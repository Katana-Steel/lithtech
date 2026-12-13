#include "Stdafx.h"
#include "TestBot.h"
#include <strings.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <sstream>
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "TestBotNav.h"

// The rules for the boss fights of the last missions (m10-01: the Seeker, 3400 health on Normal).

int CTestBot::DefendWeaponByName(const std::string& sName) const
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i)) continue;
		const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(i);
		if (pWeapon && pWeapon->szName && strcasecmp(pWeapon->szName, sName.c_str()) == 0) return i;
	}
	return -1;
}


namespace
{
	const float kBossReach = 100.0f;

	std::string BossFormat(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}	// a ray that stops this near a target point reaches the target (a large model)

	float BossConsoleFloat(const char* szName, float fDefault)
	{
		HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(szName);
		return hVar ? g_pLTClient->GetVarValueFloat(hVar) : fDefault;
	}

	// The name after the option "only", lower case, or an empty string: the one hostile AI that the command counts.
	std::string BossOnlyName(const std::vector<std::string>& a)
	{
		std::string sName;
		for (size_t i = 0; i + 1 < a.size(); ++i)
		{
			if (strcasecmp(a[i].c_str(), "only") != 0) continue;
			sName = a[i + 1];
			for (size_t c = 0; c < sName.size(); ++c) sName[c] = (char)tolower((unsigned char)sName[c]);
		}
		return sName;
	}

	bool BossNameMatches(const std::string& sOnly, const char* szName)
	{
		return sOnly.empty() || strcasecmp(sOnly.c_str(), szName) == 0;
	}

	bool BossIgnorePlayer(HOBJECT hObj, void* /*pUserData*/)
	{
		return hObj != g_pLTClient->GetClientObject() && hObj != g_pPlayerMgr->GetMoveMgr()->GetObject();
	}

	bool BossRayReaches(const LTVector& vFrom, const LTVector& vTo)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		query.m_FilterFn = BossIgnorePlayer;
		return !g_pLTClient->IntersectSegment(&query, &info) || info.m_Point.Dist(vTo) <= kBossReach;
	}
}

// leanlines <step> <x0> <z0> <x1> <z1> <y> to <x y z> [...]: for each floor point of the rectangle near the height y,
// the targets that the body centre does not reach but a leaned eye does. An AI with a ray to the body of the player
// shoots it; the lean of the player hides the body and shows the eye (m10-01: a post for LOL against the Seeker).
CTestBot::Status CTestBot::LeanLines(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	size_t nTo = 0;
	while (nTo < a.size() && strcasecmp(a[nTo].c_str(), "to") != 0) ++nTo;
	if (nTo < 6 || nTo + 4 > a.size())
	{
		sResult = "leanlines <step> <x0> <z0> <x1> <z1> <y> to <x y z> [...]";
		return kFail;
	}
	const float fStep = LTMAX((float)atof(a[0].c_str()), 16.0f);
	const float x0 = (float)atof(a[1].c_str()), z0 = (float)atof(a[2].c_str());
	const float x1 = (float)atof(a[3].c_str()), z1 = (float)atof(a[4].c_str());
	const float fY = (float)atof(a[5].c_str());
	std::vector<LTVector> aTargets;
	for (size_t i = nTo + 1; i + 2 < a.size(); i += 3)
		aTargets.push_back(LTVector((float)atof(a[i].c_str()), (float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str())));
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const float fEyeOverFeet = GetEyePos().y - (vPos.y - vDims.y);
	int nPoints = 0, nGood = 0;
	for (float x = LTMIN(x0, x1); x <= LTMAX(x0, x1); x += fStep)
	{
		for (float z = LTMIN(z0, z1); z <= LTMAX(z0, z1); z += fStep)
		{
			float fFloor = 0.0f;
			if (!TestBotNav::FloorUnder(x, z, fY + 100.0f, fFloor) || fabsf(fFloor - fY) > 64.0f) continue;
			++nPoints;
			const LTVector vCentre(x, fFloor + vDims.y, z);
			const LTVector vEye(x, fFloor + fEyeOverFeet, z);
			std::string sLine;
			int nBody = 0;
			for (size_t t = 0; t < aTargets.size(); ++t)
			{
				const bool bBody = BossRayReaches(vCentre, aTargets[t]);
				const bool bLeft = BossRayReaches(LeanedEye(vEye, aTargets[t], 1), aTargets[t]);
				const bool bRight = BossRayReaches(LeanedEye(vEye, aTargets[t], -1), aTargets[t]);
				nBody += bBody ? 1 : 0;
				sLine += BossFormat(" T%u %s%s%s", (unsigned)t + 1, bBody ? "body" : "-", bLeft ? " left" : "", bRight ? " right" : "");
			}
			Log(cmd.sId, "info", BossFormat("leanlines (%.0f %.0f %.0f): %d bodies%s", x, fFloor, z, nBody, sLine.c_str()));
			if (nBody == 0) ++nGood;
		}
	}
	sResult = BossFormat("%d points, %d with no body line, %u targets", nPoints, nGood, (unsigned)aTargets.size());
	return kOk;
}

