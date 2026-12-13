#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerStats.h"
#include "TRONPlayerStats.h"
#include "WeaponMgr.h"
#include "PlayerMgr.h"
#include "ClientWeaponMgr.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>

// The resource hog rule of the fights (m05-01, m05-04, m06-04). A hog (template ResourceHog, brain Hog) fires
// HogSuffusion: a hitscan beam of 4 vectors, 75 x 0.8..1.2 each (x 0.25 on Normal), to 5000. A disc kills a hog in one
// or two hits, but beyond about 900 the hog walks out of its flight. A vector weapon (LOL) hits at once, and a head hit
// (node factor 10) does about 116 of the 180 hit points. So:
// - against a hog beyond kHogVectorFrom, the fight fires the vector weapon (the shield rule keeps it in the hand);
// - without the energy for a vector shot, it does not stand in the open against a far hog: it takes cover, and it
//   refills at an energy item when no hog can shoot it;
// - a hog that runs to its backup node (HumanGetBackup) comes first: the node calls more hogs.
// fight nohog turns the rule off.
namespace
{
	const float kHogVectorFrom	= 900.0f;	// the disc misses a hog farther than this
	const float kHogNear		= 3000.0f;	// a hog within this distance keeps the rule on

	std::string HogFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	const char* HogWeaponName(int nWeapon)
	{
		const WEAPON* w = g_pWeaponMgr->GetWeapon(nWeapon);
		return w ? w->szName : "?";
	}

	bool HogLower(const std::string& s, const char* szPrefix)
	{
		size_t n = strlen(szPrefix);
		if (s.size() < n) return false;
		for (size_t i = 0; i < n; ++i)
		{
			if (tolower((unsigned char)s[i]) != szPrefix[i]) return false;
		}
		return true;
	}
}

void CTestBot::ParseHogOption(const std::vector<std::string>& a)
{
	m_Fight.bNoHog = false;
	m_Fight.fHogVectorFrom = kHogVectorFrom;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (HogLower(a[i], "nohog") && a[i].size() == 5) m_Fight.bNoHog = true;
		// hogvector <d>: the vector weapon from this distance (m05-01: a hog spawns about 600 from the post).
		if (HogLower(a[i], "hogvector") && a[i].size() == 9 && i + 1 < a.size()) m_Fight.fHogVectorFrom = (float)atof(a[++i].c_str());
	}
}

bool CTestBot::IsHog(const ThreatInfo& t)
{
	// The weapon of a hog shows only after HumanDraw: the name is kept from the first sight of the beam.
	if (t.sWeapon.find("HogSuffusion") != std::string::npos)
	{
		m_setHogNames.insert(t.sName);
		return true;
	}
	return m_setHogNames.count(t.sName) > 0 || HogLower(t.sName, "hog");
}

bool CTestBot::HogShooterNear(bool bFar)
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.bCanShoot && e.fDist <= kHogNear && (!bFar || e.fDist > m_Fight.fHogVectorFrom) && IsHog(e)) return true;
	}
	return false;
}

int CTestBot::HogFightWeapon(const std::string& sId, const ThreatInfo* pTarget, float fDist)
{
	if (m_Fight.bNoHog) return -1;
	int nHold = HogDiscHold(sId);
	if (nHold >= 0) return nHold;
	// The sight of a hog comes and goes, and each weapon change takes about 1.5 s with no shot: the vector weapon stays
	// in the hand while a hog is near, also without a target in the line of fire.
	if (!pTarget || !IsHog(*pTarget))
	{
		int nKeep = m_Fight.bHogWeapon && HogNear() && HogKills() > 0 ? HogChooseVector(fDist) : -1;
		if (nKeep >= 0) m_Fight.bShieldWeapon = true;
		return nKeep;
	}
	if (fDist < m_Fight.fHogVectorFrom && !m_Fight.bHogWeapon) return -1;
	int nWeapon = HogKills() > 0 ? HogChooseVector(fDist) : -1;
	std::string sKey = "hog " + pTarget->sName + (nWeapon >= 0 ? " vector" : " none");
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		if (nWeapon >= 0) Log(sId, "info", HogFormat("%s is a resource hog at %.0f (hitscan): fire %s at its head", pTarget->sName.c_str(), fDist, HogWeaponName(nWeapon)));
		else Log(sId, "info", HogFormat("%s is a resource hog at %.0f, but no vector weapon has the energy (energy %u, reserve %.0f)", pTarget->sName.c_str(), fDist, g_pPlayerStats->GetEnergy(), m_fEnergyReserve));
	}
	if (nWeapon < 0)
	{
		m_Fight.bHogWeapon = false;
		return -1;
	}
	m_Fight.bHogWeapon = true;
	m_Fight.bShieldWeapon = true;
	return nWeapon;
}

float CTestBot::HogTargetFactor(const ThreatInfo& t)
{
	if (m_Fight.bNoHog || !IsHog(t)) return 1.0f;
	return (t.sState.find("GetBackup") != std::string::npos ? 3.0f : 1.0f) * HogNearFactor(t);
}

