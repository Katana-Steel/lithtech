#include "Stdafx.h"
#include "TestBotNav.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "SFXMgr.h"
#include <math.h>
#include <map>
#include <queue>

namespace
{
	const float kCell		= 32.0f;
	const float kMaxStep	= 22.0f;	// the player walks up a step this high
	const float kMaxDrop	= 320.0f;	// the player walks off a ledge this high
	const float kBelowLeg	= 128.0f;	// a walk can pass this far under the lower end of its leg: the floor of a stairs point is not exact
	const float kGapJumpRise = 40.0f;	// a jump over a gap can land this much higher: a running jump rises 82
	const float kKnee		= 30.0f;
	const float kChest		= 72.0f;
	const float kHeadRoom	= 110.0f;	// from the feet to the top of the head, with a margin
	const float kWallGap	= 22.0f;	// a cell with a wall nearer than this costs more
	const float kHalfWidth	= 20.0f;	// the half width of the player, a bit less than its hit box
	const int	kMaxNodes	= 8000;
	const float kHazardCost	= 2000.0f;	// a cell in a damage volume: the path crosses one only if no other way exists

	bool NavFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		if (hObj == g_pLTClient->GetClientObject() || hObj == g_pPlayerMgr->GetMoveMgr()->GetObject()) return false;
		CSFXMgr* pSFXMgr = g_pGameClientShell->GetSFXMgr();
		return !pSFXMgr->GetCharacterFromHitBox(hObj) && !pSFXMgr->FindSpecialFX(SFX_CHARACTER_ID, hObj);
	}

	bool Ray(const LTVector& vFrom, const LTVector& vTo, LTVector* pHit)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = NavFilter;
		if (!g_pLTClient->IntersectSegment(&query, &info)) return false;
		if (pHit) *pHit = info.m_Point;
		return true;
	}

	// A ray can slip through the seam between two floor triangles. Two rays a few units apart keep the higher hit.
	bool FloorAt(float x, float z, float fTop, float fBottom, float& fFloor)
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

	// True if the floor is also under four points around the centre of the cell.
	bool IsFirm(float x, float z, float fFloor)
	{
		static const float s_aOffsets[4][2] = { { 10.0f, 10.0f }, { -10.0f, 10.0f }, { 10.0f, -10.0f }, { -10.0f, -10.0f } };
		for (int i = 0; i < 4; ++i)
		{
			float fHere = 0.0f;
			if (!FloorAt(x + s_aOffsets[i][0], z + s_aOffsets[i][1], fFloor + 12.0f, fFloor - 12.0f, fHere)) return false;
		}
		return true;
	}

	// The player is wider than a ray: test the passage at the centre and at each side, at knee and chest height.
	bool IsPassage(const LTVector& vFrom, const LTVector& vTo)
	{
		LTVector vDir = vTo - vFrom;
		vDir.y = 0.0f;
		vDir.Normalize();
		LTVector vSide(-vDir.z * kHalfWidth, 0.0f, vDir.x * kHalfWidth);
		for (int nSide = -1; nSide <= 1; ++nSide)
		{
			for (int nHeight = 0; nHeight < 2; ++nHeight)
			{
				LTVector vUp(0.0f, nHeight ? kChest : kKnee, 0.0f);
				if (Ray(vFrom + vUp + vSide * (float)nSide, vTo + vUp + vSide * (float)nSide, LTNULL)) return false;
			}
		}
		return true;
	}

	// The player is a cylinder that also collides with the player blockers, which rays do not see. A probe with the
	// player flags and dims slides from cell to cell over the steps: the passage is closed if it stops short.
	class PlayerProbe
	{
	public:
		PlayerProbe(const LTVector& vHalfDims, bool bOn) : m_hObject(LTNULL), m_vHalfDims(vHalfDims), m_fStair(kMaxStep), m_bDoorsOpen(false), m_bCharactersOpen(false)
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
			m_vHalfDims.y = LTMAX(m_vHalfDims.y - m_fStair * 0.5f - 1.0f, 8.0f);
			g_pPhysicsLT->SetObjectDims(m_hObject, &m_vHalfDims, 0);
		}
		~PlayerProbe()
		{
			if (m_hObject) g_pLTClient->RemoveObject(m_hObject);
		}
		// The probe must be solid to stop at the world. FLAG2_SPECIALNONSOLID lets it pass through the player.
		// fFloor is the higher floor of the two cells.
		bool IsOpen(float x0, float z0, float x1, float z1, float fFloor) const
		{
			if (!m_hObject) return true;
			float y = fFloor + m_fStair + 1.0f + m_vHalfDims.y;
			LTVector vStart(x0, y, z0), vEnd(x1, y, z1), vAt;
			g_pPhysicsLT->MoveObject(m_hObject, &vStart, MOVEOBJECT_TELEPORT);
			g_pPhysicsLT->MoveObject(m_hObject, &vEnd, 0);
			g_pLTClient->GetObjectPos(m_hObject, &vAt);
			float fWant = (vEnd - vStart).Mag(), fGot = (vAt - vStart).Mag();
			if (fGot >= fWant - 2.0f) return true;
			return (m_bDoorsOpen && IsWorldModelAhead(vAt, vEnd)) || (m_bCharactersOpen && IsCharacterNear(vAt));
		}
		// A door is a world model that opens when the player comes near: CheckLeg lets the box pass it.
		void SetDoorsOpen(bool bOpen) { m_bDoorsOpen = bOpen; }
		void SetCharactersOpen(bool bOpen) { m_bCharactersOpen = bOpen; }
	private:
		HOBJECT		m_hObject;
		LTVector	m_vHalfDims;
		float		m_fStair;	// the stair height of the player mover
		bool		m_bDoorsOpen;
		bool		m_bCharactersOpen;
		// A character stops the box too, but it moves away.
		bool IsCharacterNear(const LTVector& vAt) const
		{
			CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
			for (int i = 0; pList && i < pList->GetSize(); ++i)
			{
				CSpecialFX* pFX = (*pList)[i];
				if (!pFX || !pFX->GetServerObj() || pFX->GetServerObj() == g_pLTClient->GetClientObject()) continue;
				LTVector vPos;
				g_pLTClient->GetObjectPos(pFX->GetServerObj(), &vPos);
				float dx = vPos.x - vAt.x, dz = vPos.z - vAt.z;
				if (dx * dx + dz * dz < (m_vHalfDims.x * 2.0f + 40.0f) * (m_vHalfDims.x * 2.0f + 40.0f) && fabsf(vPos.y - vAt.y) < 120.0f) return true;
			}
			return false;
		}
		bool IsWorldModelAhead(const LTVector& vAt, const LTVector& vEnd) const
		{
			LTVector vDir = vEnd - vAt;
			vDir.y = 0.0f;
			if (vDir.MagSqr() < 1.0f) return false;
			vDir.Normalize();
			IntersectQuery query;
			IntersectInfo info;
			query.m_From = vAt;
			query.m_To = vAt + vDir * (m_vHalfDims.x * 1.5f + 8.0f);
			query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID;
			query.m_FilterFn = NavFilter;
			if (!g_pLTClient->IntersectSegment(&query, &info) || !info.m_hObject) return false;
			uint32 nType = OT_NORMAL;
			g_pCommonLT->GetObjectType(info.m_hObject, &nType);
			return nType == OT_WORLDMODEL && !IsMainWorld(info.m_hObject);
		}
	};

	struct Node
	{
		int		ix, iz;
		float	y;
		float	g;
		int		nParent;
		bool	bJump;
		bool	bClosed;
	};

	long long Key(int ix, int iz, float y)
	{
		long long nLevel = (long long)floorf(y / 40.0f);
		return ((long long)(ix + 100000) << 40) ^ ((long long)(iz + 100000) << 20) ^ (nLevel + 50000);
	}
}

