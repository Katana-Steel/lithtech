#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerStats.h"
#include "TRONPlayerStats.h"
#include "WeaponMgr.h"
#include "PlayerMgr.h"
#include "ClientWeaponMgr.h"
#include <stdarg.h>
#include <stdio.h>

// The energy budget of the hog rule (m06-04, the nest at the end of Middle.BBit). One LOL head hit kills a hog
// (each route fight: 1 hit, 180 damage, about 16 energy), so the energy buys a number of kills. In e2 h29a the bot came
// with 41 energy to 4 hogs that could shoot: it changed to LOL for the far one, killed it, ran dry and changed back to
// the disc (two changes of 1.5 s in 5 s, no throw) while three hogs within 900 fired: dead. The disc had killed one hog
// alone at 617 with no loss 10 s before. So:
// - while the disc is in the hand and a hog within disc range can shoot, the hand keeps the disc and that hog comes
//   first;
// - with more far hogs that can shoot than the energy can kill, and no hog within disc range, the player leaves their
//   sight: a cover node, else the newest spot of the walk without a hit. The hogs charge into disc range.
// The command hogbudget on turns the budget on (default off: m05-01-c4 heals at the core dumps of its hog cycles).
// fight nohog turns all hog rules off.
namespace
{
	const float kHogDiscRange	= 750.0f;	// a hog nearer than this is a disc target (e2: 617 hit, 900 out of the flight)
	const float kHogFar		= 3000.0f;	// the hogs within this distance count
	const float kWithdrawMin	= 300.0f;	// the withdraw spot is at least this far from the player
	const float kWithdrawMax	= 1500.0f;
	const float kWithdrawFor	= 8.0f;		// the time at the withdraw spot
	const float kHiddenHogHold	= 10.0f;
	const float kTrailJump		= 500.0f;	// two spots of the trail this far apart: a data stream or a teleport between
	const float kTrailJumpY		= 200.0f;
	const float kArrivalKeep	= 250.0f;	// no withdraw spot this near the arrival of a data stream

	std::string HogsFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool IsVectorWeapon(int nWeapon)
	{
		const WEAPON* w = nWeapon >= 0 ? g_pWeaponMgr->GetWeapon(nWeapon) : LTNULL;
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		return pAmmo && pAmmo->eType == VECTOR && pAmmo->nInstDamage > 0;
	}

	float HogFlatDist(const LTVector& a, const LTVector& b)
	{
		return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
	}

	bool HogRayBlocked(const LTVector& vFrom, const LTVector& vTo)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		return g_pLTClient->IntersectSegment(&query, &info) ? true : false;
	}

	int HandWeapon()
	{
		IClientWeaponBase* pHand = g_pPlayerMgr->GetClientWeaponMgr()->GetCurrentClientWeapon();
		return pHand ? pHand->GetWeaponId() : -1;
	}
}

int CTestBot::HogKills() const
{
	// Without the budget the e2 rule decides alone: the energy test of HogChooseVector.
	if (!m_bHogBudget) return 99;
	// A hog has 180 hit points, and a head hit does about 6 times the ammo damage (one LOL hit of 30 kills). The spread of
	// the weapon at 1200 gives the chance of a head hit (the Blaster: 5 a shot, 10..50 thousandths of a radian).
	const float kHogHealth = 180.0f, kHeadHit = 6.0f, kHeadRadius = 15.0f, kDist = 1200.0f;
	float fEnergy = (float)g_pPlayerStats->GetEnergy() - m_fEnergyReserve;
	int nBest = 0;
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i) || !IsVectorWeapon(i)) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId);
		float fCost = ShotEnergy(i);
		if (fCost <= 0.0f) continue;
		float fSpread = kDist * 0.001f * 0.5f * (float)(w->nMinPerturb + w->nMaxPerturb);
		float fHit = fSpread > kHeadRadius ? kHeadRadius / fSpread : 1.0f;
		float fShots = ceilf(kHogHealth / ((float)pAmmo->nInstDamage * kHeadHit)) / fHit;
		int nKills = (int)(fEnergy / (fCost * fShots));
		if (nKills > nBest) nBest = nKills;
	}
	return nBest;
}

int CTestBot::HogShooters(float fMin, float fMax)
{
	int n = 0;
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.bCanShoot && e.fDist >= fMin && e.fDist <= fMax && IsHog(e)) ++n;
	}
	return n;
}

