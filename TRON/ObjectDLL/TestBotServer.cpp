#include "StdAfx.h"
#include "TestBotServer.h"
#include <cmath>
#include "TestBotShared.h"
#include "MsgIDs.h"
#include "ServerUtilities.h"
#include "PlayerObj.h"
#include "Character.h"
#include "CharacterAlignment.h"
#include "CommandMgr.h"
#include "GameServerShell.h"
#include "AIVolumeMgr.h"
#include "AIVolume.h"
#include "AIVolumeNeighbor.h"
#include "Trigger.h"
#include "CoreDump.h"
#include "PatchRoutine.h"
#include "Camera.h"
#include "CharacterMgr.h"
#include "AI.h"
#include "AIState.h"
#include "AIUtils.h"
#include "VolumeBrush.h"
#include "TestBotAIPath.h"
#include "TestBotThreats.h"
#include "ActiveWorldModel.h"
#include "Door.h"
#include "TestBotSandbox.h"
#include "ArchiveBin.h"
#include "KeyFramer.h"
#include "BinaryBit.h"
#include "LightCycleMgr.h"
#include "LightCycleShared.h"
#include <set>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace
{
	// The damage of a volume brush is protected: a pointer to member through a derived class reads it.
	struct VolumeBrushDamage : public VolumeBrush
	{
		static float Get(VolumeBrush* pVolume) { return pVolume->*(&VolumeBrushDamage::m_fDamage); }
	};

	// A path end snaps to an AI volume nearer than this, on the floor plane.
	const float kVolumeSnap = 400.0f;
	// A point belongs to a volume if it is this much below or above the volume floor.
	const float kVolumeBelow = 64.0f;
	const float kVolumeAbove = 200.0f;

	const char* const s_aSkipClasses[] =
	{
		"Light", "DirLight", "ObjectLight", "LightGroup", "SoundFX", "SoundButeFX", "DynamicOccluderVolume", "CameraPoint",
		"SkyPointer", "WorldProperties", "AIRegion", "AIInformationVolume", "AIVolumePlayerInfo", "SpecialFX", "Speaker",
	};

	void AppendF(std::string& s, const char* szFormat, ...)
	{
		char szBuf[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		s += szBuf;
	}

	std::string JsonString(const char* sz)
	{
		std::string s = "\"";
		for (; sz && *sz; ++sz)
		{
			unsigned char c = (unsigned char)*sz;
			if (c == '"' || c == '\\') { s += '\\'; s += (char)c; }
			else if (c < 0x20) AppendF(s, "\\u%04x", c);
			else if (c >= 0x80) AppendF(s, "\\u%04x", c);
			else s += (char)c;
		}
		return s + "\"";
	}

	CPlayerObj* GetPlayer()
	{
		return CPlayerObj::GetPlayerObjList().empty() ? LTNULL : CPlayerObj::GetPlayerObjList().front();
	}

	std::string GetName(HOBJECT hObj)
	{
		char szName[128];
		if (!hObj || g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)) != LT_OK) return "";
		return szName;
	}

	std::string GetClass(HOBJECT hObj)
	{
		char szClass[64];
		szClass[0] = '\0';
		g_pLTServer->GetClassName(g_pLTServer->GetObjectClass(hObj), szClass, sizeof(szClass));
		return szClass;
	}

	Trigger* GetTrigger(HOBJECT hObj)
	{
		static HCLASS s_hTrigger = g_pLTServer->GetClass("Trigger");
		if (!hObj || !g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hTrigger)) return LTNULL;
		return (Trigger*)g_pLTServer->HandleToObject(hObj);
	}

	CCharacter* GetCharacter(HOBJECT hObj)
	{
		static HCLASS s_hCharacter = g_pLTServer->GetClass("CCharacter");
		if (!hObj || !g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hCharacter)) return LTNULL;
		return (CCharacter*)g_pLTServer->HandleToObject(hObj);
	}

	LTVector GetEyePos(CPlayerObj* pPlayer)
	{
		LTVector vPos, vDims;
		g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPos);
		g_pPhysicsLT->GetObjectDims(pPlayer->m_hObject, &vDims);
		vPos.y += vDims.y * 0.75f;
		return vPos;
	}

	// Only the world and the world models block a line of sight. A character has separate hit box objects.
	bool GeometryFilter(HOBJECT hObj, void* pUserData)
	{
		return hObj != (HOBJECT)pUserData && (IsMainWorld(hObj) || GetObjectType(hObj) == OT_WORLDMODEL);
	}

	// True if a segment from the point to the object hits nothing before the object.
	bool HasLineOfSight(const LTVector& vFrom, HOBJECT hTarget, HOBJECT hIgnore)
	{
		LTVector vTo;
		g_pLTServer->GetObjectPos(hTarget, &vTo);
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = GeometryFilter;
		query.m_pUserData = hIgnore;
		if (!g_pLTServer->IntersectSegment(&query, &info)) return true;
		return info.m_hObject == hTarget;
	}

	const char* AlignmentName(CharacterClass eClass)
	{
		switch (eClass)
		{
			case GOOD: return "good";
			case BAD: return "bad";
			case NEUTRAL: return "neutral";
			default: return "unknown";
		}
	}

	void SendReply(HCLIENT hClient, uint32 nId, bool bOk, HOBJECT hObj, const std::string& sText)
	{
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_TESTBOT);
		cMsg.Writeuint8(kTestBotMsg_Reply);
		cMsg.Writeuint32(nId);
		cMsg.Writeuint8(bOk ? 1 : 0);
		cMsg.WriteObject(hObj);
		cMsg.WriteString(sText.substr(0, kTestBotMaxText - 1).c_str());
		g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
	}

	// JSON has no NaN: a component that is not finite is written as null.
	void AppendNumber(std::string& s, float f)
	{
		if (std::isfinite(f))
			AppendF(s, "%.0f", f);
		else
			s += "null";
	}

	void AppendVector(std::string& s, const LTVector& v)
	{
		s += "[";
		AppendNumber(s, v.x);
		s += ",";
		AppendNumber(s, v.y);
		s += ",";
		AppendNumber(s, v.z);
		s += "]";
	}

	// The JSON object of one object, as seen from the player eye.
	std::string DescribeObject(HOBJECT hObj, CPlayerObj* pPlayer)
	{
		LTVector vPos, vDims;
		g_pLTServer->GetObjectPos(hObj, &vPos);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		std::string s = "{\"name\":" + JsonString(GetName(hObj).c_str()) + ",\"class\":" + JsonString(GetClass(hObj).c_str()) + ",\"pos\":";
		if (!std::isfinite(vPos.x) || !std::isfinite(vPos.y) || !std::isfinite(vPos.z))
			g_pLTServer->CPrint("TestBot: %s (%s) has a position that is not finite", GetName(hObj).c_str(), GetClass(hObj).c_str());
		AppendVector(s, vPos);
		s += ",\"dims\":";
		AppendVector(s, vDims);
		AppendF(s, ",\"visible\":%s,\"solid\":%s", (dwFlags & FLAG_VISIBLE) ? "true" : "false", (dwFlags & FLAG_SOLID) ? "true" : "false");
		if (pPlayer && hObj != pPlayer->m_hObject)
		{
			LTVector vEye = GetEyePos(pPlayer);
			s += ",\"dist\":";
			AppendNumber(s, vEye.Dist(vPos));
			AppendF(s, ",\"los\":%s", HasLineOfSight(vEye, hObj, pPlayer->m_hObject) ? "true" : "false");
		}
		Trigger* pTrigger = GetTrigger(hObj);
		if (pTrigger)
		{
			AppendF(s, ",\"locked\":%s,\"playerTrigger\":%s", pTrigger->IsLocked() ? "true" : "false", pTrigger->IsPlayerTriggerable() ? "true" : "false");
		}
		static HCLASS s_hDoor = g_pLTServer->GetClass("Door");
		if (s_hDoor && g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hDoor))
		{
			Door* pDoor = (Door*)g_pLTServer->HandleToObject(hObj);
			if (pDoor && pPlayer) AppendF(s, ",\"doorLocked\":%s,\"doorState\":%d", pDoor->IsLockedForCharacter(pPlayer->m_hObject) ? "true" : "false", pDoor->GetState());
			if (pDoor) AppendF(s, ",\"doorAge\":%.3f,\"doorTimes\":[%.3f,%.3f],\"doorEnds\":[%.1f,%.1f]", pDoor->GetMoveAge(), pDoor->GetPowerOnTime(), pDoor->GetPowerOffTime(),
				pDoor->GetOffPos().y, pDoor->GetOnPos().y);
		}
		if (GetClass(hObj) == "BinaryBit")
		{
			static const char* const s_aBitStates[] = { "powereddown", "goingtosocket", "on", "off" };
			BinaryBit* pBit = (BinaryBit*)g_pLTServer->HandleToObject(hObj);
			int nBitState = pBit ? (int)pBit->GetBitState() : -1;
			if (pBit) AppendF(s, ",\"bit\":\"%s\",\"bitLocked\":%s", nBitState >= 0 && nBitState < 4 ? s_aBitStates[nBitState] : "?", pBit->IsBitLocked() ? "true" : "false");
		}
		if (GetClass(hObj) == "CoreDump")
		{
			CoreDump* pDump = (CoreDump*)g_pLTServer->HandleToObject(hObj);
			if (pDump) AppendF(s, ",\"items\":%d,\"psetItems\":%u,\"gives\":[%.0f,%.0f]", pDump->GetNumItems(), (unsigned)pDump->GetPSetItems(), pDump->GetHitPoints(), pDump->GetEnergy());
		}
		if (GetClass(hObj) == "PatchRoutine")
		{
			PatchRoutine* pPatch = (PatchRoutine*)g_pLTServer->HandleToObject(hObj);
			if (pPatch) AppendF(s, ",\"gives\":[%d,%d]", pPatch->GetHealth(), pPatch->GetEnergy());
		}
		CCharacter* pChar = GetCharacter(hObj);
		if (pChar)
		{
			CDestructible* pDamage = pChar->GetDestructible();
			AppendF(s, ",\"health\":%.0f,\"dead\":%s", pDamage->GetHitPoints(), pChar->IsDead() ? "true" : "false");
			if (pPlayer && pChar != pPlayer)
			{
				AppendF(s, ",\"alignment\":\"%s\"", AlignmentName(GetRelativeAlignment(pPlayer->GetRelationSet(), pChar->GetRelationData())));
			}
			if (IsAI(hObj))
			{
				CAI* pAI = (CAI*)pChar;
				AppendF(s, ",\"aiState\":\"%s\"", pAI->GetState() ? pAI->GetState()->GetName() : "-");
			}
		}
		return s + "}";
	}

	bool IsSkippedClass(const std::string& sClass)
	{
		for (size_t i = 0; i < sizeof(s_aSkipClasses) / sizeof(s_aSkipClasses[0]); ++i)
		{
			if (sClass == s_aSkipClasses[i]) return true;
		}
		return sClass.compare(0, 6, "AINode") == 0 || sClass.compare(0, 8, "AIVolume") == 0;
	}

	std::string DescribeIdList(IDList* pList)
	{
		std::string s = "[";
		for (size_t n = 0; pList && n < pList->m_IDArray.size(); ++n)
		{
			AppendF(s, "%s%u", n ? "," : "", (unsigned)pList->m_IDArray[n]);
		}
		return s + "]";
	}

	std::string DescribeState(float fRadius)
	{
		CPlayerObj* pPlayer = GetPlayer();
		if (!pPlayer) return "{\"player\":null}";
		CDestructible* pDamage = pPlayer->GetDestructible();
		LTVector vPos;
		g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPos);
		std::string s = "{\"player\":{\"pos\":";
		AppendVector(s, vPos);
		AppendF(s, ",\"health\":%.0f,\"maxHealth\":%.0f,\"energy\":%.0f,\"maxEnergy\":%.0f,\"armor\":%.0f,\"psets\":%u,\"dead\":%s}",
			pDamage->GetHitPoints(), pDamage->GetMaxHitPoints(), pDamage->GetEnergy(), pDamage->GetMaxEnergy(), pDamage->GetArmorPoints(),
			(unsigned)pPlayer->GetPermissionSet(), pPlayer->IsDead() ? "true" : "false");
		s += ",\"objectives\":{\"current\":" + DescribeIdList(g_pGameServerShell->GetObjectives());
		s += ",\"optional\":" + DescribeIdList(g_pGameServerShell->GetOptionalObjectives());
		s += ",\"done\":" + DescribeIdList(g_pGameServerShell->GetCompletedObjectives()) + "}";

		std::vector<std::pair<float, HOBJECT> > aNear;
		// The inactive list holds the objects that sleep, for example most switches and doors.
		for (int nList = 0; nList < 2; ++nList)
		{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				if (hObj == pPlayer->m_hObject) continue;
				LTVector vObj;
				g_pLTServer->GetObjectPos(hObj, &vObj);
				float fDist = vObj.Dist(vPos);
				if (fDist > fRadius) continue;
				if (GetName(hObj).empty() && !GetCharacter(hObj)) continue;
				if (IsSkippedClass(GetClass(hObj))) continue;
				aNear.push_back(std::make_pair(fDist, hObj));
			}
		}
		std::sort(aNear.begin(), aNear.end());
		if (aNear.size() > 150) aNear.resize(150);
		s += ",\"nearby\":[";
		for (size_t i = 0; i < aNear.size(); ++i)
		{
			if (i) s += ",";
			s += DescribeObject(aNear[i].second, pPlayer);
		}
		return s + "]}";
	}

	struct PathVolume
	{
		AIVolume*	pVolume;
		LTVector	vMin;
		LTVector	vMax;
	};

	void GetVolumes(std::vector<PathVolume>& aVolumes, std::map<AIVolume*, int>& mapIndex)
	{
		if (!g_pAIVolumeMgr) return;
		for (uint32 i = 0; i < g_pAIVolumeMgr->GetNumVolumes(); ++i)
		{
			AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
			if (!pVolume || !pVolume->IsVolumeEnabled()) continue;
			const LTVector& a = pVolume->GetFrontTopLeft();
			const LTVector& b = pVolume->GetBackBottomRight();
			PathVolume vol;
			vol.pVolume = pVolume;
			vol.vMin = LTVector(LTMIN(a.x, b.x), LTMIN(a.y, b.y), LTMIN(a.z, b.z));
			vol.vMax = LTVector(LTMAX(a.x, b.x), LTMAX(a.y, b.y), LTMAX(a.z, b.z));
			mapIndex[pVolume] = (int)aVolumes.size();
			aVolumes.push_back(vol);
		}
	}

	// The flat distance from the point to the volume, or -1 if the point is too far above or below its floor.
	float VolumeDist(const PathVolume& vol, const LTVector& vPos)
	{
		float fAbove = vPos.y - vol.vMax.y;
		if (fAbove < -kVolumeBelow || fAbove > kVolumeAbove) return -1.0f;
		float dx = LTMAX(LTMAX(vol.vMin.x - vPos.x, 0.0f), vPos.x - vol.vMax.x);
		float dz = LTMAX(LTMAX(vol.vMin.z - vPos.z, 0.0f), vPos.z - vol.vMax.z);
		return (float)sqrt(dx * dx + dz * dz);
	}

	LTVector ClampToVolume(const PathVolume& vol, const LTVector& vPos)
	{
		return LTVector(LTCLAMP(vPos.x, vol.vMin.x, vol.vMax.x), vol.vMax.y, LTCLAMP(vPos.z, vol.vMin.z, vol.vMax.z));
	}

	void AppendPoints(std::string& sOut, const std::vector<LTVector>& aPoints)
	{
		sOut.clear();
		AppendF(sOut, "%u", (unsigned)aPoints.size());
		for (size_t i = 0; i < aPoints.size(); ++i)
		{
			AppendF(sOut, " %.0f %.0f %.0f", aPoints[i].x, aPoints[i].y, aPoints[i].z);
		}
	}

	// Dijkstra on the AI volumes. The volume graph of a level has several parts, so the search starts from
	// each volume near the start and ends in the best volume near the goal. The points are the midpoints of
	// the volume connections, then the goal. Without a volume path, the path is the straight line.
	bool FindPath(const LTVector& vFrom, const LTVector& vTo, std::string& sOut)
	{
		std::vector<PathVolume> aVolumes;
		std::map<AIVolume*, int> mapIndex;
		GetVolumes(aVolumes, mapIndex);
		size_t nCount = aVolumes.size();
		std::vector<float> aCost(nCount, -1.0f);
		std::vector<int> aPrev(nCount, -1);
		std::vector<LTVector> aEntry(nCount);
		std::vector<bool> aDone(nCount, false);
		bool bStart = false, bGoal = false;
		for (size_t i = 0; i < nCount; ++i)
		{
			float fDist = VolumeDist(aVolumes[i], vFrom);
			if (fDist >= 0.0f && fDist <= kVolumeSnap)
			{
				aCost[i] = 4.0f * fDist;
				aEntry[i] = ClampToVolume(aVolumes[i], vFrom);
				bStart = true;
			}
			float fGoal = VolumeDist(aVolumes[i], vTo);
			bGoal = bGoal || (fGoal >= 0.0f && fGoal <= kVolumeSnap);
		}
		std::vector<LTVector> aPoints;
		if (!bStart || !bGoal)
		{
			aPoints.push_back(vTo);
			AppendPoints(sOut, aPoints);
			AppendF(sOut, ";direct: the %s is off the AI volumes", !bStart ? "start" : "goal");
			return true;
		}
		for (;;)
		{
			int nBest = -1;
			for (size_t i = 0; i < nCount; ++i)
			{
				if (!aDone[i] && aCost[i] >= 0.0f && (nBest < 0 || aCost[i] < aCost[nBest])) nBest = (int)i;
			}
			if (nBest < 0) break;
			aDone[nBest] = true;
			AIVolume* pVolume = aVolumes[nBest].pVolume;
			for (uint32 n = 0; n < pVolume->GetNumNeighbors(); ++n)
			{
				AIVolumeNeighbor* pNeighbor = pVolume->GetNeighborByIndex(n);
				if (!pNeighbor) continue;
				std::map<AIVolume*, int>::iterator it = mapIndex.find(pNeighbor->GetVolume());
				if (it == mapIndex.end() || aDone[it->second]) continue;
				const LTVector& vMid = pNeighbor->GetConnectionMidpoint();
				float fCost = aCost[nBest] + aEntry[nBest].Dist(vMid);
				if (aCost[it->second] < 0.0f || fCost < aCost[it->second])
				{
					aCost[it->second] = fCost;
					aPrev[it->second] = nBest;
					aEntry[it->second] = vMid;
				}
			}
		}

		int nGoal = -1;
		float fGoalCost = 0.0f;
		for (size_t i = 0; i < nCount; ++i)
		{
			float fDist = VolumeDist(aVolumes[i], vTo);
			if (aCost[i] < 0.0f || fDist < 0.0f || fDist > kVolumeSnap) continue;
			float fCost = aCost[i] + aEntry[i].Dist(ClampToVolume(aVolumes[i], vTo)) + 4.0f * fDist;
			if (nGoal < 0 || fCost < fGoalCost)
			{
				nGoal = (int)i;
				fGoalCost = fCost;
			}
		}
		aPoints.push_back(vTo);
		if (nGoal < 0)
		{
			AppendPoints(sOut, aPoints);
			sOut += ";direct: no AI volume path";
			return true;
		}
		int nFirst = nGoal;
		for (int n = nGoal; aPrev[n] >= 0; n = aPrev[n])
		{
			aPoints.push_back(aEntry[n]);
			nFirst = aPrev[n];
		}
		if (VolumeDist(aVolumes[nFirst], vFrom) > 32.0f) aPoints.push_back(aEntry[nFirst]);
		std::reverse(aPoints.begin(), aPoints.end());
		AppendPoints(sOut, aPoints);
		AppendF(sOut, ";volumes %s to %s", ::ToString(aVolumes[nFirst].pVolume->GetName()), ::ToString(aVolumes[nGoal].pVolume->GetName()));
		return true;
	}

	bool Teleport(const char* szArgs, std::string& sOut)
	{
		ObjectCreateStruct theStruct;
		INIT_OBJECTCREATESTRUCT(theStruct);
		HCLASS hClass = g_pLTServer->GetClass("TeleportPoint");
		if (!hClass || sscanf(szArgs, "%f %f %f", &theStruct.m_Pos.x, &theStruct.m_Pos.y, &theStruct.m_Pos.z) != 3)
		{
			sOut = "setpos needs <x> <y> <z>";
			return false;
		}
		static int s_nPoint = 0;
		LTSNPrintF(theStruct.m_Name, sizeof(theStruct.m_Name), "LTTestBotTP%d", s_nPoint++);
		if (!g_pLTServer->CreateObject(hClass, &theStruct))
		{
			sOut = "cannot create a TeleportPoint";
			return false;
		}
		char szTeleport[128];
		LTSNPrintF(szTeleport, sizeof(szTeleport), "msg player (teleport %s)", theStruct.m_Name);
		g_pCmdMgr->Process(szTeleport, (HOBJECT)LTNULL, (HOBJECT)LTNULL);
		return true;
	}

	// The player triggers with a box of at least fMinSize on one flat side, within fRadius of (x, z):
	// "T <name> <x> <y> <z> <dx> <dy> <dz> <locked> <race end>" per line. A race end trigger ends the light cycles of the
	// player (a command with "endlightcycle"): the light cycle autopilot rides there.
	std::string DescribeTriggers(float x, float z, float fRadius, float fMinSize)
	{
		std::string s;
		for (int nList = 0; nList < 2; ++nList)
		{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				Trigger* pTrigger = GetTrigger(hObj);
				if (!pTrigger || !pTrigger->IsPlayerTriggerable()) continue;
				LTVector vPos, vDims;
				g_pLTServer->GetObjectPos(hObj, &vPos);
				g_pPhysicsLT->GetObjectDims(hObj, &vDims);
				if (LTMAX(vDims.x, vDims.z) * 2.0f < fMinSize) continue;
				if ((vPos.x - x) * (vPos.x - x) + (vPos.z - z) * (vPos.z - z) > fRadius * fRadius) continue;
				AppendF(s, "T %s %.0f %.0f %.0f %.0f %.0f %.0f %d %d\n", GetName(hObj).c_str(), vPos.x, vPos.y, vPos.z, vDims.x, vDims.y, vDims.z, pTrigger->IsLocked() ? 1 : 0,
					pTrigger->CommandContains("endlightcycle") ? 1 : 0);
			}
		}
		return s;
	}

	void HandleRequest(HCLIENT hClient, uint32 nId, const char* szRequest)
	{
		char szVerb[32] = "";
		int nUsed = 0;
		sscanf(szRequest, "%31s%n", szVerb, &nUsed);
		const char* szArgs = szRequest + nUsed;
		while (*szArgs == ' ') ++szArgs;
		std::string sVerb = szVerb;
		CPlayerObj* pPlayer = GetPlayer();
		std::string sOut;

		if (sVerb == "find" || sVerb == "obj")
		{
			HOBJECT hObj = LTNULL;
			if (FindNamedObject(szArgs, hObj, LTTRUE) != LT_OK || !hObj)
			{
				if (sVerb == "obj")
				{
					SendReply(hClient, nId, true, LTNULL, "{\"name\":" + JsonString(szArgs) + ",\"exists\":false}");
					return;
				}
				SendReply(hClient, nId, false, LTNULL, "no object named '" + std::string(szArgs) + "'");
				return;
			}
			if (sVerb == "obj")
			{
				std::string sDesc = DescribeObject(hObj, pPlayer);
				SendReply(hClient, nId, true, hObj, "{\"exists\":true," + sDesc.substr(1));
				return;
			}
			LTVector vPos, vDims;
			g_pLTServer->GetObjectPos(hObj, &vPos);
			g_pPhysicsLT->GetObjectDims(hObj, &vDims);
			AppendF(sOut, "%s %.1f %.1f %.1f %.1f %.1f %.1f", GetClass(hObj).c_str(), vPos.x, vPos.y, vPos.z, vDims.x, vDims.y, vDims.z);
			static HCLASS s_hActiveWorldModel = g_pLTServer->GetClass("ActiveWorldModel");
			if (pPlayer && g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hActiveWorldModel))
			{
				uint8 nNeeds = ((ActiveWorldModel*)g_pLTServer->HandleToObject(hObj))->GetPermissionSets();
				if ((pPlayer->GetPermissionSet() & nNeeds) != nNeeds)
					AppendF(sOut, " refused: the player has permission sets 0x%02x, the object needs 0x%02x", pPlayer->GetPermissionSet(), nNeeds);
			}
			if (GetClass(hObj) == "ArchiveBin")
			{
				ArchiveBin* pBin = (ArchiveBin*)g_pLTServer->HandleToObject(hObj);
				sOut += " psets";
				for (int i = 0; i < ARCHIVEBIN_MAX_ITEMS; ++i) AppendF(sOut, "%s%d", i ? "," : " ", pBin ? pBin->GetSlotPSet(i) : 0);
			}
			SendReply(hClient, nId, true, hObj, sOut);
			return;
		}
		if (sVerb == "path")
		{
			LTVector vFrom, vTo;
			if (sscanf(szArgs, "%f %f %f %f %f %f", &vFrom.x, &vFrom.y, &vFrom.z, &vTo.x, &vTo.y, &vTo.z) != 6)
			{
				SendReply(hClient, nId, false, LTNULL, "path needs two points");
				return;
			}
			bool bOk = FindPath(vFrom, vTo, sOut);
			SendReply(hClient, nId, bOk, LTNULL, sOut);
			return;
		}
		if (sVerb == "aipath")
		{
			// aipath <from x y z> <to x y z> <floor 0|1> <climb> <gap> <drop> [<excluded link>...]
			TestBotAIPath::Request req;
			int nFloor = 0, nArgsUsed = 0;
			if (sscanf(szArgs, "%f %f %f %f %f %f %d %f %f %f%n", &req.vFrom.x, &req.vFrom.y, &req.vFrom.z, &req.vTo.x, &req.vTo.y, &req.vTo.z,
				&nFloor, &req.fClimb, &req.fGap, &req.fDrop, &nArgsUsed) != 10)
			{
				SendReply(hClient, nId, false, LTNULL, "aipath needs two points, floor, climb, gap and drop");
				return;
			}
			req.bFloorGoal = nFloor != 0;
			char szLink[256];
			int nLinkUsed = 0;
			for (const char* sz = szArgs + nArgsUsed; sscanf(sz, "%255s%n", szLink, &nLinkUsed) == 1; sz += nLinkUsed) req.aExclude.push_back(szLink);
			bool bOk = TestBotAIPath::Find(pPlayer ? pPlayer->m_hObject : LTNULL, req, sOut);
			SendReply(hClient, nId, bOk, LTNULL, sOut);
			return;
		}
		if (sVerb == "aidata")
		{
			float fRadius = (float)atof(szArgs);
			SendReply(hClient, nId, true, LTNULL, TestBotThreats::DescribeAIData(pPlayer, fRadius > 0.0f ? fRadius : 3000.0f));
			return;
		}
		if (sVerb == "tally" && (strncmp(szArgs, "save ", 5) == 0 || strncmp(szArgs, "load ", 5) == 0))
		{
			const int nSlot = atoi(szArgs + 5);
			SendReply(hClient, nId, true, LTNULL, szArgs[0] == 's' ? TestBotThreats::SaveTally(nSlot) : TestBotThreats::LoadTally(nSlot));
			return;
		}
		if (sVerb == "tally")
		{
			SendReply(hClient, nId, true, LTNULL, TestBotThreats::DescribeTally());
			return;
		}
		if (sVerb == "threats" || sVerb == "cover")
		{
			float fRadius = (float)atof(szArgs);
			if (fRadius <= 0.0f) fRadius = 2000.0f;
			// threats <radius> [viewfrom <x> <y> <z>]: the Finder lines tell if each Finder would see that point.
			LTVector vViewFrom;
			const char* pszView = strstr(szArgs, "viewfrom");
			const bool bViewFrom = pszView && sscanf(pszView, "viewfrom %f %f %f", &vViewFrom.x, &vViewFrom.y, &vViewFrom.z) == 3;
			SendReply(hClient, nId, true, LTNULL, sVerb == "threats" ? TestBotThreats::Describe(pPlayer, fRadius, bViewFrom ? &vViewFrom : LTNULL) :TestBotThreats::DescribeCover(pPlayer, fRadius, strstr(szArgs, "finders") != LTNULL));
			return;
		}
		if (sVerb == "fireline")
		{
			// fireline <from x y z> <to x y z> [...]: one line for each pair.
			LTVector vFrom, vTo;
			int nPairUsed = 0;
			for (const char* sz = szArgs; sscanf(sz, "%f %f %f %f %f %f%n", &vFrom.x, &vFrom.y, &vFrom.z, &vTo.x, &vTo.y, &vTo.z, &nPairUsed) == 6; sz += nPairUsed)
			{
				sOut += TestBotThreats::DescribeFireLine(pPlayer, vFrom, vTo) + "\n";
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "seen")
		{
			// seen [why] <x y z> [...]: one line for each floor point. "why" adds the sight data of each AI.
			bool bWhy = strncmp(szArgs, "why ", 4) == 0;
			if (bWhy) szArgs += 4;
			LTVector vAt;
			int nUsed = 0;
			for (const char* sz = szArgs; sscanf(sz, "%f %f %f%n", &vAt.x, &vAt.y, &vAt.z, &nUsed) == 3; sz += nUsed)
			{
				sOut += TestBotThreats::DescribeSeen(pPlayer, vAt, bWhy) + "\n";
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "aivolumes")
		{
			// aivolumes <x y z> <radius>: one line per AI volume near the point: name type min max neighbors.
			LTVector vAt;
			float fRadius = 500.0f;
			if (sscanf(szArgs, "%f %f %f %f", &vAt.x, &vAt.y, &vAt.z, &fRadius) < 3)
			{
				SendReply(hClient, nId, false, LTNULL, "aivolumes needs a point");
				return;
			}
			std::vector<PathVolume> aVolumes;
			std::map<AIVolume*, int> mapIndex;
			GetVolumes(aVolumes, mapIndex);
			for (size_t i = 0; i < aVolumes.size(); ++i)
			{
				const PathVolume& vol = aVolumes[i];
				LTVector vNear(LTCLAMP(vAt.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vAt.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vAt.z, vol.vMin.z, vol.vMax.z));
				if (vNear.Dist(vAt) > fRadius) continue;
				AppendF(sOut, "%s %.0f %.0f %.0f %.0f %.0f %.0f", ::ToString(vol.pVolume->GetName()),
					vol.vMin.x, vol.vMin.y, vol.vMin.z, vol.vMax.x, vol.vMax.y, vol.vMax.z);
				AppendF(sOut, " type=%u w=%.1f doors=%d ->", (unsigned)vol.pVolume->GetVolumeType(), vol.pVolume->GetPathWeight(LTTRUE, LTFALSE), vol.pVolume->HasDoors() ? 1 : 0);
				for (uint32 n = 0; n < vol.pVolume->GetNumNeighbors(); ++n)
				{
					AIVolumeNeighbor* pNeighbor = vol.pVolume->GetNeighborByIndex(n);
					if (pNeighbor && pNeighbor->GetVolume()) AppendF(sOut, " %s", ::ToString(pNeighbor->GetVolume()->GetName()));
				}
				sOut += "\n";
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "explore")
		{
			// explore <first volume>: the AI volume graph and the objects that a walk can use, for the explore command.
			// "V <index> <min> <max> <neighbor indices>", then "O <class> <name> <pos> <dims> <a> <b>" (a core dump: items and
			// health; a patch routine: health and energy; a switch: its permission sets and 1 if the player has them).
			// "M <next index>" ends a page that the reply size cuts.
			int nFirst = atoi(szArgs);
			std::vector<PathVolume> aVolumes;
			std::map<AIVolume*, int> mapIndex;
			GetVolumes(aVolumes, mapIndex);
			const size_t kPageLimit = kTestBotMaxText - 2048;
			for (size_t i = (size_t)LTMAX(nFirst, 0); i < aVolumes.size(); ++i)
			{
				if (sOut.size() > kPageLimit)
				{
					AppendF(sOut, "M %u\n", (unsigned)i);
					SendReply(hClient, nId, true, LTNULL, sOut);
					return;
				}
				const PathVolume& vol = aVolumes[i];
				AppendF(sOut, "V %u %.0f %.0f %.0f %.0f %.0f %.0f", (unsigned)i, vol.vMin.x, vol.vMin.y, vol.vMin.z, vol.vMax.x, vol.vMax.y, vol.vMax.z);
				for (uint32 n = 0; n < vol.pVolume->GetNumNeighbors(); ++n)
				{
					AIVolumeNeighbor* pNeighbor = vol.pVolume->GetNeighborByIndex(n);
					std::map<AIVolume*, int>::const_iterator it = pNeighbor ? mapIndex.find(pNeighbor->GetVolume()) : mapIndex.end();
					if (it != mapIndex.end()) AppendF(sOut, " %d", it->second);
				}
				sOut += "\n";
			}
			static HCLASS s_hSwitch = g_pLTServer->GetClass("Switch");
			static HCLASS s_hExit = g_pLTServer->GetClass("ExitTrigger");
			for (int nList = 0; nList < 2 && pPlayer; ++nList)
			{
				HOBJECT hObj = LTNULL;
				while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
				{
					HCLASS hClass = g_pLTServer->GetObjectClass(hObj);
					std::string sClass = GetClass(hObj);
					int nA = 0, nB = 0;
					if (sClass == "CoreDump")
					{
						CoreDump* pDump = (CoreDump*)g_pLTServer->HandleToObject(hObj);
						if (!pDump) continue;
						// The items that the player lacks: a permission set that it has already gives nothing.
						uint8 nOwned = pDump->GetPSetItems() & pPlayer->GetPermissionSet();
						int nOwnedCount = 0;
						for (; nOwned; nOwned &= (uint8)(nOwned - 1)) ++nOwnedCount;
						nA = pDump->GetNumItems() - nOwnedCount;
						nB = (int)pDump->GetHitPoints();
					}
					else if (sClass == "PatchRoutine")
					{
						PatchRoutine* pPatch = (PatchRoutine*)g_pLTServer->HandleToObject(hObj);
						if (!pPatch) continue;
						nA = pPatch->GetHealth();
						nB = pPatch->GetEnergy();
					}
					else if (s_hSwitch && g_pLTServer->IsKindOf(hClass, s_hSwitch))
					{
						nA = ((ActiveWorldModel*)g_pLTServer->HandleToObject(hObj))->GetPermissionSets();
						nB = (pPlayer->GetPermissionSet() & nA) == nA ? 1 : 0;
					}
					else if (!(s_hExit && g_pLTServer->IsKindOf(hClass, s_hExit)) && sClass != "ArchiveBin")
					{
						continue;
					}
					if (sOut.size() > kTestBotMaxText - 256) break;
					LTVector vPos, vDims;
					g_pLTServer->GetObjectPos(hObj, &vPos);
					g_pPhysicsLT->GetObjectDims(hObj, &vDims);
					AppendF(sOut, "O %s %s %.0f %.0f %.0f %.0f %.0f %.0f %d %d\n", (s_hExit && g_pLTServer->IsKindOf(hClass, s_hExit)) ? "ExitTrigger" : sClass.c_str(),
						GetName(hObj).empty() ? "-" : GetName(hObj).c_str(), vPos.x, vPos.y, vPos.z, vDims.x, vDims.y, vDims.z, nA, nB);
				}
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "notes")
		{
			// The build notes that the player can take within the radius: "N <name> x y z <distance> <line of sight>".
			float fRadius = (float)atof(szArgs);
			if (fRadius <= 0.0f) fRadius = 400.0f;
			static HCLASS s_hNote = g_pLTServer->GetClass("BuildNote");
			LTVector vEye = pPlayer ? GetEyePos(pPlayer) : LTVector(0.0f, 0.0f, 0.0f);
			// A build note has no update: it is in the list of the inactive objects.
			for (int nList = 0; nList < 2 && pPlayer && s_hNote; ++nList)
			{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				if (!g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hNote)) continue;
				uint32 dwUser = 0;
				g_pCommonLT->GetObjectFlags(hObj, OFT_User, dwUser);
				if (!(dwUser & USRFLG_CAN_ACTIVATE)) continue;
				LTVector vPos;
				g_pLTServer->GetObjectPos(hObj, &vPos);
				float fDist = vEye.Dist(vPos);
				if (fDist > fRadius) continue;
				AppendF(sOut, "N %s %.0f %.0f %.0f %.0f %d\n", GetName(hObj).c_str(), vPos.x, vPos.y, vPos.z, fDist, HasLineOfSight(vEye, hObj, pPlayer->m_hObject) ? 1 : 0);
			}
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "staticwm")
		{
			// The world models that never move: class WorldModel and no key framer moves them. A crate, a rail or a glass
			// pane at mid height blocks the walk as a wall does. One line each: "<name> x y z dx dy dz".
			static HCLASS s_hKeyFramer = g_pLTServer->GetClass("KeyFramer");
			std::set<HOBJECT> moved;
			for (int nList = 0; nList < 2; ++nList)
			{
				HOBJECT hObj = LTNULL;
				while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
				{
					if (!s_hKeyFramer || !g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hKeyFramer)) continue;
					ConParse parse;
					parse.Init(((KeyFramer*)g_pLTServer->HandleToObject(hObj))->GetObjectNames());
					while (g_pCommonLT->Parse(&parse) == LT_OK)
					{
						if (parse.m_nArgs < 1 || !parse.m_Args[0]) continue;
						ObjArray<HOBJECT, MAX_OBJECT_ARRAY_SIZE> objArray;
						g_pLTServer->FindNamedObjects(parse.m_Args[0], objArray);
						for (uint32 i = 0; i < objArray.NumObjects(); ++i) moved.insert(objArray.GetObject(i));
					}
				}
			}
			int nCount = 0;
			for (int nList = 0; nList < 2; ++nList)
			{
				HOBJECT hObj = LTNULL;
				while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
				{
					uint32 nType = OT_NORMAL;
					g_pCommonLT->GetObjectType(hObj, &nType);
					if (nType != OT_WORLDMODEL || GetClass(hObj) != "WorldModel" || moved.count(hObj)) continue;
					uint32 dwFlags = 0;
					g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
					if (!(dwFlags & FLAG_SOLID)) continue;
					if (sOut.size() > kTestBotMaxText - 128) break;
					LTVector vPos, vDims;
					g_pLTServer->GetObjectPos(hObj, &vPos);
					g_pPhysicsLT->GetObjectDims(hObj, &vDims);
					AppendF(sOut, "%s %.1f %.1f %.1f %.1f %.1f %.1f\n", GetName(hObj).empty() ? "-" : GetName(hObj).c_str(), vPos.x, vPos.y, vPos.z, vDims.x, vDims.y, vDims.z);
					++nCount;
				}
			}
			AppendF(sOut, "count %d, moved by a key framer %d\n", nCount, (int)moved.size());
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "state")
		{
			float fRadius = (float)atof(szArgs);
			SendReply(hClient, nId, true, LTNULL, DescribeState(fRadius > 0.0f ? fRadius : 1500.0f));
			return;
		}
		if (sVerb == "triggers")
		{
			float x = 0.0f, z = 0.0f, fRadius = 0.0f, fMinSize = 0.0f;
			sscanf(szArgs, "%f %f %f %f", &x, &z, &fRadius, &fMinSize);
			SendReply(hClient, nId, true, LTNULL, DescribeTriggers(x, z, fRadius, fMinSize));
			return;
		}
		if (sVerb == "hazards")
		{
			// One line per volume brush that damages, near the player: name x0 y0 z0 x1 y1 z1 on|off; then one line per teleport pad.
			const float kPadHalfWidth = 96.0f;
			float fRadius = (float)atof(szArgs);
			LTVector vPos(0.0f, 0.0f, 0.0f);
			if (pPlayer) g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPos);
			HCLASS hVolumeClass = g_pLTServer->GetClass("VolumeBrush");
			for (int nList = 0; nList < 2; ++nList)
			{
				HOBJECT hObj = LTNULL;
				while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
				{
					if (!g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), hVolumeClass)) continue;
					VolumeBrush* pVolume = (VolumeBrush*)g_pLTServer->HandleToObject(hObj);
					if (!pVolume || VolumeBrushDamage::Get(pVolume) <= 0.0f) continue;
					LTVector vObj, vDims;
					g_pLTServer->GetObjectPos(hObj, &vObj);
					g_pPhysicsLT->GetObjectDims(hObj, &vDims);
					if (fRadius > 0.0f && vObj.Dist(vPos) > fRadius + vDims.Mag()) continue;
					AppendF(sOut, "%s %.0f %.0f %.0f %.0f %.0f %.0f %s\n", GetName(hObj).empty() ? "-" : GetName(hObj).c_str(),
						vObj.x - vDims.x, vObj.y - vDims.y, vObj.z - vDims.z, vObj.x + vDims.x, vObj.y + vDims.y, vObj.z + vDims.z,
						pVolume->GetHidden() ? "off" : "on");
				}
			}
			// The data stream pads stand on their TeleportPoint: a fight must not step onto one. State "pad".
			HCLASS hTeleportClass = g_pLTServer->GetClass("TeleportPoint");
			for (int nList = 0; nList < 2 && hTeleportClass; ++nList)
			{
				HOBJECT hObj = LTNULL;
				while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
				{
					if (!g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), hTeleportClass)) continue;
					LTVector vObj;
					g_pLTServer->GetObjectPos(hObj, &vObj);
					if (fRadius > 0.0f && vObj.Dist(vPos) > fRadius) continue;
					AppendF(sOut, "%s %.0f %.0f %.0f %.0f %.0f %.0f pad\n", GetName(hObj).empty() ? "-" : GetName(hObj).c_str(),
						vObj.x - kPadHalfWidth, vObj.y - 160.0f, vObj.z - kPadHalfWidth, vObj.x + kPadHalfWidth, vObj.y + 60.0f, vObj.z + kPadHalfWidth);
				}
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "cameras")
		{
			// One line for each Camera that is on: name and whether the player can skip it.
			for (HOBJECT hObj = g_pLTServer->GetNextObject(LTNULL); hObj; hObj = g_pLTServer->GetNextObject(hObj))
			{
				if (!IsKindOf(hObj, "Camera")) continue;
				Camera* pCamera = (Camera*)g_pLTServer->HandleToObject(hObj);
				if (!pCamera || !pCamera->IsOn()) continue;
				AppendF(sOut, "%s %d\n", GetName(hObj).empty() ? "-" : GetName(hObj).c_str(), pCamera->CanSkip() ? 1 : 0);
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "enemies")
		{
			// One line per live AI that is hostile to the player: name x y z distance line-of-sight.
			float fRadius = (float)atof(szArgs);
			CTList<CCharacter*>* pList = pPlayer ? g_pCharacterMgr->GetCharacterList(CCharacterMgr::kList_AIs) : LTNULL;
			LTVector vEye = pPlayer ? GetEyePos(pPlayer) : LTVector(0.0f, 0.0f, 0.0f);
			for (CCharacter** ppChar = pList ? pList->GetItem(TLIT_FIRST) : LTNULL; ppChar; ppChar = pList->GetItem(TLIT_NEXT))
			{
				CCharacter* pChar = *ppChar;
				if (!pChar || pChar->IsDead() || GetRelativeAlignment(pPlayer->GetRelationSet(), pChar->GetRelationData()) != BAD) continue;
				LTVector vPos;
				g_pLTServer->GetObjectPos(pChar->m_hObject, &vPos);
				if (fRadius > 0.0f && vPos.Dist(vEye) > fRadius) continue;
				AppendF(sOut, "%s %.0f %.0f %.0f %.0f %d\n", GetName(pChar->m_hObject).empty() ? "-" : GetName(pChar->m_hObject).c_str(), vPos.x, vPos.y, vPos.z,
					vPos.Dist(vEye), HasLineOfSight(vEye, pChar->m_hObject, pPlayer->m_hObject) ? 1 : 0);
			}
			SendReply(hClient, nId, true, LTNULL, sOut);
			return;
		}
		if (sVerb == "cmd" || sVerb == "asplayer")
		{
			if (!g_pCmdMgr->IsValidCmd(szArgs))
			{
				SendReply(hClient, nId, false, LTNULL, "not a valid level command");
				return;
			}
			ILTBaseClass* pSender = (sVerb == "asplayer") ? (ILTBaseClass*)pPlayer : LTNULL;
			g_pCmdMgr->Process(szArgs, pSender, (ILTBaseClass*)LTNULL);
			SendReply(hClient, nId, true, LTNULL, "");
			return;
		}
		{
			bool bOk = false;
			HOBJECT hObj = LTNULL;
			if (TestBotSandbox::Handle(sVerb, szArgs, pPlayer, bOk, sOut, hObj))
			{
				SendReply(hClient, nId, bOk, hObj, sOut);
				return;
			}
		}
		if (sVerb == "setpos")
		{
			bool bOk = Teleport(szArgs, sOut);
			SendReply(hClient, nId, bOk, LTNULL, sOut);
			return;
		}
		SendReply(hClient, nId, false, LTNULL, "unknown request '" + sVerb + "'");
	}
}

