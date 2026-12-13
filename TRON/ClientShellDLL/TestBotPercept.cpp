#include "Stdafx.h"
#include "TestBotPercept.h"
#include "TestBotNav.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "SFXMgr.h"
#include <math.h>
#include <chrono>
#include <unordered_map>
#include <algorithm>

namespace
{
	const float kStair			= 22.0f;
	const float kHalfWidth		= 20.0f;	// the side rays of a passage: a bit less than the half width of the player box
	const float kRadius			= 1500.0f;	// the map senses the floors this far from the player
	const float kPassageRadius	= 512.0f;	// and the passages this far, and on the route
	const float kRouteAhead		= 1200.0f;
	const float kBandUp			= 256.0f;	// the floor rays of a cell start this far over the feet
	const float kBandDown		= 640.0f;	// and go this far under them
	const float kStaticLife		= 60.0f;	// game seconds before the map senses a cell or a passage again
	const float kMoverLife		= 1.0f;		// the same, for a passage that a world model that can move stops
	// A floor ray answer. A world model that the game moves or shows (a bridge, a platform) changes it without a mark.
	const float kSpanLife		= 2.0f;
	const float kWorldChangeTime	= 3.0f;
	const float kBlockedLife	= 30.0f;	// a walk that a block stopped
	const float kJumpRegion		= 1024.0f;	// a jump up that failed twice: the jumps as high from take-offs this near fail too
	const double kFrameBudget	= 0.0012;	// real seconds of sensing in a frame
	const int	kMaxLevels		= 3;
	const int	kMaxSpans		= 8;

