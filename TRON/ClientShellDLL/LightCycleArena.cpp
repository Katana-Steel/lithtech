#include "Stdafx.h"
#include "LightCycleArena.h"
#include "LightCycleClientMgr.h"
#include "LightCycleShared.h"
#include "LightCycleSpeed.h"
#include "PlayerMgr.h"
#include "GameClientShell.h"
#include <algorithm>
#include <chrono>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

namespace
{
	const float	kCell			= 128.0f;
	const int	kGridSize		= 1024;		// cells on each side, with the start in the middle
	const int	kMaxFree		= 160000;
	const int	kBuildRays		= 6000;		// rays for each frame of the build
	const float	kWallLow		= 24.0f;	// the wall rays over the floor
	const float	kWallHigh		= 64.0f;
	const float	kFloorBand		= 64.0f;	// a floor this far from the start floor is the arena floor
	const float	kDecisionGap	= 0.05f;
	const float	kNearTurnTime	= 0.2f;
	const float	kMissileWait	= 0.1f;		// the time for the turn of a plan before its shot
	const float	kSpeedSlack		= 100.0f;
	const float	kZoneHeight		= 24.0f;		// the zone test point over the floor (the sensor height of AILightCycle)
	const int	kZoneSamples	= 16000;	// zone tests for each frame after the grid build
	// A turbo held this long with no kill or escape for it: use it on a long free road. A held turbo blocks the slot.
	const float	kTurboHold		= 8.0f;
	// The part of hits that keeps the full kill value (the attacks of the fight sandboxes hit 39 %), the prior of the
	// part (1 hit in 2 attacks), the least kill value, and the time after the predicted kill that still counts as a hit.
	const float	kAttackPart		= 0.35f;
	const int	kAttackPriorHits	= 1;
	const int	kAttackPriorRuns	= 2;
	const float	kKillScaleMin	= 0.2f;
	const float	kAttackGrace	= 1.0f;
	const float	kRoadTime		= 0.8f;		// the road of a move that a rider must not reach first
	const float	kSafeMargin		= 0.25f;	// seconds before a rider that the cycle must pass a cell of its road
	// A speed zone can make the cycle faster just after a turn. A turn thus needs more free road than the straight move.
	const float	kOnRoadTime		= 0.15f;
	const float	kTurnRoadTime	= 0.3f;
	// A second turn to the same side this near the last one makes a lane narrower than the cells of the grid.
	const float	kUTurnGap		= 3.0f * 128.0f;
	// A move is a trap if its free space is less than this part of the best move, or less than kTrapTime of ride.
	const int	kTrapPart		= 3;
	const float	kTrapTime		= 4.0f;
	// A second turn to the same side this soon after the last one needs more gain: a spiral into the own trail.
	const float	kSpiralTime		= 2.5f;
	// Turns to the same side in a row, each this soon after the one before, make a run. A third turn of a run costs
	// more: the cycle turns in a circle and closes itself in.
	const float	kRunGap			= 10.0f;
	const int	kRunTurns		= 2;
	const int	kPocketCells	= 1500;
	const float	kSealTime		= 2.0f;
	const float	kRiderPickReach	= 97.0f + 19.0f;
	const float	kRiderHoldTime	= 15.0f;		// the retail hold time of most powerup types (0x102d279c)
	const float	kPowerupReach	= 2.5f;		// seconds: the fight rides to a powerup that it reaches first in this time
	const int	kPowerupCost	= 10;		// the way to a powerup can lose this part of the free space in own cells
	const float	kNever			= 1.0e9f;
	const float	kLongSense		= 20000.0f;
	// Longer than the rides of the sandbox measures (lc-fight-*: 60 s), which thus measure the look-ahead alone.
	const float	kHuntAfter		= 65.0f;
	const float	kPowerupScoreLoss	= 150.0f;	// the way to a powerup can lose this much of the look-ahead score
	// A turn back within this time of the last turn rides a step to the side (see kBackCost).
	const float	kNoBackTime		= 0.5f;
	// The way to a powerup turns only if the turn reaches it this much sooner than the straight move.
	const float	kPowerupTurnTime	= 0.3f;
	const float	kDeathScore		= -100000.0f;	// the look-ahead score of a plan that crashes, plus 1000 a second before the crash
	// The value of a powerup that a plan takes (the local cycle holds none): a shield is one more trail hit and a ram,
	// a turbo or a missile a kill, a trail reset an escape. A turbo curse speeds the local cycle too, a force use makes
	// the riders use their shields: no value. Retail pickup: the boxes overlap, 97 + 4 units across (player).
	const float	kPowerupValue[kLCPowerup_Count] = { 500.0f, 300.0f, 100.0f, 250.0f, 100.0f, 0.0f, 250.0f, 200.0f, 0.0f, 250.0f };

	std::vector<CLightCycleArena::Goal> s_aGoals;

	float ApproachRate(float fValue, float fTarget, float fUpRate, float fDownRate, float fTime)
	{
		if (fValue < fTarget) return LTMIN(fTarget, fValue + fUpRate * fTime);
		if (fValue > fTarget) return LTMAX(fTarget, fValue - fDownRate * fTime);
		return fValue;
	}

	LTVector HeadingDir(int h)
	{
		return LTVector((float)(h == 0) - (float)(h == 2), 0.0f, (float)(h == 1) - (float)(h == 3));
	}

	int HeadingOf(const LTVector& v)
	{
		if (fabsf(v.x) >= fabsf(v.z)) return v.x >= 0.0f ? 0 : 2;
		return v.z >= 0.0f ? 1 : 3;
	}

	bool WorldFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		if (!hObj) return false;
		if (IsMainWorld(hObj)) return true;
		uint32 nType = 0;
		g_pCommonLT->GetObjectType(hObj, &nType);
		return nType == OT_WORLDMODEL;
	}

	bool RayHits(const LTVector& vFrom, const LTVector& vTo, LTVector* pHit = LTNULL)
	{
		ClientIntersectQuery query;
		ClientIntersectInfo info;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_FilterFn = WorldFilter;
		if (!g_pLTClient->IntersectSegment(&query, &info)) return false;
		if (pHit) *pHit = info.m_Point;
		return true;
	}
}

static FILE* TraceFile()
{
	static FILE* s_pFile = LTNULL;
	static bool s_bOpened = false;
	if (!s_bOpened)
	{
		s_bOpened = true;
		const char* sz = getenv("LT_LC_TRACE");
		if (sz && *sz) s_pFile = fopen(sz, "a");
	}
	return s_pFile;
}

void LightCycleTrace(const char* szFormat, ...)
{
	FILE* pFile = TraceFile();
	if (!pFile) return;
	va_list args;
	va_start(args, szFormat);
	fprintf(pFile, "{\"t\":%.3f,", g_pLTClient->GetTime());
	vfprintf(pFile, szFormat, args);
	fprintf(pFile, "}\n");
	va_end(args);
	fflush(pFile);
}

void CLightCycleArena::SetGoals(const std::vector<Goal>& aGoals)
{
	s_aGoals = aGoals;
}

CLightCycleArena::CLightCycleArena()
{
	m_bStarted = false;
	m_nAttacks = m_nAttackHits = 0;
	m_nAttackRider = -1;
	m_fAttackEnd = 0.0f;
	m_fKillScale = 1.0f;
	Reset();
}

void CLightCycleArena::Reset()
{
	if (m_bStarted) LightCycleTrace("\"k\":\"reset\"");
	// The rider ids change with each ride: an open attack ends here as a miss.
	if (m_nAttackRider >= 0)
	{
		m_nAttackRider = -1;
		m_fKillScale = LTCLAMP((float)(m_nAttackHits + kAttackPriorHits) / (float)(m_nAttacks + kAttackPriorRuns) / kAttackPart, kKillScaleMin, 1.0f);
		g_pLTClient->CPrint("LTCYCLE arena: attack missed (the ride ended): %d hits of %d attacks, the kill value is %.0f %%", m_nAttackHits, m_nAttacks, m_fKillScale * 100.0f);
	}
	m_nX = m_nZ = 0;
	m_fOX = m_fOZ = m_fFloor = 0.0f;
	m_aCell.clear();
	m_aEdge.clear();
	m_aQueue.clear();
	m_nQueueNext = 0;
	m_nFree = 0;
	m_bStarted = false;
	m_bReady = false;
	m_fBuildStart = 0.0f;
	m_aBlocked.clear();
	m_mapRiders.clear();
	m_bRidersSeen = false;
	m_bRidersDown = false;
	m_sMode.clear();
	m_sGoal.clear();
	m_aGoalCells.clear();
	m_sOffGrid.clear();
	m_fLastDecision = -1.0f;
	m_fLastFrame = -1.0f;
	m_nOwnWall = -1;
	m_fRiderGatePart = 0.75f;
	m_aBoxes.clear();
	m_aBoxStart.clear();
	m_aBoxList.clear();
	m_nBoxStamp = 0xffffffff;
	m_fLastReport = -1.0f;
	m_nLastChoice = 0;
	m_nLastTurn = 0;
	m_fLastTurnTime = -100.0f;
	m_nLastPowerup = kLCPowerup_None;
	m_fPickTime = 0.0f;
	m_sTrap.clear();
	m_vLastTurn.Init();
	m_aTurns.clear();
	m_route.bDone = false;
	m_ride.bDone = false;
	m_nRideStamp = m_nRideSeenStamp = 0;
	m_aRideMine.clear();
	m_aRideSeen.clear();
	m_nRouteW = m_nRouteI0 = m_nRouteK0 = m_nRouteG = 0;
	m_nFineI0 = m_nFineK0 = m_nFineStamp = m_nFineLower = m_aFineEnd[0] = m_aFineEnd[1] = m_aFineEnd[2] = 0;
	m_aFineBlock.clear();
	m_nRunDir = 0;
	m_nRunLen = 0;
	m_aGrown.clear();
	m_aGrownStamp.clear();
	m_aPocketSeen.clear();
	m_aPocketQueue.clear();
	m_nPocketStamp = 0;
	m_nPlanPocket = -1;
	m_bPlanSealable = false;
	m_nPowerupCell = -1;
	m_aZone.clear();
	m_aCellZone.clear();
	m_nZoneNext = 0;
	m_bZonesReady = false;
	m_nZoneCells = 0;
	m_fZoneMax = 4000.0f;
	m_fZoneAccel = 3000.0f;
	m_fSlowMin = 1000.0f;
	m_fSlowDecel = 3000.0f;
	m_aSegments.clear();
	m_aEdgeDist.clear();
	m_commit.bOn = false;
	m_commit.fTurnTime = 0.0f;
	m_commit.nSecondMove = 0;
	m_commit.nRider = -1;
	m_commit.bHug = false;
	m_fNormalMax = 0.0f;
	m_fAddUp = 400.0f;
	m_fAddDown = 100.0f;
	m_fNearDist = 75.0f;
	m_fTurboMax = 0.0f;
	m_fTurboAccel = 0.0f;
	m_bHoldTurbo = false;
	m_bHoldMissile = false;
	m_nMissileHeading = -1;
	m_bFastLogged = false;
	m_fTurnWait = 0.0f;
	m_fTurnGap = 0.0f;
	m_fMissileEnd = 0.0f;
	m_szMissileWhy = "";
	m_fMissileSpeed = 9000.0f;
	m_simMissile.bOn = false;
	m_simMissile.nVictim = -1;
	m_aCuts.clear();
	m_aSimPowerups.clear();
	m_aRiderPowerups.clear();
	m_aRiderTaken.clear();
	m_aLastShown.clear();
	m_nPlanPowerup = -1;
	m_aSegStart.clear();
	m_aSegList.clear();
	m_aStamp.clear();
	m_aSeen.clear();
	m_nStamp = 0;
	m_bHunt = false;
	m_fCalmStart = -1.0f;
	m_nLastRiders = 0;
	m_fMaxSpeed = 0.0f;
	m_bColorWarned = false;
}

bool CLightCycleArena::IsInOpen(int nCell, int nRadius) const
{
	const int x = nCell % m_nX, z = nCell / m_nX;
	for (int dz = -nRadius; dz <= nRadius; ++dz)
	{
		for (int dx = -nRadius; dx <= nRadius; ++dx)
		{
			if (x + dx < 0 || x + dx >= m_nX || z + dz < 0 || z + dz >= m_nZ) return false;
			const int nNear = nCell + dz * m_nX + dx;
			if (m_aCell[nNear] != 1 || m_aBlocked[nNear]) return false;
		}
	}
	return true;
}

int CLightCycleArena::CellAt(float x, float z) const
{
	int i = (int)floorf((x - m_fOX) / kCell), k = (int)floorf((z - m_fOZ) / kCell);
	if (i < 0 || k < 0 || i >= m_nX || k >= m_nZ) return -1;
	return k * m_nX + i;
}

int CLightCycleArena::Neighbor(int nCell, int nHeading) const
{
	if (nCell < 0) return -1;
	int i = nCell % m_nX, k = nCell / m_nX;
	i += (nHeading == 0) - (nHeading == 2);
	k += (nHeading == 1) - (nHeading == 3);
	if (i < 0 || k < 0 || i >= m_nX || k >= m_nZ) return -1;
	return k * m_nX + i;
}

bool CLightCycleArena::IsOpen(int nCell, int nHeading) const
{
	return nCell >= 0 && (m_aEdge[nCell] & (16 << nHeading)) != 0;
}

bool CLightCycleArena::TestEdge(int nCell, int nHeading)
{
	int nNext = Neighbor(nCell, nHeading);
	int nBack = (nHeading + 2) & 3;
	m_aEdge[nCell] |= (unsigned char)(1 << nHeading);
	if (nNext < 0) return false;
	m_aEdge[nNext] |= (unsigned char)(1 << nBack);
	LTVector a(m_fOX + ((float)(nCell % m_nX) + 0.5f) * kCell, m_fFloor, m_fOZ + ((float)(nCell / m_nX) + 0.5f) * kCell);
	LTVector b = a + HeadingDir(nHeading) * kCell;
	if (m_aCell[nNext] == 0)
	{
		LTVector vHit;
		bool bFloor = RayHits(b + LTVector(0.0f, kFloorBand, 0.0f), b - LTVector(0.0f, kFloorBand, 0.0f), &vHit) && fabsf(vHit.y - m_fFloor) < kFloorBand;
		m_aCell[nNext] = bFloor ? 1 : 2;
	}
	if (m_aCell[nNext] != 1) return false;
	if (RayHits(a + LTVector(0.0f, kWallLow, 0.0f), b + LTVector(0.0f, kWallLow, 0.0f))
		|| RayHits(a + LTVector(0.0f, kWallHigh, 0.0f), b + LTVector(0.0f, kWallHigh, 0.0f))) return false;
	m_aEdge[nCell] |= (unsigned char)(16 << nHeading);
	m_aEdge[nNext] |= (unsigned char)(16 << nBack);
	return true;
}

void CLightCycleArena::BuildStep(int nRayBudget)
{
	int nRays = 0;
	while (m_nQueueNext < m_aQueue.size() && nRays < nRayBudget)
	{
		int nCell = m_aQueue[m_nQueueNext++];
		for (int h = 0; h < 4; ++h)
		{
			if (m_aEdge[nCell] & (1 << h)) continue;
			int nNext = Neighbor(nCell, h);
			bool bNew = nNext >= 0 && m_aCell[nNext] == 0;
			nRays += 3;
			if (TestEdge(nCell, h) && bNew && m_nFree < kMaxFree)
			{
				m_aQueue.push_back(nNext);
				++m_nFree;
			}
		}
	}
	if (m_nQueueNext >= m_aQueue.size())
	{
		// Keep only the box of the free cells: the flood fills of each decision walk the whole grid.
		int i0 = m_nX, i1 = -1, k0 = m_nZ, k1 = -1;
		for (int c = 0; c < m_nX * m_nZ; ++c)
		{
			if (m_aCell[c] != 1) continue;
			i0 = LTMIN(i0, c % m_nX); i1 = LTMAX(i1, c % m_nX);
			k0 = LTMIN(k0, c / m_nX); k1 = LTMAX(k1, c / m_nX);
		}
		int nX = i1 - i0 + 1, nZ = k1 - k0 + 1;
		std::vector<unsigned char> aCell((size_t)(nX * nZ)), aEdge((size_t)(nX * nZ));
		for (int k = 0; k < nZ; ++k)
		{
			for (int i = 0; i < nX; ++i)
			{
				aCell[k * nX + i] = m_aCell[(k + k0) * m_nX + i + i0];
				aEdge[k * nX + i] = m_aEdge[(k + k0) * m_nX + i + i0];
			}
		}
		m_aCell.swap(aCell);
		m_aEdge.swap(aEdge);
		m_fOX += (float)i0 * kCell;
		m_fOZ += (float)k0 * kCell;
		m_nX = nX;
		m_nZ = nZ;
		m_aQueue.clear();
		m_bReady = true;
		BuildEdgeDist();
		g_pLTClient->CPrint("LTCYCLE arena: grid of %d free cells of %d units in a box of %d x %d cells from (%.0f %.0f), in %.1f s%s", m_nFree, (int)kCell,
			m_nX, m_nZ, m_fOX, m_fOZ, g_pLTClient->GetTime() - m_fBuildStart, m_nFree >= kMaxFree ? "; the cell limit stops it" : "");
		if (TraceFile())
		{
			// The free cells, as runs of each row: [row, first column, last column].
			std::string sRuns;
			for (int k = 0; k < m_nZ; ++k)
			{
				for (int i = 0; i < m_nX; ++i)
				{
					if (m_aCell[k * m_nX + i] != 1) continue;
					int j = i;
					while (j + 1 < m_nX && m_aCell[k * m_nX + j + 1] == 1) ++j;
					char sz[48];
					snprintf(sz, sizeof(sz), "%s[%d,%d,%d]", sRuns.empty() ? "" : ",", k, i, j);
					sRuns += sz;
					i = j;
				}
			}
			LightCycleTrace("\"k\":\"grid\",\"ox\":%.0f,\"oz\":%.0f,\"cell\":%.0f,\"nx\":%d,\"nz\":%d,\"runs\":[%s]", m_fOX, m_fOZ, kCell, m_nX, m_nZ, sRuns.c_str());
		}
	}
}

void CLightCycleArena::BuildEdgeDist()
{
	// A free cell with a closed side touches a world wall: 1. Then one more for each open step.
	m_aEdgeDist.assign(m_aCell.size(), 255);
	std::vector<int> aQueue;
	for (int c = 0; c < m_nX * m_nZ; ++c)
	{
		if (m_aCell[c] != 1) continue;
		bool bEdge = false;
		for (int h = 0; h < 4; ++h) bEdge = bEdge || !IsOpen(c, h);
		if (!bEdge) continue;
		m_aEdgeDist[c] = 1;
		aQueue.push_back(c);
	}
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		const int c = aQueue[q];
		if (m_aEdgeDist[c] >= 8) continue;
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(c, h)) continue;
			const int n = Neighbor(c, h);
			if (n < 0 || m_aEdgeDist[n] <= m_aEdgeDist[c] + 1) continue;
			m_aEdgeDist[n] = (unsigned char)(m_aEdgeDist[c] + 1);
			aQueue.push_back(n);
		}
	}
}

void CLightCycleArena::MarkWalls(const std::vector< std::vector<LTVector> >& aWalls)
{
	m_aBlocked.assign(m_aCell.size(), 0);
	for (size_t w = 0; w < aWalls.size(); ++w)
	{
		const std::vector<LTVector>& aPoints = aWalls[w];
		for (size_t k = 0; k + 1 < aPoints.size(); ++k)
		{
			LTVector a = aPoints[k], d = aPoints[k + 1] - aPoints[k];
			d.y = 0.0f;
			float fLen = d.Mag();
			int nSteps = (int)(fLen / (kCell * 0.25f)) + 1;
			for (int s = 0; s <= nSteps; ++s)
			{
				LTVector p = a + d * ((float)s / (float)nSteps);
				int nCell = CellAt(p.x, p.z);
				if (nCell >= 0) m_aBlocked[nCell] = 1;
			}
		}
	}
}

void CLightCycleArena::Flood(int nStart, int nBack, float fStart, float fSpeed, std::vector<float>& aTime, float fBase, float fDown) const
{
	aTime.assign(m_aCell.size(), kNever);
	if (nStart < 0) return;
	std::vector<int> aQueue;
	aQueue.reserve(4096);
	aTime[nStart] = fStart;
	aQueue.push_back(nStart);
	if (m_nZoneCells > 0 && fBase > 0.0f)
	{
		// A bucket queue on the time (Dial): a bucket is shorter than the step of a cell at the zone speed, so each cell
		// leaves the queue at its earliest time, with the speed of that path.
		std::vector<float>& aSpeed = m_aFloodSpeed;
		aSpeed.assign(m_aCell.size(), 0.0f);
		aSpeed[nStart] = LTMAX(fSpeed, 100.0f);
		const float fBucket = 0.5f * kCell / LTMAX(m_fZoneMax, 1000.0f);
		std::vector< std::vector<int> >& aBuckets = m_aFloodBuckets;
		for (size_t b = 0; b < aBuckets.size(); ++b) aBuckets[b].clear();
		size_t nNow = 0;
		const size_t nFirst = (size_t)(fStart / fBucket);
		if (aBuckets.size() <= nFirst) aBuckets.resize(nFirst + 1);
		aBuckets[nFirst].push_back(nStart);
		nNow = nFirst;
		size_t nLeft = 1;
		for (; nLeft > 0 && nNow < aBuckets.size(); ++nNow)
		{
			for (size_t q = 0; q < aBuckets[nNow].size(); ++q)
			{
				const int nCell = aBuckets[nNow][q];
				--nLeft;
				if ((size_t)(aTime[nCell] / fBucket) != nNow) continue;
				const float v = aSpeed[nCell];
				const float fStep = kCell / v;
				for (int h = 0; h < 4; ++h)
				{
					if (!IsOpen(nCell, h)) continue;
					const int nNext = Neighbor(nCell, h);
					if (nNext < 0 || nNext == nBack || m_aBlocked[nNext]) continue;
					const int nZone = m_aCellZone[nNext];
					float v1;
					if (nZone == kLightCycleZone_Speed) v1 = ApproachRate(v, m_fZoneMax, m_fZoneAccel, m_fZoneAccel, fStep);
					else if (nZone == kLightCycleZone_Slow) v1 = ApproachRate(v, m_fSlowMin, m_fSlowDecel, m_fSlowDecel, fStep);
					else v1 = ApproachRate(v, fBase, 2.0f * fDown, fDown, fStep);
					v1 = LTMAX(v1, 100.0f);
					const float t = aTime[nCell] + 2.0f * kCell / (v + v1);
					if (aTime[nNext] <= t) continue;
					aTime[nNext] = t;
					aSpeed[nNext] = v1;
					const size_t nB = (size_t)(t / fBucket);
					if (aBuckets.size() <= nB) aBuckets.resize(nB + 1);
					aBuckets[nB].push_back(nNext);
					++nLeft;
				}
			}
		}
		return;
	}
	float fStep = kCell / LTMAX(fSpeed, 100.0f);
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		int nCell = aQueue[q];
		float t = aTime[nCell] + fStep;
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(nCell, h)) continue;
			int nNext = Neighbor(nCell, h);
			if (nNext < 0 || nNext == nBack || m_aBlocked[nNext] || aTime[nNext] <= t) continue;
			aTime[nNext] = t;
			aQueue.push_back(nNext);
		}
	}
}

void CLightCycleArena::GoalCells(const Goal& goal, std::vector<int>& aCells) const
{
	aCells.clear();
	for (int nTry = 0; nTry < 2 && aCells.empty(); ++nTry)
	{
		float fNear = nTry == 0 ? -kCell * 0.25f : kCell * 2.0f;
		for (float x = goal.x0 - fNear + kCell * 0.5f; x < goal.x1 + fNear; x += kCell * 0.5f)
		{
			for (float z = goal.z0 - fNear + kCell * 0.5f; z < goal.z1 + fNear; z += kCell * 0.5f)
			{
				int nCell = CellAt(x, z);
				if (nCell >= 0 && m_aCell[nCell] == 1 && std::find(aCells.begin(), aCells.end(), nCell) == aCells.end()) aCells.push_back(nCell);
			}
		}
	}
}

void CLightCycleArena::GoalField(std::vector<int>& aDist) const
{
	aDist.assign(m_aCell.size(), -1);
	std::vector<int> aQueue;
	for (size_t i = 0; i < m_aGoalCells.size(); ++i)
	{
		aDist[m_aGoalCells[i]] = 0;
		aQueue.push_back(m_aGoalCells[i]);
	}
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		int nCell = aQueue[q];
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(nCell, h)) continue;
			int nNext = Neighbor(nCell, h);
			if (nNext < 0 || aDist[nNext] >= 0 || m_aBlocked[nNext]) continue;
			aDist[nNext] = aDist[nCell] + 1;
			aQueue.push_back(nNext);
		}
	}
}

// The own cells less the cells of the riders, less a cost for a turn: a turn must gain more than a little over the
// straight move, and a second turn to the same side soon must gain more again (a spiral into the own trail).
int CLightCycleArena::TurnScore(int nScore, int nMove, float fNow) const
{
	if (nMove == 0) return nScore;
	int nCost = 8 + abs(nScore) / 30;
	if ((nMove == 1 ? -1 : 1) == m_nLastTurn && fNow - m_fLastTurnTime < kSpiralTime) nCost *= 2;
	if (SameSideRun(nMove == 1 ? -1 : 1, fNow) >= kRunTurns) nCost *= 3;
	return nScore - nCost;
}

void CLightCycleArena::RecordTurn(int nTurn, const LTVector& vPos, float fNow)
{
	m_nLastTurn = nTurn;
	m_fLastTurnTime = fNow;
	m_vLastTurn = vPos;
	const TurnMark mark = { fNow, nTurn };
	m_aTurns.push_back(mark);
	if (m_aTurns.size() > 16) m_aTurns.erase(m_aTurns.begin());
}

int CLightCycleArena::SameSideRun(int nDir, float fNow) const
{
	int n = 0;
	float fAfter = fNow;
	for (size_t i = m_aTurns.size(); i-- > 0;)
	{
		if (m_aTurns[i].nDir != nDir || fAfter - m_aTurns[i].fTime > kRunGap) break;
		++n;
		fAfter = m_aTurns[i].fTime;
	}
	return n;
}

void CLightCycleArena::PrepareStamps()
{
	if (m_aStamp.size() == m_aCell.size()) return;
	m_aStamp.assign(m_aCell.size(), 0);
	m_aSeen.assign(m_aCell.size(), -1);
	m_aGrownStamp.assign(m_aCell.size(), 0);
	m_aPocketSeen.assign(m_aCell.size(), 0);
}

void CLightCycleArena::GrowObstacles()
{
	m_aGrown.assign(m_aCell.size(), 0);
	for (int k = 0; k < m_nZ; ++k)
	{
		for (int i = 0; i < m_nX; ++i)
		{
			const int c = k * m_nX + i;
			const bool bEdge = i == 0 || k == 0 || i == m_nX - 1 || k == m_nZ - 1;
			if (!bEdge && m_aCell[c] == 1 && !m_aBlocked[c]) continue;
			for (int dk = -1; dk <= 1; ++dk)
			{
				for (int di = -1; di <= 1; ++di)
				{
					if (i + di < 0 || k + dk < 0 || i + di >= m_nX || k + dk >= m_nZ) continue;
					m_aGrown[c + dk * m_nX + di] = 1;
				}
			}
		}
	}
}

