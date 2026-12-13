#include "StdAfx.h"
#include "TestBotAIPath.h"
#include "AIVolumeMgr.h"
#include "AIVolume.h"
#include "AIVolumeNeighbor.h"
#include "Door.h"
#include "ServerUtilities.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <float.h>
#include <algorithm>
#include <map>

namespace
{
	// m_bValidJumpOver is protected: a pointer to member through a derived class reads it.
	struct JumpOverValid : public AIVolumeJumpOver
	{
		static bool Get(AIVolumeJumpOver* pVolume) { return !!(pVolume->*(&JumpOverValid::m_bValidJumpOver)); }
	};

	// A start or a goal off the volumes snaps to a volume this near, on the floor plane.
	const float kStartSnap = 600.0f;
	const float kGoalSnap = 600.0f;
	// The feet can stand this far under the bottom of the start volume: a stair step and a margin.
	const float kStartUnder = 24.0f;
	// A start or a goal farther off goes to the nearest volume within this, and walks the rest off the volumes.
	const float kFarSnap = 2500.0f;
	const float kFarHeight = 400.0f;
	// The height of an object centre over its floor, at most.
	const float kObjectAbove = 250.0f;

	void AppendF(std::string& s, const char* szFormat, ...)
	{
		char szBuf[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		s += szBuf;
	}

	float Bottom(AIVolume* p) { return LTMIN(p->GetFrontBottomRight().y, p->GetFrontTopRight().y); }
	float Top(AIVolume* p) { return LTMAX(p->GetFrontBottomRight().y, p->GetFrontTopRight().y); }

	void Bounds(AIVolume* p, LTVector& vMin, LTVector& vMax)
	{
		const LTVector& a = p->GetFrontTopLeft();
		const LTVector& b = p->GetBackBottomRight();
		vMin = LTVector(LTMIN(a.x, b.x), LTMIN(a.y, b.y), LTMIN(a.z, b.z));
		vMax = LTVector(LTMAX(a.x, b.x), LTMAX(a.y, b.y), LTMAX(a.z, b.z));
	}

	// The flat distance from the point to the volume, or -1 if the height of the point does not fit.
	float FlatDist(AIVolume* p, const LTVector& vPos, float fBelow, float fAbove)
	{
		LTVector vMin, vMax;
		Bounds(p, vMin, vMax);
		if (vPos.y < vMin.y - fBelow || vPos.y > vMax.y + fAbove) return -1.0f;
		float dx = LTMAX(LTMAX(vMin.x - vPos.x, 0.0f), vPos.x - vMax.x);
		float dz = LTMAX(LTMAX(vMin.z - vPos.z, 0.0f), vPos.z - vMax.z);
		return (float)sqrt(dx * dx + dz * dz);
	}

	struct Candidate
	{
		int		nIndex;
		float	fDist;
		float	fScore;
		bool operator<(const Candidate& other) const { return fScore < other.fScore; }
	};

	// The volumes that hold the point or lie within fSnap of it, the best first. Among stacked volumes, the
	// volume with its floor nearest under the point is the best.
	void FindVolumes(const std::vector<AIVolume*>& aVolumes, const LTVector& vPos, float fBelow, float fAbove, float fSnap, std::vector<Candidate>& aOut)
	{
		for (size_t i = 0; i < aVolumes.size(); ++i)
		{
			AIVolume* p = aVolumes[i];
			if (!p || !p->IsVolumeEnabled() || p->GetVolumeType() == AIVolume::kVolumeType_Teleport) continue;
			float d = FlatDist(p, vPos, fBelow, fAbove);
			if (d < 0.0f || d > fSnap) continue;
			Candidate c;
			c.nIndex = (int)i;
			c.fDist = d;
			c.fScore = d * 4.0f + fabsf(vPos.y - Bottom(p));
			aOut.push_back(c);
		}
		std::sort(aOut.begin(), aOut.end());
	}

	AIVolumeNeighbor* Link(AIVolume* pFrom, AIVolume* pTo)
	{
		if (!pFrom || !pTo) return LTNULL;
		for (uint32 n = 0; n < pFrom->GetNumNeighbors(); ++n)
		{
			AIVolumeNeighbor* pNeighbor = pFrom->GetNeighborByIndex(n);
			if (pNeighbor && pNeighbor->GetVolume() == pTo) return pNeighbor;
		}
		return LTNULL;
	}

	std::string LinkName(AIVolume* pFrom, AIVolume* pTo)
	{
		return std::string(::ToString(pFrom->GetName())) + ">" + ::ToString(pTo->GetName());
	}

	// The jump direction of a JumpUp volume is 32 units long (AIVolumeJumpUp::CanBuildPathFrom).
	bool JumpUpDirOk(AIVolume* pJump, AIVolumeNeighbor* pNeighbor)
	{
		LTVector vJumpDir = pNeighbor->GetConnectionPerpDir() * AIVolumeJumpUp::kJumpUpWidth;
		const LTVector& vDims = pJump->GetDims();
		return vJumpDir.x + vDims.x == 0.0f || vJumpDir.x - vDims.x == 0.0f || vJumpDir.z + vDims.z == 0.0f || vJumpDir.z - vDims.z == 0.0f;
	}

	// AIVolumeJumpUp::IsValidForPath: a jump up or down through the volume, in the direction of the path.
	bool IsJumpValid(AIVolume* pPrev, AIVolume* pJump, AIVolume* pNext)
	{
		if (!pPrev) return false;
		if (!pNext) return Bottom(pPrev) > Bottom(pJump);
		AIVolumeNeighbor* pIn = Link(pPrev, pJump);
		AIVolumeNeighbor* pOut = Link(pJump, pNext);
		if (!pIn || !pOut || pIn->GetConnectionPerpDir() != pOut->GetConnectionPerpDir() || !JumpUpDirOk(pJump, pIn)) return false;
		return Bottom(pPrev) > Top(pNext) || Bottom(pNext) > Top(pPrev);
	}

	bool JumpOverDirOk(AIVolume* pJump, AIVolumeNeighbor* pNeighbor)
	{
		const LTVector& vFwd = pJump->GetForward();
		const LTVector& vPerp = pNeighbor->GetConnectionPerpDir();
		return (vFwd.x != 0.0f && vPerp.x != 0.0f) || (vFwd.z != 0.0f && vPerp.z != 0.0f);
	}

	float JumpOverLength(AIVolume* pJump)
	{
		const LTVector& vFwd = pJump->GetForward();
		return (vFwd.x != 0.0f ? pJump->GetDims().x : pJump->GetDims().z) * 2.0f;
	}

	bool DoorsLocked(AIVolume* pVolume, HOBJECT hPlayer)
	{
		if (!pVolume->HasDoors()) return false;
		static HCLASS s_hDoor = g_pLTServer->GetClass("Door");
		for (int i = 0; i < 2; ++i)
		{
			HOBJECT hDoor = pVolume->GetDoor(i);
			if (!hDoor || !g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hDoor), s_hDoor)) continue;
			Door* pDoor = (Door*)g_pLTServer->HandleToObject(hDoor);
			if (pDoor && pDoor->IsLockedForCharacter(hPlayer) && pDoor->GetState() != DOORSTATE_OPEN) return true;
		}
		return false;
	}

	// The rules of CAIPathMgr::BuildVolumePath and of the CanBuildPath* functions of the volumes, for the player.
	bool CanPass(AIVolume* pPrev, AIVolume* pCur, AIVolume* pNext, AIVolumeNeighbor* pNeighbor, HOBJECT hPlayer,
		const TestBotAIPath::Request& req, std::string& sWhy)
	{
		if (!pNext->IsVolumeEnabled()) return false;
		if (pNext->GetVolumeType() == AIVolume::kVolumeType_Teleport) return false;
		if (DoorsLocked(pNext, hPlayer)) return false;
		if (pCur->GetVolumeType() == AIVolume::kVolumeType_JumpUp)
		{
			AIVolumeJumpUp* pJump = (AIVolumeJumpUp*)pCur;
			if (pJump->OnlyJumpDown() && Bottom(pNext) > Bottom(pCur)) return false;
			if (IsJumpValid(pPrev, pCur, pNext))
			{
				if (Bottom(pNext) - Bottom(pPrev) > req.fClimb)
				{
					sWhy = "a jump up of " + LinkName(pCur, pNext) + " is higher than the climb";
					return false;
				}
				if (Bottom(pPrev) - Bottom(pNext) > req.fDrop)
				{
					sWhy = "a jump down of " + LinkName(pCur, pNext) + " is deeper than the player survives";
					return false;
				}
			}
			else if ((pPrev && Bottom(pPrev) != Bottom(pCur)) || Bottom(pNext) != Bottom(pCur))
			{
				return false;
			}
		}
		if (pCur->GetVolumeType() == AIVolume::kVolumeType_JumpOver)
		{
			if (!JumpOverValid::Get((AIVolumeJumpOver*)pCur) || !JumpOverDirOk(pCur, pNeighbor)) return false;
		}
		if (pNext->GetVolumeType() == AIVolume::kVolumeType_JumpUp && !JumpUpDirOk(pNext, pNeighbor)) return false;
		if (pNext->GetVolumeType() == AIVolume::kVolumeType_JumpOver)
		{
			if (!JumpOverValid::Get((AIVolumeJumpOver*)pNext) || !JumpOverDirOk(pNext, pNeighbor)) return false;
			if (JumpOverLength(pNext) > req.fGap)
			{
				sWhy = "the gap " + std::string(::ToString(pNext->GetName())) + " is longer than the jump";
				return false;
			}
		}
		return true;
	}

	struct GeometryFilterData
	{
		HOBJECT hIgnore;
	};

	bool GeometryOnly(HOBJECT hObj, void* pUserData)
	{
		return hObj != ((GeometryFilterData*)pUserData)->hIgnore && (IsMainWorld(hObj) || GetObjectType(hObj) == OT_WORLDMODEL);
	}

	// The floor under the point, from fTop down 600 units, or fDefault.
	float FloorAt(const LTVector& vPos, float fTop, float fDefault, HOBJECT hPlayer)
	{
		GeometryFilterData data;
		data.hIgnore = hPlayer;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = LTVector(vPos.x, fTop, vPos.z);
		query.m_To = LTVector(vPos.x, fTop - 600.0f, vPos.z);
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = GeometryOnly;
		query.m_pUserData = &data;
		if (g_pLTServer->IntersectSegment(&query, &info)) return info.m_Point.y;
		return fDefault;
	}

	// The floor point of the volume nearest to vPos.
	LTVector ClampFloor(AIVolume* pVolume, const LTVector& vPos, HOBJECT hPlayer)
	{
		LTVector vMin, vMax;
		Bounds(pVolume, vMin, vMax);
		LTVector v(LTCLAMP(vPos.x, vMin.x + 16.0f, LTMAX(vMax.x - 16.0f, vMin.x + 16.0f)), Bottom(pVolume), LTCLAMP(vPos.z, vMin.z + 16.0f, LTMAX(vMax.z - 16.0f, vMin.z + 16.0f)));
		v.y = FloorAt(v, Bottom(pVolume) + 40.0f, Bottom(pVolume), hPlayer);
		return v;
	}

	struct Point
	{
		char		cKind;
		LTVector	v;
		std::string	sLink;
	};

	bool DoorsOnly(HOBJECT hObj, void* /*pUserData*/)
	{
		static HCLASS s_hDoor = g_pLTServer->GetClass("Door");
		return s_hDoor && g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hDoor);
	}

	// A door that the walk from vFrom to vTo crosses, and that is not locked for the player: it opens when the player comes near.
	// The AI volume data marks only some of these doors.
	bool CrossesDoor(const LTVector& vFrom, const LTVector& vTo, HOBJECT hPlayer)
	{
		for (int nHeight = 0; nHeight < 2; ++nHeight)
		{
			LTVector vUp(0.0f, nHeight ? 72.0f : 30.0f, 0.0f);
			IntersectQuery query;
			IntersectInfo info;
			query.m_From = vFrom + vUp;
			query.m_To = vTo + vUp;
			query.m_Flags = INTERSECT_OBJECTS;
			query.m_FilterFn = DoorsOnly;
			if (!g_pLTServer->IntersectSegment(&query, &info) || !info.m_hObject) continue;
			Door* pDoor = (Door*)g_pLTServer->HandleToObject(info.m_hObject);
			if (pDoor && (!pDoor->IsLockedForCharacter(hPlayer) || pDoor->GetState() == DOORSTATE_OPEN)) return true;
		}
		return false;
	}
}