	double RealNow()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}

	float GameNow()
	{
		return g_pLTClient->GetTime();
	}

	HOBJECT g_hProbe = LTNULL;

	// The longest recent time of one unit of sensing (a column, or a passage with the column of its next cell), in real seconds.
	// A unit starts only if it can end inside the budget of the frame.
	// A unit with a box sweep or a new column takes up to about 0.2 ms.
	const double kMinUnitCost = 0.00015;
	double g_fUnitCost = kMinUnitCost;

	bool HasTime(double fEnd)
	{
		return RealNow() + g_fUnitCost <= fEnd;
	}

	class UnitTimer
	{
	public:
		UnitTimer() : m_fStart(RealNow()) {}
		~UnitTimer() { g_fUnitCost = LTMAX(RealNow() - m_fStart, LTMAX(g_fUnitCost * 0.999, kMinUnitCost)); }
	private:
		double m_fStart;
	};

	bool Filter(HOBJECT hObj, void* /*pUserData*/)
	{
		return TestBotPercept::IsWalkObstacle(hObj);
	}

	struct Stats
	{
		Stats() : nQueries(0), nFrames(0), nFrameQueries(0), fFrameMs(0.0f), fLongestMs(0.0f), nLongestQueries(0), fTotalMs(0.0), nCacheHits(0), nCacheMisses(0) {}
		int		nQueries;
		int		nFrames;
		int		nFrameQueries;
		float	fFrameMs;
		float	fLongestMs;
		int		nLongestQueries;
		double	fTotalMs;
		int		nCacheHits;
		int		nCacheMisses;
	};
	Stats g_Stats;
	// The sensing time of each frame since the game started, in ms. A world entry does not clear it.
	std::vector<float> g_aFrameMs;

	bool Ray(const LTVector& vFrom, const LTVector& vTo, LTVector* pHit, HOBJECT* phObj = LTNULL)
	{
		g_Stats.nQueries++;
		g_Stats.nFrameQueries++;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = Filter;
		if (!g_pLTClient->IntersectSegment(&query, &info)) return false;
		if (pHit) *pHit = info.m_Point;
		if (phObj) *phObj = info.m_hObject;
		return true;
	}

	// A world model that is not the main world and not in the fixed list of the server: a door, a gate, a platform.
	bool IsMover(HOBJECT hObj)
	{
		if (!hObj || IsMainWorld(hObj)) return false;
		uint32 nType = OT_NORMAL;
		g_pCommonLT->GetObjectType(hObj, &nType);
		return nType == OT_WORLDMODEL && TestBotNav::FixedWorldModelName(hObj).empty();
	}

	// The floor rays of the grid search: two rays a few units apart, the higher hit.
	bool RawFloor(float x, float z, float fTop, float fBottom, float& fFloor)
	{
		LTVector vHit;
		bool bHit = false;
		for (int i = 0; i < 2; ++i)
		{
			float dx = i ? 3.0f : 0.0f, dz = i ? 2.0f : 0.0f;
			if (Ray(LTVector(x + dx, fTop, z + dz), LTVector(x + dx, fBottom, z + dz), &vHit) && (!bHit || vHit.y > fFloor))
			{
				fFloor = vHit.y;
				bHit = true;
			}
		}
		return bHit;
	}

	struct Span
	{
		float	fTop, fBottom, fFloor;
		float	fTime;
		bool	bHit;
	};

	struct Level
	{
		float	y;
		float	fHead;		// the free height over the floor (up to 120)
		bool	bHazard;
	};

	struct Column
	{
		Column() : fTime(-1.0f), nLevels(0) {}
		float	fTime;		// the game time of the floor sensing, or -1
		int		nLevels;
		Level	aLevels[kMaxLevels];
	};

	struct PassageEntry
	{
		TestBotPercept::Passage	p;
		float	fTime;
		float	x, z;		// the middle of the passage, for the dirty marks
	};

	struct Mark
	{
		LTVector	v;
		float		fRadius;
		float		fTime;
	};

	struct LearnedJump
	{
		LTVector	vFrom, vTo;
		int			n;
	};

	struct LearnedWalk
	{
		LTVector	vFrom, vTo;
		float		fTime;
	};

	long long CellKey(int ix, int iz)
	{
		return ((long long)(ix + (1 << 20)) << 22) ^ (long long)(iz + (1 << 20));
	}

	int CellOf(float v)
	{
		return (int)floorf(v / TestBotPercept::kCell + 0.5f);
	}

	long long PointKey(float x, float z)
	{
		return ((long long)((int)floorf(x + 0.5f) + (1 << 22)) << 24) ^ (long long)((int)floorf(z + 0.5f) + (1 << 22));
	}

	struct PassageKey
	{
		int x0, z0, x1, z1, h;
		bool operator==(const PassageKey& o) const { return x0 == o.x0 && z0 == o.z0 && x1 == o.x1 && z1 == o.z1 && h == o.h; }
	};
	struct PassageHash
	{
		size_t operator()(const PassageKey& k) const
		{
			unsigned long long n = (unsigned long long)(unsigned)k.x0 * 73856093ULL ^ (unsigned long long)(unsigned)k.z0 * 19349663ULL
				^ (unsigned long long)(unsigned)k.x1 * 83492791ULL ^ (unsigned long long)(unsigned)k.z1 * 2654435761ULL ^ (unsigned long long)(unsigned)k.h * 40503ULL;
			return (size_t)n;
		}
	};

	struct Map
	{
		Map() : vFeet(0.0f, 0.0f, 0.0f), vDims(24.0f, 48.0f, 24.0f), vRingCentre(0.0f, 0.0f, 0.0f), nRing(0), nRingIndex(0), fRingStart(-100.0f), fWorldChange(-1.0f) {}
		std::unordered_map<long long, Column>	mapColumns;
		std::unordered_map<long long, std::vector<Span> >	mapSpans;
		std::unordered_map<PassageKey, PassageEntry, PassageHash>	mapPassages;
		std::vector<Mark>			aDirty;
		std::vector<LearnedJump>	aFailedJumps;
		std::vector<LearnedWalk>	aFalls;
		std::vector<LearnedWalk>	aBlocked;
		LTVector	vFeet, vDims;
		LTVector	vRingCentre;
		int			nRing, nRingIndex;
		float		fRingStart;
		float		fWorldChange;	// the map answers sensed before this game time are old
	};
	Map g_Map;

	// The prune of the map: it forgets the cells and the passages far from the player (not the learned facts) and all
	// the floor spans. A full prune of a big map takes up to 10 ms, so it walks a number of hash buckets in each unit of work.
	// Only the bucket index stays between frames: a rehash between frames can skip or repeat some entries.
	struct Prune
	{
		Prune() : bOn(false), nTable(0), nBucket(0), vCentre(0.0f, 0.0f, 0.0f) {}
		bool		bOn;
		int			nTable;
		size_t		nBucket;
		LTVector	vCentre;
	};
	Prune g_Prune;
	const size_t kPruneBuckets = 1024;

	// True after the last bucket of the table.
	template <class Table, class Far>
	bool PruneBuckets(Table& table, Far bFar)
	{
		std::vector<typename Table::key_type> aKeys;
		size_t nEnd = LTMIN(g_Prune.nBucket + kPruneBuckets, table.bucket_count());
		for (; g_Prune.nBucket < nEnd; ++g_Prune.nBucket)
		{
			for (typename Table::local_iterator it = table.begin(g_Prune.nBucket); it != table.end(g_Prune.nBucket); ++it)
			{
				if (bFar(*it)) aKeys.push_back(it->first);
			}
		}
		for (size_t i = 0; i < aKeys.size(); ++i) table.erase(aKeys[i]);
		return g_Prune.nBucket >= table.bucket_count();
	}

	bool IsFar(float x, float z)
	{
		const float fKeep = kRadius * 1.5f;
		float dx = x - g_Prune.vCentre.x, dz = z - g_Prune.vCentre.z;
		return dx * dx + dz * dz > fKeep * fKeep;
	}

	// One unit of the prune.
	void PruneStep()
	{
		bool bDone = false;
		if (g_Prune.nTable == 0)
		{
			bDone = PruneBuckets(g_Map.mapColumns, [](const std::pair<const long long, Column>& e)
			{
				int cx = (int)((e.first >> 22) - (1 << 20)), cz = (int)((e.first & ((1LL << 22) - 1)) - (1 << 20));
				return IsFar(cx * TestBotPercept::kCell, cz * TestBotPercept::kCell);
			});
		}
		else if (g_Prune.nTable == 1)
		{
			bDone = PruneBuckets(g_Map.mapPassages, [](const std::pair<const PassageKey, PassageEntry>& e) { return IsFar(e.second.x, e.second.z); });
		}
		else
		{
			bDone = PruneBuckets(g_Map.mapSpans, [](const std::pair<const long long, std::vector<Span> >&) { return true; });
		}
		if (!bDone) return;
		g_Prune.nBucket = 0;
		if (++g_Prune.nTable > 2) g_Prune.bOn = false;
	}

	float LastDirty(float x, float z, float fSince)
	{
		float fLast = -1.0f;
		for (size_t i = 0; i < g_Map.aDirty.size(); ++i)
		{
			const Mark& m = g_Map.aDirty[i];
			if (m.fTime <= fSince) continue;
			float dx = m.v.x - x, dz = m.v.z - z;
			if (dx * dx + dz * dz <= m.fRadius * m.fRadius) fLast = LTMAX(fLast, m.fTime);
		}
		return fLast;
	}

	bool IsStale(float fTime, float fLife, float x, float z)
	{
		if (fTime < 0.0f) return true;
		float fNow = GameNow();
		if (fNow - fTime > fLife || fNow < fTime || fTime <= g_Map.fWorldChange) return true;
		return LastDirty(x, z, fTime) > 0.0f;
	}

	// The floors of a cell: a ray down from over the feet, then a ray from under the first floor. Each floor gets its head room.
	void SenseColumn(int ix, int iz, Column& c)
	{
		float x = ix * TestBotPercept::kCell, z = iz * TestBotPercept::kCell;
		float fTop = g_Map.vFeet.y + kBandUp, fBottom = g_Map.vFeet.y - kBandDown;
		c.nLevels = 0;
		c.fTime = GameNow();
		float fStart = fTop;
		for (int n = 0; n < kMaxLevels && fStart > fBottom; ++n)
		{
			float fFloor = 0.0f;
			if (!TestBotPercept::FloorIn(x, z, fStart, fBottom, fFloor)) break;
			Level& l = c.aLevels[c.nLevels++];
			l.y = fFloor;
			LTVector vHit;
			l.fHead = Ray(LTVector(x, fFloor + 4.0f, z), LTVector(x, fFloor + 120.0f, z), &vHit) ? vHit.y - fFloor : 120.0f;
			l.bHazard = TestBotNav::IsHazard(x, fFloor, z, true);
			// The next floor is under this one: a floor slab is thinner than the head room of the player.
			fStart = fFloor - LTMAX(g_Map.vDims.y * 2.0f, 64.0f);
		}
	}

	Column* GetColumn(int ix, int iz, bool bSense)
	{
		Column& c = g_Map.mapColumns[CellKey(ix, iz)];
		if (bSense && IsStale(c.fTime, kStaticLife, ix * TestBotPercept::kCell, iz * TestBotPercept::kCell)) SenseColumn(ix, iz, c);
		return c.fTime < 0.0f ? LTNULL : &c;
	}

	const Column* FindColumn(int ix, int iz)
	{
		std::unordered_map<long long, Column>::const_iterator it = g_Map.mapColumns.find(CellKey(ix, iz));
		return it == g_Map.mapColumns.end() || it->second.fTime < 0.0f ? LTNULL : &it->second;
	}

	// The level of the column nearest to the height y, within fBand, or -1.
	int LevelNear(const Column& c, float y, float fBand)
	{
		int nBest = -1;
		for (int i = 0; i < c.nLevels; ++i)
		{
			if (fabsf(c.aLevels[i].y - y) <= fBand && (nBest < 0 || fabsf(c.aLevels[i].y - y) < fabsf(c.aLevels[nBest].y - y))) nBest = i;
		}
		return nBest;
	}

	// The passages from a cell to its eight neighbours, at each floor of the cell near the feet.
	// False if the budget of the frame ends first.
	bool SensePassages(int ix, int iz, const TestBotPercept::BoxProbe& probe, double fEnd)
	{
		Column* pCell = LTNULL;
		{
			UnitTimer timer;
			pCell = GetColumn(ix, iz, true);
		}
		if (!pCell) return true;
		for (int l = 0; l < pCell->nLevels; ++l)
		{
			float y = pCell->aLevels[l].y;
			if (fabsf(y - g_Map.vFeet.y) > 400.0f) continue;
			for (int dx = -1; dx <= 1; ++dx)
			{
				for (int dz = -1; dz <= 1; ++dz)
				{
					if (!dx && !dz) continue;
					if (!HasTime(fEnd)) return false;
					UnitTimer timer;
					Column* pNext = GetColumn(ix + dx, iz + dz, true);
					if (!pNext) continue;
					// The floor of the next cell that a walk or a jump up reaches, else the floor of a drop.
					int nNext = -1;
					for (int k = 0; k < pNext->nLevels; ++k)
					{
						float dy = pNext->aLevels[k].y - y;
						if (dy <= 150.0f && dy >= -320.0f && (nNext < 0 || pNext->aLevels[k].y > pNext->aLevels[nNext].y)) nNext = k;
					}
					if (nNext < 0) continue;
					float fHigh = LTMAX(y, pNext->aLevels[nNext].y);
					TestBotPercept::GetPassage(ix * TestBotPercept::kCell, iz * TestBotPercept::kCell, (ix + dx) * TestBotPercept::kCell, (iz + dz) * TestBotPercept::kCell, fHigh, &probe);
				}
			}
		}
		return true;
	}

	// The next cell of the ring walk around the player: first the near rings with their passages, then the far rings with
	// only their floors. False when the walk is done.
	bool NextRingCell(int& ix, int& iz, bool& bPassages)
	{
		int nMaxRing = (int)(kRadius / TestBotPercept::kCell);
		if (g_Map.nRing > nMaxRing) return false;
		int cx = CellOf(g_Map.vRingCentre.x), cz = CellOf(g_Map.vRingCentre.z);
		int r = g_Map.nRing;
		if (r == 0)
		{
			ix = cx;
			iz = cz;
			g_Map.nRing = 1;
			g_Map.nRingIndex = 0;
		}
		else
		{
			// A ring of radius r has 8r cells: walk its four sides.
			int i = g_Map.nRingIndex;
			int nSide = i / (2 * r), nAlong = i % (2 * r);
			switch (nSide)
			{
				case 0: ix = cx - r + nAlong; iz = cz - r; break;
				case 1: ix = cx + r; iz = cz - r + nAlong; break;
				case 2: ix = cx + r - nAlong; iz = cz + r; break;
				default: ix = cx - r; iz = cz + r - nAlong; break;
			}
			if (++g_Map.nRingIndex >= 8 * r)
			{
				g_Map.nRing++;
				g_Map.nRingIndex = 0;
			}
		}
		bPassages = r * TestBotPercept::kCell <= kPassageRadius;
		return true;
	}
}