bool TestBotNav::Plan(const LTVector& vFrom, const LTVector& vTo, const LTVector& vPlayerDims, float fRadius, bool bFloorGoal, float fMaxClimb,
	float fMaxGap, bool bProbe, std::vector<PathPoint>& aPath, std::string& sNote)
{
	aPath.clear();
	PlayerProbe probe(vPlayerDims, bProbe);
	float fStartY = vFrom.y;
	FloorAt(vFrom.x, vFrom.z, vFrom.y + 20.0f, vFrom.y - 100.0f, fStartY);

	float fFlat = (float)sqrt((vTo.x - vFrom.x) * (vTo.x - vFrom.x) + (vTo.z - vFrom.z) * (vTo.z - vFrom.z));
	int nBound = LTMIN((int)(fFlat / kCell) + 40, 160);
	float fGoalRadius = LTMAX(fRadius, kCell * 0.75f);
	int nMaxGapCells = LTMAX(2, (int)(fMaxGap / kCell));

	std::vector<Node> aNodes;
	std::map<long long, int> mapIndex;
	typedef std::pair<float, int> Entry;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry> > open;

	Node start;
	start.ix = start.iz = 0;
	start.y = fStartY;
	start.g = 0.0f;
	start.nParent = -1;
	start.bJump = false;
	start.bClosed = false;
	aNodes.push_back(start);
	mapIndex[Key(0, 0, fStartY)] = 0;
	open.push(Entry(fFlat, 0));

	int nGoal = -1;
	int nClosest = 0;
	float fClosest = fFlat;
	while (!open.empty() && (int)aNodes.size() < kMaxNodes)
	{
		int nCur = open.top().second;
		open.pop();
		if (aNodes[nCur].bClosed) continue;
		aNodes[nCur].bClosed = true;
		Node cur = aNodes[nCur];
		float cx = vFrom.x + cur.ix * kCell, cz = vFrom.z + cur.iz * kCell;
		float fGoalFlat = (float)sqrt((vTo.x - cx) * (vTo.x - cx) + (vTo.z - cz) * (vTo.z - cz));
		if (fGoalFlat < fClosest)
		{
			fClosest = fGoalFlat;
			nClosest = nCur;
		}
		float fAbove = vTo.y - cur.y;
		// The centre of a trigger box can be under the floor: its box goes down too.
		bool bHeightOk = bFloorGoal ? fabsf(fAbove) < 60.0f : (fAbove > -200.0f && fAbove < 250.0f);
		if (fGoalFlat <= fGoalRadius && bHeightOk)
		{
			nGoal = nCur;
			break;
		}

		for (int dx = -1; dx <= 1; ++dx)
		{
			for (int dz = -1; dz <= 1; ++dz)
			{
				if (!dx && !dz) continue;
				float fStepLen = (dx && dz) ? 1.41421f : 1.0f;
				for (int k = 1; k <= nMaxGapCells; ++k)
				{
					int nx = cur.ix + dx * k, nz = cur.iz + dz * k;
					if (abs(nx) > nBound || abs(nz) > nBound) break;
					float tx = vFrom.x + nx * kCell, tz = vFrom.z + nz * kCell;
					float fFloor = 0.0f;
					bool bGap = k > 1;
					// A short gap can also rise: the jump has height to spare over two or three cells.
					float fGapRise = k <= 3 ? LTMAX(24.0f, fMaxClimb - 40.0f) : 24.0f;
					float fTop = cur.y + (bGap ? fGapRise + 8.0f : fMaxClimb + 8.0f);
					float fBottom = cur.y - (bGap ? 96.0f : kMaxDrop);
					if (!FloorAt(tx, tz, fTop, fBottom, fFloor))
					{
						// No floor: a gap. The next cells on the line can be a landing.
						continue;
					}
					float dy = fFloor - cur.y;
					if (dy > (bGap ? fGapRise : fMaxClimb)) break;
					// A diagonal step must not cut a corner over a void: both side cells need a floor.
					if (dx && dz && k == 1)
					{
						float fSide = 0.0f;
						if (!FloorAt(cx + dx * kCell, cz, fTop, fBottom, fSide) || fabsf(fSide - cur.y) > fMaxClimb
							|| !FloorAt(cx, cz + dz * kCell, fTop, fBottom, fSide) || fabsf(fSide - cur.y) > fMaxClimb)
						{
							break;
						}
					}
					float fHigh = LTMAX(cur.y, fFloor) + (bGap ? 18.0f : 0.0f);
					if (!IsPassage(LTVector(cx, fHigh, cz), LTVector(tx, fHigh, tz))) break;
					if (!probe.IsOpen(cx, cz, tx, tz, fHigh)) break;
					bool bJump = bGap || dy > kMaxStep;
					// A jump goes straight at a face: a jump across a corner hits the edge.
					if (bJump && dx && dz) break;
					// A beam over the take-off stops the head before the feet rise over the ledge.
					if (bJump && Ray(LTVector(cx, cur.y + kChest, cz), LTVector(cx, cur.y + LTMAX(dy, 0.0f) + 24.0f + kHeadRoom, cz), LTNULL)) break;
					float fCost = kCell * k * fStepLen * (bGap ? 1.6f : 1.0f) + (bJump ? 48.0f : 0.0f) + (dy < -64.0f ? 32.0f : 0.0f);
					if (TestBotNav::IsHazard(tx, fFloor, tz, true)) fCost += kHazardCost;
					// A jump must land on a cell with a floor all around its centre: the edge of a block is no landing.
					bool bFirm = IsFirm(tx, tz, fFloor);
					if (bJump && !bFirm) continue;
					if (!bFirm) fCost += 32.0f;
					// A landing far under the take-off is often the narrow top of a part in a pit: prefer a level landing farther on.
					if (bGap && dy < -24.0f) fCost += -dy * 6.0f;
					long long nKey = Key(nx, nz, fFloor);
					std::map<long long, int>::iterator it = mapIndex.find(nKey);
					int nNext;
					if (it == mapIndex.end())
					{
						// A cell near a wall costs more: the player is wider than a ray.
						bool bNearWall = false;
						for (int nDir = 0; nDir < 4 && !bNearWall; ++nDir)
						{
							LTVector vSide(nDir == 0 ? kWallGap : (nDir == 1 ? -kWallGap : 0.0f), 0.0f, nDir == 2 ? kWallGap : (nDir == 3 ? -kWallGap : 0.0f));
							LTVector vKnee(tx, fFloor + kKnee, tz);
							bNearWall = Ray(vKnee, vKnee + vSide, LTNULL);
						}
						Node next;
						next.ix = nx;
						next.iz = nz;
						next.y = fFloor;
						next.g = -1.0f;
						next.nParent = -1;
						next.bJump = false;
						next.bClosed = false;
						nNext = (int)aNodes.size();
						aNodes.push_back(next);
						mapIndex[nKey] = nNext;
						if (bNearWall) fCost += 24.0f;
					}
					else
					{
						nNext = it->second;
					}
					Node& next = aNodes[nNext];
					float g = cur.g + fCost;
					if (!next.bClosed && (next.g < 0.0f || g < next.g))
					{
						next.g = g;
						next.nParent = nCur;
						next.bJump = bJump;
						float h = (float)sqrt((vTo.x - tx) * (vTo.x - tx) + (vTo.z - tz) * (vTo.z - tz));
						open.push(Entry(g + 1.2f * h, nNext));
					}
					// After a drop, a jump can still land farther on the line, on a higher floor.
					if (dy >= (bGap ? -24.0f : -48.0f)) break;
				}
			}
		}
	}

	if (nGoal < 0)
	{
		const Node& near = aNodes[nClosest];
		char szNote[256];
		snprintf(szNote, sizeof(szNote), "no walk path on the grid (%u cells); nearest reach (%.0f %.0f %.0f), %.0f from the goal",
			(unsigned)aNodes.size(), vFrom.x + near.ix * kCell, near.y, vFrom.z + near.iz * kCell, fClosest);
		sNote = szNote;
		return false;
	}

	std::vector<PathPoint> aRaw;
	for (int n = nGoal; n >= 0; n = aNodes[n].nParent)
	{
		PathPoint p;
		p.vPos = LTVector(vFrom.x + aNodes[n].ix * kCell, aNodes[n].y, vFrom.z + aNodes[n].iz * kCell);
		p.bJump = aNodes[n].bJump;
		aRaw.push_back(p);
	}
	std::reverse(aRaw.begin(), aRaw.end());

	// Keep the turns, the jumps and the height changes. The first point is the start cell.
	for (size_t i = 1; i < aRaw.size(); ++i)
	{
		bool bLast = i + 1 == aRaw.size();
		if (!bLast && !aRaw[i].bJump && !aRaw[i + 1].bJump)
		{
			LTVector a = aRaw[i].vPos - aRaw[i - 1].vPos, b = aRaw[i + 1].vPos - aRaw[i].vPos;
			bool bStraight = fabsf(a.x * b.z - a.z * b.x) < 1.0f && a.x * b.x + a.z * b.z > 0.0f;
			if (bStraight && fabsf(a.y) < kMaxStep && fabsf(b.y) < kMaxStep) continue;
		}
		aPath.push_back(aRaw[i]);
	}
	if (aPath.empty())
	{
		PathPoint p;
		p.vPos = LTVector(vTo.x, fStartY, vTo.z);
		p.bJump = false;
		aPath.push_back(p);
	}
	char szNote[128];
	snprintf(szNote, sizeof(szNote), "grid path, %u cells searched", (unsigned)aNodes.size());
	sNote = szNote;
	return true;
}