int CLightCycleArena::PocketCells(int nStart, float fArrive, int nRegion, bool& bSealable)
{
	bSealable = false;
	if (nStart < 0 || m_aGrown.size() != m_aCell.size()) return -1;
	int aExempt[4];
	for (int h = 0; h < 4; ++h) aExempt[h] = Neighbor(nStart, h);
	++m_nPocketStamp;
	m_aPocketQueue.clear();
	m_aPocketQueue.push_back(nStart);
	m_aPocketSeen[nStart] = m_nPocketStamp;
	float fRider = kNever;
	for (size_t q = 0; q < m_aPocketQueue.size(); ++q)
	{
		const int c = m_aPocketQueue[q];
		fRider = LTMIN(fRider, m_aRiderTime[c]);
		for (int h = 0; h < 4; ++h)
		{
			if (!IsOpen(c, h)) continue;
			const int n = Neighbor(c, h);
			if (n < 0 || m_aCell[n] != 1 || m_aBlocked[n] || m_aStamp[n] == m_nStamp || m_aPocketSeen[n] == m_nPocketStamp) continue;
			m_aPocketSeen[n] = m_nPocketStamp;
			const bool bExempt = n == aExempt[0] || n == aExempt[1] || n == aExempt[2] || n == aExempt[3];
			if (!bExempt && (m_aGrown[n] || m_aGrownStamp[n] == m_nStamp))
			{
				// A cell at the border of the pocket. The mouth is one of them: a rider that reaches one reaches the pocket.
				fRider = LTMIN(fRider, m_aRiderTime[n]);
				continue;
			}
			m_aPocketQueue.push_back(n);
			if ((int)m_aPocketQueue.size() > kPocketCells) return -1;
		}
	}
	const int nCells = (int)m_aPocketQueue.size();
	if (2 * nCells >= nRegion) return -1;
	bSealable = fRider < fArrive + kSealTime;
	return nCells;
}

bool CLightCycleArena::IsFreeSlot(uint8 nPowerup)
{
	return nPowerup == kLCPowerup_None || nPowerup == kLCPowerup_TurboCurse || nPowerup == kLCPowerup_ForceUse;
}

void CLightCycleArena::UsePowerup(CLightCycleClientMgr& cycleMgr, const PowerupCase& pc)
{
	uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup == kLCPowerup_None) return;
	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	const char* szWhy = LTNULL;
	switch (nPowerup)
	{
		case kLCPowerup_Shield:
			// The shield stays on until a trail hit, and a body touch crashes the rider: use it at once, as the riders do.
			szWhy = "a shield stays on until a trail hit: one more life, and a rider that touches the cycle crashes";
			break;
		case kLCPowerup_Turbo:
			if (pc.bTurbo) szWhy = pc.szTurboWhy;
			else if (!pc.bSearch && pc.bGoal && pc.fFront > fSpeed * 1.5f) szWhy = "a long free road to the goal";
			else if (!pc.bSearch && !pc.bAnySafe && pc.fFront > fSpeed * 1.2f) szWhy = "escape: a rider can reach every road first";
			else if (pc.fHeld > kTurboHold && !pc.bAllCrash && pc.fFront > fSpeed * 1.5f) szWhy = "no better time came: speed on a long free road, and the slot is free again";
			break;
		case kLCPowerup_TrailReset:
			if (pc.bSearch ? pc.bAllCrash : pc.bBoxed) szWhy = "escape: each plan crashes, the reset removes all trails";
			break;
		case kLCPowerup_Missile:
			if (pc.bMissile) szWhy = pc.szMissileWhy;
			else if (pc.bMissileLine) szWhy = "a rider will be on the line of the missile";
			break;
		case kLCPowerup_TrailSpike:
			if (pc.bRiderBeside) szWhy = "a rider rides beside the cycle";
			break;
		case kLCPowerup_WallExtender:
			szWhy = "a longer trail is more wall for the kills";
			break;
		case kLCPowerup_Grab:
			szWhy = "it takes the powerup of a rider or of the grid";
			break;
		default:
			// TurboCurse speeds the local cycle too; ForceUse makes the riders use their shields: held, a pickup replaces it.
			break;
	}
	if (!szWhy) return;
	const char* szName = nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?";
	g_pLTClient->CPrint("LTCYCLE arena: use powerup %s: %s", szName, szWhy);
	LightCycleTrace("\"k\":\"pu\",\"ev\":\"use\",\"type\":\"%s\",\"why\":\"%s\"", szName, szWhy);
	cycleMgr.ActivatePowerup();
}

bool CLightCycleArena::WorldFree(int nCell, int nHeading, float fDist) const
{
	for (float f = 0.0f; f < fDist; f += kCell)
	{
		if (nCell < 0 || m_aCell[nCell] != 1 || !IsOpen(nCell, nHeading)) return false;
		nCell = Neighbor(nCell, nHeading);
	}
	return true;
}

int CLightCycleArena::ZoneAt(float x, float z) const
{
	if (m_nZoneCells == 0) return kLightCycleZone_None;
	const float fi = (x - m_fOX) / kCell, fk = (z - m_fOZ) / kCell;
	const int i = (int)floorf(fi), k = (int)floorf(fk);
	if (i < 0 || k < 0 || i >= m_nX || k >= m_nZ) return kLightCycleZone_None;
	const unsigned char nBits = m_aZone[(size_t)(k * m_nX + i)];
	if (!nBits) return kLightCycleZone_None;
	const int q = (fi - (float)i >= 0.5f ? 1 : 0) + (fk - (float)k >= 0.5f ? 2 : 0);
	if (nBits & (1 << q)) return kLightCycleZone_Speed;
	if (nBits & (16 << q)) return kLightCycleZone_Slow;
	return kLightCycleZone_None;
}

int CLightCycleArena::CellZone(int nCell) const
{
	if (m_nZoneCells == 0 || nCell < 0) return kLightCycleZone_None;
	const unsigned char nBits = m_aZone[nCell];
	int nSpeed = 0, nSlow = 0;
	for (int q = 0; q < 4; ++q)
	{
		nSpeed += (nBits >> q) & 1;
		nSlow += (nBits >> (4 + q)) & 1;
	}
	if (nSpeed >= 2) return kLightCycleZone_Speed;
	if (nSlow >= 2) return kLightCycleZone_Slow;
	return kLightCycleZone_None;
}

void CLightCycleArena::SampleZones(int nBudget)
{
	if (m_aZone.size() != m_aCell.size())
	{
		m_aZone.assign(m_aCell.size(), 0);
		m_nZoneNext = 0;
		m_nZoneCells = 0;
	}
	const int nCells = m_nX * m_nZ;
	int nSamples = 0;
	for (; m_nZoneNext < nCells && nSamples < nBudget; ++m_nZoneNext)
	{
		const int c = m_nZoneNext;
		if (m_aCell[c] != 1) continue;
		const float x0 = m_fOX + (float)(c % m_nX) * kCell, z0 = m_fOZ + (float)(c / m_nX) * kCell;
		unsigned char nBits = 0;
		for (int q = 0; q < 4; ++q)
		{
			const LTVector vPoint(x0 + kCell * ((q & 1) ? 0.75f : 0.25f), m_fFloor + kZoneHeight, z0 + kCell * ((q & 2) ? 0.75f : 0.25f));
			const LightCycleZone eZone = GetLightCycleZone(g_pLTClient, vPoint);
			if (eZone == kLightCycleZone_Speed) nBits |= (unsigned char)(1 << q);
			else if (eZone == kLightCycleZone_Slow) nBits |= (unsigned char)(16 << q);
		}
		nSamples += 4;
		m_aZone[c] = nBits;
	}
	if (m_nZoneNext < nCells) return;
	m_bZonesReady = true;
	int nSpeed = 0, nSlow = 0;
	m_aCellZone.assign(m_aCell.size(), (unsigned char)kLightCycleZone_None);
	for (int c = 0; c < nCells; ++c)
	{
		if (!m_aZone[c]) continue;
		++m_nZoneCells;
		m_aCellZone[c] = (unsigned char)CellZone(c);
		if (m_aCellZone[c] == kLightCycleZone_Speed) ++nSpeed;
		else if (m_aCellZone[c] == kLightCycleZone_Slow) ++nSlow;
	}
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();
	m_fZoneMax = globals.fMaxSpeedZoneSpeed;
	m_fZoneAccel = globals.fSpeedZoneAccelRate;
	m_fSlowMin = globals.fMinSlowZoneSpeed;
	m_fSlowDecel = globals.fSlowZoneDecelRate;
	g_pLTClient->CPrint("LTCYCLE arena: zones: %d cells with a zone (%d speed, %d slow), speed zone %.0f at %.0f, slow zone %.0f at %.0f, in %.1f s", m_nZoneCells, nSpeed, nSlow,
		m_fZoneMax, m_fZoneAccel, m_fSlowMin, m_fSlowDecel, g_pLTClient->GetTime() - m_fBuildStart);
	if (TraceFile() && m_nZoneCells > 0)
	{
		// The zone cells: [cell, bits].
		std::string sZones;
		for (int c = 0; c < nCells; ++c)
		{
			if (!m_aZone[c]) continue;
			char sz[32];
			snprintf(sz, sizeof(sz), "%s[%d,%d]", sZones.empty() ? "" : ",", c, (int)m_aZone[c]);
			sZones += sz;
		}
		LightCycleTrace("\"k\":\"zones\",\"cells\":[%s]", sZones.c_str());
	}
}

