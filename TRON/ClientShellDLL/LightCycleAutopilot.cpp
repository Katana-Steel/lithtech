#include "Stdafx.h"
#include "LightCycleAutopilot.h"
#include "LightCycleClientMgr.h"
#include "CommandIDs.h"
#include "LightCycleShared.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "GameClientShell.h"
#include "ClientUtilities.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

namespace
{
	const float kReactTime		= 0.12f;	// the front sensor looks this many seconds ahead
	const float kMinTurnGap		= 0.25f;	// seconds between two turns, except with the front blocked
	const float kWanderMin		= 1.5f;		// seconds between two free turns
	const float kWanderMax		= 5.0f;
	const float kWanderFreeTime	= 1.0f;		// a free turn needs this many seconds of free road on its side
	const float kFarSensorScale	= 10.0f;	// as the AI far side sensors: FrontSensorDist * 10
	const float kLongSense		= 20000.0f;	// a turn compares the free road of the two sides up to this distance
	const float kOpenSideChance	= 0.75f;	// a free turn goes to the more open side with this chance
	const float kRiderAheadTime	= 0.4f;		// a rider in the lane band up to this many seconds of road ahead,
	const float kRiderBehind	= 300.0f;	// or up to this distance behind, makes the cycle turn away
	const float kRiderLaneWidth	= 400.0f;

	const float kGoalReached	= 400.0f;	// a waypoint nearer than this is reached
	const float kGoalAhead		= 0.5f;		// the goal is ahead if its direction is within 60 degrees of the heading
	const float kRiderPathTime	= 2.0f;		// the planner sees the path of a rider for this many seconds
	const float kOwnTrailSkip	= 240.0f;	// the newest part of the own trail is behind the cycle: the planner skips it

	int PlanHeading(float fYaw)
	{
		float x = sinf(fYaw), z = cosf(fYaw);
		if (fabsf(x) >= fabsf(z)) return x >= 0.0f ? 0 : 2;
		return z >= 0.0f ? 1 : 3;
	}

	LTVector YawDir(float fYaw)
	{
		return LTVector(sinf(fYaw), 0.0f, cosf(fYaw));
	}
}

CLightCycleAutopilot::CLightCycleAutopilot()
{
	m_nLeg = -1;
	m_nRides = 0;
	m_nBotRoute = 0;
	m_bRidersSeen = false;
	m_bRidersDownDone = false;
	m_fLastTurnTime = -1.0f;
	m_fNextWanderTime = -1.0f;
	m_bArenaNext = false;
}

namespace
{
	std::string s_sBotRoute;
	bool s_bBotRide = false;
	bool s_bBotFight = false;
	bool s_bRebuildArena = false;
	int s_nBotRoute = 0;
}

bool CLightCycleAutopilot::IsEnabled()
{
	static const char* s_szAutopilot = getenv("LT_LC_AUTOPILOT");
	return (s_szAutopilot && atoi(s_szAutopilot) != 0) || !s_sBotRoute.empty() || s_bBotRide;
}

void CLightCycleAutopilot::SetBotRoute(const char* szFile)
{
	s_sBotRoute = szFile ? szFile : "";
	s_nBotRoute++;
}

void CLightCycleAutopilot::SetBotRide(bool bOn)
{
	s_bBotRide = bOn;
}

void CLightCycleAutopilot::SetBotFight(bool bOn)
{
	s_bBotFight = bOn;
}

void CLightCycleAutopilot::RebuildArena()
{
	s_bRebuildArena = true;
}

const char* CLightCycleAutopilot::GetRouteFile()
{
	return s_sBotRoute.empty() ? getenv("LT_LC_ROUTE") : s_sBotRoute.c_str();
}

void CLightCycleAutopilot::Reset()
{
	m_fLastTurnTime = -1.0f;
	m_fNextWanderTime = -1.0f;
	m_Arena.Reset();
	m_ArenaNext.Reset();
	m_bArenaNext = false;
	if (!IsEnabled()) return;
	// A new ride (a race or a retry) has its exit locked again: the test sets the goal after the unlock.
	g_pLTClient->RunConsoleString("LTAutopilotGoal \"\"");
	g_pLTClient->RunConsoleString("LTAutopilotLeg \"\"");

	// The route starts at the start point of the level: a retry starts at a checkpoint, off the route.
	if (m_nBotRoute != s_nBotRoute)
	{
		m_nBotRoute = s_nBotRoute;
		m_nRides = 0;
	}
	m_nRides++;
	m_nLeg = -1;
	m_sLegCmd.clear();
	m_bRidersSeen = false;
	m_bRidersDownDone = false;
	if (!GetRouteFile()) return;
	if (m_nRides > 1)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: ride %d starts off the route; the route stops", m_nRides);
		return;
	}
	if (LoadRoute()) StartLeg(0);
}