bool TestBotNav::IsHazard(float x, float fFloor, float z, bool bPlainVolumes)
{
	if (!DamageVolumeAt(x, fFloor, z).empty()) return true;
	HOBJECT aList[MAX_OVERLAPPING_CONTAINERS];
	uint32 nFlags = CC_CORROSIVE_FLUID_FLAG | CC_POISON_GAS_FLAG | CC_ELECTRICITY_FLAG | CC_ENDLESS_FALL_FLAG | CC_BURN_FLAG | (bPlainVolumes ? CC_VOLUME_FLAG : 0);
	return ::GetPointContainers(LTVector(x, fFloor + 16.0f, z), aList, MAX_OVERLAPPING_CONTAINERS, nFlags) > 0;
}

bool TestBotNav::FloorUnder(float x, float z, float fTop, float& fFloor)
{
	return FloorAt(x, z, fTop, fTop - 4000.0f, fFloor);
}

bool TestBotNav::BoxFloorUnder(float x, float z, float fTop, float fHalfWidth, float& fFloor)
{
	static const float s_aCorners[5][2] = { { 0.0f, 0.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
	float d = LTMAX(fHalfWidth - 2.0f, 0.0f);
	bool bHit = false;
	for (int i = 0; i < 5; ++i)
	{
		float fHere = 0.0f;
		if (FloorAt(x + s_aCorners[i][0] * d, z + s_aCorners[i][1] * d, fTop, fTop - 4000.0f, fHere) && (!bHit || fHere > fFloor))
		{
			fFloor = fHere;
			bHit = true;
		}
	}
	return bHit;
}

namespace
{
	std::vector<TestBotNav::DamageVolume> g_aDamageVolumes;
}

void TestBotNav::SetDamageVolumes(const std::vector<DamageVolume>& aVolumes)
{
	g_aDamageVolumes = aVolumes;
}

std::string TestBotNav::DamageVolumeAt(float x, float fFloor, float z)
{
	const float kMargin = 20.0f;
	for (size_t i = 0; i < g_aDamageVolumes.size(); ++i)
	{
		const DamageVolume& v = g_aDamageVolumes[i];
		if (!v.bPad && v.bOn && x > v.vMin.x - kMargin && x < v.vMax.x + kMargin && z > v.vMin.z - kMargin && z < v.vMax.z + kMargin
			&& fFloor < v.vMax.y && fFloor + kHeadRoom > v.vMin.y)
		{
			return v.sName;
		}
	}
	return std::string();
}

namespace
{
	// A dry run of the player mover: an object with the flags and the dims of the player object of CMoveMgr
	// (FLAG_STAIRSTEP, FLAG2_PLAYERCOLLIDE) moves with MoveObject, as the player does, and falls to the floor
	// after each step. The engine then does the stair steps and stops at the player blockers.
	class DryMover
	{
	public:
		explicit DryMover(const LTVector& vHalfDims) : m_hObject(LTNULL), m_vHalfDims(vHalfDims)
		{
			ObjectCreateStruct ocs;
			INIT_OBJECTCREATESTRUCT(ocs);
			ocs.m_ObjectType = OT_NORMAL;
			ocs.m_Flags = FLAG_SOLID | FLAG_STAIRSTEP;
			ocs.m_Flags2 = FLAG2_PLAYERCOLLIDE | FLAG2_SPECIALNONSOLID;
			g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &ocs.m_Pos);
			m_hObject = g_pLTClient->CreateObject(&ocs);
			if (m_hObject) g_pPhysicsLT->SetObjectDims(m_hObject, &m_vHalfDims, 0);
		}
		~DryMover()
		{
			if (m_hObject) g_pLTClient->RemoveObject(m_hObject);
		}
		bool IsValid() const { return !!m_hObject; }
		LTVector Feet() const
		{
			LTVector v;
			g_pLTClient->GetObjectPos(m_hObject, &v);
			v.y -= m_vHalfDims.y;
			return v;
		}
		void PlaceAt(const LTVector& vFeet)
		{
			LTVector v(vFeet.x, vFeet.y + m_vHalfDims.y + 1.0f, vFeet.z);
			g_pPhysicsLT->MoveObject(m_hObject, &v, MOVEOBJECT_TELEPORT);
		}
		LTVector MoveTo(const LTVector& vFeet)
		{
			LTVector v(vFeet.x, vFeet.y + m_vHalfDims.y, vFeet.z);
			g_pPhysicsLT->MoveObject(m_hObject, &v, 0);
			return Feet();
		}
		// Falls down at most fMax units: the feet then stand on the floor, or hang fMax under the start.
		// MoveObject slides the box down a slope: the fall keeps the start x and z, as the player stands on a slope.
		// After a slide, the height comes from the floor rays at the start x and z: the slid height is inside the slope.
		LTVector Fall(float fMax)
		{
			LTVector vStart = Feet();
			LTVector v = vStart;
			v.y -= fMax;
			v = MoveTo(v);
			float fFloor = 0.0f;
			bool bSlid = fabsf(v.x - vStart.x) > 0.5f || fabsf(v.z - vStart.z) > 0.5f;
			if (bSlid && TestBotNav::BoxFloorUnder(vStart.x, vStart.z, vStart.y + 1.0f, m_vHalfDims.x, fFloor) && fFloor > v.y) v.y = LTMIN(fFloor, vStart.y);
			v.x = vStart.x;
			v.z = vStart.z;
			LTVector vCentre(v.x, v.y + m_vHalfDims.y, v.z);
			g_pPhysicsLT->MoveObject(m_hObject, &vCentre, MOVEOBJECT_TELEPORT);
			return v;
		}
	private:
		HOBJECT		m_hObject;
		LTVector	m_vHalfDims;
	};

	bool IsCharacterNear(const LTVector& vFeet, float fRadius)
	{
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		for (int i = 0; pList && i < pList->GetSize(); ++i)
		{
			CSpecialFX* pFX = (*pList)[i];
			if (!pFX || !pFX->GetServerObj() || pFX->GetServerObj() == g_pLTClient->GetClientObject()) continue;
			LTVector vPos;
			g_pLTClient->GetObjectPos(pFX->GetServerObj(), &vPos);
			float dx = vPos.x - vFeet.x, dz = vPos.z - vFeet.z;
			if (dx * dx + dz * dz < fRadius * fRadius && vPos.y > vFeet.y - 60.0f && vPos.y < vFeet.y + 180.0f) return true;
		}
		return false;
	}

	bool IsWorldModelAhead(const LTVector& vFeet, const LTVector& vTo, float fReach)
	{
		LTVector vDir = vTo - vFeet;
		vDir.y = 0.0f;
		if (vDir.MagSqr() < 1.0f) return false;
		vDir.Normalize();
		for (int nHeight = 0; nHeight < 2; ++nHeight)
		{
			IntersectQuery query;
			IntersectInfo info;
			query.m_From = vFeet + LTVector(0.0f, nHeight ? kChest : kKnee, 0.0f);
			query.m_To = query.m_From + vDir * fReach;
			query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID;
			query.m_FilterFn = NavFilter;
			if (!g_pLTClient->IntersectSegment(&query, &info) || !info.m_hObject) continue;
			uint32 nType = OT_NORMAL;
			g_pCommonLT->GetObjectType(info.m_hObject, &nType);
			if (nType == OT_WORLDMODEL && !IsMainWorld(info.m_hObject)) return true;
		}
		return false;
	}

	TestBotNav::PathPoint MakePoint(const LTVector& vFeet, bool bJump)
	{
		TestBotNav::PathPoint p;
		p.vPos = vFeet;
		p.bJump = bJump;
		return p;
	}
}

std::string TestBotNav::CheckLeg(const LTVector& vFrom, const LTVector& vTo, const LTVector& vPlayerDims, bool bDoor, float fMaxClimb, float fMaxGap,
	std::vector<PathPoint>& aJumps, LTVector& vEnd, std::string* pTrace)
{
	aJumps.clear();
	DryMover mover(vPlayerDims);
	vEnd = vTo;
	if (!mover.IsValid()) return std::string();
	float fStair = kMaxStep;
	g_pPhysicsLT->GetStairHeight(fStair);
	float fFromFloor = vFrom.y, fToFloor = vTo.y;
	// vFrom is exact feet (the player or the end of the last dry run): a ledge beside it must not lift the start.
	BoxFloorUnder(vFrom.x, vFrom.z, vFrom.y + fStair + 2.0f, vPlayerDims.x, fFromFloor);
	BoxFloorUnder(vTo.x, vTo.z, vTo.y + 48.0f, vPlayerDims.x, fToFloor);
	float fLow = LTMIN(fFromFloor, fToFloor);
	mover.PlaceAt(LTVector(vFrom.x, fFromFloor + fStair, vFrom.z));
	LTVector vFeet = mover.Fall(fStair + 48.0f);
	vEnd = vFeet;
	char sz[160];
	int nSlow = 0;
	float fBest = 1.0e9f;
	for (int nGuard = 0; nGuard < 400; ++nGuard)
	{
		float fLeft = (float)sqrt((vTo.x - vFeet.x) * (vTo.x - vFeet.x) + (vTo.z - vFeet.z) * (vTo.z - vFeet.z));
		if (fLeft < 12.0f) return std::string();
		// A path point near a wall: the box stays a little off it, and the walk ends there.
		if (fLeft < fBest - 2.0f)
		{
			fBest = fLeft;
			nSlow = 0;
		}
		else if (++nSlow >= 6)
		{
			if (fLeft < 40.0f) return std::string();
			LTSNPrintF(sz, sizeof(sz), "the player box stops at (%.0f %.0f %.0f)", vFeet.x, vFeet.y, vFeet.z);
			return sz;
		}
		float fAdvance = LTMIN(16.0f, fLeft);
		LTVector vDir(vTo.x - vFeet.x, 0.0f, vTo.z - vFeet.z);
		vDir *= 1.0f / fLeft;
		LTVector vWant(vFeet.x + vDir.x * fAdvance, vFeet.y, vFeet.z + vDir.z * fAdvance);
		LTVector vAt = mover.MoveTo(vWant);
		float fGot = fLeft - (float)sqrt((vTo.x - vAt.x) * (vTo.x - vAt.x) + (vTo.z - vAt.z) * (vTo.z - vAt.z));
		if (fGot < fAdvance * 0.5f)
		{
			// A door or a character opens the way. A ledge up to the jump height needs a jump.
			if ((bDoor && IsWorldModelAhead(vAt, vTo, vPlayerDims.x + 24.0f)) || IsCharacterNear(vAt, vPlayerDims.x * 2.0f + 40.0f))
			{
				mover.PlaceAt(vWant);
				vFeet = mover.Fall(fStair + 48.0f);
				vEnd = vFeet;
				continue;
			}
			LTVector vTop = mover.MoveTo(LTVector(vAt.x, vAt.y + fMaxClimb, vAt.z));
			LTVector vOver = mover.MoveTo(LTVector(vWant.x + vDir.x * vPlayerDims.x, vTop.y, vWant.z + vDir.z * vPlayerDims.x));
			LTVector vLand = mover.Fall(fMaxClimb + 48.0f);
			if ((vOver - vAt).Dot(vDir) > fAdvance * 0.5f && vLand.y > vAt.y + 1.0f && vLand.y - vAt.y <= fMaxClimb)
			{
				aJumps.push_back(MakePoint(vAt, false));
				aJumps.push_back(MakePoint(vLand, true));
				vFeet = vLand;
				vEnd = vFeet;
				continue;
			}
			// A corner on the line: the player steps to the side and walks on.
			bool bAround = false;
			LTVector vSide(-vDir.z, 0.0f, vDir.x);
			for (int nSide = -1; nSide <= 1 && !bAround; nSide += 2)
			{
				for (float fOff = 24.0f; fOff <= 72.0f && !bAround; fOff += 24.0f)
				{
					mover.PlaceAt(vAt);
					mover.Fall(fStair + 48.0f);
					LTVector vAside = mover.MoveTo(vAt + vSide * (fOff * (float)nSide));
					if ((vAside - vAt).Mag() < fOff - 4.0f) break;
					vAside = mover.Fall(fStair + 48.0f);
					if (vAside.y < vAt.y - fStair - 2.0f) break;
					LTVector vOn = mover.MoveTo(LTVector(vAside.x + vDir.x * 32.0f, vAside.y, vAside.z + vDir.z * 32.0f));
					float fOnLeft = (float)sqrt((vTo.x - vOn.x) * (vTo.x - vOn.x) + (vTo.z - vOn.z) * (vTo.z - vOn.z));
					if (fOnLeft > fLeft - 16.0f) continue;
					LTVector vOnFloor = mover.Fall(fStair + 48.0f);
					if (vOnFloor.y < vAside.y - fStair - 47.0f) continue;
					aJumps.push_back(MakePoint(vAside, false));
					vFeet = vOnFloor;
					vEnd = vFeet;
					bAround = true;
				}
			}
			if (bAround) continue;
			// A world model can be a door, a gate or a platform that the level moves: the real walk tests it. If it stays
			// closed, the walk makes no progress and excludes the link.
			if (IsWorldModelAhead(vAt, vTo, vPlayerDims.x + 24.0f))
			{
				mover.PlaceAt(vWant);
				vFeet = mover.Fall(fStair + 48.0f);
				vEnd = vFeet;
				continue;
			}
			LTSNPrintF(sz, sizeof(sz), "the player box stops at (%.0f %.0f %.0f)", vAt.x, vAt.y, vAt.z);
			return sz;
		}
		// On the way down to the lower end of the leg, the player can step off a ledge, as the walker does.
		float fFallMax = LTMAX(fStair + 48.0f, LTMIN(vAt.y - (fLow - kBelowLeg), kMaxDrop));
		LTVector vDown = mover.Fall(fFallMax);
		if (pTrace)
		{
			float fRay = 0.0f;
			BoxFloorUnder(vDown.x, vDown.z, vAt.y + 200.0f, vPlayerDims.x, fRay);
			char szStep[128];
			LTSNPrintF(szStep, sizeof(szStep), " (%.0f %.0f: at %.1f down %.1f ray %.1f)", vAt.x, vAt.z, vAt.y, vDown.y, fRay);
			*pTrace += szStep;
		}
		bool bDeep = vAt.y - vDown.y > fStair + 48.0f;
		if (vDown.y >= fLow - kBelowLeg && vDown.y > vAt.y - fFallMax + 1.0f && !(bDeep && IsHazard(vDown.x, vDown.y, vDown.z, false)))
		{
			vFeet = vDown;
			vEnd = vFeet;
			continue;
		}
		// The floor ends: a jump to a landing within the gap length, or a gap.
		bool bLanded = false;
		for (float d = 32.0f; d <= fMaxGap + 0.5f && !bLanded; d += 16.0f)
		{
			if (d > fLeft + 16.0f) break;
			float fStep = LTMIN(d, fLeft);
			mover.PlaceAt(LTVector(vFeet.x + vDir.x * fStep, vFeet.y + kGapJumpRise + 24.0f, vFeet.z + vDir.z * fStep));
			LTVector vLand = mover.Fall(kGapJumpRise + 72.0f);
			float fFloor = 0.0f;
			if (vLand.y > vFeet.y - 48.0f && vLand.y < vFeet.y + kGapJumpRise && IsFirm(vLand.x, vLand.z, vLand.y))
			{
				// The jump starts at the edge, on the side of the last floor.
				LTVector vEdge = vFeet;
				if (BoxFloorUnder(vAt.x, vAt.z, vFeet.y + 8.0f, vPlayerDims.x * 0.5f, fFloor) && fFloor > vFeet.y - 8.0f) vEdge = LTVector(vAt.x, fFloor, vAt.z);
				aJumps.push_back(MakePoint(vEdge, false));
				aJumps.push_back(MakePoint(vLand, true));
				vFeet = vLand;
				bLanded = true;
				vEnd = vFeet;
			}
		}
		if (bLanded) continue;
		LTSNPrintF(sz, sizeof(sz), "a gap at (%.0f %.0f): the floor falls %.0f", vAt.x, vAt.z, vAt.y - vDown.y);
		return sz;
	}
	LTSNPrintF(sz, sizeof(sz), "no end of the walk near (%.0f %.0f %.0f)", vFeet.x, vFeet.y, vFeet.z);
	return sz;
}

bool TestBotNav::PadAt(float x, float fFloor, float z)
{
	for (size_t i = 0; i < g_aDamageVolumes.size(); ++i)
	{
		const DamageVolume& v = g_aDamageVolumes[i];
		if (v.bPad && x > v.vMin.x && x < v.vMax.x && z > v.vMin.z && z < v.vMax.z && fFloor > v.vMin.y && fFloor < v.vMax.y) return true;
	}
	return false;
}
