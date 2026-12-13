#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include "ClientWeaponMgr.h"
#include "ClientWeapon.h"
#include "WeaponMgr.h"
#include <stdarg.h>
#include <stdio.h>

// The stall log: a command that must move the player, but the player stays within kStallRadius for kStallTime.
namespace
{
	const float kStallRadius	= 64.0f;
	const float kStallTime		= 5.0f;

	std::string Text(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool IsMoveVerb(const std::string& v)
	{
		return v == "goto" || v == "enter" || v == "use" || v == "talk" || v == "download" || v == "fight" || v == "explore" || v == "throw-disc";
	}

	const char* ModeName(int eMode)
	{
		return eMode == 0 ? "volumes" : eMode == 1 ? "grid" : "straight";
	}

	const char* StateName(int eState)
	{
		static const char* s_aNames[] = { "idle", "waitpath", "moving", "arrived", "failed" };
		return eState >= 0 && eState < 5 ? s_aNames[eState] : "?";
	}
}

const CTestBot::Command* CTestBot::ActiveMoveCommand(std::string& sWhat) const
{
	if (m_bGuardFight) { sWhat = "guard fight"; return &m_GuardCmd; }
	if (m_bReactRetreat) { sWhat = "retreat"; return &m_ReactCmd; }
	if (m_bNoteDetour) { sWhat = "note detour"; return &m_NoteCmd; }
	if (m_bAlarmDetour) { sWhat = "alarm detour"; return &m_AlarmCmd; }
	if (m_bEnergyDetour) { sWhat = "energy detour"; return &m_EnergyCmd; }
	if (m_bCurrent && IsMoveVerb(m_Current.sVerb)) { sWhat = m_Current.sVerb; return &m_Current; }
	return LTNULL;
}

std::string CTestBot::StallText(const Command& cmd, const std::string& sWhat) const
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	CClientWeaponMgr* pMgr = g_pPlayerMgr->GetClientWeaponMgr();
	CClientWeapon* pWeapon = pMgr ? (CClientWeapon*)pMgr->GetCurrentClientWeapon() : LTNULL;
	const WEAPON* w = pWeapon ? g_pWeaponMgr->GetWeapon(pWeapon->GetWeaponId()) : LTNULL;
	const Mover& m = cmd.move;
	std::string s = Text("at (%.0f %.0f %.0f), %s %s [%s], stage %d, health %u energy %u weapon %s",
		vPos.x, vPos.y - vDims.y, vPos.z, sWhat.c_str(), cmd.sId.c_str(), cmd.sLine.c_str(), cmd.nStage,
		g_pPlayerStats->GetHealth(), g_pPlayerStats->GetEnergy(), w ? w->szName : "-");
	s += Text("; path %s %s point %u of %u, stops %d, replans %d", ModeName(m.eMode), StateName(m.eState), (unsigned)m.nNext,
		(unsigned)m.aPoints.size(), m.nStops, m.nReplans);
	if (m.nNext < m.aPoints.size())
	{
		const LTVector& p = m.aPoints[m.nNext].vPos;
		s += Text(" to (%.0f %.0f %.0f) at %.0f", p.x, p.y, p.z, (p - vPos).Mag());
	}
	if (!m.sNote.empty()) s += ", note " + m.sNote.substr(0, 160);
	if (sWhat == "fight" || sWhat == "guard fight")
		s += Text("; fight hits %d shots %d retreat %d%s", m_Fight.nHits, m_Fight.nShots, m_Fight.bRetreat ? 1 : 0,
			m_Fight.bRetreat ? (" to " + m_Fight.sRetreatTo).c_str() : "");
	std::string sEnemies;
	int nShown = 0;
	for (size_t i = 0; i < m_Fight.aEnemies.size() && nShown < 4; ++i)
	{
		const ThreatInfo& t = m_Fight.aEnemies[i];
		if (t.fHealth <= 0.0f) continue;
		sEnemies += Text("%s%s %.0f%s%s", nShown ? ", " : "", t.sName.c_str(), t.fDist, t.bLos ? " los" : "", t.bCanShoot ? " shoots" : "");
		++nShown;
	}
	s += Text("; enemies (%.1f s old) %s", Now() - m_Fight.fThreatTime, sEnemies.empty() ? "-" : sEnemies.c_str());
	return s;
}