void CLightCycleAutopilot::Update(CLightCycleClientMgr& cycleMgr)
{
	const LIGHTCYCLE_TYPE* pType = cycleMgr.GetLocalType();
	if (!pType) return;

	if (m_nLeg >= 0)
	{
		if (cycleMgr.GetLocalPowerup() != kLCPowerup_None) cycleMgr.ActivatePowerup();
		UpdateRoute(cycleMgr);
		if (m_nLeg >= 0) return;
	}

	float fNow = g_pLTClient->GetTime();
	if (m_fNextWanderTime < 0.0f) m_fNextWanderTime = fNow + GetRandom(kWanderMin, kWanderMax);

	if (s_bBotFight && m_nLeg < 0)
	{
		if (s_bRebuildArena)
		{
			s_bRebuildArena = false;
			m_ArenaNext.Reset();
			m_bArenaNext = true;
		}
		if (m_bArenaNext)
		{
			int nNextTurn = 0;
			std::string sNextWhy;
			if (m_ArenaNext.Update(cycleMgr, false, 1.0f, kMinTurnGap, nNextTurn, sNextWhy))
			{
				std::swap(m_Arena, m_ArenaNext);
				m_ArenaNext.Reset();
				m_bArenaNext = false;
				g_pLTClient->CPrint("LTCYCLE arena: the new grid steers now");
			}
		}
		int nTurn = 0;
		std::string sWhy;
		const float fTurnWait = m_fLastTurnTime < 0.0f ? 0.0f : LTMAX(kMinTurnGap - (fNow - m_fLastTurnTime), 0.0f);
		if (m_Arena.Update(cycleMgr, fTurnWait <= 0.0f, fTurnWait, kMinTurnGap, nTurn, sWhy))
		{
			if (nTurn) Turn(cycleMgr, nTurn > 0, sWhy.c_str());
			return;
		}
		// The grid of the arena is not ready: the sensor rules steer, and a powerup waits.
	}
	else if (cycleMgr.GetLocalPowerup() != kLCPowerup_None) cycleMgr.ActivatePowerup();

	float fSpeed = cycleMgr.GetLocalSpeed();
	float fMove = fSpeed * g_pGameClientShell->GetFrameTime();
	float fYaw = g_pPlayerMgr->GetPlayerYaw();
	float fFrontDist = LTMAX(3.0f * fMove, fSpeed * kReactTime);
	float fSideDist = pType->fFrontSensorDist * kFarSensorScale;

	float fFrontFree = cycleMgr.SenseLocal(YawDir(fYaw), fFrontDist);
	bool bFrontBlocked = fFrontFree < fFrontDist;
	bool bMayTurn = m_fLastTurnTime < 0.0f || fNow - m_fLastTurnTime >= kMinTurnGap;

	// A rider near and ahead can cut across the road: turn away from its side.
	LTVector vRider;
	bool bRiderNear = false;
	if (bMayTurn && cycleMgr.GetNearestRider(vRider))
	{
		LTVector vToRider = vRider - cycleMgr.GetLocalFloorPoint();
		vToRider.y = 0.0f;
		float fAhead = vToRider.Dot(YawDir(fYaw));
		float fSide = vToRider.Dot(YawDir(fYaw + MATH_HALFPI));
		bRiderNear = fabsf(fSide) < kRiderLaneWidth && fAhead > -kRiderBehind && fAhead < fSpeed * kRiderAheadTime;
		if (bRiderNear)
		{
			bool bRiderRight = fSide > 0.0f;
			float fAway = cycleMgr.SenseLocal(YawDir(fYaw + (bRiderRight ? -MATH_HALFPI : MATH_HALFPI)), kLongSense);
			if (fAway >= fSpeed * kWanderFreeTime)
			{
				Turn(cycleMgr, !bRiderRight, "rider near");
				return;
			}
		}
	}

	LTVector vGoal;
	bool bGoal = GetGoal(cycleMgr.GetLocalFloorPoint(), vGoal);
	if (bGoal && !bFrontBlocked && bMayTurn)
	{
		LTVector vToGoal = vGoal - cycleMgr.GetLocalFloorPoint();
		vToGoal.y = 0.0f;
		float fGoalDist = vToGoal.Mag();
		float fAhead = vToGoal.Dot(YawDir(fYaw));
		float fSide = vToGoal.Dot(YawDir(fYaw + MATH_HALFPI));
		if (fAhead < kGoalAhead * fGoalDist)
		{
			bool bRight = fSide > 0.0f;
			float fFree = cycleMgr.SenseLocal(YawDir(fYaw + (bRight ? MATH_HALFPI : -MATH_HALFPI)), kLongSense);
			if (fFree >= LTMIN(fabsf(fSide), fSpeed * kWanderFreeTime))
			{
				Turn(cycleMgr, bRight, "goal");
			}
		}
		if (!bFrontBlocked) return;
	}

	if (!bFrontBlocked && !(bMayTurn && fNow >= m_fNextWanderTime)) return;

	float fRight = cycleMgr.SenseLocal(YawDir(fYaw + MATH_HALFPI), kLongSense);
	float fLeft = cycleMgr.SenseLocal(YawDir(fYaw - MATH_HALFPI), kLongSense);

	if (bFrontBlocked)
	{
		// A side with less road than the front only makes the cycle turn again at the next frame.
		if (LTMAX(fRight, fLeft) > fFrontFree) Turn(cycleMgr, fRight >= fLeft, "front blocked");
		return;
	}

	m_fNextWanderTime = fNow + GetRandom(kWanderMin, kWanderMax);
	bool bRight = (fRight >= fLeft) == (GetRandom(0.0f, 1.0f) < kOpenSideChance);
	float fFree = bRight ? fRight : fLeft;
	if (fFree >= LTMIN(fSideDist, fSpeed * kWanderFreeTime))
	{
		Turn(cycleMgr, bRight, "free turn");
	}
}