TestBotPercept::BoxProbe::BoxProbe(const LTVector& vHalfDims, bool bOn) : m_hObject(LTNULL), m_vHalfDims(vHalfDims), m_fStair(kStair)
{
	if (!bOn) return;
	g_pPhysicsLT->GetStairHeight(m_fStair);
	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	ocs.m_ObjectType = OT_NORMAL;
	ocs.m_Flags = FLAG_SOLID;
	ocs.m_Flags2 = FLAG2_PLAYERCOLLIDE | FLAG2_SPECIALNONSOLID;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &ocs.m_Pos);
	m_hObject = g_pLTClient->CreateObject(&ocs);
	if (!m_hObject) return;
	g_hProbe = m_hObject;
	m_vHalfDims.y = LTMAX(m_vHalfDims.y - m_fStair * 0.5f - 1.0f, 8.0f);
	g_pPhysicsLT->SetObjectDims(m_hObject, &m_vHalfDims, 0);
}

TestBotPercept::BoxProbe::~BoxProbe()
{
	if (!m_hObject) return;
	if (g_hProbe == m_hObject) g_hProbe = LTNULL;
	g_pLTClient->RemoveObject(m_hObject);
}

bool TestBotPercept::IsProbe(HOBJECT hObj)
{
	return hObj && hObj == g_hProbe;
}