int CTestBot::HogDiscHold(const std::string& sId)
{
	// A change from the disc to the vector weapon takes 1.5 s with no shot: not while a hog within disc range can shoot.
	// A vector weapon in the hand stays while it can kill: one LOL hit kills a hog. Without the energy for a kill (c12: the
	// shield rule then took the Blaster, 5 a shot), the disc comes back.
	if (m_Fight.bNoHog || !m_bHogBudget || HogShooters(0.0f, kHogDiscRange) == 0 || (IsVectorWeapon(HandWeapon()) && HogKills() > 0)) return -1;
	int nHand = HandWeapon();
	const WEAPON* w = nHand >= 0 ? g_pWeaponMgr->GetWeapon(nHand) : LTNULL;
	const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
	if (!pAmmo || pAmmo->nInstDamage + pAmmo->nAreaDamage <= 0) nHand = ChooseWeapon(kHogDiscRange, false);
	if (nHand < 0) return -1;
	if (!m_Fight.mapLogged["hog disc hold"])
	{
		m_Fight.mapLogged["hog disc hold"] = true;
		Log(sId, "info", HogsFormat("a hog within %.0f can shoot: the disc stays in the hand (energy %u, %d kills)", kHogDiscRange, g_pPlayerStats->GetEnergy(), HogKills()));
	}
	m_Fight.bHogWeapon = false;
	m_Fight.bShieldWeapon = false;
	return nHand;
}

float CTestBot::HogNearFactor(const ThreatInfo& t)
{
	if (m_Fight.bNoHog || !m_bHogBudget || !IsHog(t) || !t.bCanShoot || t.fDist > kHogDiscRange || IsVectorWeapon(HandWeapon())) return 1.0f;
	return 4.0f;
}

bool CTestBot::HogOutgunned()
{
	// More far hogs that can shoot than kills in the energy, and none in disc range.
	if (m_Fight.bNoHog || !m_bHogBudget || HogShooters(0.0f, kHogDiscRange) > 0) return false;
	int nFar = HogShooters(kHogDiscRange, kHogFar);
	return nFar > 0 && nFar > HogKills();
}

bool CTestBot::HogWithdraw(const std::string& sId, const LTVector& vPos, float fFeet)
{
	// Called when the fight can take cover. Without a cover node in reach, the player walks back to the newest spot of the
	// walk without a hit: the hogs lose the sight and charge.
	if (!HogOutgunned()) return false;
	// A hog that eats at a feed node does not charge: after three withdraws in 60 s the fight stays.
	while (!m_afHogWithdraws.empty() && Now() - m_afHogWithdraws.front() > 60.0f) m_afHogWithdraws.erase(m_afHogWithdraws.begin());
	if (m_afHogWithdraws.size() >= 3) return false;
	for (size_t i = 0; i < m_Fight.aCover.size(); ++i)
	{
		if (m_Fight.aCover[i].Dist(vPos) < 500.0f) return false;
	}
	// The newest spot that no hog within kHogFar sees (client rays to the head and the chest), else the newest spot.
	// A jump in the trail is a data stream or a teleport: the scan stops there, and the spots near its arrival are out
	// (campaign-e3 f1b: the walk to the arrival spot of DS3.Start entered DS3.End, and the player came out a floor up).
	int nArrival = -1;
	for (int i = (int)m_aSafe.size() - 1; i > 0 && nArrival < 0; --i)
	{
		if (HogFlatDist(m_aSafe[i - 1], m_aSafe[i]) > kTrailJump || fabsf(m_aSafe[i - 1].y - m_aSafe[i].y) > kTrailJumpY) nArrival = i;
	}
	int nSafe = -1, nSeen = -1;
	for (int i = (int)m_aSafe.size() - 1; i >= LTMAX(nArrival, 0) && nSafe < 0; --i)
	{
		if (nArrival >= 0 && HogFlatDist(m_aSafe[i], m_aSafe[nArrival]) < kArrivalKeep) continue;
		float fFlat = HogFlatDist(vPos, m_aSafe[i]);
		if (fFlat < kWithdrawMin || fFlat > kWithdrawMax || m_aSafe[i].y > fFeet + m_fMaxClimb) continue;
		if (HogSeesSpot(m_aSafe[i]))
		{
			if (nSeen < 0) nSeen = i;
		}
		else nSafe = i;
	}
	bool bSeen = nSafe < 0;
	if (bSeen) nSafe = nSeen;
	if (nSafe < 0) return false;
	m_Fight.vCover = m_aSafe[nSafe];
	m_Fight.fCoverUntil = Now() + kWithdrawFor;
	m_Fight.bHogWithdraw = true;
	m_afHogWithdraws.push_back(Now());
	m_Fight.nRetreats++;
	Log(sId, "info", HogsFormat("%d far hogs can shoot, the energy %u buys %d kills: withdraw to (%.0f %.0f %.0f), %.0f away%s, and let them come", HogShooters(kHogDiscRange, kHogFar),
		g_pPlayerStats->GetEnergy(), HogKills(), m_Fight.vCover.x, m_Fight.vCover.y, m_Fight.vCover.z, HogFlatDist(vPos, m_Fight.vCover), bSeen ? " (a hog sees each spot of the walk)" : ", out of the hog sight"));
	return true;
}