// True if the message unlocks a trigger that the player can walk into. Only a single target is checked.
static bool IsWalkInUnlock(const char* szTargets, const char* szMsg)
{
	if (!szTargets || !szMsg || strnicmp(szMsg, "unlock", 6) != 0 || strchr(szTargets, ' ')) return false;
	HOBJECT hObj = LTNULL;
	if (FindNamedObject(szTargets, hObj, LTTRUE) != LT_OK) return false;
	Trigger* pTrigger = GetTrigger(hObj);
	return pTrigger && pTrigger->IsPlayerTriggerable();
}

bool TestBotServer::IsEnabled()
{
	static const char* s_szFile = getenv("LT_TESTBOT");
	return s_szFile && s_szFile[0];
}

void TestBotServer::OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	if (!IsEnabled()) return;
	uint8 nType = pMsg->Readuint8();
	if (nType != kTestBotMsg_Request) return;
	uint32 nId = pMsg->Readuint32();
	static char s_szRequest[kTestBotMaxText];
	pMsg->ReadString(s_szRequest, sizeof(s_szRequest));
	HandleRequest(hSender, nId, s_szRequest);
}

void TestBotServer::OnLevelMsg(ILTBaseClass* pSender, ILTBaseClass* pOwner, const char* szTargets, const char* szMsg)
{
	if (!IsEnabled()) return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_TESTBOT);
	cMsg.Writeuint8(kTestBotMsg_LevelMsg);
	cMsg.WriteString(pSender ? GetName(pSender->m_hObject).c_str() : "");
	cMsg.WriteString(pOwner && pOwner != pSender ? GetName(pOwner->m_hObject).c_str() : "");
	cMsg.WriteString(szTargets ? szTargets : "");
	cMsg.WriteString(szMsg ? szMsg : "");
	cMsg.Writeuint8(IsWalkInUnlock(szTargets, szMsg) ? kTestBotLevelMsg_WalkIn : 0);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

