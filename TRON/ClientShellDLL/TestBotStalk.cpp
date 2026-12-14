#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include <math.h>
#include <sstream>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// stalk <name>...: the PRod kills patrol ICs from behind before they are alert. Retail weapon note of the PRod: "stealth
// weapon to disable non-alert enemies from behind"; an IC hears no footstep (HearEnemyFootstep 0) and sees only in a cone
// of 140 degrees.
namespace
{
	const float kStalkPoll			= 0.2f;
	const float kStalkThreats		= 6000.0f;
	const float kStalkReplan		= 120.0f;	// the goal moved this far from the last plan: plan again
	const float kStalkWalkRadius	= 60.0f;
	const float kStalkStrike		= 220.0f;	// nearer than this (flat) and on its floor: walk straight at it with the fire key
	const float kStalkStrikeLeave	= 380.0f;
	const float kStalkFloorGap		= 90.0f;
	const float kStalkFire			= 125.0f;
	const float kStalkClose			= 60.0f;
	const float kStalkSneakSwitch	= 1.5f;		// a sneak wait this long: go for another target
	const float kStalkViewCos		= 0.34f;	// half of the 140-degree sight cone of an IC
	const float kStalkViewRange		= 2000.0f;	// SeeEnemyDistance of IC_Regular
	const float kStalkTowardCos		= 0.3f;		// the AI walks or faces this near to the line to the player
	const float kStalkFlank			= 350.0f;

