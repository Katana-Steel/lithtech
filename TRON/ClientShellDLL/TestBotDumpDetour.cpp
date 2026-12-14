#include "Stdafx.h"
#include "TestBot.h"
#include <sstream>
#include <stdarg.h>
#include <stdio.h>

// guard on <radius> dumps: after a guard fight that hit an enemy, the walk takes the core dumps near the player that
// hold items that the player lacks (a permission set that a dead AI drops), then goes on. A core dump disappears
// 50 s after the death (CoreDump kTetrasLifetime). m02-03 r13: a guard fight in the ArchiveBin04 download killed
// Regular05; its core dump with permission set 5 was gone before the next use-dumps line, and ArchiveBin07 refused the use.
namespace
{
	const float		kDumpReach		= 2500.0f;	// the detour takes a core dump this near the player
	const float		kDumpTimeout	= 40.0f;
	const float		kDumpAnswer		= 5.0f;		// the wait for the object list of the server
	const unsigned	kAllVolumes		= 1000000;	// an explore page from this volume index holds only the object lines

	std::string DumpFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}
}

bool CTestBot::StartDumpDetour()
{
	if (!m_bGuardDumps || m_Fight.nHits == 0 || g_pPlayerMgr->IsPlayerDead()) return false;
	m_DumpCmd = Command();
	m_DumpCmd.sId = m_Current.sId + "d";
	m_DumpCmd.nRequest = SendRequest(DumpFormat("explore %u", kAllVolumes));
	m_DumpCmd.fStart = Now();
	m_fDumpPaused = m_GuardCmd.fStart;
	m_bDumpUse = false;
	m_bDumpDetour = true;
	return true;
}

void CTestBot::UpdateDumpDetour()
{
	if (!m_bDumpUse)
	{
		const Reply* pReply = GetReply(m_DumpCmd.nRequest);
		if (!pReply || !pReply->bDone)
		{
			if (Now() - m_DumpCmd.fStart < kDumpAnswer) return;
			Log(m_DumpCmd.sId, "info", "dump detour: no object list from the server in 5 s, the walk goes on");
			m_bDumpDetour = false;
			RestartWalk(m_fDumpPaused);
			return;
		}
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		std::istringstream in(pReply->sText);
		std::string sLine, sBest;
		float fBest = kDumpReach;
		while (std::getline(in, sLine))
		{
			char szClass[64] = "", szName[128] = "";
			LTVector v, d;
			int nLacking = 0, nHealth = 0;
			if (sscanf(sLine.c_str(), "O %63s %127s %f %f %f %f %f %f %d %d", szClass, szName, &v.x, &v.y, &v.z, &d.x, &d.y, &d.z, &nLacking, &nHealth) != 10) continue;
			if (std::string(szClass) != "CoreDump" || nLacking <= 0) continue;
			float fDist = v.Dist(vPos);
			if (fDist < fBest)
			{
				fBest = fDist;
				sBest = szName;
			}
		}
		if (sBest.empty())
		{
			m_bDumpDetour = false;
			RestartWalk(m_fDumpPaused);
			return;
		}
		std::string sId = m_DumpCmd.sId;
		m_DumpCmd = Command();
		m_DumpCmd.sId = sId;
		m_DumpCmd.sVerb = "use";
		m_DumpCmd.aArgs.push_back(sBest);
		m_DumpCmd.aArgs.push_back("timeout");
		m_DumpCmd.aArgs.push_back(DumpFormat("%.0f", kDumpTimeout));
		m_DumpCmd.sLine = DumpFormat("use %s timeout %.0f", sBest.c_str(), kDumpTimeout);
		// The detour is not an action of the script: a wait-for after the walk sees the messages since the walk started.
		uint32 nLastActionTotal = m_nLastActionTotal;
		size_t nLastStartMsgs = m_nLastStartMsgs;
		StartCommand(m_DumpCmd);
		m_nLastActionTotal = nLastActionTotal;
		m_nLastStartMsgs = nLastStartMsgs;
		m_bDumpUse = true;
		Log(sId, "start", DumpFormat("%s (after the guard fight: a core dump %.0f away holds items that the player lacks)", m_DumpCmd.sLine.c_str(), fBest));
		return;
	}
	std::string sResult;
	Status eStatus = UpdateCommand(m_DumpCmd, sResult);
	if (eStatus == kRunning && Now() - m_DumpCmd.fStart > m_DumpCmd.fTimeout)
	{
		eStatus = kFail;
		sResult = "timeout: " + sResult;
	}
	if (eStatus == kRunning) return;
	ReleaseAll();
	Log(m_DumpCmd.sId, eStatus == kOk ? "ok" : "fail", "core dump after the guard fight: " + sResult);
	m_bDumpDetour = false;
	m_bDumpUse = false;
	RestartWalk(m_fDumpPaused);
}
