#include "Stdafx.h"
#include "TestBot.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sstream>

// The alarm of Tron 2.0 is the security rezzer (server class SecRezzer). An IC that sees the player turns it on:
// it sounds its Alarm and rezzes a backup IC. The player disables it with an activation while it is idle, if the
// player has all of its permission sets (SecRezzer::HandleActivate). A disabled rezzer stays off.
namespace
{
	const float kAlarmPoll		= 1.0f;		// game seconds between two polls of the server
	const float kAlarmBand		= 250.0f;	// the bot stops only for a rezzer at most this much higher or lower
	// A live hostile AI this near defers the detour: the detour costs a few seconds, and a script can wait for a
	// patrol to turn away before a walk.
	const float kAlarmEnemyReach	= 1500.0f;
	const float kAlarmUseTimeout	= 60.0f;
	// A "wait-for enemy" command times the next walks to a patrol. The m02-02 script needs about 65 s from that
	// point to its next safe place, and a detour of 3 s in that time makes the patrol catch the player.
	const float kAlarmPatrolHold	= 90.0f;
	const int	kAlarmMaxFails	= 2;

	std::string AlarmFormat(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	// "1 2 4" for the bits 0x0b: the numbers of the permission sets, as the HUD shows them.
	std::string SetNumbers(int nSets)
	{
		std::string s;
		for (int i = 0; i < 8; ++i)
			if (nSets & (1 << i)) s += (s.empty() ? "" : " ") + AlarmFormat("%d", i + 1);
		return s.empty() ? std::string("none") : s;
	}

	struct AlarmRezzer
	{
		std::string	sName;
		LTVector	vPos;
		int			nDisabled, nCanDisable, nSpawning, nSets, nPlayerSets, nFlag;
	};
}

CTestBot::Status CTestBot::SetAlarms(const std::vector<std::string>& aArgs, std::string& sResult)
{
	if (!aArgs.empty())
	{
		std::string sMode = aArgs[0];
		for (size_t i = 0; i < sMode.size(); ++i) sMode[i] = (char)tolower(sMode[i]);
		if (sMode != "on" && sMode != "off")
		{
			sResult = "alarms on|off [radius]";
			return kFail;
		}
		m_bAlarms = sMode == "on";
	}
	if (aArgs.size() >= 2) m_fAlarmRadius = (float)atof(aArgs[1].c_str());
	sResult = m_bAlarms ? AlarmFormat("alarms on within %.0f", m_fAlarmRadius) : std::string("alarms off");
	sResult += AlarmFormat(", %d detours", m_nAlarmDetours);
	for (std::map<std::string, std::string>::const_iterator it = m_mapAlarmState.begin(); it != m_mapAlarmState.end(); ++it)
		sResult += "; " + it->first + " " + it->second;
	return kOk;
}

void CTestBot::LogAlarm(const std::string& sRezzer, const std::string& sState, const std::string& sText)
{
	if (m_mapAlarmState[sRezzer] == sState) return;
	m_mapAlarmState[sRezzer] = sState;
	Log(m_bCurrent ? m_Current.sId : "-", "info", "alarm " + sRezzer + " " + sText);
}

void CTestBot::UpdateAlarms()
{
	if (m_sAlarmWorld != m_sWorld)
	{
		m_sAlarmWorld = m_sWorld;
		m_mapAlarmState.clear();
		m_mapAlarmFails.clear();
		m_mapAlarmPressed.clear();
	}
	const bool bDead = !IsPlaying() || g_pPlayerMgr->IsPlayerDead();
	if (m_bAlarmDetour && (m_sAlarmOwner != m_Current.sId || m_bGuardFight || bDead))
	{
		// A guard fight starts the walk again when it ends: the next poll can start the detour again.
		Log(m_AlarmCmd.sId, "fail", m_bGuardFight ? "a guard fight stops the detour" : "the walk of the detour ended");
		m_bAlarmDetour = false;
	}

	const std::string& v = m_Current.sVerb;
	if (v == "wait-for" && !m_Current.aArgs.empty() && m_Current.aArgs[0] == "enemy") m_fAlarmPatrolTime = Now();
	// A build note detour owns the walk: an alarm detour waits for its end.
	if (m_bNoteDetour && !m_bAlarmDetour) return;
	bool bWalk = v == "goto" || v == "enter" || v == "use" || v == "talk" || v == "download" || v == "explore";
	// An item window must close first, as for a guard fight. A use of a rezzer by the script needs no detour.
	if (v == "use" && (m_Current.nStage == 7 || m_Current.sClass == "SecRezzer")) bWalk = bWalk && m_bAlarmDetour;
	if (v == "explore" && m_Explore.bSub && m_ExploreSub.nStage == 7) bWalk = false;
	if (!m_bAlarms || m_bGuardFight || !bWalk || bDead)
	{
		m_nAlarmRequest = 0;
		return;
	}

	const Reply* pReply = m_nAlarmRequest ? GetReply(m_nAlarmRequest) : LTNULL;
	if (!pReply || !pReply->bDone)
	{
		if (!m_nAlarmRequest && (m_fAlarmPoll < 0.0f || Now() - m_fAlarmPoll >= kAlarmPoll))
		{
			m_nAlarmRequest = SendRequest(AlarmFormat("threats %.0f", LTMAX(m_fAlarmRadius, kAlarmEnemyReach)));
			m_fAlarmPoll = Now();
		}
		return;
	}
	m_nAlarmRequest = 0;

	LTVector vPlayer, vDims;
	GetPlayerPos(vPlayer, vDims);
	std::vector<AlarmRezzer> aRezzers;
	std::string sEnemy;
	float fEnemyDist = kAlarmEnemyReach;
	std::istringstream in(pReply->sText);
	std::string sLine;
	while (std::getline(in, sLine))
	{
		char szName[128] = "";
		AlarmRezzer r;
		if (sscanf(sLine.c_str(), "Z %127s %f %f %f %d %d %d %d %d %d", szName, &r.vPos.x, &r.vPos.y, &r.vPos.z, &r.nDisabled, &r.nCanDisable,
			&r.nSpawning, &r.nSets, &r.nPlayerSets, &r.nFlag) == 10)
		{
			r.sName = szName;
			aRezzers.push_back(r);
			continue;
		}
		LTVector vPos, vVel;
		float fHalf = 0.0f, fDist = 0.0f;
		int nLos = 0, nTargets = 0, nShoot = 0;
		if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &vPos.x, &vPos.y, &vPos.z, &vVel.x, &vVel.y,
			&vVel.z, &fHalf, &fDist, &nLos, &nTargets, &nShoot) == 12 && fDist < fEnemyDist)
		{
			fEnemyDist = fDist;
			sEnemy = AlarmFormat("%s at %.0f %s", szName, fDist, nShoot ? "can shoot the player" : "lives within 1500");
		}
	}

	const AlarmRezzer* pBest = LTNULL;
	for (size_t i = 0; i < aRezzers.size(); ++i)
	{
		const AlarmRezzer& r = aRezzers[i];
		float fDist = r.vPos.Dist(vPlayer);
		std::string sAt = AlarmFormat("at (%.0f %.0f %.0f), %.0f away", r.vPos.x, r.vPos.y, r.vPos.z, fDist);
		if (m_bAlarmDetour && m_AlarmCmd.aArgs[0] == r.sName && r.nDisabled) m_mapAlarmPressed[r.sName] = m_AlarmCmd.sId;
		bool bPressed = m_mapAlarmPressed.count(r.sName) != 0;
		if (r.nDisabled)
		{
			// The server confirms each switch-off. Only a rezzer that the log showed on gets a line.
			if (bPressed) LogAlarm(r.sName, "off by " + m_mapAlarmPressed[r.sName], "switched off by " + m_mapAlarmPressed[r.sName] + " (the server says disabled) " + sAt);
			else if (m_mapAlarmState.count(r.sName) && m_mapAlarmState[r.sName].compare(0, 3, "off") != 0)
				LogAlarm(r.sName, "off, not by a detour", "switched off, not by a detour (the server says disabled) " + sAt);
			continue;
		}
		if (bPressed && !(m_bAlarmDetour && m_AlarmCmd.aArgs[0] == r.sName))
		{
			// A load can bring back a rezzer that the server said disabled: that is not a failed press.
			if (m_mapAlarmState[r.sName].compare(0, 3, "off") == 0)
			{
				Log(m_Current.sId, "info", "alarm " + r.sName + " is on again (a load): the server said disabled after " + m_mapAlarmPressed[r.sName]);
				m_mapAlarmState.erase(r.sName);
			}
			else
			{
				Log(m_Current.sId, "info", "alarm " + r.sName + ": the press of " + m_mapAlarmPressed[r.sName] + " did not disable it");
				m_mapAlarmFails[r.sName]++;
			}
			m_mapAlarmPressed.erase(r.sName);
		}
		const bool bHasSets = (r.nPlayerSets & r.nSets) == r.nSets;
		if (fDist > m_fAlarmRadius || fabsf(r.vPos.y - vPlayer.y) > kAlarmBand)
		{
			if (bHasSets && r.nCanDisable && m_mapAlarmFails[r.sName] < kAlarmMaxFails)
				LogAlarm(r.sName, "far", AlarmFormat("%s, %.0f up or down: the player can switch it off, but it is out of the radius %.0f or the band %.0f: no detour",
					sAt.c_str(), fabsf(r.vPos.y - vPlayer.y), m_fAlarmRadius, kAlarmBand));
			continue;
		}
		if (!bHasSets)
		{
			LogAlarm(r.sName, AlarmFormat("no sets %d", r.nPlayerSets), AlarmFormat("%s: skip, the player lacks the permission sets %s (the rezzer needs %s, the player has %s)",
				sAt.c_str(), SetNumbers(r.nSets & ~r.nPlayerSets).c_str(), SetNumbers(r.nSets).c_str(), SetNumbers(r.nPlayerSets).c_str()));
			continue;
		}
		if (r.nSpawning)
		{
			LogAlarm(r.sName, "spawning", sAt + ": the alarm sounds, it rezzes an IC: the bot waits until it is idle");
			continue;
		}
		if (!r.nCanDisable)
		{
			LogAlarm(r.sName, "busy", sAt + ": idle, but it takes no activation while its IC lives (activate flag off)");
			continue;
		}
		if (m_mapAlarmFails[r.sName] >= kAlarmMaxFails)
		{
			LogAlarm(r.sName, "given up", AlarmFormat("%s: the bot gives up, %d detours failed", sAt.c_str(), m_mapAlarmFails[r.sName]));
			continue;
		}
		if (!pBest || fDist < pBest->vPos.Dist(vPlayer)) pBest = &r;
	}

	if (m_bAlarmDetour)
	{
		// The rezzer turned on while the bot walked to it: it takes no activation until it is idle again.
		const std::string& sTo = m_AlarmCmd.aArgs[0];
		for (size_t i = 0; i < aRezzers.size(); ++i)
		{
			if (aRezzers[i].sName != sTo || aRezzers[i].nDisabled || aRezzers[i].nCanDisable) continue;
			Log(m_AlarmCmd.sId, "fail", "the rezzer cannot take an activation now (spawning " + AlarmFormat("%d", aRezzers[i].nSpawning) + "): the walk goes on");
			m_mapAlarmPressed.erase(sTo);
			EndAlarmDetour();
			break;
		}
		return;
	}
	if (!pBest) return;
	if (Now() - m_fAlarmPatrolTime < kAlarmPatrolHold)
	{
		LogAlarm(pBest->sName, "deferred patrol", AlarmFormat("can be switched off, deferred: the script timed this walk to a patrol (wait-for enemy %.0f s ago)",
			Now() - m_fAlarmPatrolTime));
		return;
	}
	if (m_bSneak)
	{
		LogAlarm(pBest->sName, "deferred sneak", "can be switched off, deferred: sneak on (a detour can walk into the view of a patrol)");
		return;
	}
	if (!sEnemy.empty())
	{
		LogAlarm(pBest->sName, "deferred " + sEnemy.substr(0, sEnemy.find(' ')), "can be switched off, deferred: " + sEnemy);
		return;
	}
	// The detour must not show the player to an enemy: the server tests the retail sight of each AI and each Finder
	// at the floor next to the rezzer, on the side of the player. The answer comes before the next poll.
	const Reply* pSeen = m_nAlarmSeenRequest ? GetReply(m_nAlarmSeenRequest) : LTNULL;
	bool bSeenReady = pSeen && pSeen->bDone && m_sAlarmSeenFor == pBest->sName;
	std::string sSeen = bSeenReady ? pSeen->sText : std::string();
	m_nAlarmSeenRequest = 0;
	if (!bSeenReady)
	{
		LTVector vSide = vPlayer - pBest->vPos;
		vSide.y = 0.0f;
		if (vSide.MagSqr() > 1.0f) vSide.Normalize();
		LTVector vNear = pBest->vPos + vSide * 80.0f;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vNear + LTVector(0.0f, 20.0f, 0.0f);
		query.m_To = vNear - LTVector(0.0f, 400.0f, 0.0f);
		query.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		float fFloor = g_pLTClient->IntersectSegment(&query, &info) ? info.m_Point.y : vPlayer.y - vDims.y;
		m_nAlarmSeenRequest = SendRequest(AlarmFormat("seen %.0f %.0f %.0f", vNear.x, fFloor, vNear.z));
		m_sAlarmSeenFor = pBest->sName;
		return;
	}
	while (!sSeen.empty() && (sSeen[0] == ' ' || sSeen[sSeen.size() - 1] == '\n' || sSeen[sSeen.size() - 1] == ' '))
		sSeen = sSeen[0] == ' ' ? sSeen.substr(1) : sSeen.substr(0, sSeen.size() - 1);
	if (!pSeen->bOk || sSeen != "-")
	{
		std::string sNames;
		std::istringstream names(sSeen);
		for (std::string sItem; names >> sItem; ) sNames += " " + sItem.substr(0, sItem.find(':'));
		LogAlarm(pBest->sName, "deferred seen" + sNames, "can be switched off, deferred: at the rezzer the player would be in the view of " + (pSeen->bOk ? sSeen : std::string("? (no answer)")));
		return;
	}

	m_mapAlarmState[pBest->sName] = "detour";
	m_AlarmCmd = Command();
	m_AlarmCmd.sId = AlarmFormat("%sa%d", m_Current.sId.c_str(), ++m_nAlarmDetours);
	m_AlarmCmd.sVerb = "use";
	m_AlarmCmd.aArgs.push_back(pBest->sName);
	m_AlarmCmd.sLine = "use " + pBest->sName;
	StartCommand(m_AlarmCmd);
	m_AlarmCmd.fTimeout = kAlarmUseTimeout;
	m_sAlarmOwner = m_Current.sId;
	m_bAlarmDetour = true;
	Log(m_AlarmCmd.sId, "start", AlarmFormat("%s (alarm: idle rezzer at %.0f, it needs the permission sets %s, the player has %s)", m_AlarmCmd.sLine.c_str(),
		pBest->vPos.Dist(vPlayer), SetNumbers(pBest->nSets).c_str(), SetNumbers(pBest->nPlayerSets).c_str()));
}