bool TestBotPercept::IsWalkObstacle(HOBJECT hObj)
{
	if (hObj == g_pLTClient->GetClientObject() || hObj == g_pPlayerMgr->GetMoveMgr()->GetObject() || IsProbe(hObj)) return false;
	// The player mover collides only with solid objects. A ray-hit object that is not solid (an InfoString panel, a body) is
	// no floor and no wall: the floor rays read it as a floor over a floor.
	uint32 nFlags = 0;
	g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, nFlags);
	if (!(nFlags & FLAG_SOLID)) return false;
	CSFXMgr* pSFXMgr = g_pGameClientShell->GetSFXMgr();
	return !pSFXMgr->GetCharacterFromHitBox(hObj) && !pSFXMgr->FindSpecialFX(SFX_CHARACTER_ID, hObj);
}

// The probe must be solid to stop at the world. FLAG2_SPECIALNONSOLID lets it pass through the player.
bool TestBotPercept::BoxProbe::IsOpen(float x0, float z0, float x1, float z1, float fFloor) const
{
	if (!m_hObject) return true;
	g_Stats.nQueries++;
	g_Stats.nFrameQueries++;
	float y = fFloor + m_fStair + 1.0f + m_vHalfDims.y;
	LTVector vStart(x0, y, z0), vEnd(x1, y, z1), vAt;
	// A teleport of a solid player box into a wall runs the push out of the player mover: up to 3 ms. A box that is not solid only moves.
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, 0, FLAG_SOLID);
	g_pPhysicsLT->MoveObject(m_hObject, &vStart, MOVEOBJECT_TELEPORT);
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_SOLID, FLAG_SOLID);
	g_pPhysicsLT->MoveObject(m_hObject, &vEnd, 0);
	g_pLTClient->GetObjectPos(m_hObject, &vAt);
	return (vAt - vStart).Mag() >= (vEnd - vStart).Mag() - 2.0f;
}

float TestBotPercept::LayerHeight(int nLayer)
{
	// Feet: just over a stair step. Head: just under the top of the player box.
	switch (nLayer)
	{
		case kFeet: return kStair + 4.0f;
		case kKnee: return 30.0f;
		case kWaist: return 50.0f;
		case kChest: return 72.0f;
		default: return LTMAX(g_Map.vDims.y * 2.0f - 6.0f, 80.0f);
	}
}

const char* TestBotPercept::LayerName(int nLayer)
{
	static const char* s_aszNames[kLayers] = { "feet", "knee", "waist", "chest", "head" };
	return nLayer >= 0 && nLayer < kLayers ? s_aszNames[nLayer] : "?";
}

void TestBotPercept::Reset(const std::string& /*sWhy*/)
{
	g_Map.mapColumns.clear();
	g_Map.mapSpans.clear();
	g_Map.mapPassages.clear();
	g_Map.aDirty.clear();
	g_Map.aFailedJumps.clear();
	g_Map.aFalls.clear();
	g_Map.aBlocked.clear();
	g_Map.nRing = 0;
	g_Map.nRingIndex = 0;
	g_Map.fRingStart = -100.0f;
	g_Map.fWorldChange = -1.0f;
	g_Prune = Prune();
	g_Stats = Stats();
}

void TestBotPercept::MarkWorldChanged()
{
	// A world model can take some seconds to move: what the map senses in that time is old too.
	g_Map.fWorldChange = GameNow() + kWorldChangeTime;
	g_Map.nRing = 0;
	g_Map.nRingIndex = 0;
}

void TestBotPercept::MarkDirty(const LTVector& vPos, float fRadius)
{
	Mark m;
	m.v = vPos;
	m.fRadius = fRadius;
	m.fTime = GameNow();
	g_Map.aDirty.push_back(m);
	if (g_Map.aDirty.size() > 32) g_Map.aDirty.erase(g_Map.aDirty.begin());
	// The ring walk starts again at the player, so the marked cells near it come first.
	g_Map.nRing = 0;
	g_Map.nRingIndex = 0;
}