bool CLightCycleArena::Update(CLightCycleClientMgr& cycleMgr, bool bTurnOk, float fTurnWait, float fTurnGap, int& nTurn, std::string& sWhy)
{
	nTurn = 0;
	m_fTurnWait = fTurnWait;
	m_fTurnGap = fTurnGap;
	float fNow = g_pLTClient->GetTime();
	const float fFrame = m_fLastFrame >= 0.0f && fNow > m_fLastFrame ? LTMIN(fNow - m_fLastFrame, 0.1f) : 0.0f;
	m_fLastFrame = fNow;
	LTVector vPos = cycleMgr.GetLocalFloorPoint();
	if (!m_bStarted)
	{
		m_bStarted = true;
		m_fBuildStart = fNow;
		m_nX = m_nZ = kGridSize;
		m_fFloor = vPos.y;
		m_fOX = floorf(vPos.x / kCell) * kCell - kCell * (float)(kGridSize / 2);
		m_fOZ = floorf(vPos.z / kCell) * kCell - kCell * (float)(kGridSize / 2);
		m_aCell.assign((size_t)(m_nX * m_nZ), 0);
		m_aEdge.assign(m_aCell.size(), 0);
		int nStart = CellAt(vPos.x, vPos.z);
		m_aCell[nStart] = 1;
		m_aQueue.push_back(nStart);
		m_nFree = 1;
	}
	if (!m_bReady)
	{
		BuildStep(kBuildRays);
		return false;
	}
	if (!m_bZonesReady)
	{
		SampleZones(kZoneSamples);
		return false;
	}

	if (cycleMgr.GetAIBoxStamp() != m_nBoxStamp) BuildBoxIndex(cycleMgr);

	std::vector<CLightCycleClientMgr::ArenaCycle> aCycles;
	std::vector< std::vector<LTVector> > aWalls;
	std::vector<int> aWallOwner;
	cycleMgr.GetArenaInfo(aCycles, aWalls, &aWallOwner, &m_aWallSensed);
	m_aWallLocal.assign(aWalls.size(), 0);
	m_aWallSim.assign(aWalls.size(), -1);
	for (size_t i = 0; i < aCycles.size(); ++i)
	{
		if (!aCycles[i].bLocal) continue;
		for (size_t w = 0; w < aWalls.size(); ++w) m_aWallLocal[w] = aWallOwner[w] == (int)aCycles[i].nId;
	}
	if (m_nAttackRider >= 0)
	{
		bool bAlive = false;
		for (size_t i = 0; i < aCycles.size(); ++i) bAlive = bAlive || (!aCycles[i].bLocal && aCycles[i].nId == m_nAttackRider);
		if (!bAlive || fNow > m_fAttackEnd)
		{
			if (!bAlive) ++m_nAttackHits;
			m_nAttackRider = -1;
			const float fPart = (float)(m_nAttackHits + kAttackPriorHits) / (float)(m_nAttacks + kAttackPriorRuns);
			m_fKillScale = LTCLAMP(fPart / kAttackPart, kKillScaleMin, 1.0f);
			g_pLTClient->CPrint("LTCYCLE arena: attack %s: %d hits of %d attacks, the kill value is %.0f %%", bAlive ? "missed" : "hit",
				m_nAttackHits, m_nAttacks, m_fKillScale * 100.0f);
		}
	}

	// Track the riders.
	int nRiders = 0;
	for (size_t i = 0; i < aCycles.size(); ++i)
	{
		if (aCycles[i].bLocal) continue;
		++nRiders;
		Rider& r = m_mapRiders[aCycles[i].nId];
		if (!r.bSeen)
		{
			r.bSeen = true;
			r.fSpeed = 0.0f;
			r.vLast = aCycles[i].vHead;
			r.fLastTime = fNow;
			memset(&r.mind, 0, sizeof(r.mind));
			r.nViewHeading = -1;
			r.bModelLogged = false;
			r.bOffGrid = false;
			r.fZoneAdd = 0.0f;
			r.fNormal = 0.0f;
			r.fZoneUp = 200.0f;
			r.fZoneDown = 100.0f;
			r.fHeldUntil = 0.0f;
		}
		float dt = fNow - r.fLastTime;
		if (dt >= 0.05f)
		{
			LTVector d = aCycles[i].vHead - r.vLast;
			d.y = 0.0f;
			float fSpeed = d.Mag() / dt;
			if (fSpeed < 10000.0f) r.fSpeed = r.fSpeed > 0.0f ? 0.6f * r.fSpeed + 0.4f * fSpeed : fSpeed;
			// The zone add of the server (CLightCycleSpeed::Update) from the zone of the rider and its speed without the zone add.
			if (m_nZoneCells > 0)
			{
				const int nZone = RiderZone(aCycles[i].vHead.x, aCycles[i].vHead.z, HeadingOf(aCycles[i].vDir));
				// In a zone the measured speed lags behind the zone add: the speed without it stays the one from before the zone.
				if (nZone == kLightCycleZone_None || r.fNormal <= 0.0f) r.fNormal = LTMAX(r.fSpeed - r.fZoneAdd, 0.0f);
				const float fNormal = r.fNormal;
				if (nZone == kLightCycleZone_Speed) r.fZoneAdd = ApproachRate(r.fZoneAdd, m_fZoneMax - fNormal, m_fZoneAccel, m_fZoneAccel, dt);
				else if (nZone == kLightCycleZone_Slow) r.fZoneAdd = ApproachRate(r.fZoneAdd, m_fSlowMin - fNormal, m_fSlowDecel, m_fSlowDecel, dt);
				else r.fZoneAdd = ApproachRate(r.fZoneAdd, 0.0f, r.fZoneUp, r.fZoneDown, dt);
			}
			r.vLast = aCycles[i].vHead;
			r.fLastTime = fNow;
		}
		r.nHeading = HeadingOf(aCycles[i].vDir);
	}
	if (nRiders > 0) m_bRidersSeen = true;
	if (m_fCalmStart < 0.0f || nRiders < m_nLastRiders) m_fCalmStart = fNow;
	m_nLastRiders = nRiders;
	const bool bHunt = nRiders > 0 && fNow - m_fCalmStart > kHuntAfter;
	if (bHunt != m_bHunt)
	{
		m_bHunt = bHunt;
		if (bHunt) g_pLTClient->CPrint("LTCYCLE arena: hunt: no rider crashed for %.0f s, the most own cells choose the move", kHuntAfter);
		else g_pLTClient->CPrint("LTCYCLE arena: the hunt ends");
	}
	// A level can bring new riders later: the state follows the riders that ride now.
	bool bDown = m_bRidersSeen && nRiders == 0;
	if (bDown != m_bRidersDown)
	{
		m_bRidersDown = bDown;
		g_pLTClient->CPrint(bDown ? "LTCYCLE arena: the last rider is down: ride to the race end" : "LTCYCLE arena: a new rider rides");
	}

	// The goal: an unlocked race end on the grid, or any of them after the riders. A trigger can stand at the side
	// of the track: without a free cell in its box, the free cells near the box count.
	const Goal* pGoal = LTNULL;
	float fGoalDist = kNever;
	std::vector<int> aCells;
	for (size_t g = 0; g < s_aGoals.size(); ++g)
	{
		const Goal& goal = s_aGoals[g];
		if (goal.bLocked && !m_bRidersDown) continue;
		bool bInside = vPos.x >= goal.x0 && vPos.x <= goal.x1 && vPos.z >= goal.z0 && vPos.z <= goal.z1;
		if (bInside) continue;
		GoalCells(goal, aCells);
		if (aCells.empty())
		{
			if (m_sOffGrid.find("[" + goal.sName + "]") == std::string::npos)
			{
				m_sOffGrid += "[" + goal.sName + "]";
				g_pLTClient->CPrint("LTCYCLE arena: the race end %s is off the grid", goal.sName.c_str());
			}
			continue;
		}
		float cx = (goal.x0 + goal.x1) * 0.5f, cz = (goal.z0 + goal.z1) * 0.5f;
		float d = (cx - vPos.x) * (cx - vPos.x) + (cz - vPos.z) * (cz - vPos.z);
		if (d < fGoalDist)
		{
			fGoalDist = d;
			pGoal = &goal;
		}
	}
	if (pGoal && pGoal->sName != m_sGoal)
	{
		m_sGoal = pGoal->sName;
		GoalCells(*pGoal, m_aGoalCells);
		g_pLTClient->CPrint("LTCYCLE arena: goal %s (%s), %u cells", m_sGoal.c_str(), pGoal->bLocked ? "locked, the riders are down" : "unlocked", (unsigned)m_aGoalCells.size());
	}
	if (!pGoal && !m_sGoal.empty())
	{
		m_sGoal.clear();
		m_aGoalCells.clear();
		g_pLTClient->CPrint("LTCYCLE arena: no goal");
	}

	const uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup != m_nLastPowerup)
	{
		if (nPowerup != kLCPowerup_None)
		{
			const char* szName = nPowerup < kLCPowerup_Count ? g_aszLCPowerupNames[nPowerup] : "?";
			const char* szHow = m_nPlanPowerup >= 0 ? "the look-ahead took it for its value" : (m_nPowerupCell >= 0 ? "the way to a powerup" : "on the road");
			g_pLTClient->CPrint("LTCYCLE arena: picked up powerup %s (%s)", szName, szHow);
			LightCycleTrace("\"k\":\"pu\",\"ev\":\"pick\",\"type\":\"%s\",\"why\":\"%s\"", szName, szHow);
		}
		m_nLastPowerup = nPowerup;
		m_fPickTime = fNow;
	}
	FirePendingMissile(cycleMgr, fNow);
	if (m_fLastDecision >= 0.0f && fNow - m_fLastDecision < kDecisionGap)
	{
		FireCommittedTurn(cycleMgr, fNow, fFrame, bTurnOk, vPos, nTurn, sWhy);
		return true;
	}
	m_fLastDecision = fNow;
	const std::chrono::steady_clock::time_point tDecision = std::chrono::steady_clock::now();
	MarkWalls(aWalls);
	GrowObstacles();
	PrepareStamps();
	m_nRunDir = m_aTurns.empty() ? 0 : m_aTurns.back().nDir;
	m_nRunLen = m_nRunDir != 0 ? SameSideRun(m_nRunDir, fNow) : 0;

	float fSpeed = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	m_fMaxSpeed = LTMAX(m_fMaxSpeed, fSpeed);
	const LIGHTCYCLE_SPEEDS& speeds = cycleMgr.GetLocalSpeedValues();
	m_fNormalMax = LTMIN(m_fMaxSpeed, speeds.fBaseSpeed + speeds.fMaxManualSpeedAdd);
	if (m_fNormalMax < 100.0f) m_fNormalMax = m_fMaxSpeed;
	if (speeds.fMaxWallAccelRate > 0.0f) m_fAddUp = speeds.fMaxWallAccelRate;
	if (speeds.fNormalDecelRate > 0.0f) m_fAddDown = speeds.fNormalDecelRate;
	if (speeds.fMaxWallDist > 0.0f) m_fNearDist = speeds.fMaxWallDist;
	int nHeading = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
	int nCur = CellAt(vPos.x, vPos.z);

	// The time when the first rider can be at each cell.
	m_aRiderTime.assign(m_aCell.size(), kNever);
	std::vector<float> aOne;
	bool bRiderAhead = false, bMissileLine = false, bRiderBeside = false;
	float fMissileRider = kNever;
	for (size_t i = 0; i < aCycles.size(); ++i)
	{
		if (aCycles[i].bLocal) continue;
		const Rider& r = m_mapRiders[aCycles[i].nId];
		int nCell = CellAt(aCycles[i].vHead.x, aCycles[i].vHead.z);
		Flood(nCell, Neighbor(nCell, (r.nHeading + 2) & 3), 0.0f, LTMAX(r.fSpeed, 1000.0f), aOne, LTMAX(r.fSpeed - r.fZoneAdd, 1000.0f), r.fZoneDown);
		for (size_t c = 0; c < aOne.size(); ++c) if (aOne[c] < m_aRiderTime[c]) m_aRiderTime[c] = aOne[c];
		LTVector vRel = aCycles[i].vHead - vPos;
		float fAhead = vRel.Dot(HeadingDir(nHeading)), fSide = vRel.Dot(HeadingDir((nHeading + 1) & 3));
		if (fAhead > 0.0f && fAhead < 3000.0f && fabsf(fSide) < 300.0f) bRiderAhead = true;
		// A missile at MissileSpeed along the heading: the rider must be on its line when it gets there. The body of a
		// rider is 16 units wide across its heading and 76.6 along it.
		const LTVector vRiderDir = HeadingDir(r.nHeading);
		const bool bParallel = (r.nHeading & 1) == (nHeading & 1);
		const float fMissile = LTMAX(CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed, 1000.0f);
		const float fSideThen = fSide + vRiderDir.Dot(HeadingDir((nHeading + 1) & 3)) * r.fSpeed * fAhead / fMissile;
		if (fAhead > 150.0f && fAhead < 8000.0f && fabsf(fSideThen) < (bParallel ? 12.0f : 60.0f))
		{
			bMissileLine = true;
			fMissileRider = LTMIN(fMissileRider, fAhead);
		}
		if (bParallel && fabsf(fAhead) < 300.0f && fabsf(fSide) > 48.0f && fabsf(fSide) < 400.0f) bRiderBeside = true;
	}

	std::vector<int> aGoalDist;
	if (!m_aGoalCells.empty()) GoalField(aGoalDist);

	// The moves: 0 on, 1 left, 2 right.
	struct Move { int nHeading; int nNext; float fFront; float fMargin; int nMine; int nTheirs; int nSpace; int nGoal; bool bValid; bool bStrict; };
	Move aMoves[3];
	const float fNeedOn = LTMAX(fSpeed * kOnRoadTime, 150.0f), fNeedTurn = LTMAX(fSpeed * kTurnRoadTime, 400.0f);
	LTVector vFromTurn = vPos - m_vLastTurn;
	vFromTurn.y = 0.0f;
	const bool bNearTurn = m_nLastTurn != 0 && vFromTurn.Mag() < kUTurnGap;
	bool bStrict = false;
	for (int m = 0; m < 3; ++m)
	{
		Move& mv = aMoves[m];
		mv.nHeading = m == 0 ? nHeading : (m == 1 ? (nHeading + 1) & 3 : (nHeading + 3) & 3);
		mv.fFront = cycleMgr.SenseLocal(HeadingDir(mv.nHeading), kLongSense);
		mv.nNext = IsOpen(nCur, mv.nHeading) ? Neighbor(nCur, mv.nHeading) : -1;
		mv.bValid = mv.fFront >= fNeedOn && mv.nNext >= 0 && !m_aBlocked[mv.nNext];
		const bool bUTurn = bNearTurn && m != 0 && (m == 1 ? -1 : 1) == m_nLastTurn;
		mv.bStrict = mv.bValid && (m == 0 || (mv.fFront >= fNeedTurn && !bUTurn));
		bStrict = bStrict || mv.bStrict;
	}
	for (int m = 0; m < 3; ++m)
	{
		Move& mv = aMoves[m];
		if (bStrict) mv.bValid = mv.bStrict;
		mv.fMargin = kNever;
		mv.nMine = mv.nTheirs = mv.nSpace = 0;
		mv.nGoal = -1;
		if (!mv.bValid) continue;
		LTVector vNext(m_fOX + ((float)(mv.nNext % m_nX) + 0.5f) * kCell, vPos.y, m_fOZ + ((float)(mv.nNext / m_nX) + 0.5f) * kCell);
		LTVector vTo = vNext - vPos;
		vTo.y = 0.0f;
		std::vector<float>& aOwn = m_aOwnTime[m];
		Flood(mv.nNext, nCur, vTo.Mag() / fSpeed, fSpeed, aOwn);
		// The road: the straight cells of the move for kRoadTime.
		int nRoad = mv.nNext;
		for (int s = 0; s < (int)(fSpeed * kRoadTime / kCell) + 1 && nRoad >= 0 && aOwn[nRoad] < kNever; ++s)
		{
			mv.fMargin = LTMIN(mv.fMargin, m_aRiderTime[nRoad] - aOwn[nRoad]);
			nRoad = IsOpen(nRoad, mv.nHeading) ? Neighbor(nRoad, mv.nHeading) : -1;
			if (nRoad >= 0 && m_aBlocked[nRoad]) break;
		}
		for (size_t c = 0; c < aOwn.size(); ++c)
		{
			bool bOwn = aOwn[c] < kNever, bRider = m_aRiderTime[c] < kNever;
			if (bOwn) ++mv.nSpace;
			if (bOwn && aOwn[c] + kSafeMargin < m_aRiderTime[c]) ++mv.nMine;
			else if (bRider && m_aRiderTime[c] < aOwn[c]) ++mv.nTheirs;
		}
		if (!aGoalDist.empty()) mv.nGoal = aGoalDist[mv.nNext];
	}

	// Hunt: a move into a pocket that a rider can seal counts only the cells of the pocket (it then becomes a trap).
	if (m_bHunt && m_aGoalCells.empty())
	{
		++m_nStamp;
		for (int m = 0; m < 3; ++m)
		{
			Move& mv = aMoves[m];
			if (!mv.bValid) continue;
			bool bSealable;
			const int nPocket = PocketCells(mv.nNext, m_aOwnTime[m][mv.nNext], mv.nSpace, bSealable);
			if (nPocket < 0 || !bSealable) continue;
			mv.nMine = LTMIN(mv.nMine, nPocket);
			mv.nSpace = LTMIN(mv.nSpace, nPocket);
		}
	}

	// Choose: a valid move; then one without a rider on its road; then the goal or the most own cells.
	int nBest = -1;
	bool bAnySafe = false, bAnyEven = false;
	for (int m = 0; m < 3; ++m)
	{
		if (!aMoves[m].bValid) continue;
		if (aMoves[m].fMargin >= kSafeMargin) bAnySafe = true;
	}
	// Traps: a move into a small part of the free space. It stays valid only if each move is a trap.
	int nMaxSpace = 0;
	for (int m = 0; m < 3; ++m)
		if (aMoves[m].bValid && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin)) nMaxSpace = LTMAX(nMaxSpace, aMoves[m].nSpace);
	const int nTrapCells = (int)(fSpeed * kTrapTime / kCell);
	bool aTrap[3] = { false, false, false };
	bool bAnyOpen = false;
	for (int m = 0; m < 3; ++m)
	{
		const Move& mv = aMoves[m];
		if (!mv.bValid || (bAnySafe && mv.fMargin < kSafeMargin)) continue;
		aTrap[m] = mv.nSpace * kTrapPart < nMaxSpace || mv.nSpace < nTrapCells;
		bAnyOpen = bAnyOpen || !aTrap[m];
	}
	std::string sTrap;
	static const char* const s_aMoveNames[] = { "on", "left", "right" };
	for (int m = 0; m < 3; ++m)
	{
		if (!aTrap[m] || !bAnyOpen) continue;
		aMoves[m].bValid = false;
		char sz[96];
		snprintf(sz, sizeof(sz), "%s%s %d cells", sTrap.empty() ? "" : ", ", s_aMoveNames[m], aMoves[m].nSpace);
		sTrap += sz;
	}
	if (sTrap != m_sTrap)
	{
		if (!sTrap.empty()) g_pLTClient->CPrint("LTCYCLE arena: avoid a trap: %s, the best move has %d cells", sTrap.c_str(), nMaxSpace);
		m_sTrap = sTrap;
	}
	const bool bBoxed = !bAnyOpen;
	for (int m = 0; m < 3; ++m)
	{
		if (aMoves[m].bValid && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin) && aMoves[m].nMine >= aMoves[m].nTheirs) bAnyEven = true;
	}
	bool bGoalMode = false;
	for (int m = 0; m < 3; ++m) if (aMoves[m].bValid && aMoves[m].nGoal >= 0 && (!bAnySafe || aMoves[m].fMargin >= kSafeMargin)) bGoalMode = true;
	const char* szWhy = "";
	for (int m = 0; m < 3; ++m)
	{
		const Move& mv = aMoves[m];
		if (!mv.bValid) continue;
		if (bAnySafe && mv.fMargin < kSafeMargin) continue;
		if (nBest < 0) { nBest = m; continue; }
		const Move& best = aMoves[nBest];
		if (!bAnySafe)
		{
			if (mv.fMargin > best.fMargin + 0.05f) nBest = m;
			continue;
		}
		if (bGoalMode)
		{
			if (mv.nGoal >= 0 && (best.nGoal < 0 || mv.nGoal < best.nGoal)) nBest = m;
			continue;
		}
		if (bAnyEven && mv.nMine < mv.nTheirs) continue;
		if (bAnyEven && best.nMine < best.nTheirs) { nBest = m; continue; }
		if (TurnScore(aMoves[m].nMine - aMoves[m].nTheirs, m, fNow) > TurnScore(best.nMine - best.nTheirs, nBest, fNow)) nBest = m;
	}
	if (nBest < 0)
	{
		// No valid move: the most free road.
		nBest = 0;
		for (int m = 1; m < 3; ++m) if (aMoves[m].fFront > aMoves[nBest].fFront) nBest = m;
		szWhy = "no free move: the most free road";
	}
	else if (!bAnySafe) szWhy = "a rider can reach every road first: the latest one";
	else if (bGoalMode) szWhy = "the shortest free way to the goal";
	else szWhy = "the most own cells";

	// The goal mode and the hunt do not run the look-ahead: the powerup rules then read a zero result.
	SearchResult search = SearchResult();
	search.bDone = false;
	bool bSearchForce = false;
	if (!bGoalMode && !m_bHunt)
	{
		BuildSegments(aWalls);
		m_nOwnWall = -1;
		for (size_t i = 0; i < aCycles.size(); ++i) if (aCycles[i].bLocal) m_nOwnWall = aCycles[i].nWall;
		std::vector<SimCycle> aStart;
		SimCycle bot;
		bot.nId = -1;
		bot.x = vPos.x;
		bot.z = vPos.z;
		bot.nHeading = nHeading;
		bot.fSpeed = fSpeed;
		bot.fBase = m_fNormalMax;
		bot.fMin = speeds.fMinSpeed;
		bot.fLoss = speeds.fTurnSpeedLossPercent;
		bot.fTurnSub = cycleMgr.GetLocalTurnSub();
		bot.fRecover = speeds.fTurboAccelRate;
		bot.bAccel = true;
		bot.fWallUp = speeds.fMaxWallAccelRate;
		bot.fAddDown = speeds.fNormalDecelRate;
		bot.fAddMax = speeds.fMaxExternalSpeedAdd;
		bot.fAdd = cycleMgr.GetLocalWallAdd();
		bot.fZoneAdd = cycleMgr.GetLocalZoneAdd();
		bot.fZoneUp = speeds.fNormalAccelRate;
		bot.fZoneDown = speeds.fNormalDecelRate;
		bot.nZone = cycleMgr.GetLocalZone();
		bot.fHalfWidth = LIGHTCYCLE_PLAYER_SIZE;
		bot.bNear = cycleMgr.IsLocalNearTrail();
		bot.fWallRate = 0.0f;
		bot.nLastSide = m_nLastTurn;
		bot.fKillTime = -1.0f;
		bot.nKillCause = kKill_None;
		bot.nEscapes = 0;
		bot.bKillBlind = false;
		bot.fCornerX = vPos.x;
		bot.fCornerZ = vPos.z;
		bot.bDead = false;
		bot.bShield = cycleMgr.IsLocalShield();
		bot.bSensed = true;
		for (size_t i = 0; i < aCycles.size(); ++i)
		{
			if (!aCycles[i].bLocal || aCycles[i].nWall < 0 || aCycles[i].nWall >= (int)m_aWallSensed.size()) continue;
			bot.bSensed = m_aWallSensed[aCycles[i].nWall] != 0;
			m_aWallSim[aCycles[i].nWall] = 0;
		}
		memset(&bot.mind, 0, sizeof(bot.mind));
		bot.fNotice = 0.0f;
		bot.fBlind = 0.0f;
		bot.bOffGrid = false;
		bot.fSideSensor = bot.fFarSensor = 0.0f;
		m_fTurboMax = speeds.fMaxTurboSpeed;
		m_fTurboAccel = speeds.fTurboAccelRate;
		m_bHoldTurbo = cycleMgr.GetLocalPowerup() == kLCPowerup_Turbo && m_fTurboMax > m_fNormalMax;
		m_bHoldMissile = cycleMgr.GetLocalPowerup() == kLCPowerup_Missile;
		m_fMissileSpeed = LTMAX(CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed, 1000.0f);
		if (cycleMgr.IsLocalTurbo() && m_fTurboMax > m_fNormalMax)
		{
			bot.fBase = m_fTurboMax;
			bot.fRecover = m_fTurboAccel;
		}
		// A speed over the model (a turbo curse, a zone that the grid misses): the plans keep the measured speed.
		const float fModel = LTMAX(bot.fMin, bot.fBase + bot.fAdd - bot.fTurnSub) + bot.fZoneAdd;
		if (fSpeed > fModel + kSpeedSlack)
		{
			if (!m_bFastLogged) g_pLTClient->CPrint("LTCYCLE arena: speed %.0f over the model %.0f, the plans use the measured speed", fSpeed, fModel);
			m_bFastLogged = true;
			bot.fBase += fSpeed - fModel;
		}
		else m_bFastLogged = false;
		// The powerups that a plan can take: in reach of the look-ahead, worth more than the held one.
		m_aSimPowerups.clear();
		{
			const uint8 nHeld = cycleMgr.GetLocalPowerup();
			const float fHeld = IsFreeSlot(nHeld) ? 0.0f : kPowerupValue[nHeld < kLCPowerup_Count ? nHeld : kLCPowerup_Random];
			std::vector<CLightCycleClientMgr::ArenaPowerup> aShown;
			cycleMgr.GetShownPowerups(aShown);
			for (size_t p = 0; p < aShown.size() && m_aSimPowerups.size() < 16; ++p)
			{
				const LTVector d = aShown[p].vPos - vPos;
				const uint8 nType = aShown[p].nType < kLCPowerup_Count ? aShown[p].nType : (uint8)kLCPowerup_Random;
				const float fValue = kPowerupValue[nType] - fHeld;
				if (fValue <= 0.0f || fabsf(d.x) + fabsf(d.z) > fSpeed * 2.5f) continue;
				const SimPowerup pu = { aShown[p].vPos.x, aShown[p].vPos.z, nType, fValue };
				m_aSimPowerups.push_back(pu);
			}
			// The riders see all shown powerups. A powerup that is gone near a rider: the rider holds it.
			m_aRiderPowerups.clear();
			for (size_t p = 0; p < aShown.size() && m_aRiderPowerups.size() < 16; ++p)
			{
				const SimPowerup pu = { aShown[p].vPos.x, aShown[p].vPos.z, aShown[p].nType, 0.0f };
				m_aRiderPowerups.push_back(pu);
			}
			m_aRiderTaken.assign(m_aRiderPowerups.size(), 0);
			for (size_t q = 0; q < m_aLastShown.size(); ++q)
			{
				bool bShown = false;
				for (size_t p = 0; p < aShown.size() && !bShown; ++p) bShown = fabsf(aShown[p].vPos.x - m_aLastShown[q].x) + fabsf(aShown[p].vPos.z - m_aLastShown[q].z) < 1.0f;
				if (bShown) continue;
				int nTaker = -1;
				float fNear = kRiderPickReach * 3.0f;
				for (size_t i = 0; i < aCycles.size(); ++i)
				{
					const float f = fabsf(aCycles[i].vHead.x - m_aLastShown[q].x) + fabsf(aCycles[i].vHead.z - m_aLastShown[q].z);
					if (f < fNear)
					{
						fNear = f;
						nTaker = aCycles[i].bLocal ? -1 : (int)aCycles[i].nId;
					}
				}
				// The riders use a shield at once (the game logs: 0 s); they hold the other types.
				if (nTaker >= 0 && m_aLastShown[q].nType != kLCPowerup_Shield) m_mapRiders[nTaker].fHeldUntil = fNow + kRiderHoldTime;
			}
			m_aLastShown = m_aRiderPowerups;
		}
		Segment seg = { vPos.x, vPos.z, vPos.x, vPos.z };
		bot.aPath.push_back(seg);
		aStart.push_back(bot);
		const std::vector<SimCycle> aNone;
		for (size_t i = 0; i < aCycles.size(); ++i)
		{
			if (aCycles[i].bLocal) continue;
			Rider& r = m_mapRiders[aCycles[i].nId];
			SimCycle c;
			c.nId = aCycles[i].nId;
			c.x = aCycles[i].vHead.x;
			c.z = aCycles[i].vHead.z;
			c.nHeading = r.nHeading;
			c.fSpeed = LTMAX(r.fSpeed, 800.0f);
			// The last corner and the side of the last turn come from the trail: [.., corner before, last corner, head].
			c.fCornerX = c.x - 1000.0f;
			c.fCornerZ = c.z;
			c.nLastSide = 0;
			if (aCycles[i].nWall >= 0 && aCycles[i].nWall < (int)aWalls.size())
			{
				const std::vector<LTVector>& aTrail = aWalls[aCycles[i].nWall];
				const size_t n = aTrail.size();
				if (n >= 2)
				{
					c.fCornerX = aTrail[n - 2].x;
					c.fCornerZ = aTrail[n - 2].z;
				}
				if (n >= 3)
				{
					const int h0 = HeadingOf(aTrail[n - 2] - aTrail[n - 3]), h1 = HeadingOf(aTrail[n - 1] - aTrail[n - 2]);
					c.nLastSide = h1 == ((h0 + 1) & 3) ? -1 : (h1 == ((h0 + 3) & 3) ? 1 : 0);
				}
			}
			RiderSpeeds(aCycles[i].nColorId, speeds, c);
			c.fBlind = 0.0f;
			c.fHalfWidth = LIGHTCYCLE_BODY_HALF_WIDTH;
			c.fWallRate = 0.0f;
			c.bNear = false;
			r.fZoneUp = c.fZoneUp;
			r.fZoneDown = c.fZoneDown;
			c.nZone = RiderZone(c.x, c.z, c.nHeading);
			c.fZoneAdd = m_nZoneCells > 0 ? r.fZoneAdd : 0.0f;
			float fNormal = c.fSpeed - c.fZoneAdd;
			if (c.nZone != kLightCycleZone_None && r.fNormal > 0.0f)
			{
				fNormal = r.fNormal;
				c.fSpeed = LTMAX(fNormal + c.fZoneAdd, 800.0f);
			}
			// The measured speed without the zone add: over the base speed it is the trail add, under it the loss of the last
			// turns (or a turbo).
			if (fNormal > c.fBase + c.fAddMax + 100.0f) c.fBase = fNormal;
			c.fAdd = LTCLAMP(fNormal - c.fBase, 0.0f, c.fAddMax);
			c.fTurnSub = LTMAX(c.fBase - fNormal, 0.0f);
			c.fKillTime = -1.0f;
			c.nKillCause = kKill_None;
			c.nEscapes = 0;
			c.bKillBlind = false;
			c.bDead = false;
			c.bShield = aCycles[i].bShield;
			c.bSensed = true;
			if (aCycles[i].nWall >= 0 && aCycles[i].nWall < (int)m_aWallSensed.size())
			{
				c.bSensed = m_aWallSensed[aCycles[i].nWall] != 0;
				m_aWallSim[aCycles[i].nWall] = (int)aStart.size();
			}
			c.fBlind = 0.0f;
			const int nRiderCell = CellAt(c.x, c.z);
			// A rider in a cell that is closed ahead and behind rides a lane that the grid does not hold.
			c.bOffGrid = nRiderCell < 0 || m_aCell[nRiderCell] != 1 || (!IsOpen(nRiderCell, c.nHeading) && !IsOpen(nRiderCell, (c.nHeading + 2) & 3));
			if (c.bOffGrid != r.bOffGrid)
			{
				r.bOffGrid = c.bOffGrid;
				g_pLTClient->CPrint("LTCYCLE arena: rider %d: %s the free grid at (%.0f, %.0f)", c.nId, c.bOffGrid ? "off" : "back on", c.x, c.z);
			}
			r.mind.bHeld = r.fHeldUntil > fNow;
			TrackRiderView(r, c, bot, aNone);
			Segment cs = { c.x, c.z, c.x, c.z };
			c.aPath.push_back(cs);
			aStart.push_back(c);
		}
		float aFront[3];
		for (int m = 0; m < 3; ++m) aFront[m] = aMoves[m].fFront;
		Search(aStart, aFront, bTurnOk, fNow, search);
		nBest = search.nMove;
		bSearchForce = nBest != 0 && search.aDeath[0] >= 0.0f;
		if (search.aScore[nBest] > kDeathScore + 1.0e4f) szWhy = search.nRawMove != nBest ? "look-ahead: the turn rules" : "look-ahead";
		else if (search.bRoute) szWhy = "look-ahead: each plan crashes, the route out";
		else szWhy = search.bRide ? "look-ahead: each plan crashes, the longest ride" : "look-ahead: each plan crashes, the latest crash";
	}
	const bool bAllCrash = search.bDone && search.aScore[search.nMove] <= kDeathScore + 1.0e4f;
	// Each plan crashes: no second turn within the turn gap while the front has a turn gap of ride. Turns 0.05 s apart make
	// lanes narrower than the grid, and the cycle zig-zags into a dead end. A turn that rides much longer (RideOut) does not wait.
	if (bAllCrash && nBest != 0 && !bTurnOk && aMoves[0].fFront >= fSpeed * fTurnGap && !search.bRide)
	{
		nBest = 0;
		szWhy = "look-ahead: each plan crashes, the turn waits for the turn gap";
	}

	int nPowerupMove = -1, nPowerupCell = -1;
	if (search.bDone && search.nPowerup != m_nPlanPowerup)
	{
		if (search.nPowerup >= 0)
		{
			const SimPowerup& pu = m_aSimPowerups[search.nPowerup];
			g_pLTClient->CPrint("LTCYCLE arena: the plan takes powerup %s at (%.0f %.0f)", g_aszLCPowerupNames[pu.nType], pu.x, pu.z);
		}
		m_nPlanPowerup = search.nPowerup;
	}
	if (!search.bDone) m_nPlanPowerup = -1;
	// The old way to a powerup: for powerups that the look-ahead does not reach.
	// A held missile does not block the slot: a powerup worth more replaces it.
	const uint8 nHeldNow = cycleMgr.GetLocalPowerup();
	const float fHeldValue = IsFreeSlot(nHeldNow) ? 0.0f : kPowerupValue[nHeldNow < kLCPowerup_Count ? nHeldNow : kLCPowerup_Random];
	if (bAnySafe && !bGoalMode && nBest >= 0 && aMoves[nBest].bValid && (IsFreeSlot(nHeldNow) || nHeldNow == kLCPowerup_Missile) && !(search.bDone && search.nPowerup >= 0))
	{
		std::vector<CLightCycleClientMgr::ArenaPowerup> aPowerups;
		cycleMgr.GetShownPowerups(aPowerups);
		const Move& best = aMoves[nBest];
		float fFirst = kPowerupReach, fFirstOn = kPowerupReach;
		int nOnCell = -1;
		for (size_t p = 0; p < aPowerups.size(); ++p)
		{
			const uint8 nShownType = aPowerups[p].nType < kLCPowerup_Count ? aPowerups[p].nType : (uint8)kLCPowerup_Random;
			if (kPowerupValue[nShownType] <= fHeldValue) continue;
			int nCell = CellAt(aPowerups[p].vPos.x, aPowerups[p].vPos.z);
			if (nCell < 0 || !IsInOpen(nCell, 2)) continue;
			for (int m = 0; m < 3; ++m)
			{
				const Move& mv = aMoves[m];
				if (!mv.bValid || mv.fMargin < kSafeMargin) continue;
				if (m != 0 && SameSideRun(m == 1 ? -1 : 1, fNow) >= kRunTurns) continue;
				if (m != 0 && (m == 1 ? -1 : 1) == -m_nLastTurn && fNow - m_fLastTurnTime < kNoBackTime) continue;
				if (mv.nMine - mv.nTheirs < best.nMine - best.nTheirs - best.nSpace / kPowerupCost) continue;
				float fTime = m_aOwnTime[m][nCell];
				if (search.bDone && (search.aDeath[m] >= 0.0f || search.aScore[m] < search.aScore[nBest] - kPowerupScoreLoss)) continue;
				if (m == 0 && fTime < fFirstOn && fTime + kSafeMargin < m_aRiderTime[nCell])
				{
					fFirstOn = fTime;
					nOnCell = nCell;
				}
				if (fTime < fFirst && fTime + kSafeMargin < m_aRiderTime[nCell])
				{
					fFirst = fTime;
					nPowerupMove = m;
					nPowerupCell = nCell;
				}
			}
		}
		if (nPowerupMove > 0 && nOnCell >= 0 && fFirstOn < fFirst + kPowerupTurnTime)
		{
			nPowerupMove = 0;
			nPowerupCell = nOnCell;
		}
		if (nPowerupMove >= 0)
		{
			if (nPowerupMove != nBest) szWhy = "the way to a powerup";
			nBest = nPowerupMove;
		}
	}
	if (nPowerupCell != m_nPowerupCell)
	{
		if (nPowerupCell >= 0)
			g_pLTClient->CPrint("LTCYCLE arena: ride to a powerup at (%.0f %.0f)", m_fOX + ((float)(nPowerupCell % m_nX) + 0.5f) * kCell, m_fOZ + ((float)(nPowerupCell / m_nX) + 0.5f) * kCell);
		m_nPowerupCell = nPowerupCell;
	}

	std::string sMode = m_bRidersDown ? "riders down" : (bGoalMode ? "goal" : "fight");
	if (sMode != m_sMode)
	{
		g_pLTClient->CPrint("LTCYCLE arena: mode %s%s%s", sMode.c_str(), m_sGoal.empty() ? "" : ", goal ", m_sGoal.c_str());
		m_sMode = sMode;
	}
	const Move& chosen = aMoves[nBest];
	if (fNow - m_fLastReport >= 2.0f)
	{
		m_fLastReport = fNow;
		std::string sRiders;
		for (std::map<int, Rider>::const_iterator it = m_mapRiders.begin(); it != m_mapRiders.end(); ++it)
		{
			bool bRides = false;
			for (size_t i = 0; i < aCycles.size(); ++i) bRides = bRides || (!aCycles[i].bLocal && aCycles[i].nId == it->first);
			if (!bRides) continue;
			char sz[64];
			snprintf(sz, sizeof(sz), " %d:%.0f/h%d", it->first, it->second.fSpeed, it->second.nHeading);
			sRiders += sz;
		}
		g_pLTClient->CPrint("LTCYCLE arena: %s at (%.0f %.0f) speed %.0f; on %d/%d/%d, left %d/%d/%d, right %d/%d/%d (own/rider/space), margin %.2f; riders%s",
			sMode.c_str(), vPos.x, vPos.z, fSpeed, aMoves[0].nMine, aMoves[0].nTheirs, aMoves[0].nSpace, aMoves[1].nMine, aMoves[1].nTheirs, aMoves[1].nSpace,
			aMoves[2].nMine, aMoves[2].nTheirs, aMoves[2].nSpace, chosen.fMargin >= kNever ? 99.0f : chosen.fMargin, sRiders.empty() ? " none" : sRiders.c_str());
	}

	if (TraceFile())
	{
		std::string sRid;
		for (size_t i = 0; i < aCycles.size(); ++i)
		{
			if (aCycles[i].bLocal) continue;
			const Rider& r = m_mapRiders[aCycles[i].nId];
			char sz[128];
			snprintf(sz, sizeof(sz), "%s[%d,%.0f,%.0f,%d,%.0f,%.0f,%d,%d,%.0f,%d]", sRid.empty() ? "" : ",", aCycles[i].nId, aCycles[i].vHead.x, aCycles[i].vHead.z, r.nHeading, r.fSpeed, aCycles[i].fTrailMax, (int)r.mind.bSight, r.mind.nState * 10 + r.mind.nSide,
				r.fZoneAdd, RiderZone(aCycles[i].vHead.x, aCycles[i].vHead.z, r.nHeading));
			sRid += sz;
		}
		std::string sMv;
		for (int m = 0; m < 3; ++m)
		{
			const Move& mv = aMoves[m];
			char sz[160];
			snprintf(sz, sizeof(sz), "%s[%d,%d,%.0f,%.2f,%d,%d,%d,%d]", m ? "," : "", (int)mv.bValid, (int)mv.bStrict, LTMIN(mv.fFront, 99999.0f), LTMIN(mv.fMargin, 99.0f), mv.nMine, mv.nTheirs, mv.nSpace, (int)aTrap[m]);
			sMv += sz;
		}
		std::string sSearch;
		if (search.bDone)
		{
			char sz[256];
			snprintf(sz, sizeof(sz), ",\"s\":{\"sc\":[%.0f,%.0f,%.0f],\"de\":[%.2f,%.2f,%.2f],\"pl\":[%d,%d,%d],\"n\":%d,\"ms\":%.2f,\"pk\":[%d,%d],\"run\":%d,\"kv\":[%d,%.2f,%.0f,%.2f,%d,%d,%d,%d,%d],\"hg\":%d,",
				LTMAX(search.aScore[0], -1.0e6f), LTMAX(search.aScore[1], -1.0e6f), LTMAX(search.aScore[2], -1.0e6f), search.aDeath[0], search.aDeath[1], search.aDeath[2],
				search.nMove, search.nTurnStep, search.nSecondMove, search.nPlans, search.fMs, search.nPocket, (int)search.bSealable, m_nRunDir * m_nRunLen,
				search.nKillRider, search.fKillTime, search.fKillValue, search.fKillChance, search.nVariants, (int)search.bCommit, search.nKillCause, search.nKillEscapes, (int)search.bKillBlind, (int)search.bHug);
			sSearch = sz;
			if (m_route.bDone)
			{
				snprintf(sz, sizeof(sz), "\"ro\":[%d,%d,%d,%d,%d,%d,%.2f,%d],", (int)m_route.bInRoom, m_route.aCost[0], m_route.aCost[1], m_route.aCost[2],
					m_route.nMove, m_route.nStates, m_route.fMs, (int)search.bRoute);
				sSearch += sz;
			}
			if (m_ride.bDone)
			{
				snprintf(sz, sizeof(sz), "\"rd\":[%.1f,%.1f,%.1f,%d,%.2f,%d],", m_ride.aSec[0], m_ride.aSec[1], m_ride.aSec[2], m_ride.nMove, m_ride.fMs, (int)search.bRide);
				sSearch += sz;
			}
			snprintf(sz, sizeof(sz), "\"tm\":[[%.0f,%.0f,%.0f,%.2f],[%.0f,%.0f,%.0f,%.2f],[%.0f,%.0f,%.0f,%.2f]],\"prd\":[%.1f,%.1f,%.1f,%.2f,%d],",
				search.aTerms[0][0], search.aTerms[0][1], search.aTerms[0][2], search.aTerms[0][3], search.aTerms[1][0], search.aTerms[1][1], search.aTerms[1][2], search.aTerms[1][3],
				search.aTerms[2][0], search.aTerms[2][1], search.aTerms[2][2], search.aTerms[2][3], search.aPlanRide[0], search.aPlanRide[1], search.aPlanRide[2], search.fPlanRideMs, search.nRideCut);
			sSearch += sz;
			snprintf(sz, sizeof(sz), "\"fp\":[%d,%d,%d,%d],\"ru\":[%d,%d,%d],", m_nFineLower, m_aFineEnd[0], m_aFineEnd[1], m_aFineEnd[2],
				search.nRawMove, search.nBackPlans, (int)search.bMargin);
			sSearch += sz;
			sSearch += "\"kd\":[";
			for (int i = 0; i < search.pred.nDead; ++i)
			{
				snprintf(sz, sizeof(sz), "%s[%.0f,%.0f,%.2f]", i ? "," : "", search.pred.aDead[i][0], search.pred.aDead[i][1], search.pred.aDead[i][2]);
				sSearch += sz;
			}
			sSearch += "],\"bn\":[";
			for (int i = 0; i < search.nBoxNow; ++i)
			{
				snprintf(sz, sizeof(sz), "%s%d", i ? "," : "", search.aBoxNow[i]);
				sSearch += sz;
			}
			sSearch += "],";
			sSearch += "\"pp\":[";
			for (int t = 0; t < 3; ++t)
			{
				sSearch += t ? ",[" : "[";
				for (int i = 0; i < search.pred.n[t]; ++i)
				{
					const float* p = search.pred.a[t][i];
					snprintf(sz, sizeof(sz), "%s[%.0f,%.0f,%.0f,%.0f,%.0f,%.0f]", i ? "," : "", p[0], p[1], p[2], p[3], p[4], p[5]);
					sSearch += sz;
				}
				sSearch += "]";
			}
			sSearch += "]}";
		}
		const float fDecisionMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tDecision).count();
		float fTrailMax = 0.0f;
		for (size_t i = 0; i < aCycles.size(); ++i) if (aCycles[i].bLocal) fTrailMax = aCycles[i].fTrailMax;
		LightCycleTrace("\"k\":\"d\",\"za\":%.0f,\"zn\":%d,\"ft\":%.4f,\"dms\":%.2f,\"nt\":%d,\"wa\":%.0f,\"wg\":%d,\"tm\":%.0f,\"x\":%.0f,\"z\":%.0f,\"h\":%d,\"v\":%.0f,\"c\":%d,\"best\":%d,\"ok\":%d,\"why\":\"%s\",\"mv\":[%s],\"r\":[%s]%s",
			cycleMgr.GetLocalZoneAdd(), (int)cycleMgr.GetLocalZone(), g_pGameClientShell->GetFrameTime(), fDecisionMs, (int)cycleMgr.IsLocalNearTrail(), cycleMgr.GetLocalWallAdd(), cycleMgr.GetLocalWallGap(), fTrailMax, vPos.x, vPos.z, nHeading, fSpeed, nCur, nBest, (int)bTurnOk, szWhy, sMv.c_str(), sRid.c_str(), sSearch.c_str());
	}
	// A missile goes through trails and cuts them. Only a world wall before the rider stops it.
	if (bMissileLine) bMissileLine = WorldFree(nCur, nHeading, fMissileRider);
	PowerupCase pc = { chosen.fMargin, chosen.fFront, bRiderAhead, bGoalMode, bBoxed || !chosen.bValid, bAnySafe, search.bDone, bAllCrash,
		search.bTurbo, search.szTurboWhy, search.bMissile, search.szMissileWhy, bMissileLine, bRiderBeside, fNow - m_fPickTime };
	if (pc.bMissile && search.nMissileHeading != nHeading)
	{
		// The server fires along the heading of the cycle: the shot waits for the turn of the plan.
		pc.bMissile = false;
		m_nMissileHeading = search.nMissileHeading;
		m_fMissileEnd = fNow + kMissileWait;
		m_szMissileWhy = search.szMissileWhy;
	}
	UsePowerup(cycleMgr, pc);

	const bool bTurnNow = nBest != 0 && (bTurnOk || !aMoves[0].bValid || bSearchForce);
	// Keep a kill plan for the next decision if its first move happens now as planned.
	const bool bKillPlan = search.bDone && search.nKillRider >= 0 && nBest == search.nMove && (nBest == 0 || bTurnNow) && search.fTurnAt > fNow;
	// Keep a hug plan: its turn comes when the trail ahead is kHugDist away.
	const bool bHugPlan = search.bDone && search.bHug && search.nMove == 0 && nBest == 0;
	// Keep a second turn that comes before the next decisions can make it: the plan can need it next to a trail.
	// Not when each plan crashes and a route out or a ride ranks the moves: the next decisions follow them, not the plan.
	const bool bNearSecond = search.bDone && !search.bHug && search.nSecondMove != 0 && nBest == search.nMove && (nBest == 0 || bTurnNow)
		&& search.fTurnAt > fNow && search.fTurnAt - fNow < kNearTurnTime && !(bAllCrash && (search.bRoute || search.bRide));
	if (bKillPlan || bHugPlan || bNearSecond)
	{
		if (bKillPlan && (!m_commit.bOn || m_commit.nRider != search.nKillRider))
		{
			g_pLTClient->CPrint("LTCYCLE arena: attack rider %d: a kill in %.2f s, chance %.0f %%", search.nKillRider, search.fKillTime, search.fKillChance * 100.0f);
			if (m_nAttackRider < 0)
			{
				++m_nAttacks;
				m_nAttackRider = search.nKillRider;
				m_fAttackEnd = fNow + search.fKillTime + kAttackGrace;
			}
		}
		m_commit.bOn = true;
		m_commit.fTurnTime = search.fTurnAt;
		m_commit.nSecondMove = search.nSecondMove;
		m_commit.nRider = search.nKillRider;
		m_commit.bHug = search.bHug;
	}
	else m_commit.bOn = false;
	if (bTurnNow)
	{
		nTurn = nBest == 2 ? 1 : -1;
		sWhy = szWhy;
		if (!bStrict) sWhy += " (a tight turn: no other move)";
		RecordTurn(nTurn, vPos, fNow);
	}
	else if (m_commit.bOn) FireCommittedTurn(cycleMgr, fNow, fFrame, bTurnOk, vPos, nTurn, sWhy);
	m_nLastChoice = nBest;
	return true;
}

