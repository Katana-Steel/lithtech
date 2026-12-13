// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponSequencerDisc.cpp
//
// PURPOSE : The client weapon of the Sequencer
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponSequencerDisc.h"

// Retail 0x1001bb90: the ammo MaxAmount is one higher than the highest
// MaxAmmoOverride, so the player keeps MaxAmount - MaxAmmoOverride discs back.
bool CClientWeaponSequencerDisc::HasDiscToThrow() const
{
	if ( !m_pAmmo )
	{
		return false;
	}
	const int nDiscsAway = (int)( GetWeaponSubroutineValue( "MaxAmmoOverride", 1.0f ) + 0.5f );
	return g_pPlayerStats->GetAmmoCount( m_nAmmoId ) > m_pAmmo->GetMaxAmount( LTNULL ) - nDiscsAway;
}

bool CClientWeaponSequencerDisc::IsFireBlockedByEnergy() const
{
	return IsDiscFireBlockedByEnergy();
}