CTestBot::Status CTestBot::UpdateAlarmDetour(std::string& sResult)
{
	std::string sUse;
	Status eUse = UpdateCommand(m_AlarmCmd, sUse);
	if (eUse == kRunning && Now() - m_AlarmCmd.fStart > m_AlarmCmd.fTimeout)
	{
		eUse = kFail;
		sUse = AlarmFormat("timeout after %.0f s: %s", m_AlarmCmd.fTimeout, sUse.c_str());
	}
	if (eUse == kRunning)
	{
		sResult = "alarm detour: " + sUse;
		return kRunning;
	}
	Log(m_AlarmCmd.sId, eUse == kOk ? "ok" : "fail", sUse);
	const std::string& sRezzer = m_AlarmCmd.aArgs[0];
	if (eUse == kOk)
	{
		m_mapAlarmPressed[sRezzer] = m_AlarmCmd.sId;
	}
	else
	{
		m_mapAlarmFails[sRezzer]++;
		m_mapAlarmState[sRezzer] = "failed";
	}
	EndAlarmDetour();
	sResult = "alarm detour: " + sUse;
	return kRunning;
}

void CTestBot::EndAlarmDetour()
{
	m_bAlarmDetour = false;
	m_nAlarmRequest = 0;
	m_fAlarmPoll = -1.0f;
	// The walk starts again from where the detour left the player, as after a guard fight. The detour time does not count.
	m_Current.fStart += Now() - m_AlarmCmd.fStart;
	m_Current.nStage = 0;
	m_Current.nTries = m_Current.nPresses = 0;
	m_Current.nPose = -2;
	m_Current.aTriedPoses.clear();
	m_Current.nApproach = 0;
	m_Current.fStageTime = Now();
	m_Current.fValue = 0.0f;
	m_Current.nValue = 0;
	if (m_Current.bTarget) m_Current.nRequest = 0;
	m_Current.move = Mover();
}