bool TestBotPercept::FloorIn(float x, float z, float fTop, float fBottom, float& fFloor)
{
	std::vector<Span>& aSpans = g_Map.mapSpans[PointKey(x, z)];
	for (size_t i = 0; i < aSpans.size(); )
	{
		const Span& s = aSpans[i];
		if (IsStale(s.fTime, kSpanLife, x, z))
		{
			aSpans.erase(aSpans.begin() + i);
			continue;
		}
		++i;
		// The span has no floor from its top down to its floor (or its bottom): a ray that starts inside it finds the same floor.
		float fLow = s.bHit ? s.fFloor : s.fBottom;
		if (fTop > s.fTop + 0.01f || fTop < fLow - 0.01f) continue;
		if (s.bHit && s.fFloor >= fBottom)
		{
			fFloor = s.fFloor;
			g_Stats.nCacheHits++;
			return true;
		}
		if (fBottom >= fLow - 0.01f)
		{
			g_Stats.nCacheHits++;
			return false;
		}
	}
	g_Stats.nCacheMisses++;
	Span s;
	s.fTop = fTop;
	s.fBottom = fBottom;
	s.fTime = GameNow();
	s.bHit = RawFloor(x, z, fTop, fBottom, s.fFloor);
	if (aSpans.size() >= (size_t)kMaxSpans) aSpans.erase(aSpans.begin());
	aSpans.push_back(s);
	if (s.bHit) fFloor = s.fFloor;
	return s.bHit;
}

TestBotPercept::Passage TestBotPercept::GetPassage(float x0, float z0, float x1, float z1, float fHigh, const BoxProbe* pProbe)
{
	PassageKey key;
	key.x0 = (int)floorf(x0 + 0.5f);
	key.z0 = (int)floorf(z0 + 0.5f);
	key.x1 = (int)floorf(x1 + 0.5f);
	key.z1 = (int)floorf(z1 + 0.5f);
	key.h = (int)floorf(fHigh / 4.0f + 0.5f);
	bool bBox = pProbe && pProbe->IsOn();
	std::unordered_map<PassageKey, PassageEntry, PassageHash>::iterator it = g_Map.mapPassages.find(key);
	if (it != g_Map.mapPassages.end())
	{
		PassageEntry& e = it->second;
		bool bFresh = !IsStale(e.fTime, e.p.bMover ? kMoverLife : kStaticLife, e.x, e.z);
		if (bFresh && (!bBox || e.p.nBox != 0 || e.p.nBlocked))
		{
			g_Stats.nCacheHits++;
			return e.p;
		}
		// The rays are fresh, and only the box is new.
		if (bFresh && !e.p.nBlocked)
		{
			e.p.nBox = pProbe->IsOpen(x0, z0, x1, z1, fHigh) ? 1 : 2;
			return e.p;
		}
	}
	g_Stats.nCacheMisses++;
	Passage p;
	LTVector vFrom(x0, fHigh, z0), vTo(x1, fHigh, z1);
	LTVector vDir = vTo - vFrom;
	vDir.y = 0.0f;
	if (vDir.MagSqr() > 0.01f) vDir.Normalize();
	LTVector vSide(-vDir.z * kHalfWidth, 0.0f, vDir.x * kHalfWidth);
	for (int nLayer = 0; nLayer < kLayers; ++nLayer)
	{
		LTVector vUp(0.0f, LayerHeight(nLayer), 0.0f);
		// The knee and the chest also test both sides of the player: these were the rays of the first grid.
		int nSides = nLayer == kKnee || nLayer == kChest ? 1 : 0;
		for (int nSide = -nSides; nSide <= nSides; ++nSide)
		{
			HOBJECT hHit = LTNULL;
			if (Ray(vFrom + vUp + vSide * (float)nSide, vTo + vUp + vSide * (float)nSide, LTNULL, &hHit))
			{
				p.nBlocked |= 1u << nLayer;
				if (IsMover(hHit)) p.bMover = true;
				break;
			}
		}
	}
	if (bBox && !p.nBlocked) p.nBox = pProbe->IsOpen(x0, z0, x1, z1, fHigh) ? 1 : 2;
	if (p.nBox == 2)
	{
		// What stops the box: a ray at the middle of the box, along the passage.
		HOBJECT hHit = LTNULL;
		LTVector vMid(0.0f, fHigh + g_Map.vDims.y, 0.0f);
		if (Ray(vFrom + vMid - vDir * 8.0f, vTo + vMid + vDir * (g_Map.vDims.x + 8.0f), LTNULL, &hHit) && IsMover(hHit)) p.bMover = true;
	}
	PassageEntry e;
	e.p = p;
	e.fTime = GameNow();
	e.x = (x0 + x1) * 0.5f;
	e.z = (z0 + z1) * 0.5f;
	g_Map.mapPassages[key] = e;
	return p;
}

