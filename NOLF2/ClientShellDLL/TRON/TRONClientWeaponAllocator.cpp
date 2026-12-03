
#include "Stdafx.h"

#include "StandardCreator.h"
#include "TRONClientWeaponAllocator.h"
#include "ClientWeaponBase.h"
#include "ClientWeaponNone.h"
#include "ClientWeaponDisc.h"
#include "ClientWeaponClusterDisc.h"
#include "ClientWeaponContinuousFire.h"
#include "ClientWeaponPrankster.h"
#include "ClientWeaponBall.h"
#include "ClientWeaponSequencerDisc.h"
#include "ClientWeaponSuffusion.h"

//
// Typedefs
//

// These are the various types of client weapons available
// in this game.  Be VERY VERY careful about changing these,
// or changing their order.  There are data files that rely
// on this ordering to create the proper weapon.
typedef enum _CLIENT_WEAPON_TYPE
{
	CLIENT_WEAPON_TYPE_NONE,  // this is invalid
	CLIENT_WEAPON_TYPE_VECTOR,
	CLIENT_WEAPON_TYPE_PROJECTILE,
	CLIENT_WEAPON_TYPE_DISC,
	CLIENT_WEAPON_TYPE_SEQUENCERDISC,
	CLIENT_WEAPON_TYPE_CLUSTERDISC,
	CLIENT_WEAPON_TYPE_PROD,
	CLIENT_WEAPON_TYPE_SUFFUSION,
	CLIENT_WEAPON_TYPE_LOL,
	CLIENT_WEAPON_TYPE_BALL,
	CLIENT_WEAPON_TYPE_BALLLAUNCHER,
	CLIENT_WEAPON_TYPE_DRUNKENDIMS,
	CLIENT_WEAPON_TYPE_BLASTER,
	CLIENT_WEAPON_TYPE_ENERGYCLAW,
	CLIENT_WEAPON_TYPE_PRANKSTERBIT,

	NUM_CLIENT_WEAPON_TYPES  // always last!
} CLIENT_WEAPON_TYPE;


// Here is a list of the templated classes that will
// be used to create the specific ClientWeapon.
// Template parameters are < BaseClass, DerivedClass >
CStandardCreator< IClientWeaponBase, CClientWeaponNone > ClientWeaponNoneCreator;
CStandardCreator< IClientWeaponBase, CClientWeapon > ClientWeaponCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponDisc > ClientWeaponDiscCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponClusterDisc > ClientWeaponClusterDiscCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponPRod > ClientWeaponPRodCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponEnergyClaw > ClientWeaponEnergyClawCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponPrankster > ClientWeaponPranksterCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponBall > ClientWeaponBallCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponSequencerDisc > ClientWeaponSequencerDiscCreator;
CStandardCreator< IClientWeaponBase, CClientWeaponSuffusion > ClientWeaponSuffusionCreator;


// This table matches the enumeration from above to a
// class that will create the proper client weapon
// (also defined above).  Be VERY VERY careful about
// changeing the order of these, or the corresponding
// enumeration.    There are data files that rely
// on this ordering to create the proper weapon.
CCreator< IClientWeaponBase > *aWeaponClasses[] =
{
	&ClientWeaponNoneCreator,           // CLIENT_WEAPON_TYPE_NONE,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_VECTOR,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_PROJECTILE,
	&ClientWeaponDiscCreator,           // CLIENT_WEAPON_TYPE_DISC,
	&ClientWeaponSequencerDiscCreator,  // CLIENT_WEAPON_TYPE_SEQUENCERDISC,
	&ClientWeaponClusterDiscCreator,    // CLIENT_WEAPON_TYPE_CLUSTERDISC,
	// This source has no specific class for the types below. The generic weapon fires them.
	&ClientWeaponPRodCreator,           // CLIENT_WEAPON_TYPE_PROD,
	&ClientWeaponSuffusionCreator,      // CLIENT_WEAPON_TYPE_SUFFUSION,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_LOL,
	&ClientWeaponBallCreator,           // CLIENT_WEAPON_TYPE_BALL,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_BALLLAUNCHER,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_DRUNKENDIMS,
	&ClientWeaponCreator,               // CLIENT_WEAPON_TYPE_BLASTER,
	&ClientWeaponEnergyClawCreator,     // CLIENT_WEAPON_TYPE_ENERGYCLAW,
	&ClientWeaponPranksterCreator,      // CLIENT_WEAPON_TYPE_PRANKSTERBIT,
};
static_assert( sizeof( aWeaponClasses ) / sizeof( aWeaponClasses[0] ) == NUM_CLIENT_WEAPON_TYPES, "aWeaponClasses must match CLIENT_WEAPON_TYPE" );


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronClientWeaponAllocator::New
//
//	PURPOSE:	Allocate the specified CClientWepaon.
//
// ----------------------------------------------------------------------- //

IClientWeaponBase *CTronClientWeaponAllocator::New( int nClientWeaponType ) const
{
	// return 0 if the client weapon type is invalid
	if ( CLIENT_WEAPON_TYPE_NONE > nClientWeaponType )
	{
		// specified an invalid client weapon type
		return 0;
	}

	if ( NUM_CLIENT_WEAPON_TYPES <= nClientWeaponType )
	{
		g_pLTClient->CPrint( "Unknown ClientWeaponType %d.", nClientWeaponType );
		return 0;
	}

	// return a new instance of the requested type of client weapon 
	return aWeaponClasses[ nClientWeaponType ]->New();
}
