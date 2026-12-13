#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include "TRONPlayerStats.h"
#include "ClientWeaponMgr.h"
#include "WeaponMgr.h"
#include <math.h>
#include <sstream>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Energy rules of the walks (docs/test-bot.md, "Energy"). The PRod and the other energy weapons cannot fight without
// energy, and m02-02 gives no disc before its section 4. m02-02 DS1: a react fight that started with energy 6 lost
// 90 health in each of 5 tries, 2 to 4 s of walk before the goal.
namespace
{
	const float kEnergyPoll			= 1.0f;
	const float kEnergyReach		= 900.0f;	// the energy items that a detour takes, flat distance
	const float kEnergyBand			= 250.0f;	// and at most this much higher or lower
	const float kEnergyEnemyReach	= 1500.0f;	// a live hostile AI this near defers a detour without a hit
	const float kEnergyPatrolHold	= 90.0f;	// as the alarm detour: a "wait-for enemy" times the next walks to a patrol
	const float kEnergyMinGive		= 15.0f;
	const float kEnergyItemPause	= 60.0f;	// one detour to an item in this time
	const float kEnergyUseTime		= 8.0f;		// a detour gets this time, and 1 s for each kEnergyUseSpeed units of the way
	const float kEnergyUseSpeed		= 150.0f;
	const float kArmedFraction		= 0.15f;	// under this part of the maximum energy, an energy weapon has no fight left
	const float kArmedShots			= 2.0f;
	const float kLowFraction		= 0.5f;		// a detour without a hit fills the energy under this part of the maximum
	const float kUnarmedGoalNear	= 1500.0f;	// an unarmed walk with this much left goes on under fire, no retreat
	const float kUnarmedWalkFar		= 2000.0f;	// an unarmed walk under fire takes an energy detour only if it has more left
	const float kUselessFight		= 8.0f;		// a guard fight with no damage dealt for this time, under hits, ends
	const float kUselessPause		= 15.0f;	// then the hits on a walk start no fight for this time

	std::string Text(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float FlatDistance(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

bool CTestBot::IsArmed(std::string& sWhy) const
{
	float fEnergy = (float)g_pPlayerStats->GetEnergy();
	float fNeed = -1.0f;
	std::string sWeapon;
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i)) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (!pAmmo) continue;
		float fCost = ShotEnergy(i);
		// The ammo of the PRod has no damage value: it hurts by its own code. A weapon that costs energy counts.
		const bool bDamage = pAmmo->nInstDamage + pAmmo->nAreaDamage > 0;
		if (!bDamage && fCost <= 0.0f) continue;
		if (fCost <= 0.0f)
		{
			sWhy = Text("%s costs no energy", w->szName);
			return true;
		}
		float fWant = m_fEnergyReserve + LTMAX(kArmedShots * fCost, kArmedFraction * (float)g_pPlayerStats->GetMaxEnergy());
		if (fNeed < 0.0f || fWant < fNeed)
		{
			fNeed = fWant;
			sWeapon = w->szName;
		}
	}
	if (fNeed < 0.0f)
	{
		sWhy = "no weapon that does damage";
		return false;
	}
	sWhy = Text("energy %.0f, %s needs %.0f for a fight (reserve %.0f)", fEnergy, sWeapon.c_str(), fNeed, m_fEnergyReserve);
	return fEnergy >= fNeed;
}

bool CTestBot::HasAmmoDamageWeapon() const
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i)) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (pAmmo && pAmmo->nInstDamage + pAmmo->nAreaDamage > 0) return true;
	}
	return false;
}

float CTestBot::WalkLeft() const
{
	const Mover& m = m_Current.move;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	if (m.eState != Mover::kMoving || m.nNext >= m.aPoints.size()) return -1.0f;
	float fLeft = 0.0f;
	LTVector vFrom = vPos;
	for (size_t i = m.nNext; i < m.aPoints.size(); ++i)
	{
		fLeft += FlatDistance(vFrom, m.aPoints[i].vPos);
		vFrom = m.aPoints[i].vPos;
	}
	return fLeft;
}