// defend ... lean left|right: at the post the player holds the lean key, so the camera (the eye of the target
// lines and the start of the shots) is out of cover and the body stays behind it.
// The lean starts only when the player stands still (CLeanMgr::UpdateLean): no lean on a walk or a refill.
void CTestBot::DefendLean(Command& cmd)
{
	DefendData& d = m_Defend;
	if (!d.nLean)
	{
		for (size_t i = 0; i + 1 < cmd.aArgs.size(); ++i)
		{
			if (strcasecmp(cmd.aArgs[i].c_str(), "lean") != 0) continue;
			if (strcasecmp(cmd.aArgs[i + 1].c_str(), "left") == 0) d.nLean = 1;
			if (strcasecmp(cmd.aArgs[i + 1].c_str(), "right") == 0) d.nLean = -1;
		}
		if (!d.nLean) return;
	}
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFromPost = vPos - d.vPost;
	vFromPost.y = 0.0f;
	const float kPostReach = 24.0f;
	const bool bHold = d.nLeg == 0 && !d.bFilling && vFromPost.Mag() <= kPostReach;
	if (bHold != d.bLeaning)
	{
		Log(cmd.sId, "info", bHold ? BossFormat("defend: hold lean %s", d.nLean > 0 ? "left" : "right") : std::string("defend: release the lean"));
		d.bLeaning = bHold;
		d.fLeanStart = Now();
	}
	if (!bHold) return;
	static const int s_anMoves[4] = { COMMAND_ID_FORWARD, COMMAND_ID_REVERSE, COMMAND_ID_STRAFE_LEFT, COMMAND_ID_STRAFE_RIGHT };
	for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
	// The side of the lean follows the view: with no target, the view stays on the defended point.
	if (!d.hTarget) AimAt(d.vNode);
	Hold(d.nLean > 0 ? COMMAND_ID_LEAN_LEFT : COMMAND_ID_LEAN_RIGHT);
	// Near a wall the camera stops short of the full lean (CPlayerCamera::CalcNonClipPos): the wait has a limit.
	const float kLeanOutLimit = 1.0f;
	LTVector vSide = GetEyePos() - vPos;
	vSide.y = 0.0f;
	const float fFullSide = BossConsoleFloat("LeanRadius", 250.0f) * sinf(DEG2RAD(BossConsoleFloat("LeanAngle", 3.0f)));
	if (vSide.Mag() < 0.9f * fFullSide && Now() - d.fLeanStart < kLeanOutLimit) m_abHeld[COMMAND_ID_FIRING] = false;
}

// The health of each enemy (server request "threats") every 5 s of a defence, if it changed.
void CTestBot::LogDefendHealth(Command& cmd)
{
	DefendData& d = m_Defend;
	if (d.nHealthRequest)
	{
		const Reply* pReply = GetReply(d.nHealthRequest);
		if (!pReply || !pReply->bDone) return;
		d.nHealthRequest = 0;
		std::istringstream lines(pReply->sText);
		std::string sLine, sHealth;
		const std::string sOnly = BossOnlyName(cmd.aArgs);
		int nEnemies = 0;
		d.bOnlySeen = false;
		while (std::getline(lines, sLine))
		{
			char szName[128];
			float aValues[13];
			int aFlags[3];
			if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d %f %f", szName, &aValues[0], &aValues[1], &aValues[2], &aValues[3], &aValues[4], &aValues[5],
				&aValues[6], &aValues[7], &aFlags[0], &aFlags[1], &aFlags[2], &aValues[8], &aValues[9]) != 14) continue;
			sHealth += BossFormat(" %s %.0f/%.0f at (%.0f %.0f %.0f);", szName, aValues[8], aValues[9], aValues[0], aValues[1], aValues[2]);
			if (aValues[8] <= 0.0f || !BossNameMatches(sOnly, szName)) continue;
			++nEnemies;
			d.vOnly = LTVector(aValues[0], aValues[1], aValues[2]);
			d.bOnlySeen = true;
		}
		if (nEnemies > 0) d.bSawEnemy = true;
		d.bClear = d.bSawEnemy && nEnemies == 0;
		d.bHealthSeen = true;
		if (sHealth != d.sHealthLast)
		{
			Log(cmd.sId, "info", BossFormat("defend %.0f s: player health %u, enemies:%s", Now() - cmd.fStart, g_pPlayerStats->GetHealth(), sHealth.c_str()));
			d.sHealthLast = sHealth;
		}
		return;
	}
	const float kHealthPeriod = 5.0f;
	if (Now() - d.fHealthTime < kHealthPeriod) return;
	d.fHealthTime = Now();
	d.nHealthRequest = SendRequest("threats 6000");
}