void CTestBot::HogWithdrawEnds(const std::string& sId, bool bLineOfFire)
{
	if (!m_bHogBudget) return;
	if (HogShooters(0.0f, kHogFar) > 0) m_Fight.fHogShooterAt = Now();
	// A hog in disc range ends the withdraw: the fight shoots again.
	// Any cover ends too: a hog in disc range that can shoot sees the cover (c12: 134 health lost in 6 s at a cover node).
	// Not without a line of fire back: that cover leaves the sight of a hog that hits through a gap (c18).
	if (Now() >= m_Fight.fCoverUntil || !bLineOfFire || HogShooters(0.0f, kHogDiscRange) == 0) return;
	m_Fight.fCoverUntil = Now();
	Log(sId, "info", m_Fight.bHogWithdraw ? "a hog came within disc range: the withdraw ends" : "a hog within disc range can shoot the player at the cover: the cover ends");
	m_Fight.bHogWithdraw = false;
}

bool CTestBot::HogWithdrawHolds()
{
	// The guard fight ends after 3 s with no shooter, and its walk goes on. At the withdraw spot, or with a hidden hog in
	// disc range that could shoot in the last 10 s, the fight waits: the walk would meet it in the open (campaign-e3 c7:
	// 158 health lost in 2 s to a hog at 488 after the end of a fight).
	if (m_Fight.bNoHog || !m_bHogBudget) return false;
	if (m_Fight.bHogWithdraw && Now() < m_Fight.fCoverUntil) return true;
	if (Now() - m_Fight.fHogShooterAt > kHiddenHogHold) return false;
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		if (m_Fight.aEnemies[i].fDist <= kHogDiscRange && IsHog(m_Fight.aEnemies[i])) return true;
	}
	return false;
}

bool CTestBot::HogRetreatTooLong(const std::string& sId, const std::string& sItem, float fLength)
{
	// A long retreat walk under hog fire: in c2, c4, c8, c14, c16 each walk of 430..1900 to an item ended in death.
	if (m_Fight.bNoHog || !m_bHogBudget || m_fHogRetreatMax <= 0.0f || fLength <= m_fHogRetreatMax || !HogNear()) return false;
	Log(sId, "info", HogsFormat("the retreat path to %s is %.0f long and a hog is near: no walk in its beam, the fight goes on", sItem.c_str(), fLength));
	return true;
}

bool CTestBot::HogSeesSpot(const LTVector& vFeet)
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.fDist > kHogFar || !IsHog(e)) continue;
		LTVector vEye = e.vPos + LTVector(0.0f, e.fHalfHeight * 0.7f, 0.0f);
		if (!HogRayBlocked(vEye, vFeet + LTVector(0.0f, 90.0f, 0.0f)) || !HogRayBlocked(vEye, vFeet + LTVector(0.0f, 45.0f, 0.0f))) return true;
	}
	return false;
}

CTestBot::Status CTestBot::HogBudgetCommand(const std::vector<std::string>& a, std::string& sResult)
{
	// hogbudget on|off [retreat <units>]: persistent, so the guard fights take it too.
	if (a.empty() || (a[0] != "on" && a[0] != "off"))
	{
		sResult = "usage: hogbudget on|off [retreat <units>]";
		return kFail;
	}
	m_bHogBudget = a[0] == "on";
	m_fHogRetreatMax = 0.0f;
	for (size_t i = 1; i + 1 < a.size(); ++i)
	{
		if (a[i] == "retreat") m_fHogRetreatMax = (float)atof(a[i + 1].c_str());
	}
	sResult = m_bHogBudget ? HogsFormat("the hog energy budget is on, retreat walks under hog fire at most %.0f (0: no limit)", m_fHogRetreatMax) : "the hog energy budget is off";
	return kOk;
}