void CLightCycleArena::FirePendingMissile(CLightCycleClientMgr& cycleMgr, float fNow)
{
	if (m_nMissileHeading < 0) return;
	const int nHeadingNow = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
	const bool bHeld = cycleMgr.GetLocalPowerup() == kLCPowerup_Missile;
	if (!bHeld || fNow > m_fMissileEnd)
	{
		g_pLTClient->CPrint("LTCYCLE arena: the shot after the turn stops: %s", bHeld ? "the turn did not come in time, the cycle keeps the missile" : "the missile is gone");
		m_nMissileHeading = -1;
		return;
	}
	if (nHeadingNow != m_nMissileHeading) return;
	m_nMissileHeading = -1;
	g_pLTClient->CPrint("LTCYCLE arena: use powerup Missile: %s (after the turn)", m_szMissileWhy);
	LightCycleTrace("\"k\":\"pu\",\"ev\":\"use\",\"type\":\"Missile\",\"why\":\"%s (after the turn)\"", m_szMissileWhy);
	cycleMgr.ActivatePowerup();
}

namespace
{
	const float	kSimStep		= 0.02f;
	const int	kSimSteps		= 80;		// 1.6 s
	const int	kTurnSteps[]	= { 5, 10, 17, 25, 35, 47, 62 };	// the times of the second turn, in steps
	const int	kPredictSteps[3]	= { 25, 50, 80 };	// 0.5, 1 and 1.6 s
	// The retail rider AI (AILightCycle::Decide): its half length from the animation dims, a think each server frame,
	// the turn gate at the Normal difficulty, the side and far sensors of LightCycles.txt.
	const float	kRiderHalfLength	= 76.6f;
	const float	kRiderHalfWidth		= 19.0f;
	const float	kRiderThinkStep		= 1.0f / 60.0f;
	const float	kRiderSideSensor	= 160.0f;
	const float	kRiderFarSensor		= 1600.0f;
	const float	kRiderNotice		= 18000.0f;
	// AILightCycle::Sense: a sensor ray starts 1 unit out; the front ray starts 10 units to a side, and a second ray from the
	// other side follows if the first one hits nothing.
	const float	kRiderRayStart		= 1.0f;
	const float	kRiderFrontSide		= 10.0f;
	// The view of a rider is tested again each kSightSteps steps (a test walks the grid). State 0 turns to the last
	// sighting by a 5 % chance each server frame (about kHomeDelay at 60 fps); state 3 rides kAlongLength past the trail.
	const int	kSightSteps			= 10;
	const float	kHomeDelay			= 0.25f;
	const float	kPowerupOnLine		= 23.5f;	// retail 0x1028f3b0: a powerup this near to the line of the rider needs no corner
	const float	kPowerupPlayerNear	= 300.0f;	// retail 0x10004137: no powerup ride with the player in sight this near
	const float	kAlongLength		= 1.5f * 2.0f * 76.6f;
	// The body boxes of CLightCycleMgr::TestBodies (rider half length x body half width; the player is 4 long),
	// with a margin for the error of the model.
	const float	kBodyAlong		= 76.6f + 4.0f + 24.0f;
	// Across the rider, the box is as long as along it: a rider that turns to the cycle beside it turns its box too.
	// A rider that is in this box at the start of a plan uses kBodyBeside for kBesideTime: else each plan crashes at once and
	// no move is better. A plan that gets away from the rider in that time then scores more than a plan that stays beside it.
	const float	kBodyAcross		= kBodyAlong;
	const float	kBodyBeside		= 16.0f + 16.0f + 24.0f;
	const float	kBesideTime		= 0.25f;
	// Over kBodyFastSpeed (a speed zone, a turbo), the speed error of the model moves the bodies more: a larger box.
	const float	kBodyFastSpeed	= 2500.0f;
	const float	kBodyFastTime	= 0.04f;
	// The end score: the cells that the local cycle reaches before a rider. A rider claims cells only up to this time,
	// so open space far from the riders counts.
	const float	kRiderReach		= 0.8f;
	const int	kSpaceCap		= 3000;
	// A kill: kKillValue, and up to kKillEarly more for a kill at once (less for a later one). Search checks the plans
	// with a kill again with the riders kVariantSpeed faster and slower, and with the second turn kLateSteps later:
	// the value counts the part of the speed variants that kill, and the plan takes the worst crash of all variants.
	const float	kKillValue		= 800.0f;
	const float	kKillEarly		= 600.0f;
	const float	kSeenTrailKill	= 0.25f;
	const float	kShieldRamKill	= 0.5f;
	const float	kVariantSpeed	= 0.1f;
	const int	kVariantPlans	= 3;
	const int	kLateSteps		= 2;
	// The rest of the plan of the last decision that kills: this more, so that a near tie does not drop the kill.
	const float	kCommitBonus	= 100.0f;
	// A plan that ends this near (in cells) to a world wall: a cost. The lane along an arena wall gives no speed (only
	// trails do) and riders pin the cycle there.
	const int	kEdgeCells		= 2;
	const float	kEdgeCost		= 150.0f;
	// A rider kFastPart times faster than the cycle, or more, within kPinRange of a plan end near a world wall (kPinCells)
	// can ride beside the cycle and pin it to the wall (m02-01 race 2): kPinCost.
	const int	kPinCells		= 5;
	const float	kPinRange		= 3000.0f;
	const float	kPinCost		= 600.0f;
	// A shield hit this near (Manhattan) to a rider head: the body of the rider is next.
	const float	kShieldBodyGap	= 400.0f;
	const float	kPickReach		= 97.0f + 4.0f - 6.0f;
	// A plan that breaks a trail with the shield: the shield is one life.
	const float	kShieldSpend	= 600.0f;
	// The turbo is used for a plan that it makes this much better (a kill), or that lives when each plan without it crashes.
	const float	kTurboGain		= 300.0f;
	const int	kTurboPlans		= 4;
	const float	kRiderBodyAlong	= 76.6f * 2.0f;
	const float	kRiderBodyAcross	= 16.0f * 2.0f;
	const float	kTurnCost		= 40.0f;
	const float	kNearDist		= 300.0f;
	const float	kNearCost		= 4.0f;
	const float	kHitEps			= 0.5f;
	// A turn that makes the third (or later) turn of a run (SameSideRun) costs this for each turn of the run after the
	// second. It is more than kPocketOpenCost, and a plan with a run cost gets no kRiderKill: a predicted kill does not
	// pay for a circle. A crash (-100000) or a much smaller space still costs more.
	const float	kRunCost		= 300.0f;
	const float	kRunCostMax		= 900.0f;
	// A plan that ends in a pocket that no rider can seal soon: a cost, so that open space wins a tie.
	const float	kPocketOpenCost	= 150.0f;
	// Between plans of equal score, the plan whose first turn (now or later) goes to the other side than the last turn
	// wins. Without it, a tie goes to the first plan of the search, a left turn: the cycle circles to the left.
	const float	kOtherSideBonus	= 5.0f;
	const float	kEmergencyKeep	= 0.15f;
	const float	kEmergencyRun	= 0.1f;
	// RouteOut. The window is kRouteHalf cells to each side (4096 units), and a flood stops after kRouteStates states. The
	// straight move first rides kRouteRunUp (to the next decision). If it reaches room within kRouteSlack, the cycle is in
	// room and the route changes nothing. The first move of the route must not crash in its plans before kRouteMinDeath.
	// Each plan of another move loses kRouteMiss (it stays a crash score).
	const float	kRouteCell		= 32.0f;
	const int	kRouteHalf		= 128;
	const float	kRouteRoomTime	= 12.0f;
	const int	kRouteStates	= 200000;
	const float	kRouteRiderTime	= 0.5f;
	const float	kRouteRunUp		= 0.06f;
	const float	kRouteSlack		= 0.15f;
	const float	kRouteMinDeath	= 0.1f;
	const float	kRouteMiss		= 5000.0f;
	// FinePocket: a window of kFineHalf cells of kRouteCell to each side of the cycle. A plan end in a closed region of
	// less than kFineTime of ride (a lane of kCell) scores only that region.
	const int	kFineHalf		= 256;
	const float	kFineTime		= 8.0f;
	// RideOut: a ride of at most kRideTime. When each plan crashes, the move of the longest ride wins if it rides kRideMargin
	// longer than the move that the plans choose, and no route out ranks the moves.
	const float	kRideTime		= 10.0f;
	const float	kRideMargin		= 1.0f;
	// The end of a plan: up to kOpenNearValue for the free part of the cells within kOpenNear (in kRouteCell), and up to
	// kOpenFarValue within kOpenFar. The end space (kSpaceCap) is the same in a wide region and in a long lane; this is not.
	const int	kOpenNear		= 16;
	const int	kOpenFar		= 48;
	const float	kOpenNearValue	= 150.0f;
	const float	kOpenFarValue	= 250.0f;
	// Up to kOpenWideValue for the free part within kOpenWide: a plan that ends in the open middle of the arena scores more
	// than a plan that ends in a corridor or a corner, where the next seconds need more turns. The part counts only the
	// cells of the search window (a box that crosses the window edge is not closed there).
	const int	kOpenWide		= 96;
	const float	kOpenWideValue	= 300.0f;
	// A living plan whose ride after its end (PlanRide) is kRideShort shorter than the ride of another living move loses
	// up to kRideCutCost: the own lanes of the next seconds close the region.
	const float	kRideShort		= 2.0f;
	const float	kRideCutCost	= 1000.0f;
	// A living plan that turns back within kNoBackTime of a turn (the last turn of the cycle, or the first turn of the plan)
	// loses kBackCost: the cycle rides a step to the side, and the step gains near nothing. A turn now must score
	// kTurnMargin more than the best plan of the straight move, unless that plan makes the same turn within kNoBackTime. Plans that kill
	// or take a powerup keep their score, and so do the plans of a move that escapes a region that the 10 s ride closes.
	const float	kBackCost		= 600.0f;
	const float	kTurnMargin		= 75.0f;
	const int	s_aRideDI[4]	= { 1, 0, -1, 0 };
	const int	s_aRideDK[4]	= { 0, 1, 0, -1 };
	// Hug plans: ride on, then turn kHugDist before the trail of another cycle ahead (nTurnStep kHugTurn), so the
	// cycle rides along that trail with a small gap (the wall rate falls with the gap). kAddValue: points for each unit
	// of trail add at the end of a plan.
	const int	kHugTurn		= 10000;
	const float	kHugDist		= 32.0f;
	const float	kHugLate		= 0.25f;
	// A missile cut leaves LIGHTCYCLE_SEVER_GAP of trail out to each side of the cut point; a cycle rides through it within
	// this distance of the point (the gap less the half width of a rider body). The missile is fired for a plan that
	// kills kMissileGain better than the best plan without it, or that lives when each plan without it crashes.
	const float	kCutPass		= LIGHTCYCLE_SEVER_GAP - LIGHTCYCLE_BODY_HALF_WIDTH;
	const float	kMissileGain	= 250.0f;
	const int	kMissilePlans	= 6;
	const float	kAddValue		= 0.4f;
	const float	kChaseValue		= 400.0f;	// the points of a plan that ends at a rider, down to 0 at kChaseRange
	const float	kChaseRange		= 6000.0f;
	// The near-rider points: all of kChaseValue up to a rider kChaseFullPart as fast as the cycle, none from kChaseNonePart.
	const float	kChaseFullPart	= 1.25f;
	const float	kChaseNonePart	= 1.6f;
	// A rider this many times faster than the cycle, or more, floods the end score faster (ScoreEnd).
	const float	kFastPart		= 1.15f;

	float ChaseWeight(float fPart)
	{
		return LTCLAMP((kChaseNonePart - fPart) / (kChaseNonePart - kChaseFullPart), 0.0f, 1.0f);
	}

	// The segment a-b against the segment s, which is 2 units longer at each end. t: the part of a-b to the cross.
	bool CrossSegment(float ax, float az, float bx, float bz, float sx0, float sz0, float sx1, float sz1, float& t)
	{
		float sx = sx1 - sx0, sz = sz1 - sz0;
		const float fLen = sqrtf(sx * sx + sz * sz);
		if (fLen < 0.01f) return false;
		const float ux = sx / fLen * 2.0f, uz = sz / fLen * 2.0f;
		const float px = sx0 - ux, pz = sz0 - uz;
		sx += 2.0f * ux;
		sz += 2.0f * uz;
		const float rx = bx - ax, rz = bz - az;
		const float fDen = rx * sz - rz * sx;
		if (fabsf(fDen) < 1.0e-6f) return false;
		const float tt = ((px - ax) * sz - (pz - az) * sx) / fDen;
		const float uu = ((px - ax) * rz - (pz - az) * rx) / fDen;
		if (tt < 0.0f || tt > 1.0f || uu < 0.0f || uu > 1.0f) return false;
		t = tt;
		return true;
	}

	// Retail 0x100073f0 without the collinear case: the segment a-b against the segment s, both ends included.
	bool CrossEdge(float ax, float az, float bx, float bz, float sx0, float sz0, float sx1, float sz1, float& t)
	{
		const float sx = sx1 - sx0, sz = sz1 - sz0, rx = bx - ax, rz = bz - az;
		const float fDen = rx * sz - rz * sx;
		if (fabsf(fDen) < 1.0e-8f) return false;
		const float tt = ((sx0 - ax) * sz - (sz0 - az) * sx) / fDen;
		const float uu = ((sx0 - ax) * rz - (sz0 - az) * rx) / fDen;
		if (tt < 0.0f || tt > 1.0f || uu < 0.0f || uu > 1.0f) return false;
		t = tt;
		return true;
	}

	float Dot2(float ax, float az, const LTVector& d)
	{
		return ax * d.x + az * d.z;
	}
}

float CLightCycleArena::WorldAxis(float x, float z, int nHeading, float fDist) const
{
	int c = CellAt(x, z);
	if (c < 0) return 0.0f;
	const int ix = c % m_nX, iz = c / m_nX;
	float fEdge;
	switch (nHeading & 3)
	{
		case 0: fEdge = m_fOX + (float)(ix + 1) * kCell - x; break;
		case 2: fEdge = x - (m_fOX + (float)ix * kCell); break;
		case 1: fEdge = m_fOZ + (float)(iz + 1) * kCell - z; break;
		default: fEdge = z - (m_fOZ + (float)iz * kCell); break;
	}
	while (fEdge < fDist)
	{
		const int n = Neighbor(c, nHeading);
		if (!IsOpen(c, nHeading) || n < 0 || m_aCell[n] != 1) return LTMAX(fEdge, 0.0f);
		c = n;
		fEdge += kCell;
	}
	return -1.0f;
}

bool CLightCycleArena::InCut(float x, float z) const
{
	for (size_t i = 0; i < m_aCuts.size(); ++i)
		if (fabsf(m_aCuts[i].x0 - x) + fabsf(m_aCuts[i].z0 - z) < kCutPass) return true;
	return false;
}

void CLightCycleArena::MoveMissile(std::vector<SimCycle>& aSim, float fNow)
{
	SimMissile& m = m_simMissile;
	const float fGo = m_fMissileSpeed * kSimStep;
	const float fWall = WorldAxis(m.x, m.z, m.nHeading, fGo);
	const float fLen = fWall >= 0.0f ? fWall : fGo;
	const LTVector d = HeadingDir(m.nHeading);
	const float ex = m.x + d.x * fLen, ez = m.z + d.z * fLen;
	const float x0 = LTMIN(m.x, ex), x1 = LTMAX(m.x, ex), z0 = LTMIN(m.z, ez), z1 = LTMAX(m.z, ez);
	// The first rider body on the way (CLightCycleMgr::UpdateMissiles): the box of the cycle, its half length along its heading.
	int nVictim = -1;
	float fVictim = 1.0e9f;
	for (size_t i = 1; i < aSim.size(); ++i)
	{
		const SimCycle& r = aSim[i];
		if (r.bDead) continue;
		const bool bAlongX = (r.nHeading & 1) == 0;
		const float hx = bAlongX ? kRiderHalfLength : LIGHTCYCLE_BODY_HALF_WIDTH, hz = bAlongX ? LIGHTCYCLE_BODY_HALF_WIDTH : kRiderHalfLength;
		if (r.x + hx < x0 || r.x - hx > x1 || r.z + hz < z0 || r.z - hz > z1) continue;
		const float fAt = Dot2(r.x - m.x, r.z - m.z, d);
		if (fAt < fVictim)
		{
			fVictim = fAt;
			nVictim = (int)i;
		}
	}
	if (nVictim >= 0)
	{
		aSim[nVictim].bDead = true;
		aSim[nVictim].fKillTime = fNow;
		aSim[nVictim].nKillCause = kKill_Missile;
		m.nVictim = aSim[nVictim].nId;
		m.bOn = false;
		return;
	}
	// The cuts: every trail that the move crosses.
	int c = CellAt(m.x, m.z);
	for (float f = 0.0f; c >= 0 && f <= fLen + kCell; f += kCell * 0.5f)
	{
		const int n = CellAt(m.x + d.x * LTMIN(f, fLen), m.z + d.z * LTMIN(f, fLen));
		if (n < 0) break;
		for (int k = m_aSegStart[n]; k < m_aSegStart[n + 1]; ++k)
		{
			const Segment& s = m_aSegments[m_aSegList[k]];
			float t;
			if (!CrossSegment(m.x, m.z, ex, ez, s.x0, s.z0, s.x1, s.z1, t)) continue;
			const Segment cut = { m.x + (ex - m.x) * t, m.z + (ez - m.z) * t, 0.0f, 0.0f };
			if (!InCut(cut.x0, cut.z0)) m_aCuts.push_back(cut);
		}
	}
	for (size_t i = 1; i < aSim.size(); ++i)
	{
		const std::vector<Segment>& aPath = aSim[i].aPath;
		for (size_t k = 0; k < aPath.size(); ++k)
		{
			float t;
			if (!CrossSegment(m.x, m.z, ex, ez, aPath[k].x0, aPath[k].z0, aPath[k].x1, aPath[k].z1, t)) continue;
			const Segment cut = { m.x + (ex - m.x) * t, m.z + (ez - m.z) * t, 0.0f, 0.0f };
			if (!InCut(cut.x0, cut.z0)) m_aCuts.push_back(cut);
		}
	}
	m.x = ex;
	m.z = ez;
	if (fWall >= 0.0f) m.bOn = false;
}

int CLightCycleArena::MinSecondStep(int nMove) const
{
	const float fWait = nMove != 0 ? m_fTurnGap : m_fTurnWait;
	return (int)ceilf(fWait / kSimStep - 0.001f);
}

void CLightCycleArena::FireCommittedTurn(CLightCycleClientMgr& cycleMgr, float fNow, float fFrame, bool bTurnOk, const LTVector& vPos, int& nTurn, std::string& sWhy)
{
	if (!m_commit.bOn || !bTurnOk) return;
	const int nHeadingNow = HeadingOf(LTVector(sinf(g_pPlayerMgr->GetPlayerYaw()), 0.0f, cosf(g_pPlayerMgr->GetPlayerYaw())));
	const float fSpeedNow = LTMAX(cycleMgr.GetLocalSpeed(), 100.0f);
	if (m_commit.bHug)
	{
		// The hug turn comes at the frame nearest the point kHugDist before the trail ahead.
		if (fNow > m_commit.fTurnTime + kHugLate)
		{
			m_commit.bOn = false;
			g_pLTClient->CPrint("LTCYCLE arena: hug: the trail ahead did not come at the time of the plan, the plan stops");
			return;
		}
		if (cycleMgr.SenseLocal(HeadingDir(nHeadingNow), kLongSense) > kHugDist + 0.5f * fSpeedNow * fFrame) return;
	}
	// The second turn of an attack plan comes at the frame nearest its time: a cut-off needs the exact point.
	else if (fNow + 0.5f * fFrame < m_commit.fTurnTime) return;
	const int nNew = m_commit.nSecondMove == 1 ? (nHeadingNow + 1) & 3 : (nHeadingNow + 3) & 3;
	m_commit.bOn = false;
	if (cycleMgr.SenseLocal(HeadingDir(nNew), kLongSense) >= LTMAX(fSpeedNow * kTurnRoadTime, 400.0f))
	{
		nTurn = m_commit.nSecondMove == 2 ? 1 : -1;
		sWhy = m_commit.bHug ? "look-ahead: the hug turn along the trail ahead" : (m_commit.nRider >= 0 ? "look-ahead: the turn of the attack plan at its time" : "look-ahead: the second turn of the plan at its time");
		RecordTurn(nTurn, vPos, fNow);
	}
	else if (m_commit.bHug || cycleMgr.SenseLocal(HeadingDir(nHeadingNow), kLongSense) < fSpeedNow * kDecisionGap * 2.0f)
	{
		// The trail ahead is near: a plan that stops here crashes before the next decision.
		const int nOther = m_commit.nSecondMove == 1 ? (nHeadingNow + 3) & 3 : (nHeadingNow + 1) & 3;
		const float fPlanned = cycleMgr.SenseLocal(HeadingDir(nNew), kLongSense), fOther = cycleMgr.SenseLocal(HeadingDir(nOther), kLongSense);
		const bool bOther = fOther > fPlanned;
		nTurn = (m_commit.nSecondMove == 2) != bOther ? 1 : -1;
		sWhy = "look-ahead: the second turn of the plan, to the side with the longer road";
		RecordTurn(nTurn, vPos, fNow);
		g_pLTClient->CPrint("LTCYCLE arena: %s: the road of the second turn is short (%.0f, other side %.0f) and the front is near, the cycle turns to the %s side", m_commit.bHug ? "hug" : "plan", fPlanned, fOther, bOther ? "other" : "planned");
	}
	else if (m_commit.nRider >= 0) g_pLTClient->CPrint("LTCYCLE arena: attack rider %d: the road of the second turn is not free, the plan stops", m_commit.nRider);
	else g_pLTClient->CPrint("LTCYCLE arena: the road of the second turn of the plan is not free, the plan stops");
}

void CLightCycleArena::RiderSpeeds(uint8 nColorId, const LIGHTCYCLE_SPEEDS& local, SimCycle& c)
{
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_COLOR* pColor = pButes->GetColor(nColorId);
	LIGHTCYCLE_SPEEDS s = local;
	if (!pColor || !pButes->GetSpeeds(pColor, s))
	{
		s = local;
		if (!m_bColorWarned) g_pLTClient->CPrint("LTCYCLE arena: rider %d: no speeds for its color %d, the model uses the speeds of the local cycle", c.nId, (int)nColorId);
		m_bColorWarned = true;
	}
	// AILightCycle::GetBaseSpeed: the color base speed plus LCDifficultyModifier x MaxManualSpeedAdd.
	const int nDifficulty = LTCLAMP((int)g_pGameClientShell->GetDifficulty(), 0, 3);
	const float fModifier = pButes->GetGlobals().fDifficultyModifier[nDifficulty];
	c.fBase = LTCLAMP(s.fBaseSpeed + fModifier * s.fMaxManualSpeedAdd, s.fMinSpeed, LTMAX(s.fMinSpeed, s.fMaxTurboSpeed));
	c.fMin = s.fMinSpeed;
	c.fLoss = s.fTurnSpeedLossPercent;
	c.fRecover = s.fNormalAccelRate;
	c.bAccel = false;
	c.fWallUp = s.fMaxWallAccelRate;
	c.fAddDown = s.fNormalDecelRate;
	c.fAddMax = s.fMaxExternalSpeedAdd;
	c.fZoneUp = s.fNormalAccelRate;
	c.fZoneDown = s.fNormalDecelRate;
	const LIGHTCYCLE_TYPE* pType = pColor ? pButes->GetType(pColor->nCycleType) : LTNULL;
	c.fSideSensor = pType ? pType->fRightSensorDist : kRiderSideSensor;
	c.fFarSensor = pType ? pType->fFrontSensorDist * 10.0f : kRiderFarSensor;
	c.fNotice = pType ? pType->fPlayerNoticeDist : kRiderNotice;
	// AILightCycle::GetDifficultyFactor (retail 0x1028f2c0).
	static const float s_aGatePart[4] = { 1.0f, 0.75f, 0.5f, 0.25f };
	m_fRiderGatePart = s_aGatePart[nDifficulty];
	if (!pType && !m_bColorWarned) g_pLTClient->CPrint("LTCYCLE arena: rider %d: no cycle type for its color %d, the model uses the sensors %.0f and %.0f", c.nId, (int)nColorId, c.fSideSensor, c.fFarSensor);
}

void CLightCycleArena::TrackRiderView(Rider& r, SimCycle& c, const SimCycle& bot, const std::vector<SimCycle>& aNone)
{
	if (!r.bModelLogged)
	{
		r.bModelLogged = true;
		g_pLTClient->CPrint("LTCYCLE arena: rider %d: base speed %.0f, min %.0f, turn loss %.2f, trail add %.0f, sensors %.0f and %.0f, notice %.0f", c.nId, c.fBase, c.fMin, c.fLoss, c.fAddMax,
			c.fSideSensor, c.fFarSensor, c.fNotice);
	}
	// The mind of the rider follows its think on the true state (the turn that it asks for comes in the next decisions). A turn
	// since the last decision ends the side of states 2 and 3 (AILightCycle::Turn).
	c.mind = r.mind;
	if (r.nViewHeading >= 0 && c.nHeading != r.nViewHeading) c.mind.nSide = 0;
	r.nViewHeading = c.nHeading;
	SimCycle t = c;
	RiderThink(t, bot, aNone, true, 0.0f);
	r.mind = c.mind = t.mind;
}

void CLightCycleArena::BuildSegments(const std::vector< std::vector<LTVector> >& aWalls)
{
	m_aSegments.clear();
	m_aSegWall.clear();
	for (size_t w = 0; w < aWalls.size(); ++w)
	{
		for (size_t k = 0; k + 1 < aWalls[w].size(); ++k)
		{
			const LTVector& a = aWalls[w][k];
			const LTVector& b = aWalls[w][k + 1];
			if (fabsf(a.x - b.x) + fabsf(a.z - b.z) < 0.5f) continue;
			Segment s = { a.x, a.z, b.x, b.z };
			m_aSegments.push_back(s);
			m_aSegWall.push_back((int)w);
		}
	}
	const int nCells = m_nX * m_nZ;
	m_aSegStart.assign((size_t)nCells + 1, 0);
	std::vector< std::pair<int, int> > aPairs;
	aPairs.reserve(m_aSegments.size() * 8);
	for (size_t i = 0; i < m_aSegments.size(); ++i)
	{
		const Segment& s = m_aSegments[i];
		float dx = s.x1 - s.x0, dz = s.z1 - s.z0;
		const float fLen = sqrtf(dx * dx + dz * dz);
		dx /= fLen;
		dz /= fLen;
		int nLast = -1;
		const int nSteps = (int)((fLen + 4.0f) / (kCell * 0.5f)) + 1;
		for (int k = 0; k <= nSteps; ++k)
		{
			const float f = -2.0f + (fLen + 4.0f) * (float)k / (float)nSteps;
			const int c = CellAt(s.x0 + dx * f, s.z0 + dz * f);
			if (c < 0 || c == nLast) continue;
			nLast = c;
			aPairs.push_back(std::make_pair(c, (int)i));
		}
	}
	std::sort(aPairs.begin(), aPairs.end());
	aPairs.erase(std::unique(aPairs.begin(), aPairs.end()), aPairs.end());
	m_aSegList.resize(aPairs.size());
	for (size_t i = 0; i < aPairs.size(); ++i)
	{
		m_aSegList[i] = aPairs[i].second;
		m_aSegStart[aPairs[i].first + 1]++;
	}
	for (int c = 0; c < nCells; ++c) m_aSegStart[c + 1] += m_aSegStart[c];
}