bool CTestBot::EnergyItemNear(const std::string& sThreats, std::string& sItem, float& fDist) const
{
	LTVector vPlayer, vDims;
	GetPlayerPos(vPlayer, vDims);
	sItem.clear();
	fDist = -1.0f;
	std::istringstream in(sThreats);
	std::string sLine;
	while (std::getline(in, sLine))
	{
		char szName[128] = "", szClass[64] = "";
		LTVector v;
		float fHealth = -1.0f, fEnergy = -1.0f;
		if (sscanf(sLine.c_str(), "H %127s %f %f %f %63s %f %f", szName, &v.x, &v.y, &v.z, szClass, &fHealth, &fEnergy) != 7) continue;
		// A patch routine without end sends a negative energy.
		if (fEnergy >= 0.0f && fEnergy < kEnergyMinGive) continue;
		if (fEnergy < 0.0f && strcmp(szClass, "PatchRoutine")) continue;
		float d = FlatDistance(v, vPlayer);
		if (d > kEnergyReach || fabsf(v.y - vPlayer.y) > kEnergyBand) continue;
		std::map<std::string, float>::const_iterator it = m_mapEnergyItemTime.find(szName);
		if (it != m_mapEnergyItemTime.end() && Now() - it->second < kEnergyItemPause) continue;
		if (fDist < 0.0f || d < fDist)
		{
			fDist = d;
			sItem = szName;
		}
	}
	return !sItem.empty();
}

bool CTestBot::IsWalking() const
{
	const std::string& v = m_Current.sVerb;
	if (v == "goto" || v == "explore") return true;
	// Stage 0 plans the walk again after a break (a retreat, a detour): it is part of the walk.
	return (v == "enter" || v == "use" || v == "talk" || v == "download") && m_Current.nStage <= 1;
}

bool CTestBot::UnarmedNearGoal()
{
	std::string sWhy;
	if (!IsWalking() || IsArmed(sWhy)) return false;
	float fLeft = WalkLeft();
	if (fLeft < 0.0f || fLeft > kUnarmedGoalNear) return false;
	if (Now() - m_fUnarmedLog > 3.0f)
	{
		m_fUnarmedLog = Now();
		Log(m_Current.sId, "info", Text("unarmed (%s), %.0f of walk left: no retreat, the walk goes on", sWhy.c_str(), fLeft));
	}
	return true;
}

bool CTestBot::NoFightUnarmed(const std::string& sShooter, const std::string& sDamager)
{
	std::string sWhy;
	if (IsWalking() && Now() < m_fUselessUntil)
	{
		if (Now() - m_fUnarmedLog > 3.0f)
		{
			m_fUnarmedLog = Now();
			Log(m_Current.sId, "info", Text("the last guard fight dealt no damage: no fight against %s for %.0f s more, the walk goes on", sShooter.c_str(), m_fUselessUntil - Now()));
		}
		return true;
	}
	if (IsArmed(sWhy)) return false;
	std::string sItem;
	float fItem = -1.0f;
	if (Now() - m_fEnergyThreatsTime < 3.0f) EnergyItemNear(m_sEnergyThreats, sItem, fItem);
	if (!IsWalking())
	{
		// In a wait, the fight goes to the energy item first. Without one, an unarmed fight only takes hits.
		if (!sItem.empty() || sDamager.empty() || !StartReactRetreat(sDamager, true)) return false;
		Log(m_Current.sId, "info", Text("unarmed (%s) in %s, no energy item in reach: no fight against %s, leave the line of fire",
			sWhy.c_str(), m_Current.sVerb.c_str(), sShooter.c_str()));
		return true;
	}
	// A transfer under fire stands still for seconds: only a long walk is worth it.
	float fLeft = WalkLeft();
	if (!sItem.empty() && fLeft > kUnarmedWalkFar && fItem < 0.5f * fLeft && !m_bEnergyDetour)
	{
		Log(m_Current.sId, "info", Text("unarmed (%s): no fight against %s; %s at %.0f, the walk has %.0f left: fill the energy first",
			sWhy.c_str(), sShooter.c_str(), sItem.c_str(), fItem, fLeft));
		StartEnergyDetour(sItem, fItem, "unarmed under fire");
		return true;
	}
	if (Now() - m_fUnarmedLog > 3.0f)
	{
		m_fUnarmedLog = Now();
		Log(m_Current.sId, "info", Text("unarmed (%s): no fight against %s, the walk goes on (%.0f left)%s", sWhy.c_str(), sShooter.c_str(), fLeft,
			sItem.empty() ? ", no energy item in reach" : ""));
	}
	return true;
}