void TestBotPercept::Update(const LTVector& vFeet, const LTVector& vHalfDims, const std::vector<LTVector>& aRoute)
{
	double fStart = RealNow();
	double fEnd = fStart + kFrameBudget;
	// At least one unit runs in each frame: a slow unit must not stop the sensing.
	g_fUnitCost = LTMAX(LTMIN(g_fUnitCost * 0.9, kFrameBudget * 0.5), kMinUnitCost);
	g_Stats.nFrameQueries = 0;
	g_Map.vFeet = vFeet;
	g_Map.vDims = vHalfDims;
	float fNow = GameNow();
	// The ring walk starts again when the player moves away from its centre, and every 10 s.
	float dx = vFeet.x - g_Map.vRingCentre.x, dz = vFeet.z - g_Map.vRingCentre.z;
	if (dx * dx + dz * dz > 128.0f * 128.0f || fNow - g_Map.fRingStart > 10.0f || fNow < g_Map.fRingStart)
	{
		g_Map.vRingCentre = vFeet;
		g_Map.nRing = 0;
		g_Map.nRingIndex = 0;
		g_Map.fRingStart = fNow;
	}
	if (!g_Prune.bOn && (g_Map.mapColumns.size() > 30000 || g_Map.mapPassages.size() > 120000 || g_Map.mapSpans.size() > 60000))
	{
		g_Prune = Prune();
		g_Prune.bOn = true;
		g_Prune.vCentre = vFeet;
	}
	// The prune does one unit in each frame, and more up to half of the budget: the sensing goes on while it runs.
	for (bool bFirst = true; g_Prune.bOn && (bFirst || HasTime(fStart + kFrameBudget * 0.5)); bFirst = false)
	{
		UnitTimer timer;
		PruneStep();
	}
	BoxProbe probe(vHalfDims, true);
	// The route first: the cells under the walk ahead and their passages.
	LTVector vAt = vFeet;
	float fAlong = 0.0f;
	bool bTime = true;
	for (size_t i = 0; i < aRoute.size() && fAlong < kRouteAhead && bTime; ++i)
	{
		LTVector vSeg = aRoute[i] - vAt;
		vSeg.y = 0.0f;
		float fLen = vSeg.Mag();
		int nSteps = LTMAX(1, (int)(fLen / kCell));
		for (int n = 1; n <= nSteps && bTime; ++n)
		{
			LTVector v = vAt + (aRoute[i] - vAt) * ((float)n / (float)nSteps);
			bTime = HasTime(fEnd) && SensePassages(CellOf(v.x), CellOf(v.z), probe, fEnd);
		}
		fAlong += fLen;
		vAt = aRoute[i];
	}
	int ix = 0, iz = 0;
	bool bPassages = false;
	while (bTime && HasTime(fEnd))
	{
		// A cell that the budget cuts is sensed again first in the next frame.
		int nRing = g_Map.nRing, nRingIndex = g_Map.nRingIndex;
		if (!NextRingCell(ix, iz, bPassages)) break;
		if (bPassages)
		{
			bTime = SensePassages(ix, iz, probe, fEnd);
		}
		else
		{
			UnitTimer timer;
			GetColumn(ix, iz, true);
		}
		if (!bTime)
		{
			g_Map.nRing = nRing;
			g_Map.nRingIndex = nRingIndex;
		}
	}
	float fMs = (float)((RealNow() - fStart) * 1000.0);
	g_Stats.nFrames++;
	g_Stats.fTotalMs += fMs;
	g_aFrameMs.push_back(fMs);
	if (fMs > g_Stats.fLongestMs)
	{
		g_Stats.fLongestMs = fMs;
		g_Stats.nLongestQueries = g_Stats.nFrameQueries;
	}
}

float TestBotPercept::DropNear(const LTVector& vFeet, float fRadius, float* pLanding)
{
	float fDrop = 0.0f;
	if (pLanding) *pLanding = vFeet.y;
	int nCells = (int)ceilf(fRadius / kCell);
	int cx = CellOf(vFeet.x), cz = CellOf(vFeet.z);
	for (int dx = -nCells; dx <= nCells; ++dx)
	{
		for (int dz = -nCells; dz <= nCells; ++dz)
		{
			float fx = (cx + dx) * kCell - vFeet.x, fz = (cz + dz) * kCell - vFeet.z;
			if (fx * fx + fz * fz > fRadius * fRadius) continue;
			const Column* c = FindColumn(cx + dx, cz + dz);
			if (!c || LevelNear(*c, vFeet.y, kStair + 2.0f) >= 0) continue;
			// No floor at the height of the feet: the highest floor under them is where a fall lands.
			float fLand = -1.0e9f;
			bool bOver = false;
			for (int i = 0; i < c->nLevels; ++i)
			{
				if (c->aLevels[i].y < vFeet.y && c->aLevels[i].y > fLand) fLand = c->aLevels[i].y;
				if (c->aLevels[i].y > vFeet.y) bOver = true;
			}
			// A wall cell (a floor higher than the feet and none under) is no drop.
			if (bOver && fLand < -1.0e8f) continue;
			float fHere = fLand < -1.0e8f ? kBandDown : vFeet.y - fLand;
			if (fHere > fDrop)
			{
				fDrop = fHere;
				if (pLanding) *pLanding = fLand;
			}
		}
	}
	return fDrop;
}

namespace
{
	bool SameEnds(const LTVector& a0, const LTVector& a1, const LTVector& b0, const LTVector& b1, float fFlat, float fHeight)
	{
		float d0 = (a0.x - b0.x) * (a0.x - b0.x) + (a0.z - b0.z) * (a0.z - b0.z);
		float d1 = (a1.x - b1.x) * (a1.x - b1.x) + (a1.z - b1.z) * (a1.z - b1.z);
		return d0 <= fFlat * fFlat && d1 <= fFlat * fFlat && fabsf(a0.y - b0.y) <= fHeight && fabsf(a1.y - b1.y) <= fHeight;
	}
}