// The free distance along a heading, up to fDist: the trails, the trails of the plan, and with bEdges the walls of the
// grid. Returns -1 if nothing is hit.
float CLightCycleArena::CastAxis(float x, float z, int nHeading, float fDist, const std::vector<SimCycle>& aSim, bool bEdges, bool bSkipOwn, bool* pbPlayer,
	bool bSensor) const
{
	bool bPlayer = false;
	const LTVector d = HeadingDir(nHeading);
	const float ex = x + d.x * fDist, ez = z + d.z * fDist;
	float fBest = -1.0f;
	int c = CellAt(x, z);
	if (c < 0) return bEdges ? 0.0f : -1.0f;
	const int ix = c % m_nX, iz = c / m_nX;
	float fEdge;
	switch (nHeading & 3)
	{
		case 0: fEdge = m_fOX + (float)(ix + 1) * kCell - x; break;
		case 2: fEdge = x - (m_fOX + (float)ix * kCell); break;
		case 1: fEdge = m_fOZ + (float)(iz + 1) * kCell - z; break;
		default: fEdge = z - (m_fOZ + (float)iz * kCell); break;
	}
	for (;;)
	{
		for (int k = m_aSegStart[c]; k < m_aSegStart[c + 1]; ++k)
		{
			const int w = m_aSegWall[m_aSegList[k]];
			if (bSkipOwn && m_nOwnWall >= 0 && w == m_nOwnWall) continue;
			if (bSensor && !WallSensed(w, aSim)) continue;
			const Segment& s = m_aSegments[m_aSegList[k]];
			float t;
			if (!CrossSegment(x, z, ex, ez, s.x0, s.z0, s.x1, s.z1, t)) continue;
			const float f = t * fDist;
			if (!m_aCuts.empty() && InCut(x + d.x * f, z + d.z * f)) continue;
			if (f > kHitEps && (fBest < 0.0f || f < fBest))
			{
				fBest = f;
				bPlayer = w < (int)m_aWallLocal.size() ? m_aWallLocal[w] != 0 : w == m_nOwnWall;
			}
		}
		if (fBest >= 0.0f && fBest <= fEdge) break;
		if (fEdge >= fDist) break;
		const int n = Neighbor(c, nHeading);
		if (bEdges && (!IsOpen(c, nHeading) || n < 0 || m_aCell[n] != 1))
		{
			const float f = LTMAX(fEdge, 0.0f);
			if (fBest < 0.0f || f < fBest)
			{
				fBest = f;
				bPlayer = false;
			}
			break;
		}
		if (n < 0) break;
		c = n;
		fEdge += kCell;
	}
	for (size_t i = bSkipOwn ? 1 : 0; i < aSim.size(); ++i)
	{
		if (bSensor && !aSim[i].bSensed) continue;
		const std::vector<Segment>& aPath = aSim[i].aPath;
		for (size_t k = 0; k < aPath.size(); ++k)
		{
			const Segment& s = aPath[k];
			float t;
			if (!CrossSegment(x, z, ex, ez, s.x0, s.z0, s.x1, s.z1, t)) continue;
			const float f = t * fDist;
			if (!m_aCuts.empty() && InCut(x + d.x * f, z + d.z * f)) continue;
			if (f > kHitEps && (fBest < 0.0f || f < fBest))
			{
				fBest = f;
				bPlayer = i == 0;
			}
		}
	}
	if (pbPlayer) *pbPlayer = fBest >= 0.0f && bPlayer;
	return fBest;
}

void CLightCycleArena::BuildBoxIndex(const CLightCycleClientMgr& cycleMgr)
{
	m_nBoxStamp = cycleMgr.GetAIBoxStamp();
	m_aBoxes.clear();
	const std::vector<CLightCycleClientMgr::AIBox>& aBoxes = cycleMgr.GetAIBoxes();
	for (size_t i = 0; i < aBoxes.size(); ++i)
	{
		if (!aBoxes[i].bOn) continue;
		const Segment box = { LTMIN(aBoxes[i].x0, aBoxes[i].x1), LTMIN(aBoxes[i].z0, aBoxes[i].z1), LTMAX(aBoxes[i].x0, aBoxes[i].x1), LTMAX(aBoxes[i].z0, aBoxes[i].z1) };
		m_aBoxes.push_back(box);
	}
	const int nCells = m_nX * m_nZ;
	m_aBoxStart.assign((size_t)nCells + 1, 0);
	m_aBoxList.clear();
	std::vector< std::pair<int, int> > aPairs;
	for (size_t b = 0; b < m_aBoxes.size(); ++b)
	{
		const Segment& box = m_aBoxes[b];
		const int i0 = LTMAX(0, (int)floorf((box.x0 - m_fOX) / kCell)), i1 = LTMIN(m_nX - 1, (int)floorf((box.x1 - m_fOX) / kCell));
		const int k0 = LTMAX(0, (int)floorf((box.z0 - m_fOZ) / kCell)), k1 = LTMIN(m_nZ - 1, (int)floorf((box.z1 - m_fOZ) / kCell));
		for (int k = k0; k <= k1; ++k) for (int i = i0; i <= i1; ++i) aPairs.push_back(std::make_pair(k * m_nX + i, (int)b));
	}
	std::sort(aPairs.begin(), aPairs.end());
	m_aBoxList.resize(aPairs.size());
	for (size_t i = 0; i < aPairs.size(); ++i)
	{
		m_aBoxList[i] = aPairs[i].second;
		m_aBoxStart[aPairs[i].first + 1]++;
	}
	for (int k = 0; k < nCells; ++k) m_aBoxStart[k + 1] += m_aBoxStart[k];
	g_pLTClient->CPrint("LTCYCLE arena: %u AI volume boxes of %u enabled: the walls of the rider model%s", (unsigned)m_aBoxes.size(), (unsigned)aBoxes.size(),
		m_aBoxes.empty() ? " (none: the riders see no wall)" : "");
}

namespace
{
	// Retail 0x100073f0 for an axis ray (start s, length fLen along d) and one top edge (b0 to b1) of a box: the distance from
	// s to the crossing, or -1. On one line, the crossing is the point of the overlap nearest to b0.
	float AxisEdge(float sx, float sz, const LTVector& d, float fLen, float b0x, float b0z, float b1x, float b1z)
	{
		const bool bAlongX = d.x != 0.0f;
		const float s = bAlongX ? sx : sz, sAcross = bAlongX ? sz : sx, dir = bAlongX ? d.x : d.z;
		const float e0 = bAlongX ? b0x : b0z, e1 = bAlongX ? b1x : b1z, a0 = bAlongX ? b0z : b0x, a1 = bAlongX ? b1z : b1x;
		if (a0 != a1)
		{
			// The edge crosses the line of the ray.
			if (sAcross < LTMIN(a0, a1) || sAcross > LTMAX(a0, a1)) return -1.0f;
			const float t = (e0 - s) * dir;
			return t >= 0.0f && t <= fLen ? t : -1.0f;
		}
		if (a0 != sAcross) return -1.0f;
		const float r0 = LTMIN(s, s + dir * fLen), r1 = LTMAX(s, s + dir * fLen);
		const float lo = LTMAX(r0, LTMIN(e0, e1)), hi = LTMIN(r1, LTMAX(e0, e1));
		if (lo > hi) return -1.0f;
		const float p = fabsf(lo - e0) <= fabsf(hi - e0) ? lo : hi;
		return fabsf(p - s);
	}
}

float CLightCycleArena::BoxAxis(float x, float z, int nHeading, float fDist, bool* pbInside) const
{
	if (pbInside) *pbInside = false;
	if (m_aBoxes.empty() || m_aBoxStart.empty()) return -1.0f;
	const LTVector d = HeadingDir(nHeading);
	int c = CellAt(x, z);
	if (c < 0) return -1.0f;
	if (pbInside)
	{
		for (int k = m_aBoxStart[c]; k < m_aBoxStart[c + 1] && !*pbInside; ++k)
		{
			const Segment& b = m_aBoxes[m_aBoxList[k]];
			*pbInside = b.x0 <= x && x <= b.x1 && b.z0 <= z && z <= b.z1;
		}
	}
	const int ix = c % m_nX, iz = c / m_nX;
	float fEdge;
	switch (nHeading & 3)
	{
		case 0: fEdge = m_fOX + (float)(ix + 1) * kCell - x; break;
		case 2: fEdge = x - (m_fOX + (float)ix * kCell); break;
		case 1: fEdge = m_fOZ + (float)(iz + 1) * kCell - z; break;
		default: fEdge = z - (m_fOZ + (float)iz * kCell); break;
	}
	float fBest = -1.0f;
	for (;;)
	{
		for (int k = m_aBoxStart[c]; k < m_aBoxStart[c + 1]; ++k)
		{
			const Segment& b = m_aBoxes[m_aBoxList[k]];
			// The top edges in the retail order: z max (x0 to x1), x max (z1 to z0), z min (x1 to x0), x min (z0 to z1).
			const float aE[4][4] = { { b.x0, b.z1, b.x1, b.z1 }, { b.x1, b.z1, b.x1, b.z0 }, { b.x1, b.z0, b.x0, b.z0 }, { b.x0, b.z0, b.x0, b.z1 } };
			for (int e = 0; e < 4; ++e)
			{
				const float f = AxisEdge(x, z, d, fDist, aE[e][0], aE[e][1], aE[e][2], aE[e][3]);
				if (f >= 0.0f && (fBest < 0.0f || f < fBest)) fBest = f;
			}
		}
		if (fBest >= 0.0f && fBest <= fEdge) break;
		if (fEdge >= fDist) break;
		const int n = Neighbor(c, nHeading);
		if (n < 0) break;
		c = n;
		fEdge += kCell;
	}
	return fBest;
}

float CLightCycleArena::RiderRay(float x, float z, int nHeading, float fDist, const std::vector<SimCycle>& aSim, bool& bCrash, bool* pbPlayer, bool* pbTrail) const
{
	const LTVector d = HeadingDir(nHeading);
	const float sx = x + d.x * kRiderRayStart, sz = z + d.z * kRiderRayStart, fLen = fDist - kRiderRayStart;
	if (pbPlayer) *pbPlayer = false;
	const float fTrail = CastAxis(sx, sz, nHeading, fLen, aSim, false, false, pbPlayer, true);
	if (pbTrail) *pbTrail = fTrail >= 0.0f;
	if (fTrail >= 0.0f) return fTrail;
	bool bInside = false;
	const float fBox = BoxAxis(sx, sz, nHeading, fLen, &bInside);
	if (fBox < 0.0f && bInside) bCrash = true;
	return fBox;
}

float CLightCycleArena::KillSureness(int nCause, bool bBlind)
{
	// Kill plans in the fight sets (batch G3, TimeScale 1): a trail kill while the riders do not see the trail hits 63 %, a ram
	// with the shield 24 to 42 %, a trail kill that the riders see coming 11 %.
	if (nCause == kKill_BotTrail) return bBlind ? 1.0f : kSeenTrailKill;
	if (nCause == kKill_BotBody) return bBlind ? 1.0f : kShieldRamKill;
	return 1.0f;
}

bool CLightCycleArena::WallSensed(int w, const std::vector<SimCycle>& aSim) const
{
	if (w < 0 || w >= (int)m_aWallSensed.size()) return true;
	if (!m_aWallSensed[w]) return false;
	const int s = m_aWallSim[w];
	return s < 0 || s >= (int)aSim.size() || aSim[s].bSensed;
}

bool CLightCycleArena::SensorCrash(const SimCycle& r, const std::vector<SimCycle>& aSim) const
{
	const int h = r.nHeading;
	const LTVector vLeft = HeadingDir((h + 1) & 3);
	bool bCrash = false, bCrashA = false, bCrashB = false;
	RiderRay(r.x, r.z, (h + 3) & 3, r.fSideSensor, aSim, bCrash);
	RiderRay(r.x, r.z, (h + 1) & 3, r.fSideSensor, aSim, bCrash);
	const float fFront = LTMAX(2.0f * r.fSpeed * kRiderThinkStep, r.fSpeed * kSimStep + 4.0f);
	const float fFA = RiderRay(r.x + vLeft.x * kRiderFrontSide, r.z + vLeft.z * kRiderFrontSide, h, fFront, aSim, bCrashA);
	const float fFB = RiderRay(r.x - vLeft.x * kRiderFrontSide, r.z - vLeft.z * kRiderFrontSide, h, fFront, aSim, bCrashB);
	return bCrash || ((bCrashA || bCrashB) && fFA < 0.0f && fFB < 0.0f);
}

int CLightCycleArena::FreeSides(const SimCycle& r, const std::vector<SimCycle>& aSim) const
{
	bool bNo = false;
	const int nFree = (RiderRay(r.x, r.z, (r.nHeading + 1) & 3, r.fSideSensor, aSim, bNo) < 0.0f ? 1 : 0)
		+ (RiderRay(r.x, r.z, (r.nHeading + 3) & 3, r.fSideSensor, aSim, bNo) < 0.0f ? 1 : 0);
	return bNo ? 0 : nFree;
}

bool CLightCycleArena::SightClear(float x0, float z0, float x1, float z1, const std::vector<SimCycle>& aSim, float* pfBlock) const
{
	const float dx = x1 - x0, dz = z1 - z0;
	float fBest = 2.0f;
	// The trails and the boxes of the cells on the line (a box can be in many cells: a small list of the tested ones).
	int aTested[32];
	int nTested = 0;
	int nPrev = -1;
	const int nSteps = (int)(sqrtf(dx * dx + dz * dz) / (kCell * 0.5f)) + 1;
	for (int k = 0; k <= nSteps; ++k)
	{
		const float f = (float)k / (float)nSteps;
		const int n = CellAt(x0 + dx * f, z0 + dz * f);
		if (n < 0 || n == nPrev) continue;
		nPrev = n;
		for (int j = m_aSegStart[n]; j < m_aSegStart[n + 1]; ++j)
		{
			const Segment& s = m_aSegments[m_aSegList[j]];
			float t;
			if (CrossSegment(x0, z0, x1, z1, s.x0, s.z0, s.x1, s.z1, t) && t < fBest)
			{
				if (!pfBlock) return false;
				fBest = t;
			}
		}
		if (m_aBoxStart.empty()) continue;
		for (int j = m_aBoxStart[n]; j < m_aBoxStart[n + 1]; ++j)
		{
			const int b = m_aBoxList[j];
			bool bDone = false;
			for (int i = 0; i < nTested && !bDone; ++i) bDone = aTested[i] == b;
			if (bDone) continue;
			if (nTested < 32) aTested[nTested++] = b;
			const Segment& box = m_aBoxes[b];
			const float aE[4][4] = { { box.x0, box.z1, box.x1, box.z1 }, { box.x1, box.z1, box.x1, box.z0 }, { box.x1, box.z0, box.x0, box.z0 }, { box.x0, box.z0, box.x0, box.z1 } };
			for (int e = 0; e < 4; ++e)
			{
				float t;
				if (CrossEdge(x0, z0, x1, z1, aE[e][0], aE[e][1], aE[e][2], aE[e][3], t) && t < fBest)
				{
					if (!pfBlock) return false;
					fBest = t;
				}
			}
		}
	}
	for (size_t i = 0; i < aSim.size(); ++i)
	{
		const std::vector<Segment>& aPath = aSim[i].aPath;
		for (size_t k = 0; k < aPath.size(); ++k)
		{
			const Segment& s = aPath[k];
			float t;
			if (CrossSegment(x0, z0, x1, z1, s.x0, s.z0, s.x1, s.z1, t) && t < fBest)
			{
				if (!pfBlock) return false;
				fBest = t;
			}
		}
	}
	if (fBest > 1.0f) return true;
	*pfBlock = fBest;
	return false;
}

int CLightCycleArena::RiderZone(float x, float z, int nHeading) const
{
	const LTVector a = HeadingDir(nHeading), s = HeadingDir((nHeading + 1) & 3);
	bool bSlow = false;
	for (int i = -1; i <= 1; ++i)
	{
		for (int j = -1; j <= 1; j += 2)
		{
			const float fAlong = kRiderHalfLength * (float)i, fAcross = kRiderHalfWidth * (float)j;
			const int nZone = ZoneAt(x + a.x * fAlong + s.x * fAcross, z + a.z * fAlong + s.z * fAcross);
			if (nZone == kLightCycleZone_Speed) return nZone;
			bSlow = bSlow || nZone == kLightCycleZone_Slow;
		}
	}
	return bSlow ? kLightCycleZone_Slow : kLightCycleZone_None;
}

void CLightCycleArena::TurnCycle(SimCycle& c, int nHeading)
{
	const int nOld = c.nHeading;
	c.nHeading = nHeading & 3;
	c.nLastSide = c.nHeading == ((nOld + 1) & 3) ? -1 : 1;
	// CLightCycleSpeed::OnTurn: a turn in a zone costs no speed.
	if (c.nZone == kLightCycleZone_None) c.fTurnSub += LTMAX(c.fSpeed - c.fMin, 0.0f) * c.fLoss;
	c.fSpeed = LTMAX(0.0f, LTMAX(c.fMin, c.fBase + c.fAdd - c.fTurnSub) + c.fZoneAdd);
	c.fCornerX = c.x;
	c.fCornerZ = c.z;
	// AILightCycle::Turn: the side of states 2 and 3 ends.
	c.mind.nSide = 0;
	c.fBlind = 0.0f;
	Segment s = { c.x, c.z, c.x, c.z };
	c.aPath.push_back(s);
}

int CLightCycleArena::RiderThink(SimCycle& r, const SimCycle& bot, const std::vector<SimCycle>& aSim, bool bSight, float fDt) const
{
	bool bDecided = false;
	const int nTurn = RiderDecide(r, bot, aSim, bSight, fDt, bDecided);
	if (nTurn == -2 || !bDecided) return nTurn;
	// Retail end of the decision (0x10006dbf): a held powerup ends a powerup ride, else the rider looks for one. A new state
	// ends the ride too (0x100072b0). The plans look only at the sight steps.
	RiderMind& m = r.mind;
	if (m.nState != kRider_Powerup || m.bHeld)
	{
		if (m.nState == kRider_Powerup) m.nState = kRider_Ride;
		m.nPath = 0;
	}
	if (!m.bHeld && m.nState != kRider_Powerup && bSight) RiderSeek(r, nTurn >= 0 ? nTurn : r.nHeading, bot, aSim);
	return nTurn;
}

void CLightCycleArena::RiderSeek(SimCycle& r, int nHeading, const SimCycle& bot, const std::vector<SimCycle>& aSim) const
{
	RiderMind& m = r.mind;
	int nBest = -1;
	float fBest = 0.0f;
	for (size_t p = 0; p < m_aRiderPowerups.size(); ++p)
	{
		if (p < m_aRiderTaken.size() && m_aRiderTaken[p]) continue;
		const float dx = m_aRiderPowerups[p].x - r.x, dz = m_aRiderPowerups[p].z - r.z, f = dx * dx + dz * dz;
		if (nBest < 0 || f < fBest)
		{
			nBest = (int)p;
			fBest = f;
		}
	}
	if (nBest < 0) return;
	const float px = m_aRiderPowerups[nBest].x, pz = m_aRiderPowerups[nBest].z;
	// The nearest powerup only, if no other rider rides to it.
	const auto Claims = [&](const RiderMind& o) { return o.nState == kRider_Powerup && fabsf(o.fGoalX - px) + fabsf(o.fGoalZ - pz) < 1.0f; };
	if (aSim.empty())
	{
		for (std::map<int, Rider>::const_iterator it = m_mapRiders.begin(); it != m_mapRiders.end(); ++it)
			if (it->first != r.nId && Claims(it->second.mind)) return;
	}
	for (size_t i = 1; i < aSim.size(); ++i)
		if (aSim[i].nId != r.nId && !aSim[i].bDead && Claims(aSim[i].mind)) return;
	const int h = nHeading & 3, nLeft = (h + 1) & 3, nRight = (h + 3) & 3;
	const LTVector vMy = HeadingDir(h), vLeft = HeadingDir(nLeft);
	if (Dot2(px - r.x, pz - r.z, vMy) <= 0.0f) return;
	const float sx = r.x + vMy.x, sz = r.z + vMy.z;
	if (!SightClear(sx, sz, px, pz, aSim)) return;
	if (m.bSight)
	{
		if (m.fViewDist < kPowerupPlayerNear) return;
		// The player rides across my path toward the side of the turn.
		const bool bLeftV = Dot2(m.fViewX - r.x, m.fViewZ - r.z, vLeft) > 0.0f;
		if (Dot2(m.fViewX - r.x, m.fViewZ - r.z, vMy) > 0.0f && ((bLeftV && bot.nHeading == nRight) || (!bLeftV && bot.nHeading == nLeft))) return;
	}
	float lx = r.x, lz = r.z;
	if (vMy.x != 0.0f) lx = px;
	else lz = pz;
	if (fabsf(px - lx) + fabsf(pz - lz) < kPowerupOnLine)
	{
		m.nPath = 1;
		m.aPath[0][0] = px;
		m.aPath[0][1] = pz;
	}
	else if (SightClear(sx, sz, lx, lz, aSim) && SightClear(lx, lz, px, pz, aSim))
	{
		m.nPath = 2;
		m.aPath[0][0] = lx;
		m.aPath[0][1] = lz;
		m.aPath[1][0] = px;
		m.aPath[1][1] = pz;
	}
	else return;
	m.fGoalX = px;
	m.fGoalZ = pz;
	m.nState = kRider_Powerup;
}

