#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "TestBotNav.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

// hop: a chain of jumps over blocks that no path search joins (m02-02: the floating cubes up to the decks of the
// CellBlock). Each point is a floor point on the next block: a straight walk runs up, jumps at the edge and lands.
namespace
{
	const float kHopLandHeight	= 16.0f;	// the feet within this of the point height: the player is on the block
	const float kHopFallMargin	= 24.0f;	// the feet this far under the block of the last landing: a fall
	const float kHopSettle		= 2.0f;		// after a walk ends in the air, the time to come down
	const float kHopStill		= 20.0f;	// the speed under which a jump starts: the speed of the last landing overshoots a small block
	const float kHopStillMax	= 1.5f;
	const float kHopRiseMargin	= 4.0f;
	const float kHopDownRadius	= 8.0f;		// the walk to a lower block: with a wider radius, the walk ends with the box still on the edge above
	const float kHopLevelRise	= 24.0f;	// a hop with a rise in this range walks: a running jump flies over a block of 64 (m02-02 cube H)

	std::string HopText(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	std::string HopLower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	bool IsNumber(const std::string& s)
	{
		if (s.empty()) return false;
		char* pEnd = LTNULL;
		strtod(s.c_str(), &pEnd);
		return pEnd && *pEnd == '\0';
	}
}

CTestBot::Status CTestBot::UpdateHop(Command& cmd, std::string& sResult)
{
	Hop& h = m_Hop;
	const std::vector<std::string>& a = cmd.aArgs;
	const float fNow = Now();
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const float fFeet = vPos.y - vDims.y;
	if (cmd.nStage == 0)
	{
		h = Hop();
		size_t i = 0;
		while (i + 2 < a.size() && IsNumber(a[i]) && IsNumber(a[i + 1]) && IsNumber(a[i + 2]))
		{
			h.aPoints.push_back(LTVector((float)atof(a[i].c_str()), (float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str())));
			i += 3;
		}
		for (; i < a.size(); ++i)
		{
			const std::string sKey = HopLower(a[i]);
			if (sKey == "radius" && i + 1 < a.size()) h.fRadius = (float)atof(a[++i].c_str());
			else if (sKey == "tries" && i + 1 < a.size()) h.nTries = LTMAX(1, atoi(a[++i].c_str()));
			else
			{
				sResult = "unknown option " + a[i] + ": jumps <x> <y> <z> [<x> <y> <z>]... [radius <r>] [tries <n>]";
				return kFail;
			}
		}
		if (h.aPoints.empty())
		{
			sResult = "needs a floor point: jumps <x> <y> <z> [<x> <y> <z>]... [radius <r>] [tries <n>]";
			return kFail;
		}
		// A rise over the jump of the player never lands: say so before the first jump.
		const float fJumpRise = TestBotNav::JumpRise(TestBotNav::GetJumpModel());
		float fFrom = fFeet;
		for (size_t n = 0; n < h.aPoints.size(); ++n)
		{
			if (h.aPoints[n].y - fFrom > fJumpRise - kHopRiseMargin)
			{
				sResult = HopText("hop %u rises %.0f to (%.0f %.0f %.0f), the jump of the player rises %.0f: a YAmp or a better one is missing",
					(unsigned)n + 1, h.aPoints[n].y - fFrom, h.aPoints[n].x, h.aPoints[n].y, h.aPoints[n].z, fJumpRise);
				return kFail;
			}
			fFrom = h.aPoints[n].y;
		}
		h.fLastFloor = fFeet;
		h.fStillSince = fNow;
		cmd.nStage = 1;
		Log(cmd.sId, "info", HopText("%u hops, jump rise %.0f", (unsigned)h.aPoints.size(), fJumpRise));
	}
	if (g_pPlayerMgr->IsPlayerDead())
	{
		ReleaseAll();
		sResult = HopText("the player died on hop %u of %u", (unsigned)h.nNext + 1, (unsigned)h.aPoints.size());
		return kFail;
	}
	const LTVector& vPoint = h.aPoints[h.nNext];
	const bool bOnGround = !!g_pPlayerMgr->GetMoveMgr()->IsOnGround();
	sResult = HopText("hop %u of %u, %d retries, feet (%.0f %.0f %.0f)", (unsigned)h.nNext + 1, (unsigned)h.aPoints.size(), h.nRetries, vPos.x, fFeet, vPos.z);
	if (h.fStillSince >= 0.0f)
	{
		ReleaseAll();
		LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
		vVel.y = 0.0f;
		if ((bOnGround && vVel.Mag() < kHopStill) || fNow - h.fStillSince > kHopStillMax)
		{
			h.fStillSince = -1.0f;
			const float fRise = vPoint.y - fFeet;
			const bool bLevel = fabsf(fRise) <= kHopLevelRise;
			// The drop test of the walk sees the deep fall beside a small block and hands the leg to the grid, which loops (climb3: 20 s).
			cmd.move.bNoDrop = fRise < -kHopLandHeight;
			StartMove(cmd.move, vPoint, fRise < -kHopLandHeight ? LTMIN(h.fRadius, kHopDownRadius) : h.fRadius, Mover::kStraight, bLevel, true);
			Log(cmd.sId, "info", HopText("hop %u of %u to (%.0f %.0f %.0f), rise %.0f, speed %.0f at the start%s", (unsigned)h.nNext + 1, (unsigned)h.aPoints.size(), vPoint.x, vPoint.y, vPoint.z, fRise, vVel.Mag(), bLevel ? ", a walk" : ""));
		}
		return kRunning;
	}
	// A hop down lands under the last block: only a feet point under both is a fall. The walk must not plan again from there.
	if (bOnGround && fFeet < LTMIN(h.fLastFloor, vPoint.y) - kHopFallMargin)
	{
		ReleaseAll();
		cmd.move.eState = Mover::kIdle;
		sResult = HopText("fell on hop %u of %u to (%.0f %.0f %.0f): feet at (%.0f %.0f %.0f), %.0f under the last block",
			(unsigned)h.nNext + 1, (unsigned)h.aPoints.size(), vPoint.x, vPoint.y, vPoint.z, vPos.x, fFeet, vPos.z, h.fLastFloor - fFeet);
		return kFail;
	}
	const Mover::State eMove = UpdateMove(cmd.move);
	if (eMove != Mover::kArrived && eMove != Mover::kFailed)
	{
		h.fEndTime = -1.0f;
		return kRunning;
	}
	if (h.fEndTime < 0.0f) h.fEndTime = fNow;
	if (!bOnGround && fNow - h.fEndTime < kHopSettle)
	{
		ReleaseAll();
		return kRunning;
	}
	h.fEndTime = -1.0f;
	const float dx = vPos.x - vPoint.x, dz = vPos.z - vPoint.z;
	const float fFlat = sqrtf(dx * dx + dz * dz);
	if (fabsf(fFeet - vPoint.y) <= kHopLandHeight && fFlat <= h.fRadius + kHopLandHeight)
	{
		Log(cmd.sId, "info", HopText("hop %u landed at (%.0f %.0f %.0f), %.0f from the point", (unsigned)h.nNext + 1, vPos.x, fFeet, vPos.z, fFlat));
		h.fLastFloor = vPoint.y;
		h.nTry = 0;
		if (++h.nNext >= h.aPoints.size())
		{
			ReleaseAll();
			sResult = HopText("%u hops, %d retries, at (%.0f %.0f %.0f), %.1f s", (unsigned)h.aPoints.size(), h.nRetries, vPos.x, fFeet, vPos.z, fNow - cmd.fStart);
			return kOk;
		}
		h.fStillSince = fNow;
		return kRunning;
	}
	ReleaseAll();
	if (++h.nTry >= h.nTries)
	{
		sResult = HopText("hop %u of %u to (%.0f %.0f %.0f) missed %d times: feet at (%.0f %.0f %.0f)",
			(unsigned)h.nNext + 1, (unsigned)h.aPoints.size(), vPoint.x, vPoint.y, vPoint.z, h.nTry, vPos.x, fFeet, vPos.z);
		return kFail;
	}
	h.nRetries++;
	Log(cmd.sId, "info", HopText("hop %u missed (%s): feet at (%.0f %.0f %.0f), %.0f from the point, try again",
		(unsigned)h.nNext + 1, eMove == Mover::kFailed ? "the walk failed" : "arrived off the block", vPos.x, fFeet, vPos.z, fFlat));
	h.fStillSince = fNow;
	return kRunning;
}
