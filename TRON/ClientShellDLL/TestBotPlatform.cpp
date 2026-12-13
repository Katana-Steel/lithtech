#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

// The moving platforms of m05-04. Each platform is a door that triggers itself when it closes, and all of them start at
// jumpystartup. Each move ends on a frame, and the next move starts on a later frame, so the doors drift apart: by the
// right chain, Right05 is about 3 s off Right03 at TimeScale 2. One server answer per door gives the state and the
// time into the move, and the client clock does the rest.
namespace
{
	const int kStateOpen = 1;		// AWM_STATE_ON
	const int kStateOpening = 2;	// AWM_STATE_POWERON
	const int kStateClosing = 4;	// AWM_STATE_POWEROFF

	std::string PhaseFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool PhaseNumber(const std::string& s, const char* szKey, float& f)
	{
		size_t n = s.find(szKey);
		if (n == std::string::npos) return false;
		f = (float)atof(s.c_str() + n + strlen(szKey));
		return true;
	}

	// The open and close cycle of a door, from the server answer to "obj <door>".
	struct DoorCycle
	{
		int		nState;
		float	fAge;
		float	fOn;
		float	fOff;
		float	fOffY;
		float	fOnY;
		float	fHalfY;		// half the height of the model: the top is the position plus this

		bool Parse(const std::string& s)
		{
			float fState = 0.0f;
			size_t nTimes = s.find("\"doorTimes\":[");
			size_t nEnds = s.find("\"doorEnds\":[");
			size_t nDims = s.find("\"dims\":[");
			if (s.find("\"exists\":true") == std::string::npos || !PhaseNumber(s, "\"doorState\":", fState) || !PhaseNumber(s, "\"doorAge\":", fAge)
				|| nTimes == std::string::npos || sscanf(s.c_str() + nTimes + 13, "%f,%f", &fOn, &fOff) != 2 || fOn + fOff <= 0.0f
				|| nEnds == std::string::npos || sscanf(s.c_str() + nEnds + 12, "%f,%f", &fOffY, &fOnY) != 2)
				return false;
			float fDimX = 0.0f;
			fHalfY = 0.0f;
			if (nDims != std::string::npos) sscanf(s.c_str() + nDims + 8, "%f,%f", &fDimX, &fHalfY);
			nState = (int)fState;
			return true;
		}

		float Period() const { return fOn + fOff; }

		// Seconds after the start of the open move.
		float Phase() const
		{
			if (nState == kStateOpening) return LTMAX(fAge, 0.0f);
			if (nState == kStateClosing) return fOn + LTMAX(fAge, 0.0f);
			if (nState == kStateOpen) return fOn;
			return 0.0f;
		}

		// The top of the door at a phase, with the sine ease of ActiveWorldModel (AWM_WAVE_SINE).
		float TopAt(float fPhase) const
		{
			fPhase = fmodf(fPhase, Period());
			if (fPhase < 0.0f) fPhase += Period();
			if (fPhase < fOn)
				return fOffY + (fOnY - fOffY) * 0.5f * (1.0f - cosf(MATH_PI * fPhase / fOn)) + fHalfY;
			return fOnY + (fOffY - fOnY) * 0.5f * (1.0f - cosf(MATH_PI * (fPhase - fOn) / LTMAX(fOff, 0.001f))) + fHalfY;
		}
	};
}

CTestBot::Status CTestBot::WaitForPhase(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (a.size() < 3)
	{
		sResult = "needs wait-for phase <door> <seconds>";
		return kFail;
	}
	if (cmd.nStage == 0)
	{
		cmd.nRequest = SendRequest("obj " + a[1]);
		cmd.nStage = 1;
		cmd.nValue = 0;
		return kRunning;
	}
	if (cmd.nStage == 1)
	{
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		DoorCycle door;
		if (!door.Parse(pReply->sText))
		{
			sResult = a[1] + " is not a door with a move: " + pReply->sText.substr(0, 300);
			return kFail;
		}
		float fPhase = door.Phase();
		float fPeriod = door.Period();
		float fWait = fmodf((float)atof(a[2].c_str()) - fPhase, fPeriod);
		if (fWait < 0.0f) fWait += fPeriod;
		if (cmd.nValue == 1 && fWait > fPeriod - 1.0f) fWait = 0.0f;	// the second answer is just past the phase
		cmd.fValue = Now() + fWait;
		cmd.nStage = 2;
		cmd.nValue = (cmd.nValue == 0 && fWait > 3.0f) ? 1 : 2;
		Log(cmd.sId, "info", PhaseFormat("%s: state %d, move age %.3f, phase %.3f of %.3f: wait %.3f s", a[1].c_str(), door.nState, door.fAge, fPhase, fPeriod, fWait));
	}
	// A blocked door stops its move, and its phase changes. After a long wait, ask the server again before the end.
	if (cmd.nValue == 1 && cmd.fValue - Now() < 1.5f)
	{
		cmd.nRequest = SendRequest("obj " + a[1]);
		cmd.nStage = 1;
		return kRunning;
	}
	if (Now() < cmd.fValue) return kRunning;
	sResult = PhaseFormat("%s at phase %s", a[1].c_str(), a[2].c_str());
	return kOk;
}