bool TestBotAIPath::Find(HOBJECT hPlayer, const Request& req, std::string& sOut)
{
	sOut.clear();
	if (!g_pAIVolumeMgr || !g_pAIVolumeMgr->GetNumVolumes())
	{
		sOut = "the level has no AI volumes";
		return false;
	}
	LTVector vDims(24.0f, 48.0f, 24.0f);
	if (hPlayer) g_pPhysicsLT->GetObjectDims(hPlayer, &vDims);

	uint32 nCount = g_pAIVolumeMgr->GetNumVolumes();
	std::map<AIVolume*, int> mapIndex;
	std::vector<AIVolume*> aVolumes(nCount, (AIVolume*)LTNULL);
	for (uint32 i = 0; i < nCount; ++i)
	{
		aVolumes[i] = g_pAIVolumeMgr->GetVolume(i);
		mapIndex[aVolumes[i]] = (int)i;
	}
	// The graph of a level has several parts. The start and the goal volumes must be in the same part.
	std::vector<int> aPart(nCount, -1);
	for (uint32 i = 0; i < nCount; ++i)
	{
		if (aPart[i] >= 0 || !aVolumes[i]->IsVolumeEnabled()) continue;
		std::vector<int> aOpen(1, (int)i);
		aPart[i] = (int)i;
		while (!aOpen.empty())
		{
			AIVolume* pCur = aVolumes[aOpen.back()];
			aOpen.pop_back();
			for (uint32 n = 0; n < pCur->GetNumNeighbors(); ++n)
			{
				AIVolumeNeighbor* pNeighbor = pCur->GetNeighborByIndex(n);
				std::map<AIVolume*, int>::iterator it = pNeighbor ? mapIndex.find(pNeighbor->GetVolume()) : mapIndex.end();
				if (it == mapIndex.end() || aPart[it->second] >= 0 || !it->first->IsVolumeEnabled()) continue;
				aPart[it->second] = (int)i;
				aOpen.push_back(it->second);
			}
		}
	}
	std::vector<Candidate> aStarts, aGoals;
	// The feet stand on the floor of the start volume: a volume over the feet by more than a step (a ledge beside the player after
	// a fall) is a start only if no other volume is near.
	FindVolumes(aVolumes, req.vFrom, kStartUnder, 48.0f, kStartSnap, aStarts);
	if (aStarts.empty()) FindVolumes(aVolumes, req.vFrom, 48.0f, 48.0f, kStartSnap, aStarts);
	if (req.bFloorGoal) FindVolumes(aVolumes, req.vTo, 48.0f, 48.0f, kGoalSnap, aGoals);
	else FindVolumes(aVolumes, req.vTo, 64.0f, kObjectAbove, kGoalSnap, aGoals);
	// Off the volumes, the path goes to the nearest volume. The walk off the volumes is the first or the last leg.
	bool bStartOff = aStarts.empty(), bGoalOff = aGoals.empty();
	if (bStartOff) FindVolumes(aVolumes, req.vFrom, kFarHeight, kFarHeight, kFarSnap, aStarts);
	if (bGoalOff) FindVolumes(aVolumes, req.vTo, kFarHeight, kFarHeight, kFarSnap, aGoals);
	if (aStarts.empty() || aGoals.empty())
	{
		AppendF(sOut, "the %s is off the AI volumes", aStarts.empty() ? "start" : "goal");
		return false;
	}
	int nStart = -1, nGoal = -1;
	float fBest = 0.0f, fStartSnap = 0.0f, fGoalSnap = 0.0f;
	for (size_t s = 0; s < aStarts.size(); ++s)
	{
		for (size_t g = 0; g < aGoals.size(); ++g)
		{
			if (aPart[aStarts[s].nIndex] != aPart[aGoals[g].nIndex]) continue;
			float fScore = aStarts[s].fScore + aGoals[g].fScore;
			if (nStart < 0 || fScore < fBest)
			{
				nStart = aStarts[s].nIndex;
				nGoal = aGoals[g].nIndex;
				fStartSnap = aStarts[s].fDist;
				fGoalSnap = aGoals[g].fDist;
				fBest = fScore;
			}
		}
	}
	if (nStart < 0)
	{
		AppendF(sOut, "the start (%s) and the goal (%s) are in two parts of the AI volume graph", ::ToString(aVolumes[aStarts[0].nIndex]->GetName()),
			::ToString(aVolumes[aGoals[0].nIndex]->GetName()));
		return false;
	}
	AIVolume* pStart = aVolumes[nStart];
	AIVolume* pGoal = aVolumes[nGoal];
	std::vector<float> aCost(nCount, FLT_MAX);
	std::vector<int> aPrev(nCount, -1);
	std::vector<LTVector> aEntry(nCount);
	std::vector<bool> aDone(nCount, false);
	aCost[nStart] = 0.0f;
	aEntry[nStart] = req.vFrom;
	std::string sLimit;
	for (;;)
	{
		int nCur = -1;
		for (uint32 i = 0; i < nCount; ++i)
		{
			if (!aDone[i] && aCost[i] < FLT_MAX && (nCur < 0 || aCost[i] < aCost[nCur])) nCur = (int)i;
		}
		if (nCur < 0 || aCost[nCur] > aCost[nGoal]) break;
		aDone[nCur] = true;
		AIVolume* pCur = aVolumes[nCur];
		AIVolume* pPrev = aPrev[nCur] >= 0 ? aVolumes[aPrev[nCur]] : LTNULL;
		for (uint32 n = 0; n < pCur->GetNumNeighbors(); ++n)
		{
			AIVolumeNeighbor* pNeighbor = pCur->GetNeighborByIndex(n);
			if (!pNeighbor || !pNeighbor->GetVolume()) continue;
			AIVolume* pNext = pNeighbor->GetVolume();
			std::map<AIVolume*, int>::iterator it = mapIndex.find(pNext);
			if (it == mapIndex.end() || aDone[it->second]) continue;
			float fCost = aCost[nCur] + pCur->GetPathWeight(LTTRUE, LTFALSE) * aEntry[nCur].DistSqr(pNeighbor->GetConnectionPos());
			if (fCost >= aCost[it->second] || fCost >= aCost[nGoal]) continue;
			if (std::find(req.aExclude.begin(), req.aExclude.end(), LinkName(pCur, pNext)) != req.aExclude.end()) continue;
			std::string sWhy;
			if (!CanPass(pPrev, pCur, pNext, pNeighbor, hPlayer, req, sWhy))
			{
				if (!sWhy.empty()) sLimit = sWhy;
				continue;
			}
			aCost[it->second] = fCost;
			aPrev[it->second] = nCur;
			aEntry[it->second] = pNeighbor->GetConnectionPos();
		}
	}
	if (nGoal != nStart && aPrev[nGoal] < 0)
	{
		AppendF(sOut, "no AI volume path from %s to %s", ::ToString(pStart->GetName()), ::ToString(pGoal->GetName()));
		if (!sLimit.empty()) sOut += " (" + sLimit + ")";
		// Tell a graph in two parts from a rule that stops the player.
		std::vector<int> aOpen(1, nStart);
		std::vector<bool> aSeen(nCount, false);
		aSeen[nStart] = true;
		while (!aOpen.empty())
		{
			AIVolume* pCur = aVolumes[aOpen.back()];
			aOpen.pop_back();
			for (uint32 n = 0; n < pCur->GetNumNeighbors(); ++n)
			{
				AIVolumeNeighbor* pNeighbor = pCur->GetNeighborByIndex(n);
				std::map<AIVolume*, int>::iterator it = pNeighbor ? mapIndex.find(pNeighbor->GetVolume()) : mapIndex.end();
				if (it == mapIndex.end() || aSeen[it->second] || !it->first->IsVolumeEnabled()) continue;
				aSeen[it->second] = true;
				aOpen.push_back(it->second);
			}
		}
		sOut += aSeen[nGoal] ? ": the player rules stop the path" : ": the volume graph has no link to the goal";
		return false;
	}

	std::vector<AIVolume*> aChain;
	for (int n = nGoal; n >= 0; n = aPrev[n]) aChain.insert(aChain.begin(), aVolumes[n]);

	// CAIPathMgr::BuildPath: the entry points of the connections, a character width from the corners.
	float fWidth = 2.0f * vDims.x * 1.25f;
	std::vector<Point> aPoints;
	LTVector vLast = req.vFrom;
	if (bStartOff)
	{
		Point pEdge;
		pEdge.cKind = 'm';
		pEdge.sLink = "-";
		pEdge.v = ClampFloor(pStart, req.vFrom, hPlayer);
		aPoints.push_back(pEdge);
		vLast = pEdge.v;
	}
	for (size_t i = 0; i + 1 < aChain.size(); ++i)
	{
		AIVolume* pCur = aChain[i];
		AIVolume* pNext = aChain[i + 1];
		AIVolume* pPrev = i ? aChain[i - 1] : LTNULL;
		AIVolumeNeighbor* pNeighbor = Link(pCur, pNext);
		LTVector vEntry;
		pNeighbor->FindNearestEntryPoint(i + 2 < aChain.size() ? vLast : req.vTo, &vEntry, fWidth);
		// The connection direction points into the current volume.
		LTVector vInto = -pNeighbor->GetConnectionPerpDir();
		Point p;
		p.cKind = 'm';
		p.sLink = LinkName(pCur, pNext);
		switch (pCur->GetVolumeType())
		{
			case AIVolume::kVolumeType_JumpUp:
				if (IsJumpValid(pPrev, pCur, pNext))
				{
					bool bUp = Bottom(pNext) > Bottom(pPrev);
					p.cKind = bUp ? 'u' : 'd';
					vEntry += vInto * (bUp ? 16.0f : 24.0f);
				}
				break;
			case AIVolume::kVolumeType_JumpOver:
				p.cKind = 'o';
				vEntry += vInto * 16.0f;
				break;
			case AIVolume::kVolumeType_Ladder:
				p.cKind = 'l';
				break;
			default:
				if (pCur->HasDoors() || pNext->HasDoors()) p.cKind = 'r';
				break;
		}
		float fTop = LTMAX(Bottom(pCur), Bottom(pNext)) + 40.0f;
		vEntry.y = FloorAt(vEntry, fTop, LTMAX(Bottom(pCur), Bottom(pNext)), hPlayer);
		p.v = vEntry;
		aPoints.push_back(p);
		vLast = vEntry;
	}
	if (bGoalOff)
	{
		Point pEdge;
		pEdge.cKind = 'm';
		pEdge.sLink = "-";
		pEdge.v = ClampFloor(pGoal, req.vTo, hPlayer);
		aPoints.push_back(pEdge);
	}
	Point pEnd;
	pEnd.cKind = 'm';
	pEnd.v = req.vTo;
	pEnd.sLink = "-";
	aPoints.push_back(pEnd);

	for (size_t i = 0; i < aPoints.size(); ++i)
	{
		if (aPoints[i].cKind == 'm' && CrossesDoor(i ? aPoints[i - 1].v : req.vFrom, aPoints[i].v, hPlayer)) aPoints[i].cKind = 'r';
	}
	AppendF(sOut, "%u", (unsigned)aPoints.size());
	for (size_t i = 0; i < aPoints.size(); ++i)
	{
		AppendF(sOut, " %c %.0f %.0f %.0f %s", aPoints[i].cKind, aPoints[i].v.x, aPoints[i].v.y, aPoints[i].v.z, aPoints[i].sLink.c_str());
	}
	AppendF(sOut, ";AI volumes %s to %s, %u volumes", ::ToString(pStart->GetName()), ::ToString(pGoal->GetName()), (unsigned)aChain.size());
	if (fStartSnap > 0.0f || fGoalSnap > 0.0f) AppendF(sOut, ", snapped %.0f at the start and %.0f at the goal", fStartSnap, fGoalSnap);
	if (bStartOff || bGoalOff) AppendF(sOut, ", the %s is off the volumes", bStartOff ? (bGoalOff ? "start and the goal" : "start") : "goal");
	return true;
}