// LTAutopilotGoal = "x z [x z ...]": waypoints on the floor. A reached waypoint is dropped from the variable.
bool CLightCycleAutopilot::GetGoal(const LTVector& vPos, LTVector& vGoal)
{
	char szGoal[256] = "";
	GetConsoleString("LTAutopilotGoal", szGoal, "");
	float fX = 0.0f, fZ = 0.0f;
	int nUsed = 0;
	if (sscanf(szGoal, " %f %f%n", &fX, &fZ, &nUsed) < 2) return false;

	vGoal = LTVector(fX, vPos.y, fZ);
	if (vGoal.Dist(vPos) < kGoalReached)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot reaches the waypoint (%.0f %.0f)", fX, fZ);
		char szCmd[300];
		snprintf(szCmd, sizeof(szCmd), "LTAutopilotGoal \"%s\"", szGoal + nUsed);
		g_pLTClient->RunConsoleString(szCmd);
	}
	return true;
}

void CLightCycleAutopilot::Turn(CLightCycleClientMgr& cycleMgr, bool bRight, const char* szReason)
{
	m_fLastTurnTime = g_pLTClient->GetTime();
	{
		LTVector vP = cycleMgr.GetLocalFloorPoint();
		LightCycleTrace("\"k\":\"turn\",\"x\":%.1f,\"z\":%.1f,\"dir\":%d,\"v\":%.0f,\"why\":\"%s\"", vP.x, vP.z, bRight ? 1 : -1, cycleMgr.GetLocalSpeed(), szReason);
	}
	if (cycleMgr.IsDebug())
	{
		LTVector vPoint = cycleMgr.GetLocalFloorPoint();
		g_pLTClient->CPrint("LTCYCLE autopilot turns %s (%s) at (%.0f %.0f)", bRight ? "right" : "left", szReason, vPoint.x, vPoint.z);
	}
	g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->OnCommandOn(bRight ? COMMAND_ID_RIGHT : COMMAND_ID_LEFT);
}


