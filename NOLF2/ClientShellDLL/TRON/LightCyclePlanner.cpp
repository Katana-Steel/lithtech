#include "LightCyclePlanner.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include <queue>
#include <unordered_map>

namespace
{
	const int kDX[4] = { 1, 0, -1, 0 };
	const int kDZ[4] = { 0, 1, 0, -1 };

	// A wall of the own trail must be gone this much before the cycle passes it: the tail moves in steps.
	const float kGoneSafety = 400.0f;
	const float kClearUnit = 8.0f;		// the grid stores the clearance in steps of 8 units
	const float kExtraLeg = 32.0f;		// a straight step goes at least this far
	const float kBaseClear = 96.0f;
	const float kHoldMargin = 512.0f;
	const int kRetryFrames = 3;
	const float kHoldStep = 512.0f;		// a hold plans again after this distance
	const int kResumeEvery = 4;			// a hold tries to come back to its path at every 4th plan
	const float kLeadMove = 0.5f;
	const float kMinLead = 32.0f;
	const int kMinPlanArea = 60;		// own cells that a plan back to a path needs, or half of the hold cells
	const float kEmergencyGap = 48.0f;
	const float kEmergencyLeg = 96.0f;		// and its shortest distance between two turns		// the trail gap of a plan without the rider paths (the crash test is 4 units wide)	// a hold near a path stays in its box grown by this

	int Left(int h) { return (h + 1) & 3; }
	int Right(int h) { return (h + 3) & 3; }
	int Reverse(int h) { return (h + 2) & 3; }

	LCPlanPoint Pt(float x, float z) { LCPlanPoint p; p.x = x; p.z = z; return p; }
	LCPlanPoint Step(const LCPlanPoint& p, int h, float d) { return Pt(p.x + kDX[h] * d, p.z + kDZ[h] * d); }
	float Dist(const LCPlanPoint& a, const LCPlanPoint& b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

	int HeadingOf(const LCPlanPoint& a, const LCPlanPoint& b)
	{
		float dx = b.x - a.x, dz = b.z - a.z;
		if (fabsf(dx) >= fabsf(dz)) return dx >= 0.0f ? 0 : 2;
		return dz >= 0.0f ? 1 : 3;
	}

	float PointSegDist(const LCPlanPoint& p, const LCPlanPoint& a, const LCPlanPoint& b, float& t)
	{
		float dx = b.x - a.x, dz = b.z - a.z;
		float l2 = dx * dx + dz * dz;
		t = l2 > 0.0f ? ((p.x - a.x) * dx + (p.z - a.z) * dz) / l2 : 0.0f;
		t = std::max(0.0f, std::min(1.0f, t));
		return Dist(p, Pt(a.x + dx * t, a.z + dz * t));
	}

	// Distance between the segments a-b and c-d; t gets the place of the nearest point on a-b (0..1).
	float SegSegDist(const LCPlanPoint& a, const LCPlanPoint& b, const LCPlanPoint& c, const LCPlanPoint& d, float& t)
	{
		float rx = b.x - a.x, rz = b.z - a.z, sx = d.x - c.x, sz = d.z - c.z;
		float den = rx * sz - rz * sx;
		if (fabsf(den) > 1e-6f)
		{
			float u = ((c.x - a.x) * sz - (c.z - a.z) * sx) / den;
			float v = ((c.x - a.x) * rz - (c.z - a.z) * rx) / den;
			if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)
			{
				t = u;
				return 0.0f;
			}
		}
		float tt, best, dd;
		best = PointSegDist(a, c, d, tt); t = 0.0f;
		dd = PointSegDist(b, c, d, tt); if (dd < best) { best = dd; t = 1.0f; }
		dd = PointSegDist(c, a, b, tt); if (dd < best) { best = dd; t = tt; }
		dd = PointSegDist(d, a, b, tt); if (dd < best) { best = dd; t = tt; }
		return best;
	}

	bool BoxesApart(const LCPlanPoint& a, const LCPlanPoint& b, const LCPlanPoint& c, const LCPlanPoint& d, float fGrow)
	{
		return std::max(c.x, d.x) < std::min(a.x, b.x) - fGrow || std::min(c.x, d.x) > std::max(a.x, b.x) + fGrow ||
			std::max(c.z, d.z) < std::min(a.z, b.z) - fGrow || std::min(c.z, d.z) > std::max(a.z, b.z) + fGrow;
	}