int CLightCycleArena::RiderDecide(SimCycle& r, const SimCycle& bot, const std::vector<SimCycle>& aSim, bool bSight, float fDt, bool& bDecided) const
{
	RiderMind& m = r.mind;
	const int h = r.nHeading, nLeft = (h + 1) & 3, nRight = (h + 3) & 3, nBack = (h + 2) & 3;
	const LTVector vMy = HeadingDir(h), vLeft = HeadingDir(nLeft), vBotDir = HeadingDir(bot.nHeading);
	const float fMove = r.fSpeed * kRiderThinkStep;
	// LookAtPlayer: the line from 10 units ahead of the rider to 10 units ahead of the local cycle.
	if (bSight)
	{
		const float x0 = r.x + vMy.x * 10.0f, z0 = r.z + vMy.z * 10.0f, x1 = bot.x + vBotDir.x * 10.0f, z1 = bot.z + vBotDir.z * 10.0f;
		float fBlock = 1.0f;
		m.bSight = SightClear(x0, z0, x1, z1, aSim, &fBlock);
		m.fViewX = x0 + (x1 - x0) * fBlock;
		m.fViewZ = z0 + (z1 - z0) * fBlock;
		m.fViewDist = sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0)) * fBlock;
		if (m.bSight || !m.bSeenOnce)
		{
			m.fSeenX = x1;
			m.fSeenZ = z1;
			m.bSeenOnce = true;
		}
		m.bLastSeenVisible = false;
		if (!m.bSight && (m.fSeenX - r.x) * (m.fSeenX - r.x) + (m.fSeenZ - r.z) * (m.fSeenZ - r.z) < r.fNotice * r.fNotice)
			m.bLastSeenVisible = SightClear(r.x + vMy.x, r.z + vMy.z, m.fSeenX, m.fSeenZ, aSim);
	}
	else if (m.bSight)
	{
		m.fViewX = m.fSeenX = bot.x + vBotDir.x * 10.0f;
		m.fViewZ = m.fSeenZ = bot.z + vBotDir.z * 10.0f;
		m.fViewDist = sqrtf((m.fViewX - r.x - vMy.x * 10.0f) * (m.fViewX - r.x - vMy.x * 10.0f) + (m.fViewZ - r.z - vMy.z * 10.0f) * (m.fViewZ - r.z - vMy.z * 10.0f));
	}

	// The sensors (AILightCycle::Sense): right, left, then the front from one side and, if it hits nothing, from the other
	// side. The first side alternates over all the riders: a front ray that starts in a box crashes the rider only if the
	// other front ray hits nothing.
	bool bCrash = false, bPlayerR = false, bPlayerL = false, bTrailR = false, bTrailL = false;
	const float fR = RiderRay(r.x, r.z, nRight, r.fSideSensor, aSim, bCrash, &bPlayerR, &bTrailR);
	const float fL = RiderRay(r.x, r.z, nLeft, r.fSideSensor, aSim, bCrash, &bPlayerL, &bTrailL);
	const float fFront = LTMAX(2.0f * fMove, r.fSpeed * kSimStep + 4.0f);
	bool bCrashA = false, bCrashB = false;
	const float fFA = RiderRay(r.x + vLeft.x * kRiderFrontSide, r.z + vLeft.z * kRiderFrontSide, h, fFront, aSim, bCrashA);
	const float fFB = RiderRay(r.x - vLeft.x * kRiderFrontSide, r.z - vLeft.z * kRiderFrontSide, h, fFront, aSim, bCrashB);
	const bool R = fR >= 0.0f, L = fL >= 0.0f, F = fFA >= 0.0f || fFB >= 0.0f;
	if (bCrash || ((bCrashA || bCrashB) && !F)) return -2;
	const float fReach = m_fNearDist + r.fHalfWidth - kRiderRayStart;
	r.fWallRate = (bTrailR && fR <= fReach) || (bTrailL && fL <= fReach) ? SideWallRate(r, aSim) : 0.0f;

	// The turn gate: a part of the half length since the last corner, unless the front is blocked.
	const float fGate = m_fRiderGatePart * kRiderHalfLength;
	if (!F && (r.x - r.fCornerX) * (r.x - r.fCornerX) + (r.z - r.fCornerZ) * (r.z - r.fCornerZ) < fGate * fGate) return -1;
	bDecided = true;

	const auto IsLeft = [&](float x, float z) { return Dot2(x - r.x, z - r.z, vLeft) > 0.0f; };
	const auto IsAhead = [&](float x, float z) { return Dot2(x - r.x, z - r.z, vMy) > 0.0f; };
	const auto HeadingTo = [&](float x, float z) { return HeadingOf(LTVector(x - r.x, 0.0f, z - r.z)); };
	const auto SideFree = [&](int nSide, float fDist) { bool bNo = false; return RiderRay(r.x, r.z, nSide, fDist, aSim, bNo) < 0.0f; };

	if (L && F) { m.nState = kRider_Ride; return nRight; }
	if (R && F) { m.nState = kRider_Ride; return nLeft; }
	if (F)
	{
		int nL = 0, nR = 0;
		if (m.nState == kRider_Chase)
		{
			if (m.bSight)
			{
				if (IsLeft(m.fViewX, m.fViewZ))
				{
					nL = bot.nHeading == nRight ? 5 : 10;
					if (bot.nHeading == nRight) nR += 5;
				}
				else nR = bot.nHeading == nRight ? 10 : 5;
			}
			else if (m.bLastSeenVisible && IsAhead(m.fSeenX, m.fSeenZ))
			{
				if (IsLeft(m.fSeenX, m.fSeenZ)) nL = 10;
				else nR = 10;
			}
		}
		// Retail 0x10005921: the distance from the rider point to the hit point, over the far sensor length.
		bool bNo = false;
		const float fRF = RiderRay(r.x, r.z, nRight, r.fFarSensor, aSim, bNo);
		const float fLF = RiderRay(r.x, r.z, nLeft, r.fFarSensor, aSim, bNo);
		const float fRFPart = (fRF + kRiderRayStart) / r.fFarSensor, fLFPart = (fLF + kRiderRayStart) / r.fFarSensor;
		if (fRF >= 0.0f) nL += (int)((1.0f - fRFPart * fRFPart) * 20.0f);
		if (fLF >= 0.0f) nR += (int)((1.0f - fLFPart * fLFPart) * 20.0f);
		// +10 to the side opposite the last turn if its far sensor is free.
		if (fRF < 0.0f && r.nLastSide == -1) nR += 10;
		if (fLF < 0.0f && r.nLastSide == 1) nL += 10;
		return nR > nL ? nRight : nLeft;
	}

	// The trail of the player beside the rider: state 3 (it rides on), or the chase if the player is in sight on the other side.
	if (bPlayerR && bPlayerL) { m.nState = kRider_Ride; return -1; }
	if (bPlayerR || bPlayerL)
	{
		m.nSide = bPlayerR ? 1 : -1;
		m.fSavedX = r.x;
		m.fSavedZ = r.z;
		m.nState = kRider_Alongside;
		if (m.bSight && IsLeft(m.fViewX, m.fViewZ) == bPlayerR)
		{
			m.nState = kRider_Chase;
			return bPlayerR ? nLeft : nRight;
		}
		return -1;
	}

	switch (m.nState)
	{
		case kRider_Chase:
		{
			if (m.bSight)
			{
				const float fLead = kRiderHalfLength + bot.fSpeed * kRiderThinkStep;
				const float tx = m.fViewX + vBotDir.x * fLead, tz = m.fViewZ + vBotDir.z * fLead;
				const int nDirT = HeadingTo(tx, tz);
				// The player crosses my path: if I reach the crossing first, I ride on to cut him off.
				if (IsAhead(tx, tz) && (nDirT == nRight || nDirT == nLeft) && (bot.nHeading == nRight || bot.nHeading == nLeft))
				{
					const float fDist = sqrtf((m.fViewX - r.x) * (m.fViewX - r.x) + (m.fViewZ - r.z) * (m.fViewZ - r.z));
					float t;
					if (CrossSegment(r.x, r.z, r.x + vMy.x * fDist, r.z + vMy.z * fDist, m.fViewX, m.fViewZ, m.fViewX + vBotDir.x * fDist, m.fViewZ + vBotDir.z * fDist, t))
					{
						const float fMyTime = t * fDist / LTMAX(r.fSpeed, 1.0f);
						const float cx = r.x + vMy.x * t * fDist, cz = r.z + vMy.z * t * fDist;
						const float fBotTime = sqrtf((cx - m.fViewX) * (cx - m.fViewX) + (cz - m.fViewZ) * (cz - m.fViewZ)) / LTMAX(bot.fSpeed, 1.0f);
						if (fBotTime > fMyTime) return -1;
					}
				}
				// The far side sensors with a hit nearer than fNear.
				const float fNear = 2.0f * fMove + kRiderHalfLength;
				if (nDirT == nRight && SideFree(nRight, fNear)) return nRight;
				if (nDirT == nLeft && SideFree(nLeft, fNear)) return nLeft;
				if (nDirT == nBack)
				{
					if (IsLeft(tx, tz)) return L ? -1 : nLeft;
					return R ? -1 : nRight;
				}
				return -1;
			}
			if (m.fViewDist > r.fNotice || !m.bLastSeenVisible)
			{
				m.nState = kRider_Ride;
				return -1;
			}
			// The chase of the last sighting: while it is ahead, the rider aims at its own line level with it.
			const float fNear = (m_fRiderGatePart + 1.0f) * fMove + kRiderHalfLength;
			float sx = m.fSeenX, sz = m.fSeenZ;
			if (IsAhead(sx, sz))
			{
				float lx = r.x, lz = r.z;
				if (vMy.x != 0.0f) lx = sx;
				else lz = sz;
				if (lx != sx || lz != sz)
				{
					sx = lx + vMy.x * fMove;
					sz = lz + vMy.z * fMove;
				}
			}
			const int nDirS = HeadingTo(sx, sz);
			if (nDirS == nRight && SideFree(nRight, fNear)) return nRight;
			if (nDirS == nLeft && SideFree(nLeft, fNear)) return nLeft;
			return -1;
		}

		case kRider_Powerup:
		{
			// Retail state 4 (0x10006b5a): a blocked way ends the ride; at a point, turn toward the next one.
			if (bSight)
			{
				bool bClear = m.nPath > 0;
				float x0 = r.x + vMy.x, z0 = r.z + vMy.z;
				for (int p = 0; p < m.nPath && bClear; ++p)
				{
					bClear = SightClear(x0, z0, m.aPath[p][0], m.aPath[p][1], aSim);
					x0 = m.aPath[p][0];
					z0 = m.aPath[p][1];
				}
				if (!bClear)
				{
					m.nState = kRider_Ride;
					m.nPath = 0;
					return -1;
				}
			}
			if (m.nPath <= 0)
			{
				m.nState = kRider_Ride;
				return -1;
			}
			// A plan step is longer than a retail think: the point is reached within the step. On the true state (fDt 0), the
			// rider that already turned toward the powerup is past the point of its line.
			const float fAlong = Dot2(m.aPath[0][0] - r.x, m.aPath[0][1] - r.z, vMy);
			const float fAcross = fabsf(Dot2(m.aPath[0][0] - r.x, m.aPath[0][1] - r.z, vLeft));
			bool bReached = fAcross < 2.0f * kPowerupOnLine && fAlong <= LTMAX(fMove, r.fSpeed * fDt);
			if (!bReached && fDt <= 0.0f && m.nPath == 2 && HeadingTo(m.aPath[1][0], m.aPath[1][1]) == h)
				bReached = Dot2(m.aPath[0][0] - r.x, m.aPath[0][1] - r.z, HeadingDir(h)) <= 0.0f;
			if (!bReached) return -1;
			m.aPath[0][0] = m.aPath[1][0];
			m.aPath[0][1] = m.aPath[1][1];
			if (--m.nPath <= 0)
			{
				m.nState = kRider_Ride;
				return -1;
			}
			const int nDir = HeadingTo(m.aPath[0][0], m.aPath[0][1]);
			return nDir == nLeft || nDir == nRight ? nDir : -1;
		}

		case kRider_TurnToSide:
			// The state stays 2 after the turn (retail), and the turn ends the side.
			if (m.nSide == -1) return nLeft;
			if (m.nSide == 1) return nRight;
			return -1;

		case kRider_Alongside:
		{
			if ((r.x - m.fSavedX) * (r.x - m.fSavedX) + (r.z - m.fSavedZ) * (r.z - m.fSavedZ) > kAlongLength * kAlongLength)
			{
				m.nState = kRider_TurnToSide;
				if (m.bSight)
				{
					const bool bLeftV = IsLeft(m.fViewX, m.fViewZ);
					if ((m.nSide == -1 && bLeftV) || (m.nSide == 1 && !bLeftV))
					{
						m.nSide = 0;
						m.nState = kRider_Chase;
					}
				}
			}
			return -1;
		}

		default:
		{
			if (m.bSight && m.fViewDist < r.fNotice)
			{
				m.nState = kRider_Chase;
				return -1;
			}
			// A homing turn to the player (to the point of the last sighting if the rider sees it, else to the view point) by a
			// 5 % chance each server frame (about kHomeDelay), and not twice to the same side.
			const float tx = !m.bSight && m.bLastSeenVisible ? m.fSeenX : m.fViewX, tz = !m.bSight && m.bLastSeenVisible ? m.fSeenZ : m.fViewZ;
			const int nDir = HeadingTo(tx, tz);
			const bool bHome = (nDir == nRight && !R && r.nLastSide != 1) || (nDir == nLeft && !L && r.nLastSide != -1);
			r.fBlind = bHome ? r.fBlind + fDt : 0.0f;
			if (bHome && fDt > 0.0f && r.fBlind >= kHomeDelay) return nDir;
			return -1;
		}
	}
}

float CLightCycleArena::CruiseSpeed(const SimCycle& c)
{
	return LTMAX(0.0f, LTMAX(c.fMin, c.fBase + c.fAdd) + c.fZoneAdd);
}

bool CLightCycleArena::BodyTouch(const SimCycle& bot, const SimCycle& r, float fAcrossBox)
{
	const float rx = bot.x - r.x, rz = bot.z - r.z;
	const float fAlong = fabsf(Dot2(rx, rz, HeadingDir(r.nHeading))), fAcross = fabsf(Dot2(rx, rz, HeadingDir((r.nHeading + 1) & 3)));
	const float fFast = kBodyFastTime * LTMAX(0.0f, LTMAX(bot.fSpeed, r.fSpeed) - kBodyFastSpeed);
	return fAlong < kBodyAlong + fFast && fAcross < fAcrossBox + fFast;
}

float CLightCycleArena::SideWallRate(const SimCycle& c, const std::vector<SimCycle>& aSim) const
{
	const float fReach = m_fNearDist + c.fHalfWidth;
	const float fR = CastAxis(c.x, c.z, (c.nHeading + 3) & 3, fReach, aSim, false);
	const float fL = CastAxis(c.x, c.z, (c.nHeading + 1) & 3, fReach, aSim, false);
	float fSide = fR;
	if (fL >= 0.0f && (fSide < 0.0f || fL < fSide)) fSide = fL;
	if (fSide < 0.0f) return 0.0f;
	return CLightCycleSpeed::WallRate((int)LTMAX(fSide - c.fHalfWidth, 1.0f), m_fNearDist);
}

float CLightCycleArena::ScoreEnd(const std::vector<SimCycle>& aSim, int& nPocket, bool& bSealable)
{
	nPocket = -1;
	bSealable = false;
	++m_nStamp;
	for (size_t i = 0; i < aSim.size(); ++i)
	{
		for (size_t k = 0; k < aSim[i].aPath.size(); ++k)
		{
			const Segment& s = aSim[i].aPath[k];
			const float dx = s.x1 - s.x0, dz = s.z1 - s.z0;
			const int nSteps = (int)((fabsf(dx) + fabsf(dz)) / 32.0f) + 1;
			for (int j = 0; j <= nSteps; ++j)
			{
				const int c = CellAt(s.x0 + dx * (float)j / (float)nSteps, s.z0 + dz * (float)j / (float)nSteps);
				if (c < 0 || m_aStamp[c] == m_nStamp) continue;
				m_aStamp[c] = m_nStamp;
				const int ci = c % m_nX, ck = c / m_nX;
				for (int dk = -1; dk <= 1; ++dk)
					for (int di = -1; di <= 1; ++di)
						if (ci + di >= 0 && ck + dk >= 0 && ci + di < m_nX && ck + dk < m_nZ) m_aGrownStamp[c + dk * m_nX + di] = m_nStamp;
			}
		}
	}
	// One flood from all cycles at once, a layer for each cell. A cell goes to the first cycle; a tie goes to the riders.
	const int nRider = m_nStamp * 2, nOwn = m_nStamp * 2 + 1;
	std::vector<int> aBot, aRid, aNext;
	const int nStart = CellAt(aSim[0].x, aSim[0].z);
	if (nStart < 0) return 0.0f;
	float fRiderSpeed = 0.0f;
	for (size_t i = 1; i < aSim.size(); ++i)
	{
		if (aSim[i].bDead) continue;
		const int c = CellAt(aSim[i].x, aSim[i].z);
		if (c < 0) continue;
		m_aSeen[c] = nRider;
		aRid.push_back(c);
		fRiderSpeed = LTMAX(fRiderSpeed, aSim[i].fSpeed);
	}
	m_aSeen[nStart] = nOwn;
	aBot.push_back(nStart);
	int nCount = 1;
	// A rider faster than the cycle (a speed zone, a turbo) floods up to fPart layers for each layer of the cycle, and claims
	// cells fPart times longer: it can close the space of the cycle before the cycle fills it.
	float fRiderCruise = 0.0f;
	for (size_t i = 1; i < aSim.size(); ++i) if (!aSim[i].bDead) fRiderCruise = LTMAX(fRiderCruise, CruiseSpeed(aSim[i]));
	const float fPart = LTMAX(1.0f, fRiderCruise / LTMAX(CruiseSpeed(aSim[0]), 100.0f) / kFastPart);
	const int nRiderLayers = (int)(fRiderSpeed * kRiderReach * fPart / kCell);
	float aSteps[2] = { 0.0f, 0.0f };
	int aDone[2] = { 0, 0 };
	while (!aBot.empty() && nCount < kSpaceCap)
	{
		for (int nSide = 0; nSide < 2; ++nSide)
		{
			std::vector<int>& aFront = nSide == 0 ? aRid : aBot;
			if (nSide == 0 && aDone[0] >= nRiderLayers) aRid.clear();
			for (aSteps[nSide] += nSide == 0 ? fPart : 1.0f; (float)(aDone[nSide] + 1) <= aSteps[nSide] && !aFront.empty(); ++aDone[nSide])
			{
				if (nSide == 0 && aDone[0] >= nRiderLayers) { aRid.clear(); break; }
				aNext.clear();
				for (size_t q = 0; q < aFront.size(); ++q)
				{
					const int c = aFront[q];
					for (int h = 0; h < 4; ++h)
					{
						if (!IsOpen(c, h)) continue;
						const int n = Neighbor(c, h);
						if (n < 0 || m_aCell[n] != 1 || m_aBlocked[n] || m_aStamp[n] == m_nStamp) continue;
						if (m_aSeen[n] == nRider || m_aSeen[n] == nOwn) continue;
						m_aSeen[n] = nSide == 0 ? nRider : nOwn;
						aNext.push_back(n);
						if (nSide == 1) ++nCount;
					}
				}
				aFront.swap(aNext);
			}
		}
	}
	const float fSpace = (float)LTMIN(nCount, kSpaceCap);
	nPocket = PocketCells(nStart, kSimSteps * kSimStep, nCount, bSealable);
	const float fEnd = nPocket < 0 ? fSpace : (bSealable ? LTMIN(fSpace, (float)nPocket) : fSpace - kPocketOpenCost);
	const int nFine = FinePocket(aSim);
	if (nFine < 0) return fEnd;
	const float fFine = (float)nFine * kRouteCell * kRouteCell / (kCell * kCell);
	if (fFine < fEnd) ++m_nFineLower;
	return LTMIN(fEnd, fFine);
}

int CLightCycleArena::FinePocket(const std::vector<SimCycle>& aSim)
{
	const int W = 2 * kFineHalf + 1;
	if (m_aFineBlock.size() != (size_t)(W * W)) return -1;
	if (m_aFineSeen.size() != m_aFineBlock.size() || m_nFineStamp > 0x3fffffff)
	{
		m_aFineSeen.assign(m_aFineBlock.size(), 0);
		m_nFineStamp = 0;
	}
	m_nFineStamp += 2;
	const int nPath = m_nFineStamp, nSeen = m_nFineStamp + 1;
	const auto CellOf = [&](float x, float z)
	{
		const int i = (int)floorf((x - m_fOX) / kRouteCell) - m_nFineI0, k = (int)floorf((z - m_fOZ) / kRouteCell) - m_nFineK0;
		return i >= 0 && k >= 0 && i < W && k < W ? k * W + i : -1;
	};
	for (size_t i = 0; i < aSim.size(); ++i)
	{
		for (size_t p = 0; p < aSim[i].aPath.size(); ++p)
		{
			const Segment& s = aSim[i].aPath[p];
			const float dx = s.x1 - s.x0, dz = s.z1 - s.z0;
			const int nSteps = (int)((fabsf(dx) + fabsf(dz)) / (kRouteCell * 0.25f)) + 1;
			for (int j = 0; j <= nSteps; ++j)
			{
				const int c = CellOf(s.x0 + dx * (float)j / (float)nSteps, s.z0 + dz * (float)j / (float)nSteps);
				if (c >= 0) m_aFineSeen[c] = nPath;
			}
		}
	}
	const int nStart = CellOf(aSim[0].x, aSim[0].z);
	if (nStart < 0) return -1;
	const int nCap = (int)(kFineTime * LTMAX(aSim[0].fSpeed, 500.0f) * kCell / (kRouteCell * kRouteCell));
	std::vector<int>& aQueue = m_aFineQueue;
	aQueue.clear();
	aQueue.push_back(nStart);
	m_aFineSeen[nStart] = nSeen;
	for (size_t q = 0; q < aQueue.size(); ++q)
	{
		const int c = aQueue[q], i = c % W, k = c / W;
		if (i == 0 || k == 0 || i == W - 1 || k == W - 1)
		{
			++m_aFineEnd[0];
			return -1;
		}
		const int aNext[4] = { c + 1, c - 1, c + W, c - W };
		for (int h = 0; h < 4; ++h)
		{
			const int n = aNext[h];
			if (m_aFineBlock[n] || m_aFineSeen[n] == nPath || m_aFineSeen[n] == nSeen) continue;
			m_aFineSeen[n] = nSeen;
			aQueue.push_back(n);
			if ((int)aQueue.size() >= nCap)
			{
				++m_aFineEnd[1];
				return -1;
			}
		}
	}
	++m_aFineEnd[2];
	return (int)aQueue.size();
}

bool CLightCycleArena::SimulatePlan(std::vector<SimCycle>& aSim, int nMove, int nTurnStep, int nSecondMove, const float aFront[3], PlanResult& plan,
	PredictSet& pred)
{
	SimCycle& bot = aSim[0];
	int nTurns = 0;
	float fNear = 0.0f;
	float fDeath = -1.0f;
	plan.fKillValue = 0.0f;
	plan.nKillRider = -1;
	plan.fKillTime = -1.0f;
	plan.nKillCause = kKill_None;
	plan.nKillEscapes = 0;
	plan.bKillBlind = false;
	plan.nPowerup = -1;
	plan.fMinRider = 1.0e9f;
	plan.bShieldSpent = false;
	// The cycle cannot turn again before the turn gap: a second turn comes at its step or after the gap.
	const int nMinStep = MinSecondStep(nMove);
	if (nTurnStep >= 0 && nTurnStep != kHugTurn && nTurnStep < nMinStep) nTurnStep = nMinStep;
	plan.fTurnTime = nTurnStep >= 0 && nTurnStep < kSimSteps && nSecondMove != 0 ? (float)nTurnStep * kSimStep : -1.0f;
	plan.fAddValue = 0.0f;
	plan.fSpace = plan.fChase = plan.fEdge = plan.fOpen = 0.0f;
	bool aTaken[16];
	const int nPowerups = LTMIN((int)m_aSimPowerups.size(), 16);
	for (int p = 0; p < nPowerups; ++p) aTaken[p] = false;
	pred.n[0] = pred.n[1] = pred.n[2] = 0;
	pred.nDead = 0;
	m_aRiderTaken.assign(m_aRiderPowerups.size(), 0);
	m_nPlanPocket = -1;
	m_bPlanSealable = false;
	bool aBeside[16];
	for (size_t i = 1; i < aSim.size() && i < 16; ++i) aBeside[i] = !aSim[i].bDead && BodyTouch(bot, aSim[i], kBodyAcross);
	const float fLeg1Limit = aFront[nMove] - 8.0f;
	const float fHorizon = kSimSteps * kSimStep;
	float fLeg1 = 0.0f;
	bool bLeg1 = true;

	if (nMove != 0)
	{
		TurnCycle(bot, nMove == 1 ? bot.nHeading + 1 : bot.nHeading + 3);
		++nTurns;
	}
	for (int nStep = 0; nStep < kSimSteps && fDeath < 0.0f; ++nStep)
	{
		const float fNow = (float)(nStep + 1) * kSimStep;
		if (m_simMissile.bOn) MoveMissile(aSim, fNow);
		if (nTurnStep == kHugTurn && nSecondMove != 0 && plan.fTurnTime < 0.0f && nStep >= nMinStep)
		{
			// The hug turn: at kHugDist before the trail of another cycle ahead, so the cycle rides along it near.
			const float fStep = bot.fSpeed * kSimStep;
			const float fAhead = CastAxis(bot.x, bot.z, bot.nHeading, fStep + kHugDist, aSim, false, true);
			if (fAhead >= 0.0f && fAhead - kHugDist <= fStep)
			{
				const float fGo = LTMAX(fAhead - kHugDist, 0.0f);
				const LTVector d = HeadingDir(bot.nHeading);
				bot.x += d.x * fGo;
				bot.z += d.z * fGo;
				bot.aPath.back().x1 = bot.x;
				bot.aPath.back().z1 = bot.z;
				plan.fTurnTime = ((float)nStep + fGo / LTMAX(fStep, 1.0f)) * kSimStep;
				TurnCycle(bot, nSecondMove == 1 ? bot.nHeading + 1 : bot.nHeading + 3);
				++nTurns;
				bLeg1 = false;
			}
		}
		if (nStep == nTurnStep && nSecondMove != 0)
		{
			TurnCycle(bot, nSecondMove == 1 ? bot.nHeading + 1 : bot.nHeading + 3);
			++nTurns;
			bLeg1 = false;
		}
		// The riders think on the state at the start of the step (AILightCycle::Update and Decide).
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			SimCycle& r = aSim[i];
			if (r.bDead || r.bOffGrid) continue;
			const int nNew = RiderThink(r, bot, aSim, nStep > 0 && nStep % kSightSteps == 0, kSimStep);
			if (nNew == -2)
			{
				r.bDead = true;
				r.fKillTime = fNow;
				r.nKillCause = kKill_Box;
			}
			else if (nNew >= 0) TurnCycle(r, nNew);
		}
		bot.fWallRate = SideWallRate(bot, aSim);
		// All cycles move.
		for (size_t i = 0; i < aSim.size(); ++i)
		{
			SimCycle& c = aSim[i];
			if (c.bDead) continue;
			const float fStep = c.fSpeed * kSimStep;
			// A rider crashes only on a trail: the grid closes some gaps of the world that a rider rides through, and the
			// front sensor of the rider sees the grid edges and turns it before them.
			bool bBotTrail = false;
			float fHit = c.bOffGrid ? -1.0f : CastAxis(c.x, c.z, c.nHeading, fStep, aSim, i == 0 && !bLeg1, false, &bBotTrail);
			if (i != 0 && fHit >= 0.0f && bBotTrail && !c.bShield) c.nEscapes = FreeSides(c, aSim);
			if (i == 0 && bLeg1 && fLeg1 + fStep > fLeg1Limit)
			{
				const float f = LTMAX(fLeg1Limit - fLeg1, 0.0f);
				if (fHit < 0.0f || f < fHit) fHit = f;
			}
			if (i == 0 && c.bShield && fHit >= 0.0f)
			{
				// The shield takes one hit of a rider trail (not a world wall): the cycle rides through. A plan does not
				// spend it on the own trail: that closes a loop. The body test comes after the trail hit, without the
				// shield: a rider body near the hit crashes the cycle.
				const float fTrail = CastAxis(c.x, c.z, c.nHeading, fStep + 10.0f, aSim, false, true);
				bool bBodyNear = false;
				for (size_t j = 1; j < aSim.size() && !bBodyNear; ++j)
					bBodyNear = !aSim[j].bDead && fabsf(aSim[j].x - c.x) + fabsf(aSim[j].z - c.z) < kShieldBodyGap;
				if (fTrail >= 0.0f && fTrail <= fHit + 10.0f && !bBodyNear)
				{
					c.bShield = false;
					plan.bShieldSpent = true;
					bLeg1 = false;
					fHit = -1.0f;
				}
			}
			const LTVector d = HeadingDir(c.nHeading);
			const float fGo = fHit >= 0.0f ? fHit : fStep;
			c.x += d.x * fGo;
			c.z += d.z * fGo;
			c.aPath.back().x1 = c.x;
			c.aPath.back().z1 = c.z;
			if (i == 0 && bLeg1) fLeg1 += fGo;
			// CLightCycleSpeed::Update.
			const float fRate = c.fWallRate;
			c.bNear = fRate > 0.0f;
			c.fAdd = fRate > 0.0f ? LTMIN(c.fAddMax, c.fAdd + fRate * c.fWallUp * kSimStep) : LTMAX(0.0f, c.fAdd - c.fAddDown * kSimStep);
			const float fRecover = c.bAccel ? c.fRecover + fRate * c.fWallUp : (fRate > 0.0f ? fRate * c.fWallUp : c.fRecover);
			c.fTurnSub = LTMAX(0.0f, c.fTurnSub - fRecover * kSimStep);
			const float fNormal = LTMAX(c.fMin, c.fBase + c.fAdd - c.fTurnSub);
			if (m_nZoneCells > 0)
			{
				c.nZone = i == 0 ? ZoneAt(c.x, c.z) : RiderZone(c.x, c.z, c.nHeading);
				if (c.nZone == kLightCycleZone_Speed) c.fZoneAdd = ApproachRate(c.fZoneAdd, m_fZoneMax - fNormal, m_fZoneAccel, m_fZoneAccel, kSimStep);
				else if (c.nZone == kLightCycleZone_Slow) c.fZoneAdd = ApproachRate(c.fZoneAdd, m_fSlowMin - fNormal, m_fSlowDecel, m_fSlowDecel, kSimStep);
				else c.fZoneAdd = ApproachRate(c.fZoneAdd, 0.0f, c.fZoneUp, c.fZoneDown, kSimStep);
			}
			c.fSpeed = LTMAX(0.0f, fNormal + c.fZoneAdd);
			if (fHit < 0.0f) continue;
			if (i != 0 && c.bShield)
			{
				// The shield takes one trail hit and cuts the trail.
				c.bShield = false;
				if (bBotTrail) bot.bSensed = false;
				continue;
			}
			c.bDead = true;
			c.fKillTime = fNow;
			c.nKillCause = bBotTrail ? kKill_BotTrail : kKill_OtherTrail;
			c.bKillBlind = !bot.bSensed;
			if (i == 0) fDeath = fNow;
		}
		if (fDeath >= 0.0f) break;
		// The bodies: the model takes each touch of the local cycle as its crash. Between riders, the rider whose nose
		// is in the box of the other crashes (the server: the mover crashes).
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			SimCycle& r = aSim[i];
			if (r.bDead) continue;
			const float rx = bot.x - r.x, rz = bot.z - r.z;
			const LTVector vAlong = HeadingDir(r.nHeading);
			if (BodyTouch(bot, r, i < 16 && aBeside[i] && fNow <= kBesideTime ? kBodyBeside : kBodyAcross))
			{
				// A shield crashes the other cycle (the server rule); a rider with a shield too: the local cycle crashes.
				if (bot.bShield && !r.bShield)
				{
					r.bDead = true;
					r.fKillTime = fNow;
					r.nKillCause = kKill_BotBody;
					r.bKillBlind = !bot.bSensed;
					continue;
				}
				fDeath = fNow;
			}
			const float fDist = sqrtf(rx * rx + rz * rz);
			plan.fMinRider = LTMIN(plan.fMinRider, fDist);
			if (fDist < kNearDist) fNear += (kNearDist - fDist) / kNearDist;
			for (size_t j = 1; j < aSim.size(); ++j)
			{
				const SimCycle& o = aSim[j];
				if (j == i || o.bDead || r.bOffGrid) continue;
				const float nx = r.x + vAlong.x * kRiderHalfLength - o.x, nz = r.z + vAlong.z * kRiderHalfLength - o.z;
				if (fabsf(nx) + fabsf(nz) > kRiderBodyAlong) continue;
				const LTVector vO = HeadingDir(o.nHeading);
				if (fabsf(Dot2(nx, nz, vO)) < kRiderHalfLength && fabsf(Dot2(nx, nz, HeadingDir((o.nHeading + 1) & 3))) < kRiderBodyAcross * 0.5f)
				{
					r.bDead = true;
					r.fKillTime = fNow;
					r.nKillCause = kKill_RiderBody;
					break;
				}
			}
		}
		// The powerups of the riders: a rider that takes one holds it.
		for (size_t p = 0; p < m_aRiderTaken.size(); ++p)
		{
			if (m_aRiderTaken[p]) continue;
			for (size_t i = 0; i < aSim.size(); ++i)
			{
				SimCycle& c = aSim[i];
				const float fReach = i == 0 ? kPickReach : kRiderPickReach;
				if (c.bDead || fabsf(c.x - m_aRiderPowerups[p].x) >= fReach || fabsf(c.z - m_aRiderPowerups[p].z) >= fReach) continue;
				m_aRiderTaken[p] = 1;
				if (i != 0) c.mind.bHeld = true;
				break;
			}
		}
		// The powerups: the first cycle whose box reaches one takes it.
		for (int p = 0; p < nPowerups && fDeath < 0.0f; ++p)
		{
			if (aTaken[p]) continue;
			const SimPowerup& pu = m_aSimPowerups[p];
			for (size_t i = 0; i < aSim.size(); ++i)
			{
				const SimCycle& c = aSim[i];
				const float fReach = i == 0 ? kPickReach : kRiderPickReach;
				if (c.bDead || fabsf(c.x - pu.x) >= fReach || fabsf(c.z - pu.z) >= fReach) continue;
				aTaken[p] = true;
				if (i == 0 && plan.nPowerup < 0) plan.nPowerup = p;
				break;
			}
		}
		for (int t = 0; t < 3; ++t)
		{
			if (nStep + 1 != kPredictSteps[t]) continue;
			for (size_t i = 0; i < aSim.size() && pred.n[t] < 8; ++i)
			{
				const SimCycle& c = aSim[(i + 1) % aSim.size()];
				float* p = pred.a[t][pred.n[t]++];
				p[0] = (float)c.nId;
				p[1] = c.x;
				p[2] = c.z;
				p[3] = c.fSpeed;
				p[4] = (float)c.nHeading;
				p[5] = c.bDead ? 1.0f : 0.0f;
			}
		}
	}
	pred.nDead = 0;
	for (size_t i = 1; i < aSim.size() && pred.nDead < 8; ++i)
	{
		if (!aSim[i].bDead) continue;
		float* p = pred.aDead[pred.nDead++];
		p[0] = (float)aSim[i].nId;
		p[1] = (float)aSim[i].nKillCause;
		p[2] = aSim[i].fKillTime;
	}
	plan.fDeath = fDeath;
	if (fDeath >= 0.0f)
	{
		plan.fScore = kDeathScore + fDeath * 1000.0f;
		return false;
	}
	const float fRunCost = PlanRunCost(nMove, nTurnStep, nSecondMove);
	const int nSide1 = nMove == 0 ? 0 : (nMove == 1 ? -1 : 1);
	const int nFirstSide = nSide1 != 0 ? nSide1 : (nTurnStep >= 0 && nSecondMove != 0 ? (nSecondMove == 1 ? -1 : 1) : 0);
	// The kills. A plan with a run cost gets none: a predicted kill does not pay for a circle.
	if (fRunCost <= 0.0f)
	{
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			const SimCycle& r = aSim[i];
			if (!r.bDead || r.fKillTime < 0.0f || !BotKill(r.nKillCause)) continue;
			plan.fKillValue += (kKillValue + kKillEarly * (1.0f - r.fKillTime / fHorizon)) * KillSureness(r.nKillCause, r.bKillBlind) * m_fKillScale;
			if (plan.nKillRider < 0 || r.fKillTime < plan.fKillTime)
			{
				plan.nKillRider = r.nId;
				plan.fKillTime = r.fKillTime;
				plan.nKillCause = r.nKillCause;
				plan.nKillEscapes = r.nEscapes;
				plan.bKillBlind = r.bKillBlind;
			}
		}
	}
	float fEdge = 0.0f;
	const int nEnd = CellAt(bot.x, bot.z);
	if (nEnd >= 0 && m_aEdgeDist.size() == m_aCell.size() && m_aEdgeDist[nEnd] <= kEdgeCells) fEdge = kEdgeCost;
	if (nEnd >= 0 && m_aEdgeDist.size() == m_aCell.size() && m_aEdgeDist[nEnd] <= kPinCells)
	{
		for (size_t i = 1; i < aSim.size(); ++i)
		{
			const SimCycle& r = aSim[i];
			if (r.bDead || CruiseSpeed(r) < kFastPart * CruiseSpeed(bot)) continue;
			if ((r.x - bot.x) * (r.x - bot.x) + (r.z - bot.z) * (r.z - bot.z) > kPinRange * kPinRange) continue;
			fEdge = kPinCost;
			break;
		}
	}
	// The trail add at the end: speed for the next seconds. Not along the own trail, and not with a run cost: that is a circle.
	if (fRunCost <= 0.0f && bot.fAdd > 0.0f)
	{
		const float fReach = m_fNearDist + bot.fHalfWidth;
		const float fR = CastAxis(bot.x, bot.z, (bot.nHeading + 3) & 3, fReach, aSim, false, true);
		const float fL = CastAxis(bot.x, bot.z, (bot.nHeading + 1) & 3, fReach, aSim, false, true);
		if (fR >= 0.0f || fL >= 0.0f) plan.fAddValue = kAddValue * bot.fAdd;
	}
	// The way to the riders: an attack needs a rider in the horizon, and a rider that does not see the cycle does not come.
	// A rider faster than the cycle at the end of the plan (a speed zone, a turbo) wins each race to a cell, and a chase of it
	// ends in a box: the points fall with the speed of the rider over the speed of the cycle (ChaseWeight).
	float fChase = 0.0f;
	for (size_t i = 1; i < aSim.size(); ++i)
	{
		const SimCycle& r = aSim[i];
		if (r.bDead || r.bOffGrid) continue;
		const float fDist = sqrtf((r.x - bot.x) * (r.x - bot.x) + (r.z - bot.z) * (r.z - bot.z));
		fChase = LTMAX(fChase, kChaseValue * ChaseWeight(CruiseSpeed(r) / LTMAX(CruiseSpeed(bot), 100.0f)) * LTMAX(1.0f - fDist / kChaseRange, 0.0f));
	}
	const float fPowerup = plan.nPowerup >= 0 ? m_aSimPowerups[plan.nPowerup].fValue : 0.0f;
	plan.fSpace = ScoreEnd(aSim, m_nPlanPocket, m_bPlanSealable);
	plan.fChase = fChase;
	plan.fEdge = fEdge;
	const float fOpenNear = OpenPart(bot.x, bot.z, kOpenNear), fOpenFar = OpenPart(bot.x, bot.z, kOpenFar);
	plan.fOpen = 0.5f * (fOpenNear + fOpenFar);
	plan.fScore = plan.fSpace + plan.fKillValue + fPowerup + plan.fAddValue + fChase - (plan.bShieldSpent ? kShieldSpend : 0.0f)
		+ kOpenNearValue * fOpenNear + kOpenFarValue * fOpenFar + kOpenWideValue * OpenPart(bot.x, bot.z, kOpenWide, true)
		- kTurnCost * (float)nTurns - kNearCost * fNear
		- LTMIN(fRunCost, kRunCostMax) - fEdge + (nFirstSide != 0 && m_nRunDir != 0 && nFirstSide != m_nRunDir ? kOtherSideBonus : 0.0f);
	return true;
}

