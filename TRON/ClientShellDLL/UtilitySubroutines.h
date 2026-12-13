// ----------------------------------------------------------------------- //
//
// MODULE  : UtilitySubroutines.h
//
// PURPOSE : Client effects of the retail utility subroutines
//
// ----------------------------------------------------------------------- //

#ifndef __UTILITY_SUBROUTINES_H__
#define __UTILITY_SUBROUTINES_H__

#include "ltbasedefs.h"

namespace UtilitySubroutines
{
	// Retail: a utility subroutine is active while it is installed in system memory.
	bool	IsInstalled( const char *pszName );

	// The value <Key>[Corrupt]<Difficulty> of an installed utility subroutine,
	// for its version. Returns false if the subroutine is not installed.
	bool	GetValue( const char *pszName, const char *pszKey, float &fValue );

	// Retail 0x10096a30: MegaHurtz, Corrode and (on a player primitive)
	// Primitive_charge add their EnergyUseMultiplier to the weapon cost.
	float	GetWeaponEnergyUseMultiplier( bool bPlayerPrimitive );

	// Retail CTronPlayerMgr 0x100a7030: Fuzzy_signature scales the volume
	// of the footsteps of the local player by AISoundVolumeScalar.
	int		ScaleFootstepVolume( int nVolume );

	// The server keeps the state of each utility subroutine (retail object
	// message 137). Call MarkDirty() after a change of the installed
	// subroutines. Update() sends the states after a change or to a new
	// player object.
	void	MarkDirty();
	void	Update();

	// Retail Profiler (CTronTargetMgr 0x100adfd0, 0x100ae3e6): while the player
	// aims at a character in the Distance of the installed version, the client
	// asks the character for TARGET_PROP_PROFILE.
	void	UpdateProfiler( HOBJECT hTarget, uint32 dwUserFlags, float fDistance );
	// Retail 0x100ae9c2: builds the profile text from the answer of the server.
	void	ReadProfile( HOBJECT hTarget, ILTMessage_Read *pMsg );
	// The text that CHUDProfiler draws, empty when there is no profile.
	const char*	GetProfileText();
	bool	IsProfilerCorrupt();
}

#endif // __UTILITY_SUBROUTINES_H__