// wait-for meet <from> <to> [below <d>] [for <s>]: waits until the top of the door <to> is level with the top of the
// door <from>, or at most <d> below it (default 48), for <s> seconds (default 0.4: the time of a hop). If the doors
// do not meet in the next 40 s, it waits for the time with the smallest step.
CTestBot::Status CTestBot::WaitForMeet(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (a.size() < 3)
	{
		sResult = "needs wait-for meet <from> <to> [below <d>] [for <s>]";
		return kFail;
	}
	if (cmd.nStage == 0)
	{
		cmd.nRequest = SendRequest("obj " + a[1]);
		cmd.nStage = 1;
		return kRunning;
	}
	if (cmd.nStage == 1)
	{
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		cmd.sValue = pReply->sText;
		cmd.fStageTime = Now();
		cmd.nRequest = SendRequest("obj " + a[2]);
		cmd.nStage = 2;
		return kRunning;
	}
	if (cmd.nStage == 2)
	{
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		DoorCycle from, to;
		if (!from.Parse(cmd.sValue) || !to.Parse(pReply->sText))
		{
			sResult = "not two doors with a move: " + cmd.sValue.substr(0, 200) + " " + pReply->sText.substr(0, 200);
			return kFail;
		}
		float fBelow = 48.0f, fFor = 0.4f;
		for (size_t i = 3; i + 1 < a.size(); i += 2)
		{
			if (a[i] == "below") fBelow = (float)atof(a[i + 1].c_str());
			else if (a[i] == "for") fFor = (float)atof(a[i + 1].c_str());
		}
		// The answer for <from> is older than the answer for <to>.
		float fFromPhase = from.Phase() + (Now() - cmd.fStageTime);
		float fToPhase = to.Phase();
		const float kStep = 0.02f, kStepUp = 16.0f;
		float fBest = 0.0f, fBestCost = 1e9f;
		for (float t = 0.0f; t < 40.0f; t += kStep)
		{
			float fCost = 0.0f;
			for (float u = t; u <= t + fFor; u += kStep)
			{
				float fRise = to.TopAt(fToPhase + u) - from.TopAt(fFromPhase + u);
				fCost = LTMAX(fCost, LTMAX(fRise - kStepUp, -fBelow - fRise));
			}
			if (fCost < fBestCost)
			{
				fBestCost = fCost;
				fBest = t;
			}
			if (fCost <= 0.0f) break;
		}
		cmd.fValue = Now() + fBest;
		cmd.nStage = 3;
		Log(cmd.sId, "info", PhaseFormat("%s phase %.3f, %s phase %.3f: wait %.3f s, step %.0f past the limit", a[1].c_str(), fFromPhase, a[2].c_str(), fToPhase,
			fBest, LTMAX(fBestCost, 0.0f)));
		if (fBestCost > 0.0f) Log(cmd.sId, "info", PhaseFormat("%s and %s do not meet in 40 s: the smallest step", a[1].c_str(), a[2].c_str()));
	}
	if (Now() < cmd.fValue) return kRunning;
	sResult = PhaseFormat("%s meets %s", a[2].c_str(), a[1].c_str());
	return kOk;
}

// hop <x> <y> <z> [for <s>]: turns to the point and holds forward until the player stands within 10 of it (flat
// distance), for at most s seconds (default 3). A walk from one moving platform to the next: goto stops at a fall or
// 48 short of its goal, and a platform window is often shorter than the time that this costs.
CTestBot::Status CTestBot::HopCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	if (a.size() < 3)
	{
		sResult = "needs hop <x> <y> <z> [for <s>]";
		return kFail;
	}
	const LTVector vGoal((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
	float fFor = 3.0f;
	if (a.size() >= 5 && a[3] == "for") fFor = (float)atof(a[4].c_str());
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims))
	{
		sResult = "no player";
		return kFail;
	}
	float dx = vGoal.x - vPos.x, dz = vGoal.z - vPos.z;
	float fFlat = sqrtf(dx * dx + dz * dz);
	if (fFlat <= 10.0f && cmd.nStage == 0)
	{
		cmd.nStage = 1;
		cmd.fStageTime = Now();
	}
	if (cmd.nStage == 1)
	{
		// The player keeps its speed in the air and on a platform that moves: back against the speed to stop on the point.
		LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
		vVel.y = 0.0f;
		if (vVel.Mag() < 40.0f || Now() - cmd.fStageTime > 1.0f)
		{
			sResult = PhaseFormat("at (%.0f %.0f %.0f), %.0f from the point", vPos.x, vPos.y, vPos.z, fFlat);
			return kOk;
		}
		AimAt(vPos + vVel);
		Hold(COMMAND_ID_REVERSE);
		return kRunning;
	}
	if (Now() - cmd.fStart > fFor)
	{
		sResult = PhaseFormat("timeout after %.1f s at (%.0f %.0f %.0f), %.0f from the point", fFor, vPos.x, vPos.y, vPos.z, fFlat);
		return kFail;
	}
	AimAt(LTVector(vGoal.x, vPos.y, vGoal.z));
	Hold(COMMAND_ID_FORWARD);
	return kRunning;
}