float CLightCycleArena::PlanRunCost(int nMove, int nTurnStep, int nSecondMove) const
{
	float fRunCost = 0.0f;
	const int nSide1 = nMove == 0 ? 0 : (nMove == 1 ? -1 : 1);
	const int nRun1 = nSide1 != 0 && nSide1 == m_nRunDir ? m_nRunLen : 0;
	if (nRun1 >= kRunTurns) fRunCost += kRunCost * (float)(nRun1 - kRunTurns + 1);
	if (nTurnStep >= 0 && nSecondMove != 0)
	{
		const int nSide2 = nSecondMove == 1 ? -1 : 1;
		const int nRun2 = nSide2 == nSide1 ? (nRun1 + 1) : (nSide1 == 0 && nSide2 == m_nRunDir ? m_nRunLen : 0);
		if (nRun2 >= kRunTurns) fRunCost += kRunCost * (float)(nRun2 - kRunTurns + 1);
	}
	return fRunCost;
}

void CLightCycleArena::RasterTrails(float fX, float fZ, int nHalf, std::vector<unsigned char>& aBlock, int& nI0, int& nK0) const
{
	const int nPerCell = (int)(kCell / kRouteCell);
	const int W = 2 * nHalf + 1;
	nI0 = (int)floorf((fX - m_fOX) / kRouteCell) - nHalf;
	nK0 = (int)floorf((fZ - m_fOZ) / kRouteCell) - nHalf;
	aBlock.assign((size_t)(W * W), 1);
	for (int k = 0; k < W; ++k)
	{
		const int gk = nK0 + k;
		if (gk < 0 || gk >= m_nZ * nPerCell) continue;
		for (int i = 0; i < W; ++i)
		{
			const int gi = nI0 + i;
			if (gi < 0 || gi >= m_nX * nPerCell) continue;
			const int c = (gk / nPerCell) * m_nX + gi / nPerCell;
			if (m_aCell[c] != 1) continue;
			// A world wall between two grid cells closes the row of small cells at that side.
			const int di = gi % nPerCell, dk = gk % nPerCell;
			const bool bWall = (di == nPerCell - 1 && !IsOpen(c, 0)) || (di == 0 && !IsOpen(c, 2)) || (dk == nPerCell - 1 && !IsOpen(c, 1)) || (dk == 0 && !IsOpen(c, 3));
			if (!bWall) aBlock[k * W + i] = 0;
		}
	}
	const float fX0 = m_fOX + (float)nI0 * kRouteCell, fZ0 = m_fOZ + (float)nK0 * kRouteCell;
	const float fX1 = fX0 + (float)W * kRouteCell, fZ1 = fZ0 + (float)W * kRouteCell;
	for (size_t s = 0; s < m_aSegments.size(); ++s)
	{
		const Segment& seg = m_aSegments[s];
		if (LTMAX(seg.x0, seg.x1) < fX0 || LTMIN(seg.x0, seg.x1) > fX1 || LTMAX(seg.z0, seg.z1) < fZ0 || LTMIN(seg.z0, seg.z1) > fZ1) continue;
		const float dx = seg.x1 - seg.x0, dz = seg.z1 - seg.z0;
		const int nSteps = (int)((fabsf(dx) + fabsf(dz)) / (kRouteCell * 0.25f)) + 1;
		for (int j = 0; j <= nSteps; ++j)
		{
			const int i = (int)floorf((seg.x0 + dx * (float)j / (float)nSteps - m_fOX) / kRouteCell) - nI0;
			const int k = (int)floorf((seg.z0 + dz * (float)j / (float)nSteps - m_fOZ) / kRouteCell) - nK0;
			if (i >= 0 && k >= 0 && i < W && k < W) aBlock[k * W + i] = 1;
		}
	}
}

void CLightCycleArena::RouteOut(const std::vector<SimCycle>& aStart, const float aFront[3], RouteResult& route)
{
	const std::chrono::steady_clock::time_point tStart = std::chrono::steady_clock::now();
	const SimCycle& bot = aStart[0];
	const float fSpeed = LTMAX(bot.fSpeed, 500.0f);
	const int W = 2 * kRouteHalf + 1;
	m_nRouteW = W;
	RasterTrails(bot.x, bot.z, kRouteHalf, m_aRouteBlock, m_nRouteI0, m_nRouteK0);
	m_nRouteG = LTMAX(1, (int)ceilf(fSpeed * m_fTurnGap / kRouteCell));
	const auto CloseAt = [&](float x, float z)
	{
		const int i = (int)floorf((x - m_fOX) / kRouteCell) - m_nRouteI0, k = (int)floorf((z - m_fOZ) / kRouteCell) - m_nRouteK0;
		if (i >= 0 && k >= 0 && i < W && k < W) m_aRouteBlock[k * W + i] = 1;
	};
	// The riders: the head, and the road ahead for kRouteRiderTime, one cell wide to each side.
	for (size_t r = 1; r < aStart.size(); ++r)
	{
		const SimCycle& c = aStart[r];
		if (c.bDead) continue;
		const LTVector d = HeadingDir(c.nHeading), side = HeadingDir((c.nHeading + 1) & 3);
		const float fRoad = LTMAX(c.fSpeed, 800.0f) * kRouteRiderTime;
		for (float f = -kRouteCell; f <= fRoad; f += kRouteCell * 0.5f)
			for (int w = -1; w <= 1; ++w) CloseAt(c.x + d.x * f + side.x * kRouteCell * (float)w, c.z + d.z * f + side.z * kRouteCell * (float)w);
	}
	// Room: the regions of clear cells with kRouteRoomTime of ride (a lane of kCell), or at the edge of the window.
	const int nRoomCells = (int)(kRouteRoomTime * fSpeed * kCell / (kRouteCell * kRouteCell));
	m_aRouteRoom.assign((size_t)(W * W), 0);
	m_aRouteLabel.assign((size_t)(W * W), 0);
	const auto Clear = [&](int i, int k)
	{
		for (int dk = -1; dk <= 1; ++dk)
			for (int di = -1; di <= 1; ++di)
			{
				const int ni = i + di, nk = k + dk;
				if (ni >= 0 && nk >= 0 && ni < W && nk < W && m_aRouteBlock[nk * W + ni]) return false;
			}
		return true;
	};
	for (int c = 0; c < W * W; ++c) m_aRouteLabel[c] = m_aRouteBlock[c] || !Clear(c % W, c / W) ? -1 : 0;
	std::vector<int>& aQueue = m_aRouteNodes;
	int nLabel = 0;
	for (int c0 = 0; c0 < W * W; ++c0)
	{
		if (m_aRouteLabel[c0] != 0) continue;
		++nLabel;
		aQueue.clear();
		aQueue.push_back(c0);
		m_aRouteLabel[c0] = nLabel;
		bool bEdge = false;
		for (size_t q = 0; q < aQueue.size(); ++q)
		{
			const int c = aQueue[q], i = c % W, k = c / W;
			bEdge = bEdge || i == 0 || k == 0 || i == W - 1 || k == W - 1;
			const int aN[4] = { i + 1 < W ? c + 1 : -1, i > 0 ? c - 1 : -1, k + 1 < W ? c + W : -1, k > 0 ? c - W : -1 };
			for (int n = 0; n < 4; ++n)
			{
				if (aN[n] < 0 || m_aRouteLabel[aN[n]] != 0) continue;
				m_aRouteLabel[aN[n]] = nLabel;
				aQueue.push_back(aN[n]);
			}
		}
		if (bEdge || (int)aQueue.size() >= nRoomCells)
			for (size_t q = 0; q < aQueue.size(); ++q) m_aRouteRoom[aQueue[q]] = 1;
	}
	// The turn gap now, in cells: a turn now needs the gap, or a front closer than the gap.
	const float fSince = m_fTurnWait > 0.0f ? LTMAX(m_fTurnGap - m_fTurnWait, 0.0f) : m_fTurnGap;
	const int nGapNow = m_fTurnWait > 0.0f ? LTMIN(m_nRouteG - 1, (int)(fSince * fSpeed / kRouteCell)) : m_nRouteG;
	const bool bTurnNow = nGapNow >= m_nRouteG || aFront[0] < fSpeed * m_fTurnGap;
	const int nAhead = LTMAX(1, (int)ceilf(fSpeed * kRouteRunUp / kRouteCell));
	const int nSlack = LTMAX(nAhead, (int)ceilf(fSpeed * kRouteSlack / kRouteCell));
	route.bDone = true;
	route.bInRoom = false;
	route.nMove = -1;
	route.nStates = 0;
	for (int m = 0; m < 3; ++m)
	{
		route.aCost[m] = -2;
		if (aFront[m] < 16.0f || (m != 0 && !bTurnNow)) continue;
		const int h = m == 0 ? bot.nHeading : (m == 1 ? (bot.nHeading + 1) & 3 : (bot.nHeading + 3) & 3);
		int nStates = 0;
		route.aCost[m] = RouteFlood(m, h, nGapNow, nAhead, nStates);
		route.nStates += nStates;
		if (route.aCost[m] < 0) continue;
		// The cheapest route wins; on a tie the straight move, then a turn to the other side than the last turn.
		const bool bOther = m != 0 && (m == 1 ? -1 : 1) != m_nRunDir;
		if (route.nMove < 0 || route.aCost[m] < route.aCost[route.nMove] || (route.aCost[m] == route.aCost[route.nMove] && route.nMove != 0 && bOther))
			route.nMove = m;
	}
	route.bInRoom = route.aCost[0] >= 0 && route.aCost[0] <= nSlack;
	route.fMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tStart).count();
}

int CLightCycleArena::RouteFlood(int nMove, int nHeading, int nGap, int nAhead, int& nStates)
{
	static const int s_aDI[4] = { 1, 0, -1, 0 };
	static const int s_aDK[4] = { 0, 1, 0, -1 };
	const int W = m_nRouteW, G = LTMIN(m_nRouteG, 250);
	const int nPerCell = (int)(kCell / kRouteCell);
	nStates = 0;
	m_aRouteBest.assign((size_t)(W * W * 4), 0);
	// A step from cell (i, k) along h: the next cell is free, and the walls of the grid between two cells are open.
	const auto Step = [&](int i, int k, int h, int& ni, int& nk)
	{
		ni = i + s_aDI[h];
		nk = k + s_aDK[h];
		if (ni < 0 || nk < 0 || ni >= W || nk >= W || m_aRouteBlock[nk * W + ni]) return false;
		const int gi = m_nRouteI0 + i, gk = m_nRouteK0 + k;
		const int c = (gk / nPerCell) * m_nX + gi / nPerCell, n = ((m_nRouteK0 + nk) / nPerCell) * m_nX + (m_nRouteI0 + ni) / nPerCell;
		return c == n || IsOpen(c, h);
	};
	// The cells of the run-up (the cycle rides on to the next decision) and the start cell get the own trail: a route
	// must not come back through them. They are open again at the end.
	std::vector<int> aClosed;
	int i = kRouteHalf, k = kRouteHalf, g = nGap;
	aClosed.push_back(k * W + i);
	const int nSteps = nMove == 0 ? nAhead : 1;
	for (int s = 0; s < nSteps; ++s)
	{
		int ni, nk;
		if (!Step(i, k, nHeading, ni, nk)) return -1;
		i = ni;
		k = nk;
		g = nMove == 0 ? LTMIN(G, g + 1) : 1;
		if (s + 1 < nSteps) aClosed.push_back(k * W + i);
	}
	for (size_t j = 0; j < aClosed.size(); ++j) if (!m_aRouteBlock[aClosed[j]]) m_aRouteBlock[aClosed[j]] = 2;
	// A node: (cell * 4 + heading) * 256 + gap, and the cost. Buckets of the cost modulo 4 (a step costs 1 or 3).
	std::vector<int>& aNode = m_aRouteNodes;
	aNode.clear();
	for (int b = 0; b < 4; ++b) m_aRouteBucket[b].clear();
	const auto Push = [&](int pi, int pk, int ph, int pg, int nCost)
	{
		unsigned char& best = m_aRouteBest[(size_t)((pk * W + pi) * 4 + ph)];
		if (best >= pg + 1) return;
		best = (unsigned char)(pg + 1);
		m_aRouteBucket[nCost & 3].push_back((int)aNode.size() / 2);
		aNode.push_back(((pk * W + pi) * 4 + ph) * 256 + pg);
		aNode.push_back(nCost);
	};
	Push(i, k, nHeading, g, nSteps);
	int nGoal = -1, nCost = nSteps, nEmpty = 0;
	size_t aNext[4] = { 0, 0, 0, 0 };
	while (nGoal < 0 && nStates < kRouteStates && nEmpty < 4)
	{
		std::vector<int>& bucket = m_aRouteBucket[nCost & 3];
		if (aNext[nCost & 3] >= bucket.size())
		{
			bucket.clear();
			aNext[nCost & 3] = 0;
			++nCost;
			++nEmpty;
			continue;
		}
		nEmpty = 0;
		const int nNode = bucket[aNext[nCost & 3]++];
		if (aNode[nNode * 2 + 1] != nCost) continue;
		++nStates;
		const int e = aNode[nNode * 2];
		const int cg = e & 255, ch = (e >> 8) & 3, cc = e >> 10;
		const int ci = cc % W, ck = cc / W;
		// The goal needs the turn gap done. Before that, the cycle can be forced on into a trail.
		if (m_aRouteRoom[cc] && cg >= G)
		{
			nGoal = nNode;
			break;
		}
		for (int t = 0; t < 3; ++t)
		{
			const int nh = t == 0 ? ch : (t == 1 ? (ch + 1) & 3 : (ch + 3) & 3);
			if (nh != ch && cg < G) continue;
			int ni, nk;
			if (!Step(ci, ck, nh, ni, nk)) continue;
			Push(ni, nk, nh, nh != ch ? 1 : LTMIN(G, cg + 1), nCost + (m_aRouteLabel[nk * W + ni] > 0 ? 1 : 3));
		}
	}
	for (size_t j = 0; j < aClosed.size(); ++j) if (m_aRouteBlock[aClosed[j]] == 2) m_aRouteBlock[aClosed[j]] = 0;
	return nGoal < 0 ? -1 : aNode[nGoal * 2 + 1];
}

void CLightCycleArena::RideOut(const std::vector<SimCycle>& aStart, const float aFront[3], RideResult& ride)
{
	const std::chrono::steady_clock::time_point tStart = std::chrono::steady_clock::now();
	const int W = 2 * kFineHalf + 1;
	ride.bDone = false;
	ride.nMove = -1;
	ride.aSec[0] = ride.aSec[1] = ride.aSec[2] = -1.0f;
	ride.fMs = 0.0f;
	if (m_aFineBlock.size() != (size_t)(W * W)) return;
	if (m_aRideBlock.size() != m_aFineBlock.size()) BuildRideBlock(aStart);
	const SimCycle& bot = aStart[0];
	const float fSpeed = LTMAX(bot.fSpeed, 500.0f);
	const int G = LTMAX(1, (int)ceilf(fSpeed * m_fTurnGap / kRouteCell));
	const float fSince = m_fTurnWait > 0.0f ? LTMAX(m_fTurnGap - m_fTurnWait, 0.0f) : m_fTurnGap;
	const int nGapNow = m_fTurnWait > 0.0f ? LTMIN(G - 1, (int)(fSince * fSpeed / kRouteCell)) : G;
	const int nMax = LTMAX(2, (int)(kRideTime * fSpeed / kRouteCell));
	const int c0 = kFineHalf * W + kFineHalf;
	for (int m = 0; m < 3; ++m)
	{
		if (aFront[m] < 16.0f) continue;
		const int h = m == 0 ? bot.nHeading : (m == 1 ? (bot.nHeading + 1) & 3 : (bot.nHeading + 3) & 3);
		const int i = kFineHalf + s_aRideDI[h], k = kFineHalf + s_aRideDK[h];
		int nBest = 0;
		if (!m_aRideBlock[k * W + i])
		{
			for (int p = 0; p < 3; ++p)
			{
				++m_nRideStamp;
				m_aRideMine[c0] = m_nRideStamp;
				m_aRideMine[k * W + i] = m_nRideStamp;
				nBest = LTMAX(nBest, 1 + RideSteps(i, k, h, m == 0 ? LTMIN(G, nGapNow + 1) : 1, G, nMax - 1, p));
				if (nBest >= nMax) break;
			}
		}
		ride.aSec[m] = (float)nBest * kRouteCell / fSpeed;
		// The longest ride wins; on a tie the straight move.
		if (ride.nMove < 0 || ride.aSec[m] > ride.aSec[ride.nMove] + 0.01f) ride.nMove = m;
	}
	ride.bDone = true;
	ride.fMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tStart).count();
}

void CLightCycleArena::BuildRideBlock(const std::vector<SimCycle>& aStart)
{
	const int W = 2 * kFineHalf + 1;
	m_aRideBlock = m_aFineBlock;
	if (m_aRideMine.size() != m_aFineBlock.size() || m_nRideStamp > 0x3fffffff || m_nRideSeenStamp > 0x3fffffff)
	{
		m_aRideMine.assign(m_aFineBlock.size(), 0);
		m_aRideSeen.assign(m_aFineBlock.size(), 0);
		m_nRideStamp = m_nRideSeenStamp = 0;
	}
	const auto CloseAt = [&](float x, float z)
	{
		const int i = (int)floorf((x - m_fOX) / kRouteCell) - m_nFineI0, k = (int)floorf((z - m_fOZ) / kRouteCell) - m_nFineK0;
		if (i >= 0 && k >= 0 && i < W && k < W) m_aRideBlock[k * W + i] = 1;
	};
	for (size_t r = 1; r < aStart.size(); ++r)
	{
		const SimCycle& c = aStart[r];
		if (c.bDead) continue;
		const LTVector d = HeadingDir(c.nHeading), side = HeadingDir((c.nHeading + 1) & 3);
		const float fRoad = LTMAX(c.fSpeed, 800.0f) * kRouteRiderTime;
		for (float f = -kRouteCell; f <= fRoad; f += kRouteCell * 0.5f)
			for (int w = -1; w <= 1; ++w) CloseAt(c.x + d.x * f + side.x * kRouteCell * (float)w, c.z + d.z * f + side.z * kRouteCell * (float)w);
	}
}

float CLightCycleArena::PlanRide(const std::vector<SimCycle>& aSim, float fSince)
{
	const int W = 2 * kFineHalf + 1;
	if (m_aRideBlock.size() != (size_t)(W * W) || m_aRideMine.size() != m_aRideBlock.size()) return -1.0f;
	const SimCycle& bot = aSim[0];
	const float fSpeed = LTMAX(bot.fSpeed, 500.0f);
	const int i = (int)floorf((bot.x - m_fOX) / kRouteCell) - m_nFineI0, k = (int)floorf((bot.z - m_fOZ) / kRouteCell) - m_nFineK0;
	if (i <= 0 || k <= 0 || i >= W - 1 || k >= W - 1) return kRideTime;
	const int G = LTMAX(1, (int)ceilf(fSpeed * m_fTurnGap / kRouteCell));
	const int nGap = LTMIN(G, (int)(fSince * fSpeed / kRouteCell));
	const int nMax = LTMAX(2, (int)(kRideTime * fSpeed / kRouteCell));
	int nBest = 0;
	for (int p = 0; p < 3 && nBest < nMax; ++p)
	{
		const int nStamp = ++m_nRideStamp;
		for (size_t c = 0; c < aSim.size(); ++c)
		{
			for (size_t s = 0; s < aSim[c].aPath.size(); ++s)
			{
				const Segment& g = aSim[c].aPath[s];
				const float dx = g.x1 - g.x0, dz = g.z1 - g.z0;
				const int nSteps = (int)((fabsf(dx) + fabsf(dz)) / (kRouteCell * 0.5f)) + 1;
				for (int j = 0; j <= nSteps; ++j)
				{
					const int ci = (int)floorf((g.x0 + dx * (float)j / (float)nSteps - m_fOX) / kRouteCell) - m_nFineI0;
					const int ck = (int)floorf((g.z0 + dz * (float)j / (float)nSteps - m_fOZ) / kRouteCell) - m_nFineK0;
					if (ci >= 0 && ck >= 0 && ci < W && ck < W) m_aRideMine[ck * W + ci] = nStamp;
				}
			}
		}
		m_aRideMine[k * W + i] = nStamp;
		nBest = LTMAX(nBest, RideSteps(i, k, bot.nHeading, nGap, G, nMax, p));
	}
	return (float)nBest * kRouteCell / fSpeed;
}

float CLightCycleArena::OpenPart(float fX, float fZ, int nHalf, bool bClipped) const
{
	const int W = 2 * kFineHalf + 1;
	if (m_aFineSum.size() != (size_t)((W + 1) * (W + 1))) return 1.0f;
	const int i = (int)floorf((fX - m_fOX) / kRouteCell) - m_nFineI0, k = (int)floorf((fZ - m_fOZ) / kRouteCell) - m_nFineK0;
	const int i0 = LTMAX(i - nHalf, 0), k0 = LTMAX(k - nHalf, 0), i1 = LTMIN(i + nHalf + 1, W), k1 = LTMIN(k + nHalf + 1, W);
	if (i1 <= i0 || k1 <= k0) return 0.0f;
	const int nAll = bClipped ? (i1 - i0) * (k1 - k0) : (2 * nHalf + 1) * (2 * nHalf + 1);
	const int nClosed = m_aFineSum[k1 * (W + 1) + i1] - m_aFineSum[k0 * (W + 1) + i1] - m_aFineSum[k1 * (W + 1) + i0] + m_aFineSum[k0 * (W + 1) + i0];
	const int nFree = (i1 - i0) * (k1 - k0) - nClosed;
	return (float)nFree / (float)nAll;
}

