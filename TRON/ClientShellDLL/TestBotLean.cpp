#include "Stdafx.h"
#include "TestBot.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "CommandIDs.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <sstream>
#include "LeanMgr.h"

// The lean of retail Tron 2.0 (CLeanMgr, keys Q and E): the camera rolls LeanAngle degrees (8 in the retail autoexec.cfg)
// around a point LeanRadius (250) under it, in LeanOutTime (0.3 s). The player box does not move, and a disc leaves
// from the camera. A Finder tests its sight to the centre of the player object (CScanner::CanSeeObject), so a player
// whose centre is behind cover is hidden from it, but its leaned eye can see the Finder and throw at it.
namespace
{
	const float kLeanReach		= 32.0f;	// the player leans only this near the stand point of the fight
	const float kFinderReach	= 72.0f;	// a ray that stops this near a Finder reaches it (DiscReachesFinder)
	const float kBrakeSpeed		= 50.0f;	// over this speed UpdateFight brakes before a drop

	std::string LeanFormat(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool IgnorePlayer(HOBJECT hObj, void* /*pUserData*/)
	{
		return hObj != g_pLTClient->GetClientObject() && hObj != g_pPlayerMgr->GetMoveMgr()->GetObject();
	}

	float ConsoleFloat(const char* szName, float fDefault)
	{
		HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(szName);
		return hVar ? g_pLTClient->GetVarValueFloat(hVar) : fDefault;
	}

	bool RayReaches(const LTVector& vFrom, const LTVector& vTo)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = IgnorePlayer;
		return !g_pLTClient->IntersectSegment(&query, &info) || info.m_Point.Dist(vTo) <= kFinderReach;
	}

	std::string LeanLower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	const char* LeanName(int nLean)
	{
		return nLean > 0 ? "left" : "right";
	}
}

// The camera of CLeanMgr::CalculateNewPosRot, fully leaned out, for a player that faces vToward from the eye vEye.
LTVector CTestBot::LeanedEye(const LTVector& vEye, const LTVector& vToward, int nLean) const
{
	const float fRadius = ConsoleFloat("LeanRadius", 250.0f);
	const float fAngle = DEG2RAD(ConsoleFloat("LeanAngle", 3.0f)) * (float)nLean;
	LTVector vDir = vToward - vEye;
	const float fYaw = atan2f(vDir.x, vDir.z);
	LTMatrix mRotation;
	LTRotation(0.0f, fYaw, fAngle).ConvertToMatrix(mRotation);
	return mRotation * LTVector(0.0f, fRadius, 0.0f) + LTVector(vEye.x, vEye.y - fRadius, vEye.z);
}

// fight lean left|right: while the player stands at the fight start, it holds the lean key.
void CTestBot::ParseLeanOption(const std::vector<std::string>& a)
{
	m_Fight.nLean = 0;
	for (size_t i = 0; i + 1 < a.size(); ++i)
	{
		if (LeanLower(a[i]) != "lean") continue;
		if (LeanLower(a[i + 1]) == "left") m_Fight.nLean = 1;
		if (LeanLower(a[i + 1]) == "right") m_Fight.nLean = -1;
	}
}