bool CLightCycleAutopilot::LoadRoute()
{
	const char* szFile = GetRouteFile();
	FILE* pFile = fopen(szFile, "r");
	if (!pFile)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: cannot read %s", szFile);
		return false;
	}
	m_aLegs.clear();
	bool bGrid = false;
	char szLine[8192];
	while (fgets(szLine, sizeof(szLine), pFile))
	{
		char* szBar = strchr(szLine, '|');
		if (!szBar) continue;
		std::string sName(szLine, szBar - szLine);
		char* szPts = szBar + 1;
		szPts[strcspn(szPts, "\r\n")] = 0;
		if (sName == "grid")
		{
			std::string sError;
			bGrid = m_Driver.Planner().LoadGrid(szPts, sError);
			if (!bGrid) g_pLTClient->CPrint("LTCYCLE autopilot route: %s", sError.c_str());
			continue;
		}
		RouteLeg leg;
		leg.sName = sName;
		leg.eKind = RouteLeg::kPath;
		leg.bRidersDown = false;
		if (!strncmp(szPts, "loop ", 5)) leg.eKind = RouteLeg::kLoop;
		else if (!strncmp(szPts, "hold ", 5)) leg.eKind = RouteLeg::kHold;
		else if (!strncmp(szPts, "exit ", 5)) leg.eKind = RouteLeg::kExit;
		if (leg.eKind != RouteLeg::kPath) szPts += 5;
		// Parts after ';': "closed" boxes and the "region" of a hold.
		char* szPart = strchr(szPts, ';');
		if (szPart) *szPart++ = 0;
		while (szPart)
		{
			char* szNext = strchr(szPart, ';');
			if (szNext) *szNext++ = 0;
			char szWord[16] = "";
			int nUsed = 0;
			sscanf(szPart, " %15s%n", szWord, &nUsed);
			if (!strcmp(szWord, "riders-down") && leg.eKind == RouteLeg::kExit)
			{
				leg.bRidersDown = true;
				szPart = szNext;
				continue;
			}
			if (strcmp(szWord, "region") && strcmp(szWord, "closed"))
			{
				g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s has an unknown part \"%s\"; the autopilot does not use it", sName.c_str(), szWord);
				szPart = szNext;
				continue;
			}
			std::vector<float>& aOut = !strcmp(szWord, "region") ? leg.aRegion : leg.aClosed;
			float f;
			const char* sz = szPart + nUsed;
			while (sscanf(sz, " %f%n", &f, &nUsed) == 1)
			{
				aOut.push_back(f);
				sz += nUsed;
			}
			szPart = szNext;
		}
		float fX, fZ;
		int nUsed;
		while (sscanf(szPts, " %f %f%n", &fX, &fZ, &nUsed) == 2)
		{
			LCPlanPoint p;
			p.x = fX;
			p.z = fZ;
			leg.aPoints.push_back(p);
			szPts += nUsed;
		}
		if (leg.eKind == RouteLeg::kHold ? leg.aPoints.size() != 2 : leg.aPoints.size() < 2)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s has bad points; the route ends before it", leg.sName.c_str());
			break;
		}
		m_aLegs.push_back(leg);
	}
	fclose(pFile);
	g_pLTClient->CPrint("LTCYCLE autopilot route: %d legs from %s", (int)m_aLegs.size(), szFile);
	if (!bGrid)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: no planner grid; the route stops");
		return false;
	}
	return !m_aLegs.empty();
}

void CLightCycleAutopilot::StartLeg(int nLeg)
{
	m_nLeg = nLeg < (int)m_aLegs.size() ? nLeg : -1;
	if (m_nLeg < 0)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: end of the route");
		return;
	}
	const RouteLeg& leg = m_aLegs[m_nLeg];
	if (leg.eKind == RouteLeg::kExit)
	{
		g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s waits for LTAutopilotLeg; the route stops", leg.sName.c_str());
		m_nLeg = -1;
		return;
	}
	CLightCyclePlanner& planner = m_Driver.Planner();
	if (leg.eKind == RouteLeg::kPath && m_nLeg + 1 < (int)m_aLegs.size() && m_aLegs[m_nLeg + 1].eKind == RouteLeg::kLoop)
	{
		// The approach and the loop are one path for the driver: a detour can go to the loop.
		m_nLeg++;
		const RouteLeg& loop = m_aLegs[m_nLeg];
		planner.SetClosedBoxes(loop.aClosed);
		m_Driver.SetLoop(leg.aPoints, loop.aPoints);
		if (loop.aRegion.size() == 4) m_Driver.SetHoldRegion(loop.aRegion[0], loop.aRegion[1], loop.aRegion[2], loop.aRegion[3]);
		g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s, then the loop %s", leg.sName.c_str(), loop.sName.c_str());
		return;
	}
	planner.SetClosedBoxes(leg.aClosed);
	if (leg.eKind == RouteLeg::kHold)
	{
		planner.SetRegion(true, leg.aPoints[0].x, leg.aPoints[0].z, leg.aPoints[1].x, leg.aPoints[1].z);
		m_Driver.SetHold();
	}
	else
	{
		m_Driver.SetPath(leg.aPoints);
	}
	g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s", leg.sName.c_str());
}