// The parts of defend in this file: the health log, the lean, and "untilclear" (the defence ends with no enemy left).
CTestBot::Status CTestBot::DefendExtras(Command& cmd, Status eDefend, std::string& sResult)
{
	DefendData& d = m_Defend;
	bool bUntilClear = false;
	for (size_t i = 0; i < cmd.aArgs.size(); ++i) bUntilClear = bUntilClear || strcasecmp(cmd.aArgs[i].c_str(), "untilclear") == 0;
	if (eDefend == kOk && bUntilClear && !d.bClear && sResult.compare(0, 8, "defended") == 0)
	{
		sResult = "enemies are left at the end: " + sResult;
		return kFail;
	}
	if (eDefend != kRunning) return eDefend;
	LogDefendHealth(cmd);
	DefendLean(cmd);
	if (bUntilClear && d.bHealthSeen && !d.bSawEnemy)
	{
		sResult = "no enemy at the start";
		return kOk;
	}
	float fNoTarget = -1.0f;
	for (size_t i = 0; i + 1 < cmd.aArgs.size(); ++i)
	{
		if (strcasecmp(cmd.aArgs[i].c_str(), "notarget") == 0) fNoTarget = (float)atof(cmd.aArgs[i + 1].c_str());
	}
	if (d.hTarget && DefendTargetCounts(cmd, d.hTarget)) d.fLastTarget = Now();
	if (fNoTarget > 0.0f && Now() - LTMAX(cmd.fStart, d.fLastTarget) > fNoTarget)
	{
		sResult = BossFormat("no target for %.0f s: %d targets, %d shots", fNoTarget, d.nTargets, d.nShots);
		return kFail;
	}
	if (!bUntilClear || !d.bClear) return kRunning;
	sResult = BossFormat("no enemy left after %.0f s: %d targets, %d shots, %d refills", Now() - cmd.fStart, d.nTargets, d.nShots, d.nRefills);
	return kOk;
}

// With the option "only <name>", a target counts for notarget only near the last place of that AI (a boss on a vantage node).
bool CTestBot::DefendTargetCounts(Command& cmd, HOBJECT hTarget)
{
	const float kOnlyNear = 400.0f;
	if (BossOnlyName(cmd.aArgs).empty()) return true;
	if (!m_Defend.bOnlySeen) return false;
	LTVector vPos;
	g_pLTClient->GetObjectPos(hTarget, &vPos);
	return vPos.Dist(m_Defend.vOnly) <= kOnlyNear;
}

// enemies [radius]: one log line with the name, health and position of each hostile AI (server request "threats").
CTestBot::Status CTestBot::LogEnemies(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (!cmd.nRequest) cmd.nRequest = SendRequest("threats " + (a.empty() ? std::string("6000") : a[0]));
	const Reply* pReply = GetReply(cmd.nRequest);
	if (!pReply || !pReply->bDone) return kRunning;
	std::istringstream lines(pReply->sText);
	std::string sLine;
	sResult.clear();
	while (std::getline(lines, sLine))
	{
		char szName[128];
		float aPos[3], aSkip[5], fHealth = 0.0f, fMax = 0.0f;
		int aFlags[3];
		if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d %f %f", szName, &aPos[0], &aPos[1], &aPos[2], &aSkip[0], &aSkip[1], &aSkip[2],
			&aSkip[3], &aSkip[4], &aFlags[0], &aFlags[1], &aFlags[2], &fHealth, &fMax) != 14) continue;
		sResult += BossFormat("%s%s %.0f/%.0f at (%.0f %.0f %.0f) %s", sResult.empty() ? "" : "; ", szName, fHealth, fMax, aPos[0], aPos[1], aPos[2], aFlags[0] ? "sees the player" : "");
	}
	if (sResult.empty()) sResult = "no enemy";
	return kOk;
}