	std::string Text(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	std::string LowerText(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	float FlatGap(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

void CTestBot::ReadStalkThreats(Command& cmd, const std::string& sText, const LTVector& vPos, float fStep)
{
	Stalk& k = m_Stalk;
	for (size_t t = 0; t < k.aTargets.size(); ++t) k.aTargets[t].bListed = false;
	bool bFinderWatches = false;
	std::istringstream in(sText);
	std::string sLine;
	while (std::getline(in, sLine))
	{
		char szName[128] = "";
		char szWeapon[64] = "", szState[64] = "";
		LTVector v, vVel;
		float fHalf = 0.0f, fDist = 0.0f, fHealth = 0.0f, fMax = 0.0f, fSkip[10];
		int nLos = 0, nTargets = 0, nShoot = 0, nSkip[6], nLocked = 0;
		float fTorsoX = 0.0f, fTorsoZ = 0.0f;
		if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d %f %f %f %f %63s %d %d %f %f %f %f %f %d %d %d %63s %d %f %f", szName, &v.x, &v.y, &v.z,
			&vVel.x, &vVel.y, &vVel.z, &fHalf, &fDist, &nLos, &nTargets, &nShoot, &fHealth, &fMax, &fSkip[0], &fSkip[1], szWeapon, &nSkip[0], &nSkip[1],
			&fSkip[2], &fSkip[3], &fSkip[4], &fSkip[5], &fSkip[6], &nSkip[2], &nSkip[3], &nSkip[4], szState, &nLocked, &fTorsoX, &fTorsoZ) == 31)
		{
			for (size_t t = 0; t < k.aTargets.size(); ++t)
			{
				StalkTarget& g = k.aTargets[t];
				if (LowerText(szName) != g.sKey || fHealth <= 0.0f) continue;
				g.bListed = true;
				g.bKnown = true;
				g.vPos = v;
				g.fHalf = fHalf;
				g.bLos = nLos != 0;
				LTVector vFace(vVel.x, 0.0f, vVel.z);
				g.bWalks = vFace.Mag() >= 30.0f;
				if (!g.bWalks) vFace = LTVector(fTorsoX, 0.0f, fTorsoZ);
				if (vFace.Mag() > 0.01f) g.vFace = vFace / vFace.Mag();
				LTVector vTo(vPos.x - v.x, 0.0f, vPos.z - v.z);
				const float fFlat = vTo.Mag();
				g.fFacing = fFlat > 1.0f ? vTo.Dot(g.vFace) / fFlat : 1.0f;
				g.bInView = g.bLos && fFlat < kStalkViewRange && g.fFacing > kStalkViewCos;
				if (g.bInView)
				{
					g.fViewTime += fStep;
					if (!g.bViewLogged) Log(cmd.sId, "info", Text("the player is in the sight cone of %s at %.0f, facing %.2f", g.sName.c_str(), fFlat, g.fFacing));
					g.bViewLogged = true;
				}
				if (nTargets && !g.bAlert)
				{
					g.bAlert = true;
					g.fAlertDist = vPos.Dist(v);
					Log(cmd.sId, "info", Text("%s targets the player at %.0f (state %s)", g.sName.c_str(), g.fAlertDist, szState));
				}
			}
			continue;
		}
		char szFinder[128] = "";
		int nClear = 0, nWatches = 0;
		float fFinderHealth = 0.0f, fFinderMax = 0.0f;
		if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f %f %d", szFinder, &v.x, &v.y, &v.z, &nClear, &fFinderHealth, &fFinderMax, &nWatches) == 8 && nWatches && fFinderHealth > 0.0f)
		{
			bFinderWatches = true;
			if (!k.bFinderLogged) Log(cmd.sId, "info", Text("%s sees the player at (%.0f %.0f %.0f), from (%.0f %.0f %.0f)", szFinder, vPos.x, vPos.y, vPos.z, v.x, v.y, v.z));
			k.bFinderLogged = true;
		}
	}
	if (bFinderWatches) k.fFinderTime += fStep;
	for (size_t t = 0; t < k.aTargets.size(); ++t)
	{
		StalkTarget& g = k.aTargets[t];
		if (g.bKnown && !g.bListed && !g.bDead)
		{
			g.bDead = true;
			Log(cmd.sId, "info", Text("%s is dead after %.1f s", g.sName.c_str(), Now() - cmd.fStart));
		}
	}
}

// The next target: one that does not face the player and has no line to it, else the nearest that does not see the player.
// A target that faces the player comes last: the walk then goes to its side, out of its sight cone.
int CTestBot::PickStalkTarget(const LTVector& vPos) const
{
	const Stalk& k = m_Stalk;
	int nBest = -1;
	float fBest = 0.0f;
	for (size_t t = 0; t < k.aTargets.size(); ++t)
	{
		const StalkTarget& g = k.aTargets[t];
		if (!g.bKnown || g.bDead) continue;
		const bool bHigh = k.bBelow && g.vPos.y - g.fHalf > k.fBelow;
		const float fRank = (bHigh ? 40000.0f : 0.0f) + (g.bInView ? 20000.0f : 0.0f) + (g.fFacing > kStalkTowardCos ? 10000.0f : 0.0f) + FlatGap(vPos, g.vPos);
		if (nBest < 0 || fRank < fBest)
		{
			nBest = (int)t;
			fBest = fRank;
		}
	}
	return nBest;
}

CTestBot::Status CTestBot::UpdateStalk(Command& cmd, std::string& sResult)
{
	Stalk& k = m_Stalk;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		k = Stalk();
		for (size_t i = 0; i < cmd.aArgs.size(); ++i)
		{
			if (LowerText(cmd.aArgs[i]) == "behind" && i + 1 < cmd.aArgs.size()) k.fBehind = (float)atof(cmd.aArgs[++i].c_str());
			else if (LowerText(cmd.aArgs[i]) == "below" && i + 1 < cmd.aArgs.size())
			{
				k.bBelow = true;
				k.fBelow = (float)atof(cmd.aArgs[++i].c_str());
			}
			else
			{
				StalkTarget g;
				g.sName = cmd.aArgs[i];
				g.sKey = LowerText(cmd.aArgs[i]);
				k.aTargets.push_back(g);
			}
		}
		if (k.aTargets.empty())
		{
			sResult = "needs an AI: stalk <name>... [behind <units>] [below <y>]";
			return kFail;
		}
		k.nStartHealth = g_pPlayerStats->GetHealth();
		k.nStartEnergy = g_pPlayerStats->GetEnergy();
		cmd.nStage = 1;
	}
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	if (g_pPlayerMgr->IsPlayerDead())
	{
		ReleaseAll();
		sResult = Text("the player died; %s", StalkSummary(cmd).c_str());
		return kFail;
	}
	if (!k.nThreats && fNow - k.fPoll >= kStalkPoll)
	{
		k.nThreats = SendRequest(Text("threats %.0f", kStalkThreats));
		k.fPoll = fNow;
	}
	const Reply* pReply = k.nThreats ? GetReply(k.nThreats) : LTNULL;
	if (pReply && pReply->bDone)
	{
		k.nThreats = 0;
		const float fStep = k.fLastSample > 0.0f ? fNow - k.fLastSample : 0.0f;
		k.fLastSample = fNow;
		ReadStalkThreats(cmd, pReply->sText, vPos, fStep);
		k.nAnswers++;
		bool bLeft = false;
		for (size_t t = 0; t < k.aTargets.size(); ++t)
		{
			if (!k.aTargets[t].bKnown && k.nAnswers >= 3)
			{
				ReleaseAll();
				sResult = "no AI " + k.aTargets[t].sName + " with health on the server";
				return kFail;
			}
			bLeft = bLeft || !k.aTargets[t].bDead;
		}
		if (!bLeft)
		{
			ReleaseAll();
			sResult = Text("all dead; %s", StalkSummary(cmd).c_str());
			return kOk;
		}
		// A target that saw the player or is in reach of the PRod is engaged: the walk does not leave it.
		const bool bEngaged = k.nCurrent >= 0 && !k.aTargets[k.nCurrent].bDead && (k.bStrike || k.aTargets[k.nCurrent].bAlert);
		const bool bCurrentBad = k.nCurrent >= 0 && !bEngaged && (k.aTargets[k.nCurrent].bInView || k.aTargets[k.nCurrent].fFacing > kStalkTowardCos ||
			(k.bBelow && k.aTargets[k.nCurrent].vPos.y - k.aTargets[k.nCurrent].fHalf > k.fBelow));
		if (k.nCurrent < 0 || k.aTargets[k.nCurrent].bDead || (!k.bStrike && bCurrentBad))
		{
			const int nPick = PickStalkTarget(vPos);
			if (nPick != k.nCurrent && nPick >= 0)
			{
				const StalkTarget& g = k.aTargets[nPick];
				Log(cmd.sId, "info", Text("target %s at %.0f, facing the player %.2f%s", g.sName.c_str(), FlatGap(vPos, g.vPos), g.fFacing, g.bInView ? ", it can see the player" : ""));
				k.nCurrent = nPick;
				k.bStrike = false;
				ReleaseAll();
				cmd.move.eState = Mover::kIdle;
				k.nSwitches++;
			}
		}
	}
	if (k.nCurrent < 0)
	{
		sResult = "waiting for the server";
		return kRunning;
	}
	StalkTarget& g = k.aTargets[k.nCurrent];
	const float fFlat = FlatGap(vPos, g.vPos);
	const float fFloorGap = fabsf((vPos.y - vDims.y) - (g.vPos.y - g.fHalf));
	if (!k.bStrike && fFlat < kStalkStrike && fFloorGap < kStalkFloorGap)
	{
		k.bStrike = true;
		ReleaseAll();
		cmd.move.eState = Mover::kIdle;
		Log(cmd.sId, "info", Text("strike at %s from %.0f, %s, energy %u", g.sName.c_str(), fFlat, g.bAlert ? "it is alert" : "it is not alert", g_pPlayerStats->GetEnergy()));
		g.fStrikeStart = fNow;
	}
	else if (k.bStrike && (fFlat > kStalkStrikeLeave || fFloorGap > kStalkFloorGap * 2.0f))
	{
		k.bStrike = false;
		ReleaseAll();
		Log(cmd.sId, "info", Text("%s is %.0f away: walk again", g.sName.c_str(), fFlat));
	}
	sResult = Text("%s at %.0f, %s", g.sName.c_str(), fFlat, k.bStrike ? "strike" : "walk");
	if (k.bStrike)
	{
		const LTVector vChest(g.vPos.x, g.vPos.y + g.fHalf * 0.3f, g.vPos.z);
		ReleaseAll();
		AimAt(vChest);
		if (fFlat > kStalkClose) Hold(COMMAND_ID_FORWARD);
		if (fFlat < kStalkFire && g_pPlayerStats->GetEnergy() > 0)
		{
			Hold(COMMAND_ID_FIRING);
			k.fFireTime += fNow - k.fLastFrame;
		}
		k.fLastFrame = fNow;
		return kRunning;
	}
	// Behind the AI, on the side away from its walk: the player comes from out of its sight cone. An AI that faces the
	// player gets the goal at its side, on the side of the player.
	LTVector vGoal(g.vPos.x - g.vFace.x * k.fBehind, g.vPos.y - g.fHalf, g.vPos.z - g.vFace.z * k.fBehind);
	if (g.fFacing > kStalkTowardCos && !g.bAlert)
	{
		LTVector vSide(-g.vFace.z, 0.0f, g.vFace.x);
		if (vSide.Dot(LTVector(vPos.x - g.vPos.x, 0.0f, vPos.z - g.vPos.z)) < 0.0f) vSide = -vSide;
		vGoal = LTVector(g.vPos.x + vSide.x * kStalkFlank, g.vPos.y - g.fHalf, g.vPos.z + vSide.z * kStalkFlank);
	}
	if (cmd.move.eState == Mover::kIdle || cmd.move.eState == Mover::kArrived || cmd.move.eState == Mover::kFailed || FlatGap(vGoal, k.vGoal) > kStalkReplan)
	{
		if (cmd.move.eState == Mover::kFailed) k.nWalkFails++;
		k.vGoal = vGoal;
		k.nPlans++;
		StartMove(cmd.move, vGoal, kStalkWalkRadius, Mover::kVolumes, false, true);
	}
	UpdateMove(cmd.move);
	// "sneak on": the walk waits while an AI would see the way ahead. The wait counts, and a long one sends the walk to
	// another target.
	if (cmd.move.fSneakWait >= 0.0f)
	{
		k.fSneakTime += fNow - k.fLastFrame;
		if (fNow - cmd.move.fSneakWait > kStalkSneakSwitch)
		{
			for (size_t n = 1; n < k.aTargets.size(); ++n)
			{
				const int nNext = (int)((k.nCurrent + n) % k.aTargets.size());
				if (!k.aTargets[nNext].bKnown || k.aTargets[nNext].bDead) continue;
				Log(cmd.sId, "info", Text("the way to %s is in view: target %s", g.sName.c_str(), k.aTargets[nNext].sName.c_str()));
				k.nCurrent = nNext;
				k.nSwitches++;
				ReleaseAll();
				cmd.move.eState = Mover::kIdle;
				cmd.move.fSneakWait = -1.0f;
				break;
			}
		}
	}
	k.fLastFrame = fNow;
	return kRunning;
}

std::string CTestBot::StalkSummary(const Command& cmd) const
{
	const Stalk& k = m_Stalk;
	std::string s = Text("%.1f s, %.1f s of fire, %.1f s of sneak waits, %.1f s seen by a Finder, %d target changes, %d plans, %d failed walks, health %u -> %u, energy %u -> %u",
		Now() - cmd.fStart, k.fFireTime, k.fSneakTime, k.fFinderTime, k.nSwitches, k.nPlans, k.nWalkFails, k.nStartHealth, g_pPlayerStats->GetHealth(), k.nStartEnergy,
		g_pPlayerStats->GetEnergy());
	for (size_t t = 0; t < k.aTargets.size(); ++t)
	{
		const StalkTarget& g = k.aTargets[t];
		s += Text("; %s %s, %s, %.1f s in its sight cone", g.sName.c_str(), g.bDead ? "dead" : "alive",
			g.bAlert ? Text("it targeted the player at %.0f", g.fAlertDist).c_str() : "it never targeted the player", g.fViewTime);
	}
	return s;
}