// The lean starts only when the player stands still (CLeanMgr::UpdateLean), and a step takes the body out of cover:
// at the stand point the rule drops the move keys of the fight (strafe, edge step, line strafe).
void CTestBot::UpdateLean(Command& cmd, bool bEscape)
{
	if (!m_Fight.nLean) return;
	const int nNewReleases = m_Fight.nReleases - m_Fight.nLeanSeenReleases;
	m_Fight.nLeanSeenReleases = m_Fight.nReleases;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const bool bWalking = cmd.move.eState != Mover::kIdle && cmd.move.eState != Mover::kArrived;
	LTVector vFromStand = vPos - m_Fight.vStart;
	vFromStand.y = 0.0f;
	const bool bHold = !bWalking && !m_Fight.bPeekHidden && vFromStand.Mag() <= kLeanReach;
	if (bHold != m_Fight.bLeaning)
	{
		Log(cmd.sId, "info", bHold ? LeanFormat("lean: hold lean %s at (%.0f %.0f %.0f)", LeanName(m_Fight.nLean), vPos.x, vPos.y - vDims.y, vPos.z)
			: LeanFormat("lean: release the lean (%s)", bWalking ? "a walk" : m_Fight.bPeekHidden ? "the peek hide" : "off the stand point"));
		m_Fight.bLeaning = bHold;
		m_Fight.fLeanStart = Now();
	}
	if (!bHold) return;
	// The brake on a push toward a drop and the escape from a projectile area keep their moves.
	LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
	vVel.y = 0.0f;
	if (!bEscape && vVel.Mag() <= kBrakeSpeed)
	{
		static const int s_anMoves[4] = { COMMAND_ID_FORWARD, COMMAND_ID_REVERSE, COMMAND_ID_STRAFE_LEFT, COMMAND_ID_STRAFE_RIGHT };
		for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
	}
	Hold(m_Fight.nLean > 0 ? COMMAND_ID_LEAN_LEFT : COMMAND_ID_LEAN_RIGHT);
	// A disc leaves from the camera: a throw before the lean is out leaves from a point that the probe did not test.
	// Near a wall the camera stops short of the full lean (CPlayerCamera::CalcNonClipPos), so the wait has a limit.
	const float kLeanOutLimit = 1.0f;
	LTVector vSide = GetEyePos() - vPos;
	vSide.y = 0.0f;
	const float fFullSide = ConsoleFloat("LeanRadius", 250.0f) * sinf(DEG2RAD(ConsoleFloat("LeanAngle", 3.0f)));
	if (vSide.Mag() < 0.9f * fFullSide && Now() - m_Fight.fLeanStart < kLeanOutLimit) m_abHeld[COMMAND_ID_FIRING] = false;
	if (nNewReleases > 0)
	{
		m_Fight.nLeanReleases += nNewReleases;
		Log(cmd.sId, "info", LeanFormat("lean: release with the eye %.0f to the side of the body", vSide.Mag()));
	}
}

std::string CTestBot::LeanCounts() const
{
	return m_Fight.nLean ? LeanFormat(", %d leaned releases", m_Fight.nLeanReleases) : std::string();
}

// leanprobe <x> <y> <z> [...]: for each floor point and each Finder with health, the client lines that a lean
// changes: "body" (the Finder to the centre of the player there), "eye", "left" and "right" (the eye, upright and
// fully leaned to each side while it faces the Finder, to the Finder). A lean point has body 0 and left or right 1.
CTestBot::Status CTestBot::LeanProbe(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (!cmd.nRequest) cmd.nRequest = SendRequest("threats 6000");
	const Reply* pReply = GetReply(cmd.nRequest);
	if (!pReply || !pReply->bDone) return kRunning;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	if (g_pPlayerMgr->GetLeanMgr()->IsLeaning())
	{
		sResult = "the player leans: the eye height is not known";
		return kFail;
	}
	const float fEyeOverFeet = GetEyePos().y - (vPos.y - vDims.y);
	std::istringstream lines(pReply->sText);
	std::string sLine;
	std::vector<std::pair<std::string, LTVector> > aFinders;
	while (std::getline(lines, sLine))
	{
		char szName[128];
		LTVector vFinder;
		int nSees = 0;
		float fHealth = 0.0f;
		if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f", szName, &vFinder.x, &vFinder.y, &vFinder.z, &nSees, &fHealth) == 6 && fHealth > 0.0f)
			aFinders.push_back(std::make_pair(std::string(szName), vFinder));
	}
	for (size_t i = 0; i + 2 < a.size(); i += 3)
	{
		const LTVector vFeet((float)atof(a[i].c_str()), (float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()));
		const LTVector vCentre(vFeet.x, vFeet.y + vDims.y, vFeet.z);
		const LTVector vEye(vFeet.x, vFeet.y + fEyeOverFeet, vFeet.z);
		std::string sPoint = LeanFormat("(%.0f %.0f %.0f):", vFeet.x, vFeet.y, vFeet.z);
		for (size_t n = 0; n < aFinders.size(); ++n)
		{
			const LTVector& vFinder = aFinders[n].second;
			sPoint += LeanFormat(" %s body %d eye %d left %d right %d;", aFinders[n].first.c_str(), RayReaches(vCentre, vFinder) ? 1 : 0, RayReaches(vEye, vFinder) ? 1 : 0,
				RayReaches(LeanedEye(vEye, vFinder, 1), vFinder) ? 1 : 0, RayReaches(LeanedEye(vEye, vFinder, -1), vFinder) ? 1 : 0);
		}
		Log(cmd.sId, "info", "leanprobe " + sPoint);
	}
	sResult = LeanFormat("%u points, %u Finders", (unsigned)(a.size() / 3), (unsigned)aFinders.size());
	return kOk;
}