// cross <x> <y> <z> [radius <r>] via <x> <y> <z> [via <x> <y> <z> ...]: a walk past a boss that kills on contact.
// The bot asks the server for the hostile AIs, takes the via point with the largest flat distance to the nearest
// one, and walks there and then to the point. The walks use the AI volumes, as goto does.
CTestBot::Status CTestBot::Cross(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (cmd.nStage == 0)
	{
		if (a.size() < 3)
		{
			sResult = "needs a point: cross <x> <y> <z> [radius <r>] via <x> <y> <z> [...]";
			return kFail;
		}
		if (!cmd.nRequest) cmd.nRequest = SendRequest("threats 6000");
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		cmd.nRequest = 0;
		const std::string sOnly = BossOnlyName(a);
		std::vector<LTVector> aEnemies;
		std::istringstream lines(pReply->sText);
		std::string sLine;
		while (std::getline(lines, sLine))
		{
			char szName[128];
			LTVector v;
			if (sscanf(sLine.c_str(), "E %127s %f %f %f", szName, &v.x, &v.y, &v.z) == 4 && BossNameMatches(sOnly, szName)) aEnemies.push_back(v);
		}
		bool bIfEnemy = false;
		for (size_t i = 3; i < a.size(); ++i) bIfEnemy = bIfEnemy || strcasecmp(a[i].c_str(), "ifenemy") == 0;
		if (bIfEnemy && aEnemies.empty())
		{
			sResult = "no enemy: no walk";
			return kOk;
		}
		cmd.vTarget = LTVector((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
		cmd.fValue = 24.0f;
		float fBest = -1.0f;
		std::string sVias;
		for (size_t i = 3; i < a.size(); ++i)
		{
			if (strcasecmp(a[i].c_str(), "radius") == 0 && i + 1 < a.size()) cmd.fValue = (float)atof(a[++i].c_str());
			if (strcasecmp(a[i].c_str(), "via") != 0 || i + 3 >= a.size()) continue;
			const LTVector vVia((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str()));
			i += 3;
			float fNearest = 100000.0f;
			for (size_t e = 0; e < aEnemies.size(); ++e)
			{
				LTVector vFlat = aEnemies[e] - vVia;
				vFlat.y = 0.0f;
				fNearest = LTMIN(fNearest, vFlat.Mag());
			}
			sVias += BossFormat(" (%.0f %.0f) %.0f", vVia.x, vVia.z, fNearest);
			if (fNearest > fBest)
			{
				fBest = fNearest;
				cmd.vStand = vVia;
			}
		}
		if (fBest < 0.0f)
		{
			sResult = "needs a via point";
			return kFail;
		}
		Log(cmd.sId, "info", BossFormat("cross: %u enemies; via point and distance to the nearest:%s; the walk goes by (%.0f %.0f %.0f)",
			(unsigned)aEnemies.size(), sVias.c_str(), cmd.vStand.x, cmd.vStand.y, cmd.vStand.z));
		StartMove(cmd.move, cmd.vStand, 24.0f, Mover::kVolumes, false, true);
		cmd.nStage = 1;
	}
	const Mover::State eMove = UpdateMove(cmd.move);
	if (eMove == Mover::kFailed)
	{
		sResult = BossFormat("the walk to (%.0f %.0f %.0f) fails: %s", cmd.nStage == 1 ? cmd.vStand.x : cmd.vTarget.x, cmd.nStage == 1 ? cmd.vStand.y : cmd.vTarget.y,
			cmd.nStage == 1 ? cmd.vStand.z : cmd.vTarget.z, cmd.move.sNote.c_str());
		return kFail;
	}
	if (eMove != Mover::kArrived) return kRunning;
	if (cmd.nStage == 1)
	{
		StartMove(cmd.move, cmd.vTarget, cmd.fValue, Mover::kVolumes, false, true);
		cmd.nStage = 2;
		return kRunning;
	}
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	sResult = BossFormat("at (%.0f %.0f %.0f) by (%.0f %.0f %.0f)", vPos.x, vPos.y, vPos.z, cmd.vStand.x, cmd.vStand.y, cmd.vStand.z);
	return kOk;
}