void CLightCycleAutopilot::StartExitLeg(int nLeg, const char* szWhy)
{
	m_nLeg = nLeg;
	m_Driver.Planner().SetClosedBoxes(m_aLegs[nLeg].aClosed);
	m_Driver.SetExit(m_aLegs[nLeg].aPoints);
	g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s (exit, %s)", m_aLegs[nLeg].sName.c_str(), szWhy);
}

void CLightCycleAutopilot::PrintLog(const std::string& sLog)
{
	size_t nStart = 0;
	while (nStart < sLog.size())
	{
		size_t nEnd = sLog.find('\n', nStart);
		if (nEnd == std::string::npos) nEnd = sLog.size();
		g_pLTClient->CPrint("LTCYCLE autopilot route: %s", sLog.substr(nStart, nEnd - nStart).c_str());
		nStart = nEnd + 1;
	}
}

void CLightCycleAutopilot::UpdateRoute(CLightCycleClientMgr& cycleMgr)
{
	char szLeg[64] = "";
	GetConsoleString("LTAutopilotLeg", szLeg, "");
	if (!szLeg[0]) m_sLegCmd.clear();
	if (szLeg[0] && m_sLegCmd != szLeg)
	{
		m_sLegCmd = szLeg;
		int nFound = -1;
		for (size_t i = 0; i < m_aLegs.size(); i++) if (m_aLegs[i].sName == szLeg) nFound = (int)i;
		if (nFound < 0)
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: no leg %s", szLeg);
		}
		else if (m_aLegs[nFound].eKind == RouteLeg::kExit)
		{
			StartExitLeg(nFound, "LTAutopilotLeg");
		}
		else
		{
			StartLeg(nFound);
		}
		if (m_nLeg < 0) return;
	}

	LTVector vRider;
	if (cycleMgr.GetNearestRider(vRider))
	{
		m_bRidersSeen = true;
	}
	else if (m_bRidersSeen && !m_bRidersDownDone)
	{
		m_bRidersDownDone = true;
		for (size_t i = 0; i < m_aLegs.size(); i++)
		{
			if (m_aLegs[i].bRidersDown && (int)i != m_nLeg)
			{
				StartExitLeg((int)i, "riders down");
				break;
			}
		}
	}

	float fYaw = g_pPlayerMgr->GetPlayerYaw();
	int nHeading = PlanHeading(fYaw);
	LTVector vPos = cycleMgr.GetLocalFloorPoint();
	LCPlanPoint p;
	p.x = vPos.x;
	p.z = vPos.z;
	float fSpeed = cycleMgr.GetLocalSpeed();
	CLightCyclePlanner& planner = m_Driver.Planner();
	cycleMgr.GetPlanWalls(kRiderPathTime, kOwnTrailSkip, m_aWalls, m_aRiders, planner);
	planner.SetWalls(m_aWalls);
	planner.SetRiders(m_aRiders, LTMAX(fSpeed, 1.0f));

	std::string sLog;
	int nNewHeading = nHeading;
	CLightCycleDriver::Result eResult = m_Driver.Update(p, nHeading, fSpeed, g_pGameClientShell->GetFrameTime(), nNewHeading, sLog);
	if (!sLog.empty()) PrintLog(sLog);
	switch (eResult)
	{
		case CLightCycleDriver::kResult_Turn:
		{
			LTVector vRight = YawDir(fYaw + MATH_HALFPI);
			float fRight = (nNewHeading == 0 ? 1.0f : nNewHeading == 2 ? -1.0f : 0.0f) * vRight.x + (nNewHeading == 1 ? 1.0f : nNewHeading == 3 ? -1.0f : 0.0f) * vRight.z;
			Turn(cycleMgr, fRight > 0.0f, "route");
			break;
		}
		case CLightCycleDriver::kResult_End:
		{
			const RouteLeg& leg = m_aLegs[m_nLeg];
			if (m_nLeg + 1 < (int)m_aLegs.size() && m_aLegs[m_nLeg + 1].eKind == RouteLeg::kExit)
			{
				g_pLTClient->CPrint("LTCYCLE autopilot route: leg %s ends; the exit leg %s needs a loop or a hold", leg.sName.c_str(), m_aLegs[m_nLeg + 1].sName.c_str());
				m_nLeg = -1;
				break;
			}
			StartLeg(m_nLeg + 1);
			break;
		}
		case CLightCycleDriver::kResult_Failed:
		{
			g_pLTClient->CPrint("LTCYCLE autopilot route: the driver stops at (%.0f %.0f); the route stops", p.x, p.z);
			m_nLeg = -1;
			break;
		}
		default:
			break;
	}
}