void TestBotPercept::RecordFailedJump(const LTVector& vFrom, const LTVector& vTo)
{
	for (size_t i = 0; i < g_Map.aFailedJumps.size(); ++i)
	{
		LearnedJump& j = g_Map.aFailedJumps[i];
		if (SameEnds(j.vFrom, j.vTo, vFrom, vTo, 48.0f, 24.0f))
		{
			j.n++;
			return;
		}
	}
	LearnedJump j;
	j.vFrom = vFrom;
	j.vTo = vTo;
	j.n = 1;
	g_Map.aFailedJumps.push_back(j);
}

int TestBotPercept::FailedJumps(const LTVector& vFrom, const LTVector& vTo)
{
	int n = 0;
	float fRise = vTo.y - vFrom.y;
	for (size_t i = 0; i < g_Map.aFailedJumps.size(); ++i)
	{
		const LearnedJump& j = g_Map.aFailedJumps[i];
		if (SameEnds(j.vFrom, j.vTo, vFrom, vTo, 48.0f, 24.0f)) n = LTMAX(n, j.n);
		// A jump up that failed twice: a jump up as high or higher from the same floor near it fails too.
		float fFailedRise = j.vTo.y - j.vFrom.y;
		float dx = j.vFrom.x - vFrom.x, dz = j.vFrom.z - vFrom.z;
		if (j.n >= 2 && fFailedRise > kStair && fRise >= fFailedRise - 4.0f && fabsf(j.vFrom.y - vFrom.y) <= 24.0f && dx * dx + dz * dz <= kJumpRegion * kJumpRegion)
		{
			n = LTMAX(n, j.n);
		}
	}
	return n;
}

bool TestBotPercept::PeekClosed(float x0, float z0, float x1, float z1, float fHigh)
{
	PassageKey key;
	key.x0 = (int)floorf(x0 + 0.5f);
	key.z0 = (int)floorf(z0 + 0.5f);
	key.x1 = (int)floorf(x1 + 0.5f);
	key.z1 = (int)floorf(z1 + 0.5f);
	key.h = (int)floorf(fHigh / 4.0f + 0.5f);
	for (int dh = -1; dh <= 1; ++dh)
	{
		PassageKey k = key;
		k.h += dh;
		std::unordered_map<PassageKey, PassageEntry, PassageHash>::const_iterator it = g_Map.mapPassages.find(k);
		if (it == g_Map.mapPassages.end()) continue;
		const PassageEntry& e = it->second;
		if (!IsStale(e.fTime, e.p.bMover ? kMoverLife : kStaticLife, e.x, e.z) && !e.p.IsOpen()) return true;
	}
	return false;
}

void TestBotPercept::RecordFall(const LTVector& vFrom, const LTVector& vTo)
{
	LearnedWalk w;
	w.vFrom = vFrom;
	w.vTo = vTo;
	w.fTime = GameNow();
	g_Map.aFalls.push_back(w);
	MarkDirty(vTo, 256.0f);
}

void TestBotPercept::RecordBlocked(const LTVector& vFrom, const LTVector& vTo)
{
	LearnedWalk w;
	w.vFrom = vFrom;
	w.vTo = vTo;
	w.fTime = GameNow();
	g_Map.aBlocked.push_back(w);
	if (g_Map.aBlocked.size() > 64) g_Map.aBlocked.erase(g_Map.aBlocked.begin());
	MarkDirty(vFrom, 192.0f);
}

bool TestBotPercept::IsBlocked(const LTVector& vFrom, const LTVector& vTo)
{
	float fNow = GameNow();
	LTVector vDir = vTo - vFrom;
	vDir.y = 0.0f;
	float fLen = vDir.Mag();
	if (fLen < 1.0f) return false;
	vDir *= 1.0f / fLen;
	for (size_t i = 0; i < g_Map.aBlocked.size(); ++i)
	{
		const LearnedWalk& w = g_Map.aBlocked[i];
		if (fNow - w.fTime > kBlockedLife || fNow < w.fTime) continue;
		// The stop point of the walk lies on the passage, and the walk went the same way.
		LTVector vWalk = w.vTo - w.vFrom;
		vWalk.y = 0.0f;
		if (vWalk.MagSqr() < 1.0f) continue;
		vWalk.Normalize();
		if (vWalk.Dot(vDir) < 0.7f) continue;
		LTVector vRel = w.vFrom - vFrom;
		vRel.y = 0.0f;
		float t = vRel.Dot(vDir);
		if (t < -16.0f || t > fLen + 16.0f) continue;
		LTVector vOff = vRel - vDir * t;
		if (vOff.MagSqr() <= 24.0f * 24.0f && fabsf(w.vFrom.y - vFrom.y) < 40.0f) return true;
	}
	return false;
}