bool CTestBot::HogNoVector()
{
	if (m_Fight.bNoHog || !HasHitscanWeapon()) return false;
	return HogChooseVector(m_Fight.fHogVectorFrom) < 0 || HogKills() == 0;
}

bool CTestBot::HogWantsCover(const std::string& sId)
{
	// A far hog that can shoot and no energy for a vector shot: the disc misses it, and each burst can take 60..90.
	if ((!HogNoVector() && !HogOutgunned()) || !HogShooterNear(true)) return false;
	if (!m_Fight.mapLogged["hog cover"])
	{
		m_Fight.mapLogged["hog cover"] = true;
		Log(sId, "info", HogFormat("a far hog can shoot and no vector weapon has the energy (energy %u): take cover", g_pPlayerStats->GetEnergy()));
	}
	return true;
}

bool CTestBot::HogNeedsEnergy()
{
	// The refill walk starts only 4 s after the last hog that could shoot the player: the sight of a hog comes and goes
	// from one server answer to the next, and a walk in the open is the worst place.
	if (!HogNoVector()) return false;
	if (HogShooterNear(false)) m_Fight.fHogShotAt = Now();
	if (Now() - m_Fight.fHogShotAt < 4.0f) return false;
	return HogNear();
}

bool CTestBot::HasHitscanWeapon() const
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i)) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (pAmmo && pAmmo->eType == VECTOR && pAmmo->nInstDamage > 0) return true;
	}
	return false;
}

bool CTestBot::HogNear()
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		if (m_Fight.aEnemies[i].fDist <= kHogNear && IsHog(m_Fight.aEnemies[i])) return true;
	}
	return false;
}

bool CTestBot::HogNoWalk(const std::string& sId, const ThreatInfo& t)
{
	// A hog that hits with no line of fire back: a walk to it crosses its beam in the open. The cover rule of the fight
	// (no line of fire back) takes the player out of its sight instead.
	if (m_Fight.bNoHog || !IsHog(t)) return false;
	std::string sKey = "hog no walk " + t.sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		Log(sId, "info", HogFormat("%s (a resource hog at %.0f) hits with no line of fire back: no walk into its beam", t.sName.c_str(), t.fDist));
	}
	return true;
}

CTestBot::Status CTestBot::NoItemCommand(const std::vector<std::string>& a, std::string& sResult)
{
	// noitem <name>...: the fights do not walk to these health or energy items (m06-04: PatchRoutine05 and 07 stand on
	// a ledge 145 over the lower floor, with no way up). noitem clear empties the list.
	if (a.size() == 1 && a[0] == "clear") m_setNoItems.clear();
	else
	{
		for (size_t i = 0; i < a.size(); ++i) m_setNoItems.insert(a[i]);
	}
	sResult = HogFormat("%u items skipped by the fights", (unsigned)m_setNoItems.size());
	return kOk;
}

int CTestBot::HogChooseVector(float fDist) const
{
	// The expected damage for each point of energy: the spread of a vector weapon (MinPerturb..MaxPerturb, in thousandths
	// of a radian) makes it miss the head of a far hog. The Blaster (10..50) put 8 of 17 shots on Hog06 at 1075 for 180
	// damage and spent the energy of two fights; LOL (0) hits the head.
	const float kHeadRadius = 15.0f;
	int nBest = -1;
	float fBest = 0.0f;
	float fHand = -1.0f;
	IClientWeaponBase* pHand = g_pPlayerMgr->GetClientWeaponMgr()->GetCurrentClientWeapon();
	int nHand = pHand ? pHand->GetWeaponId() : -1;
	float fEnergy = (float)g_pPlayerStats->GetEnergy();
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i) || !g_pPlayerMgr->GetClientWeaponMgr()->CanChangeToWeapon((uint8)i)) continue;
		std::map<int, bool>::const_iterator itBad = m_Fight.mapBadWeapons.find(i);
		if (itBad != m_Fight.mapBadWeapons.end() && itBad->second) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (!w || !pAmmo || pAmmo->eType != VECTOR || pAmmo->nInstDamage <= 0 || (float)w->nRange < fDist) continue;
		float fCost = ShotEnergy(i);
		if (fCost <= 0.0f || fEnergy - fCost < m_fEnergyReserve) continue;
		float fSpread = fDist * 0.001f * 0.5f * (float)(w->nMinPerturb + w->nMaxPerturb);
		float fHit = fSpread > kHeadRadius ? kHeadRadius / fSpread : 1.0f;
		float fValue = (float)pAmmo->nInstDamage * fHit / fCost;
		if (i == nHand) fHand = fValue;
		if (nBest < 0 || fValue > fBest)
		{
			nBest = i;
			fBest = fValue;
		}
	}
	// Each weapon change takes about 1.5 s with no shot. Near the cross-over distance, LOL and the Blaster change places at each step.
	const float kKeepHand = 0.8f;
	if (fHand >= 0.0f && fHand >= kKeepHand * fBest) return nHand;
	return nBest;
}