void CTestBot::StartEnergyDetour(const std::string& sItem, float fDist, const std::string& sWhy)
{
	m_mapEnergyItemTime[sItem] = Now();
	m_EnergyCmd = Command();
	m_EnergyCmd.sId = Text("%se%d", m_Current.sId.c_str(), ++m_nEnergyDetours);
	m_EnergyCmd.sVerb = "use";
	m_EnergyCmd.aArgs.push_back(sItem);
	m_EnergyCmd.sLine = "use " + sItem;
	StartCommand(m_EnergyCmd);
	m_EnergyCmd.fTimeout = kEnergyUseTime + fDist / kEnergyUseSpeed;
	m_sEnergyOwner = m_Current.sId;
	m_bEnergyDetour = true;
	Log(m_EnergyCmd.sId, "start", Text("%s (energy: %s, %u of %u, the item is %.0f away)", m_EnergyCmd.sLine.c_str(), sWhy.c_str(),
		g_pPlayerStats->GetEnergy(), g_pPlayerStats->GetMaxEnergy(), fDist));
}

void CTestBot::UpdateEnergyKeep()
{
	if (m_sEnergyWorld != m_sWorld)
	{
		m_sEnergyWorld = m_sWorld;
		m_mapEnergyItemTime.clear();
	}
	const bool bDead = !IsPlaying() || g_pPlayerMgr->IsPlayerDead();
	if (m_bEnergyDetour && (m_sEnergyOwner != m_Current.sId || m_bGuardFight || bDead))
	{
		Log(m_EnergyCmd.sId, "fail", m_bGuardFight ? "a guard fight stops the energy detour" : "the walk of the energy detour ended");
		m_bEnergyDetour = false;
	}
	const std::string& v = m_Current.sVerb;
	if (v == "wait-for" && !m_Current.aArgs.empty() && m_Current.aArgs[0] == "enemy") m_fEnergyPatrolTime = Now();
	if (m_bEnergyDetour || m_bNoteDetour || m_bAlarmDetour || m_bGuardFight || m_bReactRetreat || bDead || !IsWalkStage(m_Current))
	{
		m_nEnergyRequest = 0;
		return;
	}
	const Reply* pReply = m_nEnergyRequest ? GetReply(m_nEnergyRequest) : LTNULL;
	if (!pReply || !pReply->bDone)
	{
		if (!m_nEnergyRequest && Now() - m_fEnergyPoll >= kEnergyPoll)
		{
			m_nEnergyRequest = SendRequest(Text("threats %.0f", kEnergyEnemyReach));
			m_fEnergyPoll = Now();
		}
		return;
	}
	m_nEnergyRequest = 0;
	m_sEnergyThreats = pReply->sText;
	m_fEnergyThreatsTime = Now();
	std::string sWhy;
	if (IsArmed(sWhy) && (float)g_pPlayerStats->GetEnergy() >= kLowFraction * (float)g_pPlayerStats->GetMaxEnergy()) return;
	if (HasDisc()) return;
	std::string sItem;
	float fDist = -1.0f;
	if (!EnergyItemNear(pReply->sText, sItem, fDist)) return;
	// The walk of the script goes to this item already.
	if (!m_Current.aArgs.empty() && m_Current.aArgs[0] == sItem) return;
	std::string sDefer;
	if (Now() - m_fEnergyPatrolTime < kEnergyPatrolHold) sDefer = Text("the script timed this walk to a patrol (wait-for enemy %.0f s ago)", Now() - m_fEnergyPatrolTime);
	else if (m_bSneak || m_bCrouch) sDefer = "a stealth walk (sneak or crouch)";
	else
	{
		std::istringstream in(pReply->sText);
		std::string sLine;
		while (std::getline(in, sLine) && sDefer.empty())
		{
			char szName[128] = "";
			LTVector vPos, vVel;
			float fHalf = 0.0f, fEnemy = 0.0f;
			int nLos = 0, nTargets = 0, nShoot = 0;
			if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &vPos.x, &vPos.y, &vPos.z, &vVel.x, &vVel.y, &vVel.z,
				&fHalf, &fEnemy, &nLos, &nTargets, &nShoot) == 12 && fEnemy < kEnergyEnemyReach)
				sDefer = Text("%s at %.0f", szName, fEnemy);
		}
	}
	if (!sDefer.empty())
	{
		std::string sKey = sItem + " " + sDefer.substr(0, 12);
		if (m_sEnergyDeferLog != sKey)
		{
			m_sEnergyDeferLog = sKey;
			Log(m_Current.sId, "info", Text("energy %u of %u (%s): %s at %.0f, deferred: %s", g_pPlayerStats->GetEnergy(), g_pPlayerStats->GetMaxEnergy(),
				sWhy.c_str(), sItem.c_str(), fDist, sDefer.c_str()));
		}
		return;
	}
	StartEnergyDetour(sItem, fDist, "low, no enemy near");
}

