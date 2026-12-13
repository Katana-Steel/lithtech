#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

namespace
{
	std::string Text(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float FlatGap(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}

	const float kHoldoutPoll	= 0.3f;		// the poll of the object state
	const float kHoldoutRound	= 10.0f;	// the longest fight round: then the player goes back to the point
	const float kHoldoutPause	= 1.0f;		// between two fight rounds
	const float kHoldoutMoved	= 1000.0f;	// a height change from the point that only the level makes

	bool ObjectStateMatches(const std::string& s, const std::string& sState)
	{
		bool bExists = s.find("\"exists\":true") != std::string::npos;
		if (sState == "gone") return !bExists;
		if (sState == "exists") return bExists;
		if (sState == "dead") return !bExists || s.find("\"dead\":true") != std::string::npos;
		if (sState == "alive") return bExists && s.find("\"dead\":false") != std::string::npos;
		if (sState == "hidden") return bExists && s.find("\"visible\":false") != std::string::npos;
		if (sState == "visible") return bExists && s.find("\"visible\":true") != std::string::npos;
		return false;
	}

	std::string LowerText(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	bool ReadPoint(const std::vector<std::string>& a, size_t i, LTVector& v)
	{
		if (i + 3 > a.size()) return false;
		v = LTVector((float)atof(a[i].c_str()), (float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()));
		return true;
	}
}

// holdout <x> <y> <z> until <object> <state> | for <s> [back <x> <y> <z>] [radius <r>] [drift <units>] [minhealth <percent>]
CTestBot::Status CTestBot::UpdateHoldout(Command& cmd, std::string& sResult)
{
	Holdout& h = m_Holdout;
	const std::vector<std::string>& a = cmd.aArgs;
	float fNow = Now();
	if (cmd.nStage == 0)
	{
		h = Holdout();
		if (!ReadPoint(a, 0, h.vAnchor))
		{
			sResult = "needs a point: holdout <x> <y> <z> until <object> <state> | for <s> [back <x> <y> <z>] [radius <r>] [drift <units>] [minhealth <percent>]";
			return kFail;
		}
		for (size_t i = 3; i < a.size(); ++i)
		{
			std::string sKey = LowerText(a[i]);
			if (sKey == "until" && i + 2 < a.size())
			{
				h.sObject = a[i + 1];
				h.sState = LowerText(a[i + 2]);
				i += 2;
			}
			else if (sKey == "for" && i + 1 < a.size()) h.fFor = (float)atof(a[++i].c_str());
			else if (sKey == "back" && ReadPoint(a, i + 1, h.vBack))
			{
				h.bBack = true;
				i += 3;
			}
			else if (sKey == "radius" && i + 1 < a.size()) h.fRadius = (float)atof(a[++i].c_str());
			else if (sKey == "drift" && i + 1 < a.size()) h.fDrift = (float)atof(a[++i].c_str());
			else if (sKey == "minhealth" && i + 1 < a.size()) h.sMinHealth = a[++i];
			else
			{
				sResult = "unknown option " + a[i];
				return kFail;
			}
		}
		if (h.sObject.empty() && h.fFor <= 0.0f)
		{
			sResult = "needs an end: until <object> <state> or for <s>";
			return kFail;
		}
		h.nHealthStart = g_pPlayerStats->GetHealth();
		cmd.fTimeout = LTMAX(cmd.fTimeout, h.fFor + 30.0f);
		cmd.nStage = 1;
	}
	if (g_pPlayerMgr->IsPlayerDead())
	{
		sResult = Text("the player died after %d fight rounds", h.nRounds);
		return kFail;
	}
	std::string sSummary = Text("%d fight rounds, health %u -> %u", h.nRounds, h.nHealthStart, g_pPlayerStats->GetHealth());

	// A walk back after a lift or a teleport of the level can go off an edge (m06-01: the battle lift goes down 3000).
	LTVector vNow, vNowDims;
	GetPlayerPos(vNow, vNowDims);
	if (fabsf(vNow.y - h.vAnchor.y) > kHoldoutMoved)
	{
		ReleaseAll();
		sResult = Text("the level moved the player %.0f up or down from the point, %s", fabsf(vNow.y - h.vAnchor.y), sSummary.c_str());
		return kOk;
	}

	// The end: the object state, polled on the server; or the time.
	if (!h.sObject.empty())
	{
		const Reply* pReply = h.nObjRequest ? GetReply(h.nObjRequest) : LTNULL;
		if (pReply && pReply->bDone)
		{
			h.nObjRequest = 0;
			if (ObjectStateMatches(pReply->sText, h.sState))
			{
				ReleaseAll();
				sResult = Text("%s %s after %.0f s, %s%s", h.sObject.c_str(), h.sState.c_str(), fNow - cmd.fStart, sSummary.c_str(),
					h.bBackLeg ? Text(", %.0f s at the back point", fNow - h.fBackSince).c_str() : "");
				return kOk;
			}
		}
		if (!h.nObjRequest && fNow - h.fObjPoll >= kHoldoutPoll)
		{
			h.nObjRequest = SendRequest("obj " + h.sObject);
			h.fObjPoll = fNow;
		}
	}
	else if (fNow - cmd.fStart >= h.fFor)
	{
		ReleaseAll();
		sResult = Text("%.0f s, %s", h.fFor, sSummary.c_str());
		return kOk;
	}

	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);

	// The moving damage volume of "outrun" comes near: the fights end, and the player goes to the back point and stays.
	if (OutrunStopsFight())
	{
		if (h.bFighting)
		{
			h.bFighting = false;
			Log(h.fight.sId, "ok", OutrunText());
		}
		if (h.bBack && !h.bBackLeg)
		{
			h.bBackLeg = true;
			h.fBackSince = fNow;
			cmd.move.eState = Mover::kIdle;
			Log(cmd.sId, "info", Text("holdout: %s, go to the back point (%.0f %.0f %.0f)", OutrunText().c_str(), h.vBack.x, h.vBack.y, h.vBack.z));
		}
	}
	if (h.bBackLeg)
	{
		WalkHoldout(cmd, h.vBack, 40.0f);
		sResult = "at the back point, " + sSummary;
		return kRunning;
	}

	if (h.bFighting)
	{
		std::string sFight;
		Status eFight = UpdateFight(h.fight, sFight);
		if (eFight == kRunning && fNow - h.fight.fStart > kHoldoutRound)
		{
			eFight = kOk;
			sFight = Text("the round ends after %.0f s", kHoldoutRound);
		}
		if (eFight != kRunning)
		{
			Log(h.fight.sId, eFight == kOk ? "ok" : "fail", sFight);
			h.bFighting = false;
			h.fRoundEnd = fNow;
			ReleaseAll();
		}
		sResult = "fighting, " + sSummary;
		return kRunning;
	}

	// Between the rounds the player goes back to the point: a fight walks off, and the next round starts there.
	if (FlatGap(vPos, h.vAnchor) > h.fDrift)
	{
		WalkHoldout(cmd, h.vAnchor, h.fDrift * 0.5f);
		sResult = "back to the point, " + sSummary;
		return kRunning;
	}
	cmd.move.eState = Mover::kIdle;
	if (fNow - h.fRoundEnd >= kHoldoutPause && !OutrunStopsFight())
	{
		h.fight = Command();
		h.fight.sId = cmd.sId + Text("h%d", h.nRounds);
		h.fight.sVerb = "fight";
		h.fight.aArgs.push_back(Text("%.0f", h.fRadius));
		h.fight.aArgs.push_back("nochase");
		h.fight.aArgs.push_back("noretreat");
		h.fight.aArgs.push_back("minhealth");
		h.fight.aArgs.push_back(h.sMinHealth);
		h.fight.sLine = "fight " + h.fight.aArgs[0] + " nochase noretreat minhealth " + h.sMinHealth;
		h.fight.fStart = fNow;
		h.fight.fTimeout = kHoldoutRound;
		h.fight.fStageTime = fNow;
		h.bFighting = true;
		h.nRounds++;
		Log(h.fight.sId, "start", h.fight.sLine + " (holdout round)");
	}
	sResult = "at the point, " + sSummary;
	return kRunning;
}

void CTestBot::WalkHoldout(Command& cmd, const LTVector& vGoal, float fRadius)
{
	// A straight walk first: the point is near. If it fails, the walk plans on the AI volumes.
	if (cmd.move.eState == Mover::kIdle || cmd.move.vGoal.Dist(vGoal) > 1.0f)
	{
		StartMove(cmd.move, vGoal, fRadius, Mover::kStraight, false, true);
	}
	Mover::State eMove = UpdateMove(cmd.move);
	if (eMove == Mover::kFailed && Now() - m_Holdout.fWalkFail >= 1.0f)
	{
		m_Holdout.fWalkFail = Now();
		Log(cmd.sId, "info", Text("holdout: the straight walk to (%.0f %.0f %.0f) failed, plan on the AI volumes", vGoal.x, vGoal.y, vGoal.z));
		StartMove(cmd.move, vGoal, fRadius, cmd.move.eMode == Mover::kStraight ? Mover::kVolumes : Mover::kStraight, false, true);
	}
}