	void Appendf(std::string& s, const char* szFormat, ...) __attribute__((format(printf, 2, 3)));
	void Appendf(std::string& s, const char* szFormat, ...)
	{
		char sz[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(sz, sizeof(sz), szFormat, args);
		va_end(args);
		s += sz;
		s += '\n';
	}
}

CLightCyclePlanner::CLightCyclePlanner()
{
	m_Params.fLane = 256.0f;
	m_Params.fMinLeg = 256.0f;
	m_Params.fMinClear = 192.0f;
	m_Params.fTrailGap = 160.0f;
	m_Params.fHorizon = 10000.0f;
	m_Params.fLookAhead = 6000.0f;
	m_Params.fTurnCost = 512.0f;
	m_Params.nMaxExpand = 30000;
	m_Params.fRiderMargin = 0.3f;
	m_Params.fAreaDepth = 3000.0f;
	m_Params.fAreaLen = 3000.0f;
	m_fOwnSpeed = 1.0f;
	m_nX = m_nZ = 0;
	m_fOX = m_fOZ = 0.0f;
	m_fCell = 32.0f;
	m_bRegion = false;
	m_bInHold = false;
	memset(m_aRegion, 0, sizeof(m_aRegion));
	m_nCX = m_nCZ = 0;
	m_fCX0 = m_fCZ0 = 0.0f;
	m_fHoldStart = 0.0f;
	m_fBestLen = 0.0f;
	m_nExpanded = 0;
	m_nLimit = 0;
	m_nLastArea = 0;
	m_bPresentOnly = false;
}

bool CLightCyclePlanner::LoadGrid(const char* szFile, std::string& sError)
{
	FILE* pFile = fopen(szFile, "rb");
	if (!pFile)
	{
		sError = std::string("cannot read ") + szFile;
		return false;
	}
	char szMagic[4];
	int aSize[2];
	float aOrigin[3];
	bool bOk = fread(szMagic, 1, 4, pFile) == 4 && memcmp(szMagic, "LCG1", 4) == 0 &&
		fread(aSize, sizeof(int), 2, pFile) == 2 && fread(aOrigin, sizeof(float), 3, pFile) == 3 &&
		aSize[0] > 0 && aSize[1] > 0 && aSize[0] < 100000 && aSize[1] < 100000;
	if (bOk)
	{
		m_aClear.resize((size_t)aSize[0] * aSize[1]);
		bOk = fread(&m_aClear[0], 1, m_aClear.size(), pFile) == m_aClear.size();
	}
	fclose(pFile);
	if (!bOk)
	{
		m_aClear.clear();
		sError = std::string("bad grid file ") + szFile;
		return false;
	}
	m_nX = aSize[0];
	m_nZ = aSize[1];
	m_fOX = aOrigin[0];
	m_fOZ = aOrigin[1];
	m_fCell = aOrigin[2];
	return true;
}

float CLightCyclePlanner::MapClearance(float x, float z) const
{
	int i = (int)floorf((x - m_fOX) / m_fCell), j = (int)floorf((z - m_fOZ) / m_fCell);
	if (i < 0 || j < 0 || i >= m_nX || j >= m_nZ) return 0.0f;
	return m_aClear[(size_t)j * m_nX + i] * kClearUnit;
}

float CLightCyclePlanner::MinLeg() const
{
	return m_bPresentOnly ? std::min(kEmergencyLeg, m_Params.fMinLeg) : m_Params.fMinLeg;
}

float CLightCyclePlanner::TrailGap() const
{
	return m_bPresentOnly ? std::min(kEmergencyGap, m_Params.fTrailGap) : m_Params.fTrailGap;
}

float CLightCyclePlanner::MapRun(const LCPlanPoint& p, int nHeading, float fMax) const
{
	const float fStep = 16.0f;
	for (float d = fStep; d <= fMax; d += fStep)
	{
		if (MapClearance(p.x + kDX[nHeading & 3] * d, p.z + kDZ[nHeading & 3] * d) < 24.0f) return d - fStep;
	}
	return fMax;
}

void CLightCyclePlanner::SetRegion(bool bOn, float x0, float z0, float x1, float z1)
{
	if (bOn && m_bRegion && x0 == m_aRegion[0] && z0 == m_aRegion[1] && x1 == m_aRegion[2] && z1 == m_aRegion[3]) return;
	m_bRegion = bOn;
	m_aRegion[0] = std::min(x0, x1);
	m_aRegion[1] = std::min(z0, z1);
	m_aRegion[2] = std::max(x0, x1);
	m_aRegion[3] = std::max(z0, z1);
}

bool CLightCyclePlanner::InRegion(const LCPlanPoint& p) const
{
	return !m_bRegion || (p.x >= m_aRegion[0] && p.x <= m_aRegion[2] && p.z >= m_aRegion[1] && p.z <= m_aRegion[3]);
}

bool CLightCyclePlanner::IsMapEdgeFree(const LCPlanPoint& a, const LCPlanPoint& b) const
{
	if (m_bInHold && (!InRegion(a) || !InRegion(b))) return false;
	float fLen = Dist(a, b);
	int n = (int)ceilf(fLen / 16.0f);
	for (int k = 0; k <= n; k++)
	{
		float f = n ? (float)k / n : 0.0f;
		if (MapClearance(a.x + (b.x - a.x) * f, a.z + (b.z - a.z) * f) < m_Params.fMinClear) return false;
	}
	for (size_t i = 0; i + 3 < m_aClosed.size(); i += 4)
	{
		if (!BoxesApart(a, b, Pt(m_aClosed[i], m_aClosed[i + 1]), Pt(m_aClosed[i + 2], m_aClosed[i + 3]), m_Params.fMinClear)) return false;
	}
	return true;
}

bool CLightCyclePlanner::IsEdgeFree(const LCPlanPoint& a, const LCPlanPoint& b, float fStartDist, bool bMap) const
{
	if (bMap && !IsMapEdgeFree(a, b)) return false;
	float fLen = Dist(a, b);
	for (size_t i = 0; i < m_aWalls.size(); i++)
	{
		const LCPlanWall& w = m_aWalls[i];
		if (w.fGone + kGoneSafety <= fStartDist || (m_bPresentOnly && w.fAppear > 0.0f)) continue;
		if (BoxesApart(a, b, w.a, w.b, TrailGap())) continue;
		float t;
		if (SegSegDist(a, b, w.a, w.b, t) >= TrailGap()) continue;
		float fAt = fStartDist + t * fLen;
		if (fAt < w.fGone + kGoneSafety && fAt > w.fAppear - kGoneSafety) return false;
	}
	return true;
}

float CLightCyclePlanner::NextLine(float fPos, int nSign, float fMinDist, float fOrigin, const float* pfExtra) const
{
	float fLane = m_Params.fLane;
	float fTarget = fPos + nSign * fMinDist;
	float k = (fTarget - fOrigin) / fLane;
	float v = fOrigin + fLane * (nSign > 0 ? ceilf(k - 1e-3f) : floorf(k + 1e-3f));
	if (pfExtra)
	{
		float fExtra = (*pfExtra - fPos) * nSign;
		if (fExtra >= fMinDist - 1e-3f && fExtra < (v - fPos) * nSign) v = *pfExtra;
	}
	return v;
}

bool CLightCyclePlanner::HitsPath(const LCPlanPoint& a, const LCPlanPoint& b, const std::vector<Edge>& aPath) const
{
	if (aPath.size() < 2) return false;
	for (size_t i = 0; i + 1 < aPath.size(); i++)
	{
		const Edge& e = aPath[i];
		if (BoxesApart(a, b, e.a, e.b, TrailGap())) continue;
		float t;
		if (SegSegDist(a, b, e.a, e.b, t) < TrailGap()) return true;
	}
	return false;
}

void CLightCyclePlanner::BuildCoarseMap()
{
	float fLane = m_Params.fLane;
	m_fCX0 = m_aRegion[0];
	m_fCZ0 = m_aRegion[1];
	m_nCX = std::max(1, (int)ceilf((m_aRegion[2] - m_aRegion[0]) / fLane));
	m_nCZ = std::max(1, (int)ceilf((m_aRegion[3] - m_aRegion[1]) / fLane));
	m_aCoarseMap.assign((size_t)m_nCX * m_nCZ, 0);
	for (int j = 0; j < m_nCZ; j++)
	{
		for (int i = 0; i < m_nCX; i++)
		{
			if (MapClearance(m_fCX0 + (i + 0.5f) * fLane, m_fCZ0 + (j + 0.5f) * fLane) < m_Params.fMinClear) m_aCoarseMap[(size_t)j * m_nCX + i] = 1;
		}
	}
}

// Breadth-first distance from each rider head over the free coarse cells, as time.
void CLightCyclePlanner::BuildRiderTime()
{
	float fLane = m_Params.fLane;
	m_aRiderTime.assign(m_aCoarse.size(), 1.0e9f);
	std::vector<int> aDist(m_aCoarse.size());
	std::vector<int> aQueue;
	for (size_t r = 0; r < m_aRiders.size(); r++)
	{
		const LCPlanRider& rider = m_aRiders[r];
		int i0 = (int)floorf((rider.p.x - m_fCX0) / fLane), j0 = (int)floorf((rider.p.z - m_fCZ0) / fLane);
		if (i0 < 0 || j0 < 0 || i0 >= m_nCX || j0 >= m_nCZ || rider.fSpeed <= 0.0f) continue;
		std::fill(aDist.begin(), aDist.end(), -1);
		aQueue.assign(1, j0 * m_nCX + i0);
		aDist[aQueue[0]] = 0;
		for (size_t q = 0; q < aQueue.size(); q++)
		{
			int c = aQueue[q], i = c % m_nCX, j = c / m_nCX;
			m_aRiderTime[c] = std::min(m_aRiderTime[c], aDist[c] * fLane / rider.fSpeed);
			for (int h = 0; h < 4; h++)
			{
				int ni = i + kDX[h], nj = j + kDZ[h];
				if (ni < 0 || nj < 0 || ni >= m_nCX || nj >= m_nCZ) continue;
				int n = nj * m_nCX + ni;
				// The trails stop a rider, but the cell of a rider head is not free in the coarse map.
				if (aDist[n] >= 0 || (m_aCoarse[n] && aDist[c] > 0)) continue;
				aDist[n] = aDist[c] + 1;
				aQueue.push_back(n);
			}
		}
	}
}

// The coarse cells blocked at the path distance fAt: the map and the walls that are there (the paths of the
// riders up to fAppearUntil). The search uses them to order its moves.
void CLightCyclePlanner::BuildCoarse(std::vector<unsigned char>& aOut, float fAt, float fAppearUntil) const
{
	float fLane = m_Params.fLane, fGap = TrailGap();
	aOut = m_aCoarseMap;
	for (size_t w = 0; w < m_aWalls.size(); w++)
	{
		const LCPlanWall& wall = m_aWalls[w];
		if (wall.fGone + kGoneSafety <= fAt || wall.fAppear > fAppearUntil) continue;
		const LCPlanPoint& a = wall.a;
		const LCPlanPoint& b = wall.b;
		float fLen = Dist(a, b);
		int n = (int)ceilf(fLen / (fLane * 0.25f));
		for (int k = 0; k <= n; k++)
		{
			float f = n ? (float)k / n : 0.0f;
			float x = a.x + (b.x - a.x) * f, z = a.z + (b.z - a.z) * f;
			for (int q = 0; q < 5; q++)
			{
				float px = x + (q == 1 ? fGap : q == 2 ? -fGap : 0.0f), pz = z + (q == 3 ? fGap : q == 4 ? -fGap : 0.0f);
				int i = (int)floorf((px - m_fCX0) / fLane), j = (int)floorf((pz - m_fCZ0) / fLane);
				if (i >= 0 && j >= 0 && i < m_nCX && j < m_nCZ) aOut[(size_t)j * m_nCX + i] = 1;
			}
		}
	}
}

bool CLightCyclePlanner::IsCoarseFree(float x, float z) const
{
	int i = (int)floorf((x - m_fCX0) / m_Params.fLane), j = (int)floorf((z - m_fCZ0) / m_Params.fLane);
	if (i < 0 || j < 0 || i >= m_nCX || j >= m_nCZ) return false;
	return m_aCoarse[(size_t)j * m_nCX + i] == 0;
}

float CLightCyclePlanner::FreeRun(const LCPlanPoint& p, int nHeading, float fMax) const
{
	float fStep = m_Params.fLane * 0.5f;
	float d = fStep;
	for (; d <= fMax; d += fStep)
	{
		LCPlanPoint q = Step(p, nHeading, d);
		if (!IsCoarseFree(q.x, q.z)) break;
	}
	return d - fStep;
}

bool CLightCyclePlanner::HoldSearch(const LCPlanPoint& p, int nHeading, float fSinceTurn, float fDist, std::vector<Edge>& aStack)
{
	m_nExpanded++;
	if (fDist > m_fBestLen)
	{
		m_fBestLen = fDist;
		m_aBest = aStack;
	}
	if (fDist >= m_Params.fHorizon) return true;
	if (m_nExpanded >= m_nLimit) return false;

	// Straight on while the road is open, then the turn to the side with more free road.
	int aOrder[3] = { nHeading, Left(nHeading), Right(nHeading) };
	float aScore[3];
	float fLane = m_Params.fLane;
	for (int k = 0; k < 3; k++)
	{
		int h = aOrder[k];
		aScore[k] = FreeRun(p, h, 8.0f * fLane);
		if (h == nHeading && aScore[k] >= 2.0f * fLane) aScore[k] += 100000.0f;
	}
	for (int a = 0; a < 3; a++)
	{
		for (int b = a + 1; b < 3; b++)
		{
			if (aScore[b] > aScore[a])
			{
				std::swap(aScore[a], aScore[b]);
				std::swap(aOrder[a], aOrder[b]);
			}
		}
	}

	for (int k = 0; k < 3; k++)
	{
		int h = aOrder[k];
		Edge e;
		if (!FirstEdge(p, nHeading, h, fSinceTurn, fDist, e)) continue;
		if (HitsPath(e.a, e.b, aStack)) continue;
		float d = Dist(e.a, e.b);
		aStack.push_back(e);
		if (HoldSearch(e.b, h, h != nHeading ? d : fSinceTurn + d, fDist + d, aStack)) return true;
		aStack.pop_back();
		if (m_nExpanded >= m_nLimit) return false;
	}
	return false;
}

namespace
{
	void EdgesToPoints(const LCPlanPoint& vFrom, const std::vector<LCPlanPoint>& aEnds, std::vector<LCPlanPoint>& aPath)
	{
		aPath.clear();
		aPath.push_back(vFrom);
		LCPlanPoint vPrev = vFrom;
		for (size_t i = 0; i < aEnds.size(); i++)
		{
			bool bLast = i + 1 == aEnds.size();
			if (!bLast && HeadingOf(vPrev, aEnds[i]) == HeadingOf(aEnds[i], aEnds[i + 1])) continue;
			aPath.push_back(aEnds[i]);
			vPrev = aEnds[i];
		}
	}
}

// The edge from p with heading h to the next lane line, if it is free.
bool CLightCyclePlanner::FirstEdge(const LCPlanPoint& p, int nHeading, int h, float fSinceTurn, float fDist, Edge& e) const
{
	bool bTurn = h != nHeading;
	if (bTurn && fSinceTurn < MinLeg()) return false;
	float fMin = bTurn ? MinLeg() : kExtraLeg;
	float fOrigin = kDX[h] ? m_fOX + 0.5f * m_fCell : m_fOZ + 0.5f * m_fCell;
	float fLine = NextLine(kDX[h] ? p.x : p.z, kDX[h] + kDZ[h], fMin, fOrigin, NULL);
	e.a = p;
	e.b = kDX[h] ? Pt(fLine, p.z) : Pt(p.x, fLine);
	return IsEdgeFree(e.a, e.b, m_fHoldStart + fDist);
}

// The cells that the local cycle reaches before the riders, from the end of the edge aPath[nEdges - 1] (breadth
// first, at fStart). The edges up to it block their cells. A cell of the own trail is free after the trail tail
// passed it.
int CLightCyclePlanner::VoronoiArea(const std::vector<Edge>& aPath, size_t nEdges, float fStart) const
{
	float fLane = m_Params.fLane;
	std::vector<unsigned char> aBlocked(m_aFixed);
	for (size_t k = 0; k < nEdges; k++)
	{
		const Edge& e = aPath[k];
		float fLen = Dist(e.a, e.b);
		for (float t = 0.0f; t < fLen; t += fLane * 0.25f)
		{
			int i = (int)floorf((e.a.x + (e.b.x - e.a.x) * t / fLen - m_fCX0) / fLane), j = (int)floorf((e.a.z + (e.b.z - e.a.z) * t / fLen - m_fCZ0) / fLane);
			if (i >= 0 && j >= 0 && i < m_nCX && j < m_nCZ) aBlocked[(size_t)j * m_nCX + i] = 1;
		}
	}
	const LCPlanPoint& vEnd = aPath[nEdges - 1].b;
	int i0 = (int)floorf((vEnd.x - m_fCX0) / fLane), j0 = (int)floorf((vEnd.z - m_fCZ0) / fLane);
	if (i0 < 0 || j0 < 0 || i0 >= m_nCX || j0 >= m_nCZ) return 0;
	std::vector<float> aDist(aBlocked.size(), -1.0f);
	std::vector<int> aQueue(1, j0 * m_nCX + i0);
	aDist[aQueue[0]] = fStart;
	int nArea = 0;
	for (size_t q = 0; q < aQueue.size(); q++)
	{
		int c0 = aQueue[q], i = c0 % m_nCX, j = c0 / m_nCX;
		if (aDist[c0] / m_fOwnSpeed + m_Params.fRiderMargin < m_aRiderTime[c0]) nArea++;
		else if (q > 0) continue;
		for (int h = 0; h < 4; h++)
		{
			int ni = i + kDX[h], nj = j + kDZ[h];
			if (ni < 0 || nj < 0 || ni >= m_nCX || nj >= m_nCZ) continue;
			int n = nj * m_nCX + ni;
			float d = aDist[c0] + fLane;
			if (aDist[n] >= 0.0f || aBlocked[n] || d < m_aOwnGone[n] + kGoneSafety) continue;
			aDist[n] = d;
			aQueue.push_back(n);
		}
	}
	return nArea;
}

// The fewest own cells seen from the ends of the edges of aPath, up to fAreaDepth. A path into a pocket whose exit
// the riders reach first gets the cells of the pocket only.
int CLightCyclePlanner::PathArea(const std::vector<Edge>& aPath, float fStart) const
{
	int nArea = -1;
	float fDist = fStart;
	for (size_t k = 0; k < aPath.size(); k++)
	{
		fDist += Dist(aPath[k].a, aPath[k].b);
		int n = VoronoiArea(aPath, k + 1, fDist);
		if (nArea < 0 || n < nArea) nArea = n;
		if (fDist - fStart >= m_Params.fAreaDepth) break;
	}
	return std::max(nArea, 0);
}

// The fixed obstacles of the area count (the map and the rider trails) and the gone distance of the own trail.
void CLightCyclePlanner::BuildAreaCells(float fStartDist)
{
	float fLane = m_Params.fLane, fGap = TrailGap();
	m_aFixed = m_aCoarseMap;
	m_aOwnGone.assign(m_aCoarseMap.size(), -1.0e9f);
	for (size_t w = 0; w < m_aWalls.size(); w++)
	{
		const LCPlanWall& wall = m_aWalls[w];
		if (wall.fAppear > 0.0f || wall.fGone + kGoneSafety <= fStartDist) continue;
		bool bOwn = wall.fGone < kLCPlanForever;
		float fLen = Dist(wall.a, wall.b);
		int n = (int)ceilf(fLen / (fLane * 0.25f));
		for (int k = 0; k <= n; k++)
		{
			float f = n ? (float)k / n : 0.0f;
			float x = wall.a.x + (wall.b.x - wall.a.x) * f, z = wall.a.z + (wall.b.z - wall.a.z) * f;
			for (int q = 0; q < 5; q++)
			{
				float px = x + (q == 1 ? fGap : q == 2 ? -fGap : 0.0f), pz = z + (q == 3 ? fGap : q == 4 ? -fGap : 0.0f);
				int i = (int)floorf((px - m_fCX0) / fLane), j = (int)floorf((pz - m_fCZ0) / fLane);
				if (i < 0 || j < 0 || i >= m_nCX || j >= m_nCZ) continue;
				size_t c = (size_t)j * m_nCX + i;
				if (bOwn) m_aOwnGone[c] = std::max(m_aOwnGone[c], wall.fGone);
				else m_aFixed[c] = 1;
			}
		}
	}
}

void CLightCyclePlanner::BuildHoldGrids(float fStartDist)
{
	BuildCoarseMap();
	BuildCoarse(m_aCoarse, fStartDist, fStartDist + m_Params.fHorizon);
	BuildRiderTime();
	BuildAreaCells(fStartDist);
}

int CLightCyclePlanner::ScorePath(const std::vector<LCPlanPoint>& aPath, float fStartDist)
{
	if (!m_bRegion || aPath.size() < 2) return -1;
	BuildHoldGrids(fStartDist);
	std::vector<Edge> aEdges;
	for (size_t i = 1; i < aPath.size(); i++)
	{
		Edge e;
		e.a = aPath[i - 1];
		e.b = aPath[i];
		aEdges.push_back(e);
	}
	return PathArea(aEdges, fStartDist);
}

// Each first move gets a short search: the move needs a free path of fHorizon units. Among the moves with such a
// path, the move with the most cells that the cycle reaches before the riders wins (straight on at a tie).
float CLightCyclePlanner::PlanHold(const LCPlanPoint& vFrom, int nHeading, float fSinceTurn, float fStartDist, std::vector<LCPlanPoint>& aPath)
{
	aPath.clear();
	if (!m_bRegion) return 0.0f;
	m_bInHold = true;
	m_fHoldStart = fStartDist;
	m_nExpanded = 0;
	BuildHoldGrids(fStartDist);

	std::vector<Edge> aChoice;
	float fChoiceLen = 0.0f;
	int nChoiceArea = -1;
	const int aMoves[3] = { nHeading, Left(nHeading), Right(nHeading) };
	for (int k = 0; k < 3; k++)
	{
		Edge e;
		if (!FirstEdge(vFrom, nHeading, aMoves[k], fSinceTurn, 0.0f, e)) continue;
		float d = Dist(e.a, e.b);
		std::vector<Edge> aStack(1, e);
		m_aBest = aStack;
		m_fBestLen = d;
		m_nLimit = m_nExpanded + m_Params.nMaxExpand / 3;
		HoldSearch(e.b, aMoves[k], k ? d : fSinceTurn + d, d, aStack);
		int nArea = PathArea(m_aBest, fStartDist);
		// A move with a free path of fAreaLen competes by its own cells; a shorter one by its length.
		float fAreaLen = std::min(m_Params.fAreaLen, m_Params.fHorizon);
		bool bReach = m_fBestLen >= fAreaLen, bChoiceReach = fChoiceLen >= fAreaLen;
		bool bBetter = nChoiceArea < 0 || (bReach && !bChoiceReach) ||
			(bReach == bChoiceReach && (bReach ? nArea > nChoiceArea : m_fBestLen > fChoiceLen + 1.0f));
		if (bBetter)
		{
			aChoice = m_aBest;
			fChoiceLen = m_fBestLen;
			nChoiceArea = nArea;
		}
	}
	m_bInHold = false;
	m_nLastArea = nChoiceArea;
	if (aChoice.empty()) return 0.0f;
	std::vector<LCPlanPoint> aEnds;
	for (size_t i = 0; i < aChoice.size(); i++) aEnds.push_back(aChoice[i].b);
	EdgesToPoints(vFrom, aEnds, aPath);
	return fChoiceLen;
}

bool CLightCyclePlanner::PlanTo(const LCPlanPoint& vFrom, int nHeading, float fSinceTurn, float fStartDist, const LCPlanPoint& vTo, int nNextHeading,
	std::vector<LCPlanPoint>& aPath)
{
	struct Node
	{
		LCPlanPoint	p;
		int			h;
		float		g, fDist, fSince;
		int			nParent;
	};
	std::vector<Node> aNodes;
	std::unordered_map<long long, int> aBest;
	typedef std::pair<float, int> Entry;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry> > aOpen;
	const float fWindow = 8000.0f;
	float aBox[4] = { std::min(vFrom.x, vTo.x) - fWindow, std::min(vFrom.z, vTo.z) - fWindow, std::max(vFrom.x, vTo.x) + fWindow, std::max(vFrom.z, vTo.z) + fWindow };

	struct Key
	{
		static long long Of(const LCPlanPoint& p, int h)
		{
			long long x = (long long)lroundf(p.x) + (1 << 21), z = (long long)lroundf(p.z) + (1 << 21);
			return (x << 24) | (z << 2) | h;
		}
	};
	auto Heuristic = [&](const LCPlanPoint& p) { return fabsf(p.x - vTo.x) + fabsf(p.z - vTo.z); };

	Node n0;
	n0.p = vFrom; n0.h = nHeading; n0.g = 0.0f; n0.fDist = 0.0f; n0.fSince = fSinceTurn; n0.nParent = -1;
	aNodes.push_back(n0);
	aBest[Key::Of(vFrom, nHeading)] = 0;
	aOpen.push(Entry(Heuristic(vFrom), 0));
	m_nExpanded = 0;
	int nGoal = -1;
	float fOX = m_fOX + 0.5f * m_fCell, fOZ = m_fOZ + 0.5f * m_fCell;
	while (!aOpen.empty() && m_nExpanded < 4 * m_Params.nMaxExpand)
	{
		Entry top = aOpen.top();
		aOpen.pop();
		Node cur = aNodes[top.second];
		if (top.first > cur.g + Heuristic(cur.p) + 0.01f) continue;
		m_nExpanded++;
		if (Dist(cur.p, vTo) < 1.0f && (nNextHeading < 0 || cur.h != Reverse(nNextHeading)))
		{
			nGoal = top.second;
			break;
		}
		for (int k = 0; k < 3; k++)
		{
			int h = k == 0 ? cur.h : k == 1 ? Left(cur.h) : Right(cur.h);
			bool bTurn = h != cur.h;
			if (bTurn && cur.fSince < MinLeg()) continue;
			float fMin = bTurn ? MinLeg() : kExtraLeg;
			float fExtra = kDX[h] ? vTo.x : vTo.z;
			float fLine = NextLine(kDX[h] ? cur.p.x : cur.p.z, kDX[h] + kDZ[h], fMin, kDX[h] ? fOX : fOZ, &fExtra);
			LCPlanPoint b = kDX[h] ? Pt(fLine, cur.p.z) : Pt(cur.p.x, fLine);
			if (b.x < aBox[0] || b.x > aBox[2] || b.z < aBox[1] || b.z > aBox[3]) continue;
			float d = Dist(cur.p, b);
			float g = cur.g + d + (bTurn ? m_Params.fTurnCost : 0.0f);
			long long key = Key::Of(b, h);
			std::unordered_map<long long, int>::iterator it = aBest.find(key);
			if (it != aBest.end() && aNodes[it->second].g <= g) continue;
			if (!IsEdgeFree(cur.p, b, fStartDist + cur.fDist)) continue;
			Node next;
			next.p = b; next.h = h; next.g = g; next.fDist = cur.fDist + d; next.fSince = bTurn ? d : cur.fSince + d; next.nParent = top.second;
			aNodes.push_back(next);
			aBest[key] = (int)aNodes.size() - 1;
			aOpen.push(Entry(g + Heuristic(b), (int)aNodes.size() - 1));
		}
	}
	aPath.clear();
	if (nGoal < 0) return false;
	std::vector<LCPlanPoint> aEnds;
	for (int n = nGoal; n > 0; n = aNodes[n].nParent) aEnds.push_back(aNodes[n].p);
	std::reverse(aEnds.begin(), aEnds.end());
	EdgesToPoints(vFrom, aEnds, aPath);

	// The search does not know its own trail: a path that crosses itself is refused.
	std::vector<Edge> aEdges;
	for (size_t i = 1; i < aPath.size(); i++)
	{
		Edge e;
		e.a = aPath[i - 1];
		e.b = aPath[i];
		if (HitsPath(e.a, e.b, aEdges))
		{
			aPath.clear();
			return false;
		}
		aEdges.push_back(e);
	}
	return true;
}

CLightCycleDriver::CLightCycleDriver()
{
	m_nNext = 0;
	m_bLoop = false;
	m_bHold = false;
	m_bExit = false;
	m_bOwnRegion = false;
	m_fLook = 0.0f;
	m_fSincePlan = 0.0f;
	m_nHoldPlans = 0;
	m_vLastTurn = Pt(0.0f, 0.0f);
	m_fFrameTime = 0.0f;
	m_nFailures = 0;
	m_nHoldArea = 0;
}

void CLightCycleDriver::SetPath(const std::vector<LCPlanPoint>& aPoints)
{
	m_aPath = aPoints;
	m_nNext = 1;
	m_bLoop = false;
	m_bHold = false;
	m_bOwnRegion = false;
	m_aResume.clear();
	m_bExit = false;
	if (!aPoints.empty()) m_vLastTurn = aPoints[0];
}

void CLightCycleDriver::SetHold()
{
	m_aPath.clear();
	m_nNext = 0;
	m_bLoop = false;
	m_bHold = true;
	m_bExit = false;
	m_bOwnRegion = true;
	m_aResume.clear();
}

void CLightCycleDriver::SetLoop(const std::vector<LCPlanPoint>& aApproach, const std::vector<LCPlanPoint>& aLap)
{
	m_aLoop = aLap;
	m_aPath = aApproach;
	m_aPath.insert(m_aPath.end(), aLap.begin() + 1, aLap.end());
	m_aPath.push_back(aLap[0]);
	m_nNext = 1;
	m_bLoop = true;
	m_bHold = false;
	m_bExit = false;
	m_bOwnRegion = false;
	m_aResume.clear();
	m_vLastTurn = aApproach[0];
	ExtendLoop();
}

// The path keeps at least one lap ahead of the cycle, and drops the points behind it.
void CLightCycleDriver::ExtendLoop()
{
	if (!m_bLoop || m_bHold || m_aLoop.size() < 2) return;
	if (m_nNext > 1)
	{
		m_aPath.erase(m_aPath.begin(), m_aPath.begin() + (m_nNext - 1));
		m_nNext = 1;
	}
	while (m_aPath.size() < m_nNext + m_aLoop.size() + 1)
	{
		m_aPath.insert(m_aPath.end(), m_aLoop.begin() + 1, m_aLoop.end());
		m_aPath.push_back(m_aLoop[0]);
	}
}

void CLightCycleDriver::SetExit(const std::vector<LCPlanPoint>& aAfter)
{
	if (m_bLoop && !aAfter.empty())
	{
		for (size_t k = m_nNext; k < m_aPath.size(); k++)
		{
			if (Dist(m_aPath[k], aAfter[0]) < 1.0f)
			{
				m_aPath.resize(k);
				m_aPath.insert(m_aPath.end(), aAfter.begin(), aAfter.end());
				m_bLoop = false;
				return;
			}
		}
	}
	m_bLoop = false;
	m_aAfter = aAfter;
	m_aPath.clear();
	m_nNext = 0;
	m_bHold = false;
	m_bExit = true;
}

bool CLightCycleDriver::IsAheadFree(const LCPlanPoint& vPos, float fLook, int* pnBlockedPoint) const
{
	float s = 0.0f;
	LCPlanPoint a = vPos;
	for (size_t k = m_nNext; k < m_aPath.size() && s < fLook; k++)
	{
		const LCPlanPoint& b = m_aPath[k];
		// The map was tested when the path was made (offline for the route file): only the live walls count here.
		bool bFree = m_Planner.IsEdgeFree(a, b, s, false);
		if (!bFree)
		{
			*pnBlockedPoint = (int)k;
			return false;
		}
		s += Dist(a, b);
		a = b;
	}
	return true;
}

// A way from q to one of the points of aTargets (in order, at most nTries). On success the path is the plan, then
// the points that follow the target in aFollow (aFollow[nFollowStart + k] follows aTargets[k]).
bool CLightCycleDriver::PlanToOneOf(const LCPlanPoint& vPos, const LCPlanPoint& q, int nHeading, float fSince, float fLead,
	const std::vector<LCPlanPoint>& aTargets, const std::vector<int>& aFollowFrom, const std::vector<LCPlanPoint>& aFollow,
	size_t nTries, std::string& sLog, const char* szWhy)
{
	std::vector<LCPlanPoint> aPlan;
	for (size_t k = 0; k < aTargets.size() && k < nTries; k++)
	{
		int f = aFollowFrom[k];
		int nNextHeading = f >= 0 && f < (int)aFollow.size() ? HeadingOf(aTargets[k], aFollow[f]) : -1;
		if (!m_Planner.PlanTo(q, nHeading, fSince, fLead, aTargets[k], nNextHeading, aPlan)) continue;
		std::vector<LCPlanPoint> aOld;
		aOld.swap(m_aPath);
		size_t nOldNext = m_nNext;
		m_aPath.assign(1, vPos);
		m_aPath.insert(m_aPath.end(), aPlan.begin(), aPlan.end());
		if (f >= 0) m_aPath.insert(m_aPath.end(), aFollow.begin() + f, aFollow.end());
		m_nNext = 1;
		// The path after the target must be free too, or the next frame finds it blocked again.
		int nBlocked = 0;
		bool bFree = IsAheadFree(vPos, m_fLook, &nBlocked);
		// A way back into a pocket that the riders close is worse than the hold: it needs enough own cells.
		int nArea = bFree ? m_Planner.ScorePath(m_aPath, 0.0f) : 0;
		int nMinArea = std::min(kMinPlanArea, m_nHoldArea / 2);
		if (!bFree || (nArea >= 0 && nArea < nMinArea))
		{
			if (bFree) Appendf(sLog, "plan to (%.0f %.0f) (%s): %d own cells < %d, refused", aTargets[k].x, aTargets[k].z, szWhy, nArea, nMinArea);
			m_aPath.swap(aOld);
			m_nNext = nOldNext;
			continue;
		}
		Appendf(sLog, "plan to (%.0f %.0f) (%s) at (%.0f %.0f): %d points, %d nodes", aTargets[k].x, aTargets[k].z, szWhy, vPos.x, vPos.z, (int)aPlan.size(), m_Planner.GetLastExpanded());
		return true;
	}
	Appendf(sLog, "plan to one of %d points (%s) at (%.0f %.0f): no path, %d nodes in the last search", (int)std::min(aTargets.size(), nTries), szWhy, vPos.x, vPos.z, m_Planner.GetLastExpanded());
	return false;
}

// Back from the hold to the loop (any of its points, the nearest first) or to the rest of the fixed path.
bool CLightCycleDriver::TryResume(const LCPlanPoint& vPos, const LCPlanPoint& q, int nHeading, float fSince, float fLead, std::string& sLog)
{
	std::vector<LCPlanPoint> aTargets;
	std::vector<int> aFollowFrom;
	std::vector<LCPlanPoint> aFollow;
	if (m_bLoop)
	{
		// aFollow: two laps from the point after lap[0]; lap[k] is followed by aFollow[k].
		size_t n = m_aLoop.size();
		for (size_t r = 0; r < 2; r++)
		{
			for (size_t k = 1; k <= n; k++) aFollow.push_back(m_aLoop[k % n]);
		}
		std::vector<std::pair<float, int> > aOrder;
		for (size_t k = 0; k < n; k++) aOrder.push_back(std::make_pair(fabsf(m_aLoop[k].x - q.x) + fabsf(m_aLoop[k].z - q.z), (int)k));
		std::sort(aOrder.begin(), aOrder.end());
		for (size_t i = 0; i < aOrder.size(); i++)
		{
			aTargets.push_back(m_aLoop[aOrder[i].second]);
			aFollowFrom.push_back(aOrder[i].second);
		}
	}
	else
	{
		for (size_t k = 0; k < m_aResume.size(); k++)
		{
			aTargets.push_back(m_aResume[k]);
			aFollowFrom.push_back((int)k + 1);
		}
		aFollow = m_aResume;
	}
	if (!PlanToOneOf(vPos, q, nHeading, fSince, fLead, aTargets, aFollowFrom, aFollow, 6, sLog, "resume")) return false;
	Appendf(sLog, "resume the %s", m_bLoop ? "loop" : "route");
	m_bHold = false;
	m_aResume.clear();
	return true;
}

bool CLightCycleDriver::Replan(const LCPlanPoint& vPos, int nHeading, float fMove, std::string& sLog, const char* szWhy, float fMinHold)
{
	const LCPlanParams& params = m_Planner.Params();
	// The plans start at q. The driver turns at a point less than half a frame move ahead, so a lead of half a
	// move lets the first turn come in this frame. The lead itself is not in the plan: test it.
	float fLead = std::max(kLeadMove * fMove, kMinLead);
	LCPlanPoint q = Step(vPos, nHeading, fLead);
	if (!m_Planner.IsEdgeFree(vPos, q, 0.0f, false)) Appendf(sLog, "lead of %.0f units blocked at (%.0f %.0f)", fLead, vPos.x, vPos.z);
	float fSince = Dist(vPos, m_vLastTurn) + fLead;

	if (!m_bHold && !m_bExit)
	{
		// A way to a later point of the path, the first point after the blocked part first.
		int nBlocked = (int)m_nNext;
		IsAheadFree(vPos, 1.0e9f, &nBlocked);
		std::vector<LCPlanPoint> aRest(m_aPath.begin() + std::min((size_t)nBlocked, m_aPath.size()), m_aPath.end());
		std::vector<int> aFollowFrom;
		for (size_t k = 0; k < aRest.size(); k++) aFollowFrom.push_back((int)k + 1);
		if (PlanToOneOf(vPos, q, nHeading, fSince, fLead, aRest, aFollowFrom, aRest, 4, sLog, szWhy)) return true;
		// No way: hold near the path and come back to it later.
		m_aResume = aRest;
		m_bHold = true;
		if (!m_bOwnRegion)
		{
			float x0 = vPos.x, z0 = vPos.z, x1 = vPos.x, z1 = vPos.z;
			const std::vector<LCPlanPoint>& aArea = m_bLoop ? m_aLoop : m_aResume;
			for (size_t k = 0; k < aArea.size(); k++)
			{
				x0 = std::min(x0, aArea[k].x); z0 = std::min(z0, aArea[k].z);
				x1 = std::max(x1, aArea[k].x); z1 = std::max(z1, aArea[k].z);
			}
			m_Planner.SetRegion(true, x0 - kHoldMargin, z0 - kHoldMargin, x1 + kHoldMargin, z1 + kHoldMargin);
		}
		Appendf(sLog, "hold near the %s at (%.0f %.0f)", m_bLoop ? "loop" : "route", vPos.x, vPos.z);
		fMinHold = 0.0f;
	}

	if (m_bExit)
	{
		std::vector<int> aFollowFrom(1, 1);
		std::vector<LCPlanPoint> aTarget(1, m_aAfter[0]);
		if (PlanToOneOf(vPos, q, nHeading, fSince, fLead, aTarget, aFollowFrom, m_aAfter, 1, sLog, szWhy))
		{
			m_bExit = false;
			m_bHold = false;
			return true;
		}
		// Hold where the cycle is, and try the exit again at the next plan.
		if (!m_bHold) Appendf(sLog, "hold before the exit at (%.0f %.0f)", vPos.x, vPos.z);
		m_bHold = true;
	}
	else if (m_bHold && (m_bLoop || !m_aResume.empty()) && m_nHoldPlans++ % kResumeEvery == 0 && TryResume(vPos, q, nHeading, fSince, fLead, sLog))
	{
		m_fSincePlan = 0.0f;
		return true;
	}

	std::vector<LCPlanPoint> aPlan;
	float fLen = m_Planner.PlanHold(q, nHeading, fSince, fLead, aPlan);
	if (aPlan.size() < 2 && fMinHold <= 0.0f)
	{
		m_Planner.SetPresentWallsOnly(true);
		fLen = m_Planner.PlanHold(q, nHeading, fSince, fLead, aPlan);
		m_Planner.SetPresentWallsOnly(false);
		Appendf(sLog, "plan hold at (%.0f %.0f): no free move with the rider paths; %.0f units without them", vPos.x, vPos.z, fLen);
	}
	if (fLen <= fMinHold) return false;
	Appendf(sLog, "plan hold (%s) at (%.0f %.0f): %d points, %.0f units, %d nodes, %d own cells", szWhy, vPos.x, vPos.z, (int)aPlan.size(), fLen, m_Planner.GetLastExpanded(),
		m_Planner.GetLastArea());
	if (aPlan.size() < 2)
	{
		Appendf(sLog, "plan hold: no free move at (%.0f %.0f)", vPos.x, vPos.z);
		return false;
	}
	if (fLen < params.fHorizon) Appendf(sLog, "plan hold: short path %.0f < horizon %.0f", fLen, params.fHorizon);
	m_fSincePlan = 0.0f;
	m_nHoldArea = m_Planner.GetLastArea();
	m_aPath.assign(1, vPos);
	m_aPath.insert(m_aPath.end(), aPlan.begin(), aPlan.end());
	m_nNext = 1;
	return true;
}

CLightCycleDriver::Result CLightCycleDriver::Update(const LCPlanPoint& vPos, int nHeading, float fSpeed, float fFrameTime, int& nNewHeading, std::string& sLog)
{
	ExtendLoop();
	fFrameTime = std::max(0.005f, std::min(0.2f, fFrameTime));
	m_fFrameTime = m_fFrameTime > 0.0f ? 0.8f * m_fFrameTime + 0.2f * fFrameTime : fFrameTime;
	float fMove = fSpeed * m_fFrameTime;
	// The turn point can be half a frame move off: the plans keep that much more room from the map obstacles.
	m_Planner.Params().fMinClear = kBaseClear + 0.5f * fMove;
	const LCPlanParams& params = m_Planner.Params();

	if (m_nNext >= m_aPath.size())
	{
		if (!m_bHold && !m_bExit) return kResult_End;
		if (m_nFailures > 0)
		{
			m_nFailures--;
			return kResult_None;
		}
		if (!Replan(vPos, nHeading, fMove, sLog, m_bHold ? "start" : "exit"))
		{
			Appendf(sLog, "no plan at (%.0f %.0f): the cycle rides on", vPos.x, vPos.z);
			m_nFailures = kRetryFrames;
			return kResult_None;
		}
	}

	int nBlocked = 0;
	float fLook = std::max(params.fLookAhead, 2.0f * fSpeed);
	m_fLook = fLook;
	if (!IsAheadFree(vPos, fLook, &nBlocked))
	{
		// Without a new plan the cycle keeps its path: the blocked part can be a rider path that does not come.
		// The next try waits a few frames.
		if (m_nFailures > 0)
		{
			m_nFailures--;
		}
		else if (!Replan(vPos, nHeading, fMove, sLog, "blocked"))
		{
			Appendf(sLog, "no plan at (%.0f %.0f): the cycle keeps its path", vPos.x, vPos.z);
			m_nFailures = kRetryFrames;
		}
	}
	else if (m_bHold && m_fSincePlan >= kHoldStep)
	{
		Replan(vPos, nHeading, fMove, sLog, "step");
	}
	m_fSincePlan += fSpeed * fFrameTime;

	const LCPlanPoint& vPoint = m_aPath[m_nNext];
	float fAhead = (vPoint.x - vPos.x) * kDX[nHeading] + (vPoint.z - vPos.z) * kDZ[nHeading];
	if (fAhead > 0.5f * fMove) return kResult_None;

	if (m_nNext + 1 >= m_aPath.size())
	{
		m_nNext = m_aPath.size();
		return m_bHold ? kResult_None : kResult_End;
	}
	const LCPlanPoint& vNext = m_aPath[++m_nNext];
	int h = HeadingOf(vPoint, vNext);
	if (h == nHeading) return kResult_None;
	if (h == Reverse(nHeading))
	{
		Appendf(sLog, "U-turn asked at (%.0f %.0f)", vPoint.x, vPoint.z);
		return kResult_Failed;
	}
	m_vLastTurn = vPos;
	nNewHeading = h;
	return kResult_Turn;
}