CTestBot::Status CTestBot::UpdateEnergyDetour(std::string& sResult)
{
	std::string sUse;
	Status eUse = UpdateCommand(m_EnergyCmd, sUse);
	if (eUse == kRunning && Now() - m_EnergyCmd.fStart > m_EnergyCmd.fTimeout)
	{
		eUse = kFail;
		sUse = Text("timeout after %.0f s: %s", m_EnergyCmd.fTimeout, sUse.c_str());
	}
	if (eUse == kRunning)
	{
		sResult = "energy detour: " + sUse;
		return kRunning;
	}
	Log(m_EnergyCmd.sId, eUse == kOk ? "ok" : "fail", sUse);
	// An item that a detour did not reach is behind a door or a blocker: no more detours to it in this world.
	if (eUse != kOk) m_mapEnergyItemTime[m_EnergyCmd.aArgs[0]] = Now() + 1.0e6f;
	m_bEnergyDetour = false;
	m_nEnergyRequest = 0;
	m_fEnergyPoll = Now();
	RestartWalk(m_EnergyCmd.fStart);
	sResult = "energy detour: " + sUse;
	return kRunning;
}

// A guard fight that deals no damage while the player takes hits: the weapon does not reach the shooter (the PRod, range
// 130, against an IC that throws discs from 300 to 560; m02-02 section 4: 0 damage in 20 s, 125 health lost). The walk
// goes on: it can lead to a better weapon or out of the line of fire. A disc fight stays: an IC blocks discs for a long time.
bool CTestBot::GuardFightUseless(std::string& sResult)
{
	if (!m_bGuardFight || m_Fight.bRetreat || HasAmmoDamageWeapon()) return false;
	float fSince = Now() - LTMAX(m_fStallHitTime, m_Fight.fStartTime);
	if (fSince < kUselessFight || Now() - m_fLastHurt > 2.0f) return false;
	m_fUselessUntil = Now() + kUselessPause;
	sResult = Text("no target that the fight can hurt: no damage dealt for %.0f s, the player takes hits (health %u, energy %u): the walk goes on",
		fSince, g_pPlayerStats->GetHealth(), g_pPlayerStats->GetEnergy());
	return true;
}
