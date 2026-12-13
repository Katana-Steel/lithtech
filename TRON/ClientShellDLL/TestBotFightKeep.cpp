#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "PlayerStats.h"
#include "TRONPlayerStats.h"
#include "ClientWeaponMgr.h"
#include "ClientWeapon.h"
#include "ClientWeaponDisc.h"
#include "WeaponMgr.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace
{
	// The sight of an AI to the player comes and goes from one server answer to the next.
	const float kShooterMemory	= 3.0f;
	// The test ray goes this far past the side of the player box.
	const float kWallGap		= 32.0f;

	// m_bFire is protected: a pointer to member through a derived class reads it.
	struct ShotState : public CClientWeapon
	{
		// The fire key of the animation came: the weapon sends the shot in its next update.
		static bool IsPending(const CClientWeapon* pWeapon) { return pWeapon->*(&ShotState::m_bFire); }
	};

	std::string Text(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	std::string NameOfWeapon(int nWeapon)
	{
		const WEAPON* w = g_pWeaponMgr->GetWeapon(nWeapon);
		return w ? w->szName : "-";
	}

	bool WallFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		return hObj != g_pLTClient->GetClientObject() && hObj != g_pPlayerMgr->GetMoveMgr()->GetObject();
	}
}

bool CTestBot::ShooterRecently(const ThreatInfo* pThreat)
{
	// The weapon choice takes an energy weapon only against an enemy that can shoot the player. Without this memory, each
	// change of the sight changes the weapon, and a change takes about 1.5 s: the hand holds no weapon that can fire
	// (m02-04 barrier: Disc and Sequencer in turn for 30 s, 25 presses and no throw).
	float fNow = Now();
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		if (m_Fight.aEnemies[t].bCanShoot) m_mapShooterSeen[m_Fight.aEnemies[t].sName] = fNow;
	}
	if (!pThreat) return false;
	if (pThreat->bCanShoot) return true;
	std::map<std::string, float>::const_iterator it = m_mapShooterSeen.find(pThreat->sName);
	return it != m_mapShooterSeen.end() && fNow - it->second < kShooterMemory;
}

bool CTestBot::WallBeside(const LTVector& vDir) const
{
	// A strafe into a wall keeps the player in place under fire (m02-04 barrier: 4 s at the corridor wall, 3 ball hits).
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims)) return false;
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = vPos;
	query.m_To = vPos + vDir * (vDims.x + kWallGap);
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = WallFilter;
	return g_pLTClient->IntersectSegment(&query, &info) ? true : false;
}

bool CTestBot::RecoverDisc(const std::string& sId, CClientWeapon* pWeapon, bool bSwitching)
{
	// If the energy of the Sequencer ends while its disc flies, the game puts NoWeapon in the hand, and the weapon
	// choice of the fight then refuses the disc too (m02-04 barrier: 25 presses, no shot, death). The player presses
	// the key of the disc, as a player does.
	if (bSwitching || Now() - m_Fight.fLastSwitch < 1.5f) return false;
	// Only NoWeapon: the PRod and the other energy weapons have their own rules for low energy.
	if (pWeapon && NameOfWeapon(pWeapon->GetWeaponId()) != "NoWeapon") return false;
	int nDisc = -1;
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		if (w && !strcmp(w->szName, "Disc") && g_pPlayerStats->HaveWeapon((uint8)i)) nDisc = i;
	}
	if (nDisc < 0) return false;
	// A change to the disc that already failed in this fight is not tried again. In m02-02 the player owns the disc
	// before PickupDisc makes it available: each try held back the normal weapon choice (38 s with NoWeapon, no hit).
	if (m_Fight.mapBadWeapons.count(nDisc) && m_Fight.mapBadWeapons[nDisc]) return false;
	CClientWeaponMgr* pMgr = g_pPlayerMgr->GetClientWeaponMgr();
	Log(sId, "info", Text("%s in the hand, energy %u: change to the disc (available %d, selectable %d, can change %d)",
		pWeapon ? NameOfWeapon(pWeapon->GetWeaponId()).c_str() : "no weapon", g_pPlayerStats->GetEnergy(),
		g_pTronPlayerStats->IsWeaponAvailable((uint8)nDisc) ? 1 : 0, g_pTronPlayerStats->IsWeaponSelectable((uint8)nDisc) ? 1 : 0,
		pMgr && pMgr->CanChangeToWeapon((uint8)nDisc) ? 1 : 0));
	if (!ChangeWeaponAfterShot(sId, nDisc)) return false;
	m_Fight.fLastSwitch = Now();
	m_Fight.nSwitchTo = nDisc;
	return true;
}

bool CTestBot::ChangeWeaponAfterShot(const std::string& sId, int nWeapon)
{
	// The game sends the weapon change to the server at once. A shot that leaves in the same frame carries the old
	// weapon, and the server drops it (CPlayerObj::HandleWeaponFireMessage). The client keeps the shot spent: a disc
	// stays away for good, and the Disc counts as without ammo. Retail has the same order (0x10167500 sends the change
	// through 0x10126600; the disc sends its throw in 0x10018cb0 in any state). A player rarely presses a weapon key in
	// that frame; the bot does it often.
	CClientWeaponMgr* pMgr = g_pPlayerMgr->GetClientWeaponMgr();
	const CClientWeapon* pWeapon = pMgr ? dynamic_cast<const CClientWeapon*>(pMgr->GetCurrentClientWeapon()) : LTNULL;
	if (pWeapon && ShotState::IsPending(pWeapon))
	{
		Log(sId, "info", "the change to " + NameOfWeapon(nWeapon) + " waits: the shot of " + NameOfWeapon(pWeapon->GetWeaponId()) + " leaves in this frame");
		return false;
	}
	g_pPlayerMgr->ChangeWeapon((uint8)nWeapon);
	return true;
}