int CLightCycleArena::RideSteps(int i, int k, int nHeading, int nGap, int nGapFull, int nMax, int nPolicy)
{
	const int W = 2 * kFineHalf + 1;
	const int nStamp = m_nRideStamp;
	const auto Free = [&](int ci, int ck)
	{
		return ci >= 0 && ck >= 0 && ci < W && ck < W && !m_aRideBlock[ck * W + ci] && m_aRideMine[ck * W + ci] != nStamp;
	};
	int h = nHeading, g = nGap;
	for (int n = 1; n <= nMax; ++n)
	{
		// The window edge: open space.
		if (i <= 0 || k <= 0 || i >= W - 1 || k >= W - 1) return nMax;
		const int hL = (h + 1) & 3, hR = (h + 3) & 3;
		const bool bOn = Free(i + s_aRideDI[h], k + s_aRideDK[h]);
		const bool bTurn = g >= nGapFull;
		const bool bL = bTurn && Free(i + s_aRideDI[hL], k + s_aRideDK[hL]);
		const bool bR = bTurn && Free(i + s_aRideDI[hR], k + s_aRideDK[hR]);
		if (!bOn && !bL && !bR) return n - 1;
		int nh = bOn ? h : (bL ? hL : hR);
		if ((int)bOn + (int)bL + (int)bR > 1)
		{
			const bool bAhead2 = bOn && Free(i + 2 * s_aRideDI[h], k + 2 * s_aRideDK[h]);
			if (nPolicy == 0)
			{
				// To the most free cells: tested when the road ahead ends and each turn gap; else straight on.
				if (!bAhead2 || n % nGapFull == 0)
				{
					int nMost = -1;
					const int aH[3] = { h, hL, hR };
					const bool aOk[3] = { bOn, bL, bR };
					for (int t = 0; t < 3; ++t)
					{
						if (!aOk[t]) continue;
						const int f = RideFlood(i + s_aRideDI[aH[t]], k + s_aRideDK[aH[t]], nMax - n + 2);
						if (f > nMost)
						{
							nMost = f;
							nh = aH[t];
						}
					}
				}
			}
			else
			{
				// A wall on side hS: the front closes, turn to the other side; the wall ends, turn to hS.
				const int hS = nPolicy == 1 ? hL : hR, hO = nPolicy == 1 ? hR : hL;
				const bool bS = nPolicy == 1 ? bL : bR, bO = nPolicy == 1 ? bR : bL;
				if (!bAhead2) nh = bO ? hO : (bS ? hS : h);
				else if (bS && !Free(i + s_aRideDI[hS] - s_aRideDI[h], k + s_aRideDK[hS] - s_aRideDK[h])
					&& Free(i + 2 * s_aRideDI[hS], k + 2 * s_aRideDK[hS])) nh = hS;
				else nh = h;
			}
		}
		g = nh == h ? LTMIN(g + 1, nGapFull) : 1;
		h = nh;
		i += s_aRideDI[h];
		k += s_aRideDK[h];
		m_aRideMine[k * W + i] = nStamp;
	}
	return nMax;
}

int CLightCycleArena::RideFlood(int i, int k, int nCap)
{
	const int W = 2 * kFineHalf + 1;
	const int nStamp = m_nRideStamp, nSeen = ++m_nRideSeenStamp;
	std::vector<int>& aQueue = m_aRideQueue;
	aQueue.clear();
	aQueue.push_back(k * W + i);
	m_aRideSeen[k * W + i] = nSeen;
	for (size_t q = 0; q < aQueue.size() && (int)aQueue.size() < nCap; ++q)
	{
		const int c = aQueue[q], ci = c % W, ck = c / W;
		if (ci == 0 || ck == 0 || ci == W - 1 || ck == W - 1) return nCap;
		const int aN[4] = { c + 1, c - 1, c + W, c - W };
		for (int d = 0; d < 4; ++d)
		{
			const int n = aN[d];
			if (m_aRideBlock[n] || m_aRideMine[n] == nStamp || m_aRideSeen[n] == nSeen) continue;
			m_aRideSeen[n] = nSeen;
			aQueue.push_back(n);
		}
	}
	return LTMIN((int)aQueue.size(), nCap);
}

void CLightCycleArena::Search(std::vector<SimCycle>& aStart, const float aFront[3], bool bTurnOk, float fNow, SearchResult& result)
{
	const std::chrono::steady_clock::time_point tStart = std::chrono::steady_clock::now();
	RasterTrails(aStart[0].x, aStart[0].z, kFineHalf, m_aFineBlock, m_nFineI0, m_nFineK0);
	{
		const int W = 2 * kFineHalf + 1;
		m_aFineSum.resize((size_t)((W + 1) * (W + 1)));
		std::fill(m_aFineSum.begin(), m_aFineSum.begin() + W + 1, 0);
		if (m_aFineBlock.size() != (size_t)(W * W)) m_aFineSum.clear();
		else
		{
			for (int k = 0; k < W; ++k)
			{
				int nRow = 0;
				m_aFineSum[(k + 1) * (W + 1)] = 0;
				for (int i = 0; i < W; ++i)
				{
					nRow += m_aFineBlock[k * W + i] ? 1 : 0;
					m_aFineSum[(k + 1) * (W + 1) + i + 1] = m_aFineSum[k * (W + 1) + i + 1] + nRow;
				}
			}
		}
		m_aRideBlock.clear();
	}
	m_nFineLower = m_aFineEnd[0] = m_aFineEnd[1] = m_aFineEnd[2] = 0;
	result.bDone = true;
	result.nBoxNow = 0;
	for (size_t i = 1; i < aStart.size() && result.nBoxNow < 8; ++i)
		if (!aStart[i].bOffGrid && SensorCrash(aStart[i], aStart)) result.aBoxNow[result.nBoxNow++] = aStart[i].nId;
	result.nPlans = 0;
	result.nMove = 0;
	result.nTurnStep = -1;
	result.nSecondMove = 0;
	result.pred.n[0] = result.pred.n[1] = result.pred.n[2] = 0;
	result.nPocket = -1;
	result.bSealable = false;
	result.fKillValue = 0.0f;
	result.fKillChance = 0.0f;
	result.nKillRider = -1;
	result.fKillTime = -1.0f;
	result.nKillCause = kKill_None;
	result.nKillEscapes = 0;
	result.bKillBlind = false;
	result.nVariants = 0;
	result.bCommit = false;
	result.fTurnAt = -1.0f;
	result.nPowerup = -1;
	result.bShieldSpent = false;
	result.bTurbo = false;
	result.szTurboWhy = "";
	result.bHug = false;
	result.bRoute = false;
	result.bRide = false;
	result.fPlanRideMs = 0.0f;
	result.nRideCut = 0;
	result.nRawMove = -1;
	result.nBackPlans = 0;
	result.bMargin = false;
	for (int m = 0; m < 3; ++m)
	{
		result.aPlanRide[m] = -1.0f;
		for (int t = 0; t < 4; ++t) result.aTerms[m][t] = 0.0f;
	}
	result.bMissile = false;
	result.nMissileHeading = -1;
	result.szMissileWhy = "";

	struct Candidate
	{
		int		nMove, nTurnStep, nSecond;
		bool	bCommit;
		int		nKillRuns;	// the runs of the variant check that kill (-1: not checked)
		PlanResult	plan;
		int		nPocket;
		bool	bSealable;
		PredictSet	pred;
	};
	std::vector<Candidate> aCand;
	aCand.reserve(48);
	std::vector<SimCycle> aSim;
	// A plan again without its adjustments (commit bonus, variant mean, emergency rule): the base of a powerup test.
	const auto RawPlan = [&](const Candidate& c)
	{
		Candidate t = c;
		aSim = aStart;
		SimulatePlan(aSim, t.nMove, t.nTurnStep, t.nSecond, aFront, t.plan, t.pred);
		return t.plan;
	};
	for (int m = 0; m < 3; ++m)
	{
		result.aScore[m] = -1.0e9f;
		result.aDeath[m] = -1.0f;
		if (aFront[m] < 16.0f) continue;
		const int nTurnPlans = (int)(sizeof(kTurnSteps) / sizeof(kTurnSteps[0]));
		const int nMinStep = MinSecondStep(m);
		for (int k = -1; k < nTurnPlans; ++k)
		{
			// The steps before the turn gap give one plan at the first step that the gap allows.
			if (k >= 0 && k + 1 < nTurnPlans && kTurnSteps[k + 1] <= nMinStep) continue;
			for (int nSecond = (k < 0 ? 0 : 1); nSecond <= (k < 0 ? 0 : 2); ++nSecond)
			{
				Candidate cand;
				cand.nMove = m;
				cand.nTurnStep = k < 0 ? -1 : LTMAX(kTurnSteps[k], nMinStep);
				cand.nSecond = nSecond;
				cand.bCommit = false;
				cand.nKillRuns = -1;
				aCand.push_back(cand);
			}
		}
	}
	// Hug plans: a trail of another cycle ahead in the horizon.
	const bool bHugAhead = aFront[0] >= 16.0f
		&& CastAxis(aStart[0].x, aStart[0].z, aStart[0].nHeading, aStart[0].fSpeed * (float)kSimSteps * kSimStep, aStart, false, true) > kHugDist + 8.0f;
	for (int nSecond = 1; nSecond <= 2 && bHugAhead; ++nSecond)
	{
		if (m_commit.bOn && m_commit.bHug && m_commit.nSecondMove == nSecond) continue;
		Candidate cand;
		cand.nMove = 0;
		cand.nTurnStep = kHugTurn;
		cand.nSecond = nSecond;
		cand.bCommit = false;
		cand.nKillRuns = -1;
		aCand.push_back(cand);
	}
	// The rest of the last committed plan (a kill, a hug or a near second turn): ride on, then its second turn.
	if (m_commit.bOn && m_commit.bHug && bHugAhead)
	{
		Candidate cand;
		cand.nMove = 0;
		cand.nTurnStep = kHugTurn;
		cand.nSecond = m_commit.nSecondMove;
		cand.bCommit = true;
		cand.nKillRuns = -1;
		aCand.push_back(cand);
	}
	else if (m_commit.bOn && !m_commit.bHug && aFront[0] >= 16.0f)
	{
		const int nStep = (int)((m_commit.fTurnTime - fNow) / kSimStep + 0.5f);
		if (nStep >= 1 && nStep < kSimSteps)
		{
			Candidate cand;
			cand.nMove = 0;
			cand.nTurnStep = nStep;
			cand.nSecond = m_commit.nSecondMove;
			cand.bCommit = true;
			cand.nKillRuns = -1;
			aCand.push_back(cand);
		}
	}
	for (size_t i = 0; i < aCand.size(); ++i)
	{
		Candidate& cand = aCand[i];
		aSim = aStart;
		SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, cand.plan, cand.pred);
		cand.nPocket = m_nPlanPocket;
		cand.bSealable = m_bPlanSealable;
		if (cand.bCommit && cand.plan.nKillRider >= 0) cand.plan.fScore += kCommitBonus;
		++result.nPlans;
	}
	// The plans with a kill: again with the riders faster and slower. The kill counts for the part of the runs that
	// kill; a crash of the local cycle in any run is the crash of the plan.
	for (int v = 0; v < kVariantPlans; ++v)
	{
		int nBest = -1;
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			const PlanResult& p = aCand[i].plan;
			if (aCand[i].nKillRuns >= 0 || p.fKillValue <= 0.0f || p.fDeath >= 0.0f) continue;
			if (nBest < 0 || p.fScore > aCand[nBest].plan.fScore) nBest = (int)i;
		}
		if (nBest < 0) break;
		Candidate& cand = aCand[nBest];
		float fKill = cand.plan.fKillValue, fWorst = cand.plan.fScore;
		int nKillRuns = 1;
		for (int s = -1; s <= 1; s += 2)
		{
			aSim = aStart;
			for (size_t i = 1; i < aSim.size(); ++i)
			{
				aSim[i].fSpeed *= 1.0f + kVariantSpeed * (float)s;
				aSim[i].fAddMax *= 1.0f + kVariantSpeed * (float)s;
				aSim[i].fBase *= 1.0f + kVariantSpeed * (float)s;
				aSim[i].fZoneAdd *= 1.0f + kVariantSpeed * (float)s;
			}
			PlanResult p;
			PredictSet pred;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, p, pred);
			++result.nPlans;
			if (p.fDeath >= 0.0f) fWorst = LTMIN(fWorst, p.fScore);
			fKill += p.fKillValue;
			if (p.fKillValue > 0.0f) ++nKillRuns;
		}
		// The second turn kLateSteps later: a frame can come after the turn time. The kill does not count here.
		if (cand.nTurnStep >= 0 && cand.nTurnStep + kLateSteps < kSimSteps)
		{
			aSim = aStart;
			PlanResult p;
			PredictSet pred;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep + kLateSteps, cand.nSecond, aFront, p, pred);
			++result.nPlans;
			if (p.fDeath >= 0.0f) fWorst = LTMIN(fWorst, p.fScore);
		}
		++result.nVariants;
		const float fMean = fKill / 3.0f;
		cand.plan.fScore = fWorst <= kDeathScore + 1.0e4f ? fWorst : cand.plan.fScore - cand.plan.fKillValue + fMean;
		cand.plan.fDeath = fWorst <= kDeathScore + 1.0e4f ? (fWorst - kDeathScore) / 1000.0f : -1.0f;
		cand.plan.fKillValue = fMean;
		cand.nKillRuns = nKillRuns;
	}
	// The turn rules (kBackCost, kTurnMargin) come after the ride cut.
	std::vector<float> aRule(aCand.size(), 0.0f);
	const auto RuleFree = [&](const Candidate& cand)
	{
		return cand.plan.fDeath >= 0.0f || cand.plan.nKillRider >= 0 || cand.plan.nPowerup >= 0;
	};
	const auto ApplyRules = [&]()
	{
		const int nLastSide = m_aTurns.empty() ? 0 : m_aTurns.back().nDir;
		const float fSinceTurn = m_aTurns.empty() ? kNever : fNow - m_aTurns.back().fTime;
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			const Candidate& cand = aCand[i];
			if (RuleFree(cand)) continue;
			const int nSide1 = cand.nMove == 0 ? 0 : (cand.nMove == 1 ? -1 : 1);
			const bool bSecond = cand.nTurnStep >= 0 && cand.nTurnStep != kHugTurn && cand.nSecond != 0;
			const int nSide2 = bSecond ? (cand.nSecond == 1 ? -1 : 1) : 0;
			const float fSecond = bSecond ? (float)cand.nTurnStep * kSimStep : kNever;
			const bool bBack = (nSide1 != 0 && nSide1 == -nLastSide && fSinceTurn < kNoBackTime)
				|| (nSide1 != 0 && nSide2 == -nSide1 && fSecond < kNoBackTime)
				|| (nSide1 == 0 && nSide2 != 0 && nSide2 == -nLastSide && fSinceTurn + fSecond < kNoBackTime);
			if (!bBack) continue;
			aRule[i] += kBackCost;
			++result.nBackPlans;
		}
		int nStraight = -1;
		for (size_t i = 0; i < aCand.size(); ++i)
			if (aCand[i].nMove == 0 && aCand[i].plan.fDeath < 0.0f && (nStraight < 0 || aCand[i].plan.fScore - aRule[i] > aCand[nStraight].plan.fScore - aRule[nStraight])) nStraight = (int)i;
		if (nStraight < 0) return;
		const Candidate& on = aCand[nStraight];
		const bool bTurnsSoon = on.nTurnStep >= 0 && on.nTurnStep != kHugTurn && on.nSecond != 0 && (float)on.nTurnStep * kSimStep <= kNoBackTime;
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			const Candidate& cand = aCand[i];
			if (cand.nMove == 0 || RuleFree(cand)) continue;
			if (bTurnsSoon && on.nSecond == cand.nMove) continue;
			aRule[i] += kTurnMargin;
			result.bMargin = true;
		}
	};
	// Each plan crashes: a turn costs speed, and a new turn each decision turns the cycle in circles. A turn now must
	// crash kEmergencyKeep later than the straight move, and a turn that continues a run of turns kEmergencyRun later.
	// The run cost counts here too, as crash time: without it the cycle turns to one side again and again (an inward spiral).
	// Then, out of room, each move other than the first move of the route out (RouteOut) loses kRouteMiss.
	bool bAllCrash = true;
	for (size_t i = 0; i < aCand.size() && bAllCrash; ++i) bAllCrash = aCand[i].plan.fScore <= kDeathScore + 1.0e4f;
	if (!bAllCrash)
	{
		const std::chrono::steady_clock::time_point tRide = std::chrono::steady_clock::now();
		BuildRideBlock(aStart);
		int aBest[3] = { -1, -1, -1 };
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			const int m = aCand[i].nMove;
			if (aCand[i].plan.fDeath < 0.0f && (aBest[m] < 0 || aCand[i].plan.fScore > aCand[aBest[m]].plan.fScore)) aBest[m] = (int)i;
		}
		const auto RideOf = [&](int m)
		{
			const Candidate& cand = aCand[aBest[m]];
			RawPlan(cand);
			const float fHorizon = (float)kSimSteps * kSimStep;
			const float fSince = cand.nTurnStep >= 0 && cand.nTurnStep != kHugTurn && cand.nSecond != 0 ? fHorizon - (float)cand.nTurnStep * kSimStep : fHorizon;
			result.aPlanRide[m] = PlanRide(aSim, fSince);
		};
		// The move of the best plan first: if it rides long enough, a cut of another move changes nothing.
		int nTop = -1;
		for (int m = 0; m < 3; ++m) if (aBest[m] >= 0 && (nTop < 0 || aCand[aBest[m]].plan.fScore > aCand[aBest[nTop]].plan.fScore)) nTop = m;
		float fLongest = -1.0f;
		if (nTop >= 0)
		{
			RideOf(nTop);
			fLongest = result.aPlanRide[nTop];
			if (fLongest < kRideTime - kRideShort)
			{
				for (int m = 0; m < 3; ++m)
				{
					if (m == nTop || aBest[m] < 0) continue;
					RideOf(m);
					fLongest = LTMAX(fLongest, result.aPlanRide[m]);
				}
			}
		}
		const auto CutRides = [&]()
		{
			for (int m = 0; m < 3; ++m)
			{
				if ((result.nRideCut & (1 << m)) || result.aPlanRide[m] < 0.0f || result.aPlanRide[m] > fLongest - kRideShort) continue;
				result.nRideCut |= 1 << m;
				const float fCut = kRideCutCost * (kRideTime - result.aPlanRide[m]) / kRideTime;
				for (size_t i = 0; i < aCand.size(); ++i) if (aCand[i].nMove == m) aCand[i].plan.fScore -= fCut;
			}
		};
		CutRides();
		ApplyRules();
		// A turn that escapes a closing region pays no turn rule: if the rules change the move, the 10 s ride of each move
		// decides, and the plans of a move that the ride does not cut, while it cuts another move, keep their score.
		const auto TopMove = [&](bool bRules)
		{
			int nTop = -1;
			for (size_t i = 0; i < aCand.size(); ++i)
				if (nTop < 0 || aCand[i].plan.fScore - (bRules ? aRule[i] : 0.0f) > aCand[nTop].plan.fScore - (bRules ? aRule[nTop] : 0.0f)) nTop = (int)i;
			return nTop < 0 ? -1 : aCand[nTop].nMove;
		};
		const int nRawTop = TopMove(false);
		if (nRawTop >= 0 && nRawTop != TopMove(true))
		{
			for (int m = 0; m < 3; ++m)
			{
				if (aBest[m] < 0 || result.aPlanRide[m] >= 0.0f) continue;
				RideOf(m);
				fLongest = LTMAX(fLongest, result.aPlanRide[m]);
			}
			CutRides();
			if (result.nRideCut != 0)
				for (size_t i = 0; i < aCand.size(); ++i)
					if (aRule[i] > 0.0f && !(result.nRideCut & (1 << aCand[i].nMove))) aRule[i] = 0.0f;
		}
		for (size_t i = 0; i < aCand.size(); ++i) aCand[i].plan.fScore -= aRule[i];
		result.fPlanRideMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tRide).count();
	}
	m_route.bDone = false;
	m_ride.bDone = false;
	bool aRoute[3] = { false, false, false }, aRide[3] = { false, false, false };
	if (bAllCrash)
	{
		float aDeath[3] = { -1.0f, -1.0f, -1.0f };
		for (size_t i = 0; i < aCand.size(); ++i)
		{
			Candidate& cand = aCand[i];
			aDeath[cand.nMove] = LTMAX(aDeath[cand.nMove], cand.plan.fDeath);
			if (cand.nMove == 0) cand.plan.fScore += kEmergencyKeep * 1000.0f;
			else if ((cand.nMove == 1 ? -1 : 1) == m_nRunDir && m_nRunLen >= 1) cand.plan.fScore -= kEmergencyRun * 1000.0f;
			cand.plan.fScore -= LTMIN(PlanRunCost(cand.nMove, cand.nTurnStep, cand.nSecond), kRunCostMax);
		}
		RouteOut(aStart, aFront, m_route);
		const int nRoute = m_route.nMove;
		if (!m_route.bInRoom && nRoute >= 0 && aDeath[nRoute] >= kRouteMinDeath)
		{
			aRoute[nRoute] = true;
			for (size_t i = 0; i < aCand.size(); ++i) if (aCand[i].nMove != nRoute) aCand[i].plan.fScore -= kRouteMiss;
		}
		else
		{
			RideOut(aStart, aFront, m_ride);
			int nNow = -1;
			for (size_t i = 0; i < aCand.size(); ++i) if (nNow < 0 || aCand[i].plan.fScore > aCand[nNow].plan.fScore) nNow = (int)i;
			const int nRide = m_ride.nMove;
			if (m_ride.bDone && nNow >= 0 && nRide >= 0 && nRide != aCand[nNow].nMove && m_ride.aSec[nRide] >= m_ride.aSec[aCand[nNow].nMove] + kRideMargin)
			{
				aRide[nRide] = true;
				for (size_t i = 0; i < aCand.size(); ++i) if (aCand[i].nMove != nRide) aCand[i].plan.fScore -= kRouteMiss;
			}
		}
	}
	float fBest = -1.0e9f, fRawBest = -1.0e9f;
	int nBest = -1;
	for (size_t i = 0; i < aCand.size(); ++i)
	{
		const Candidate& cand = aCand[i];
		const int m = cand.nMove;
		if (cand.plan.fScore + aRule[i] > fRawBest)
		{
			fRawBest = cand.plan.fScore + aRule[i];
			result.nRawMove = m;
		}
		if (cand.plan.fScore > result.aScore[m])
		{
			result.aScore[m] = cand.plan.fScore;
			result.aDeath[m] = cand.plan.fDeath;
			result.aTerms[m][0] = cand.plan.fSpace;
			result.aTerms[m][1] = cand.plan.fChase;
			result.aTerms[m][2] = cand.plan.fEdge;
			result.aTerms[m][3] = cand.plan.fOpen;
		}
		if (cand.plan.fScore > fBest)
		{
			fBest = cand.plan.fScore;
			nBest = (int)i;
		}
	}
	// A held turbo: the plans near a rider (or, if each plan crashes, the best ones) again with the turbo now.
	if (m_bHoldTurbo && nBest >= 0)
	{
		const bool bAllCrash = aCand[nBest].plan.fScore <= kDeathScore + 1.0e4f;
		std::vector<int> aPick;
		for (int k = 0; k < kTurboPlans; ++k)
		{
			int nPick = -1;
			for (size_t i = 0; i < aCand.size(); ++i)
			{
				if (std::find(aPick.begin(), aPick.end(), (int)i) != aPick.end()) continue;
				if (!bAllCrash && aCand[i].plan.fMinRider > 2000.0f) continue;
				if (nPick < 0 || aCand[i].plan.fScore > aCand[nPick].plan.fScore) nPick = (int)i;
			}
			if (nPick < 0) break;
			aPick.push_back(nPick);
		}
		int nTurbo = -1;
		Candidate turbo;
		for (size_t k = 0; k < aPick.size(); ++k)
		{
			Candidate cand = aCand[aPick[k]];
			const PlanResult raw = RawPlan(cand);
			aSim = aStart;
			aSim[0].fBase = m_fTurboMax;
			aSim[0].fRecover = m_fTurboAccel;
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, cand.plan, cand.pred);
			cand.nPocket = m_nPlanPocket;
			cand.bSealable = m_bPlanSealable;
			cand.nKillRuns = -1;
			++result.nPlans;
			if (cand.plan.fDeath >= 0.0f) continue;
			const bool bGain = bAllCrash ? raw.fDeath >= 0.0f : cand.plan.nKillRider >= 0 && cand.plan.fScore > raw.fScore + kTurboGain;
			if (bGain && (nTurbo < 0 || cand.plan.fScore > turbo.plan.fScore))
			{
				nTurbo = aPick[k];
				turbo = cand;
			}
		}
		if (nTurbo >= 0)
		{
			result.bTurbo = true;
			result.szTurboWhy = bAllCrash ? "escape: each plan crashes without the turbo, one lives with it" : "a kill with the turbo";
			aCand.push_back(turbo);
			nBest = (int)aCand.size() - 1;
		}
	}
	// A held missile: the best plans again with the missile fired along their first heading.
	if (m_bHoldMissile && nBest >= 0 && !result.bTurbo)
	{
		const bool bAllCrash = aCand[nBest].plan.fScore <= kDeathScore + 1.0e4f;
		std::vector<int> aPick;
		for (int k = 0; k < kMissilePlans; ++k)
		{
			int nPick = -1;
			for (size_t i = 0; i < aCand.size(); ++i)
			{
				if (std::find(aPick.begin(), aPick.end(), (int)i) != aPick.end()) continue;
				if (nPick < 0 || aCand[i].plan.fScore > aCand[nPick].plan.fScore) nPick = (int)i;
			}
			if (nPick < 0) break;
			aPick.push_back(nPick);
		}
		int nShot = -1;
		Candidate shot;
		for (size_t k = 0; k < aPick.size(); ++k)
		{
			Candidate cand = aCand[aPick[k]];
			const PlanResult raw = RawPlan(cand);
			aSim = aStart;
			m_simMissile.bOn = true;
			m_simMissile.nVictim = -1;
			m_simMissile.x = aStart[0].x;
			m_simMissile.z = aStart[0].z;
			const int nShotHeading = cand.nMove == 0 ? aStart[0].nHeading : (cand.nMove == 1 ? aStart[0].nHeading + 1 : aStart[0].nHeading + 3) & 3;
			m_simMissile.nHeading = nShotHeading;
			m_aCuts.clear();
			SimulatePlan(aSim, cand.nMove, cand.nTurnStep, cand.nSecond, aFront, cand.plan, cand.pred);
			const bool bCut = !m_aCuts.empty();
			m_simMissile.bOn = false;
			m_aCuts.clear();
			cand.nPocket = m_nPlanPocket;
			cand.bSealable = m_bPlanSealable;
			cand.nKillRuns = -1;
			++result.nPlans;
			if (cand.plan.fDeath >= 0.0f) continue;
			// The shot must do the gain: the same plan without the missile crashes, or the missile hits the rider.
			const bool bGain = bAllCrash ? raw.fDeath >= 0.0f && bCut : m_simMissile.nVictim >= 0 && cand.plan.fScore > raw.fScore + kMissileGain;
			if (bGain && (nShot < 0 || cand.plan.fScore > shot.plan.fScore))
			{
				nShot = aPick[k];
				shot = cand;
				result.nMissileHeading = nShotHeading;
			}
		}
		if (nShot >= 0)
		{
			result.bMissile = true;
			result.szMissileWhy = bAllCrash ? "escape: each plan crashes, the missile cuts a way through the trails ahead" : "a kill with the missile";
			aCand.push_back(shot);
			nBest = (int)aCand.size() - 1;
		}
	}
	if (nBest >= 0)
	{
		const Candidate& cand = aCand[nBest];
		result.nMove = cand.nMove;
		result.nPowerup = cand.plan.nPowerup;
		result.bShieldSpent = cand.plan.bShieldSpent;
		result.nTurnStep = cand.nTurnStep;
		result.nSecondMove = cand.nSecond;
		result.nPocket = cand.nPocket;
		result.bSealable = cand.bSealable;
		result.bCommit = cand.bCommit;
		result.fTurnAt = cand.plan.fTurnTime >= 0.0f ? fNow + cand.plan.fTurnTime : -1.0f;
		result.bHug = cand.nTurnStep == kHugTurn && cand.plan.fTurnTime >= 0.0f;
		result.bRoute = aRoute[cand.nMove];
		result.bRide = aRide[cand.nMove];
		result.nKillRider = cand.plan.nKillRider;
		result.fKillTime = cand.plan.fKillTime;
		result.nKillCause = cand.plan.nKillCause;
		result.nKillEscapes = cand.plan.nKillEscapes;
		result.bKillBlind = cand.plan.bKillBlind;
		result.fKillValue = cand.plan.fKillValue;
		result.fKillChance = cand.nKillRuns >= 0 ? (float)cand.nKillRuns / 3.0f : (cand.plan.fKillValue > 0.0f ? 1.0f : 0.0f);
		result.pred = cand.pred;
	}
	// A turn soon after the last one waits while the straight move lives.
	if (!bTurnOk && result.nMove != 0 && result.aDeath[0] < 0.0f && result.aScore[0] > -1.0e8f) result.nMove = 0;
	result.fMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tStart).count();
}