void TestBotServer::Update()
{
	static float s_fLastSend = -1.0f;
	static uint32 s_nLastSign = 0;
	if (IsEnabled()) TestBotThreats::UpdateTally(GetPlayer());
	if (!IsEnabled() || !g_pLightCycleMgr || !g_pAIVolumeMgr || !g_pAIVolumeMgr->IsInitialized()) return;
	CPlayerObj* pPlayer = GetPlayer();
	if (!pPlayer || !g_pLightCycleMgr->IsCyclist(pPlayer->m_hObject))
	{
		s_fLastSend = -1.0f;
		return;
	}
	const uint32 nVolumes = LTMIN(g_pAIVolumeMgr->GetNumVolumes(), (uint32)0xffff);
	uint32 nSign = nVolumes * 2654435761u;
	for (uint32 i = 0; i < nVolumes; ++i)
	{
		const AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
		if (pVolume && pVolume->IsVolumeEnabled()) nSign = (nSign ^ (i + 1)) * 16777619u;
	}
	const float fNow = g_pLTServer->GetTime();
	if (s_fLastSend >= 0.0f && fNow >= s_fLastSend && fNow - s_fLastSend < 1.0f && nSign == s_nLastSign) return;
	s_fLastSend = fNow;
	s_nLastSign = nSign;
	// Retail 0x1000a6d0 and 0x1000a660 read the XZ box of the top corners: x from FrontTopLeft to FrontTopRight, z from BackTopLeft
	// to FrontTopLeft.
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_AI_VOLUMES);
	cMsg.Writeuint16((uint16)nVolumes);
	for (uint32 i = 0; i < nVolumes; ++i)
	{
		const AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
		const bool bOn = pVolume && pVolume->IsVolumeEnabled();
		cMsg.Writefloat(pVolume ? pVolume->GetFrontTopLeft().x : 0.0f);
		cMsg.Writefloat(pVolume ? pVolume->GetBackTopLeft().z : 0.0f);
		cMsg.Writefloat(pVolume ? pVolume->GetFrontTopRight().x : 0.0f);
		cMsg.Writefloat(pVolume ? pVolume->GetFrontTopLeft().z : 0.0f);
		cMsg.Writeuint8(bOn ? 1 : 0);
	}
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}