void CTestBot::UpdateStall()
{
	UpdateFightStall();
	std::string sWhat;
	const Command* pCmd = IsPlaying() && !g_pPlayerMgr->IsPlayerDead() ? ActiveMoveCommand(sWhat) : LTNULL;
	LTVector vPos, vDims;
	if (pCmd) GetPlayerPos(vPos, vDims);
	// A held activation (a transfer), an open window (a download, the items of a core dump) and a fight that lands hits keep the player in place on purpose.
	bool bBusy = pCmd && (m_abHeld[COMMAND_ID_ACTIVATE] || (pCmd->sVerb == "download" && pCmd->nStage >= 6) || (pCmd->sVerb == "use" && pCmd->nStage == 7) || ((sWhat == "fight" || sWhat == "guard fight") && Now() - m_fStallHitTime < 2.0f));
	if (pCmd && (sWhat == "fight" || sWhat == "guard fight") && m_Fight.nHits != m_nStallHits)
	{
		m_nStallHits = m_Fight.nHits;
		m_fStallHitTime = Now();
	}
	std::string sKey = pCmd ? pCmd->sId : std::string();
	bool bMoved = pCmd && (vPos - m_vStallFrom).Mag() > kStallRadius;
	if (!pCmd || bBusy || bMoved || sKey != m_sStallId)
	{
		if (m_bStalled)
		{
			float fFor = Now() - m_fStallSince;
			Log(m_sStallId.empty() ? "-" : m_sStallId, "info", Text("stall end after %.1f s: %s", fFor,
				!pCmd ? "the command ended or waits" : bBusy ? "an activation or a hit" : bMoved ? "the player moved" : "another command"));
			if (fFor > m_fStallMax) m_fStallMax = fFor;
		}
		m_bStalled = false;
		m_vStallFrom = vPos;
		m_fStallSince = Now();
		m_sStallId = sKey;
		return;
	}
	if (!m_bStalled && Now() - m_fStallSince > kStallTime)
	{
		m_bStalled = true;
		m_nStalls++;
		m_fStallLog = Now();
		Log(pCmd->sId, "info", Text("stall %d: under %.0f in %.0f s, ", m_nStalls, kStallRadius, kStallTime) + StallText(*pCmd, sWhat));
	}
	else if (m_bStalled && Now() - m_fStallLog > kStallTime)
	{
		m_fStallLog = Now();
		Log(pCmd->sId, "info", Text("stall %d goes on, %.0f s: ", m_nStalls, Now() - m_fStallSince) + StallText(*pCmd, sWhat));
	}
}

// A fight stall: no damage dealt for kStallTime while an enemy can shoot the player. The player can move all the time
// (strafes, dodges), so the position test does not see it.
void CTestBot::UpdateFightStall()
{
	std::string sWhat;
	const Command* pCmd = IsPlaying() && !g_pPlayerMgr->IsPlayerDead() ? ActiveMoveCommand(sWhat) : LTNULL;
	bool bFight = pCmd && (sWhat == "fight" || sWhat == "guard fight");
	bool bShooter = false;
	for (size_t i = 0; bFight && i < m_Fight.aEnemies.size(); ++i) bShooter = bShooter || (m_Fight.aEnemies[i].bCanShoot && m_Fight.aEnemies[i].fHealth > 0.0f);
	float fSince = bFight ? Now() - LTMAX(m_fStallHitTime, m_Fight.fStartTime) : 0.0f;
	bool bStuck = bFight && bShooter && fSince > kStallTime && pCmd->sId == m_sFightStallId;
	if (bFight && pCmd->sId != m_sFightStallId) m_sFightStallId = pCmd->sId;
	if (!bStuck)
	{
		if (m_bFightStalled)
			Log(m_sFightStallId, "info", Text("fight stall end after %.1f s: %s", Now() - m_fFightStallSince,
				!bFight ? "the fight ended" : !bShooter ? "no enemy can shoot the player" : "a hit"));
		m_bFightStalled = false;
		return;
	}
	std::string sArmed;
	IsArmed(sArmed);
	if (!m_bFightStalled)
	{
		m_bFightStalled = true;
		m_fFightStallSince = Now() - fSince;
		m_fStallLog = Now();
		Log(pCmd->sId, "info", Text("fight stall %d: no damage dealt for %.0f s while an enemy can shoot the player (%s), ", ++m_nFightStalls, fSince, sArmed.c_str()) + StallText(*pCmd, sWhat));
	}
	else if (Now() - m_fStallLog > kStallTime)
	{
		m_fStallLog = Now();
		Log(pCmd->sId, "info", Text("fight stall %d goes on, %.0f s (%s): ", m_nFightStalls, Now() - m_fFightStallSince, sArmed.c_str()) + StallText(*pCmd, sWhat));
	}
}