std::string TestBotPercept::Describe()
{
	int nColumns = 0, nMulti = 0, nLowHead = 0, nHazard = 0;
	for (std::unordered_map<long long, Column>::const_iterator it = g_Map.mapColumns.begin(); it != g_Map.mapColumns.end(); ++it)
	{
		const Column& c = it->second;
		if (c.fTime < 0.0f) continue;
		nColumns++;
		if (c.nLevels > 1) nMulti++;
		for (int i = 0; i < c.nLevels; ++i)
		{
			if (c.aLevels[i].fHead < g_Map.vDims.y * 2.0f) nLowHead++;
			if (c.aLevels[i].bHazard) nHazard++;
		}
	}
	int nOpen = 0, nBlocked = 0, nBoxOnly = 0, nMover = 0;
	int anLowest[kLayers] = { 0, 0, 0, 0, 0 };
	for (std::unordered_map<PassageKey, PassageEntry, PassageHash>::const_iterator it = g_Map.mapPassages.begin(); it != g_Map.mapPassages.end(); ++it)
	{
		const Passage& p = it->second.p;
		if (p.IsOpen()) nOpen++;
		else nBlocked++;
		if (!p.nBlocked && p.nBox == 2) nBoxOnly++;
		if (p.bMover) nMover++;
		for (int l = 0; l < kLayers; ++l)
		{
			if (p.nBlocked & (1u << l))
			{
				anLowest[l]++;
				break;
			}
		}
	}
	int nFailed = 0;
	for (size_t i = 0; i < g_Map.aFailedJumps.size(); ++i) nFailed += g_Map.aFailedJumps[i].n;
	char sz[768];
	LTSNPrintF(sz, sizeof(sz), "%d cells (%d with floors over floors, %d floors with a low head room, %d in a damage volume); %d passages: %d open, %d blocked "
		"(lowest blocked layer: feet %d, knee %d, waist %d, chest %d, head %d; the box only %d), %d at a world model that can move; learned: %d failed jumps (%u places), "
		"%u falls, %u blocked walks; %d queries in %d frames, %.0f ms in all, longest frame %.2f ms (%d queries); cache %d hits, %d misses",
		nColumns, nMulti, nLowHead, nHazard, nOpen + nBlocked, nOpen, nBlocked, anLowest[0], anLowest[1], anLowest[2], anLowest[3], anLowest[4], nBoxOnly, nMover,
		nFailed, (unsigned)g_Map.aFailedJumps.size(), (unsigned)g_Map.aFalls.size(), (unsigned)g_Map.aBlocked.size(), g_Stats.nQueries, g_Stats.nFrames,
		g_Stats.fTotalMs, g_Stats.fLongestMs, g_Stats.nLongestQueries, g_Stats.nCacheHits, g_Stats.nCacheMisses);
	return sz;
}

std::string TestBotPercept::DescribeAt(float x, float z)
{
	int ix = CellOf(x), iz = CellOf(z);
	const Column* c = FindColumn(ix, iz);
	char sz[256];
	LTSNPrintF(sz, sizeof(sz), "cell (%.0f %.0f)", ix * kCell, iz * kCell);
	std::string s = sz;
	if (!c) return s + ": not sensed";
	for (int i = 0; i < c->nLevels; ++i)
	{
		LTSNPrintF(sz, sizeof(sz), "%s floor %.0f head room %.0f%s", i ? ";" : ":", c->aLevels[i].y, c->aLevels[i].fHead, c->aLevels[i].bHazard ? " damage volume" : "");
		s += sz;
	}
	int nPassages = 0;
	for (std::unordered_map<PassageKey, PassageEntry, PassageHash>::const_iterator it = g_Map.mapPassages.begin(); it != g_Map.mapPassages.end(); ++it)
	{
		const PassageKey& k = it->first;
		if (k.x0 != (int)floorf(ix * kCell + 0.5f) || k.z0 != (int)floorf(iz * kCell + 0.5f)) continue;
		const Passage& p = it->second.p;
		std::string sLayers;
		for (int l = 0; l < kLayers; ++l)
		{
			if (p.nBlocked & (1u << l)) sLayers += std::string(sLayers.empty() ? "" : "+") + LayerName(l);
		}
		LTSNPrintF(sz, sizeof(sz), "%s to (%d %d) at %d: %s%s%s", nPassages++ ? ";" : "; passages", k.x1, k.z1, k.h * 4, p.IsOpen() ? "open" : "blocked",
			sLayers.empty() ? (p.nBox == 2 ? " (box)" : "") : (" (" + sLayers + ")").c_str(), p.bMover ? " mover" : "");
		s += sz;
	}
	float fLanding = 0.0f;
	float fDrop = DropNear(LTVector(ix * kCell, c->nLevels ? c->aLevels[0].y : 0.0f, iz * kCell), kCell * 1.5f, &fLanding);
	if (fDrop > kStair)
	{
		LTSNPrintF(sz, sizeof(sz), "; a drop of %.0f beside it%s", fDrop, fLanding < -1.0e8f ? " into a void" : "");
		s += sz;
	}
	return s;
}

float TestBotPercept::TakeLongestFrame(int* pQueries)
{
	float f = g_Stats.fLongestMs;
	if (pQueries) *pQueries = g_Stats.nLongestQueries;
	g_Stats.fLongestMs = 0.0f;
	g_Stats.nLongestQueries = 0;
	return f;
}

bool TestBotPercept::KnownFloorNear(float x, float z, float y, float fBand, float& fFloor)
{
	const Column* c = FindColumn(CellOf(x), CellOf(z));
	int n = c ? LevelNear(*c, y, fBand) : -1;
	if (n < 0) return false;
	fFloor = c->aLevels[n].y;
	return true;
}

std::string TestBotPercept::FrameCost()
{
	if (g_aFrameMs.empty()) return "no frame of sensing";
	std::vector<float> a = g_aFrameMs;
	size_t n50 = a.size() / 2, n99 = LTMIN(a.size() - 1, a.size() * 99 / 100);
	std::nth_element(a.begin(), a.begin() + n50, a.end());
	float f50 = a[n50];
	std::nth_element(a.begin(), a.begin() + n99, a.end());
	float f99 = a[n99];
	float fMax = *std::max_element(a.begin(), a.end());
	size_t nOver = 0;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (a[i] > kFrameBudget * 1000.0) nOver++;
	}
	char sz[192];
	LTSNPrintF(sz, sizeof(sz), "sensing cost of %u frames: p50 %.3f ms, p99 %.3f ms, max %.2f ms, %u over %.1f ms", (unsigned)a.size(), f50, f99, fMax, (unsigned)nOver, kFrameBudget * 1000.0);
	return sz;
}
