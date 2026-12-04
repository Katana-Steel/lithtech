
#ifndef  _WeaponFireInfo_h_INCLUDED_
#define  _WeaponFireInfo_h_INCLUDED_


#include "MsgIDs.h"
#ifdef _TRONBUILD
#include "SubroutineFireFlags.h"
#endif


struct WeaponFireInfo
{
	WeaponFireInfo()
		: hFiredFrom( LTNULL )
		, hTestObj( LTNULL )
		, vPath()
		, vFirePos()
		, vFlashPos()
		, nSeed( 0 )
		, bAltFire( LTFALSE )
		, fPerturbU( 1.0f )	// 0.0 - 1.0
		, fPerturbR( 1.0f )	// 0.0 - 1.0
		, bOverrideVelocity( LTFALSE )
		, fOverrideVelocity( 0.0f )
		, nFireTimestamp( 0 )
		, hClientObjImpact( INVALID_HOBJECT )
		, nDiscTrackingType( 0 )
		, vPointTarget()
		, vControlDirection()
		, vControlPosition()
		, hObjectTarget( 0 )
		, hSocket( INVALID_MODEL_SOCKET )
		, fDiscReleaseAngle( 0.0f )
		, fHorizontalSpread( 0.0f )
		, fHorizontalPerturb( 0.0f )
		, fVerticalSpread( 0.0f )
		, nNumberOfShards( 0 )
#ifdef _TRONBUILD
		, fDamageMultiplier( 1.0f )
		, nVectorsPerRound( 0 )
		, nSubroutineVersion( 0xff )
		, bSubroutineCorrupt( false )
		, fRange( 0.0f )
		, fChargeDamageMultiplier( 1.0f )
		, bDiscAutoAim( false )
#endif
	{
	}

	HOBJECT     hFiredFrom;
	HOBJECT     hTestObj;
	LTVector    vPath;
	LTVector    vFirePos;
	LTVector    vFlashPos;
	uint8       nSeed;
	LTBOOL      bAltFire;
	LTFLOAT     fPerturbU;
	LTFLOAT     fPerturbR;
	LTBOOL      bOverrideVelocity;
	LTFLOAT     fOverrideVelocity;
	uint32      nFireTimestamp;

	LTVector	vClientObjImpactPos;
	HOBJECT		hClientObjImpact;

	//
	// Disc Information
	//

	// type of disc tracking
	uint8       nDiscTrackingType;

	// point needed if the disc is homing in on a point
	LTVector    vPointTarget;

	// control vector to help with controlling the disc
	LTVector    vControlDirection;

	// control location to help with controlling the disc
	LTVector    vControlPosition;

	// an object needed if the disc is homing in on an object
	HOBJECT     hObjectTarget;

	// Optional socket for the disc to return to.
	HMODELSOCKET hSocket;

	// When the disc is released, instead of sending
	// it straight forward, throw it off center at this
	// angle (specified in RADIANS).  Positive values
	// mean "right", negative values mean "left".
	// NOTE: Only used by the player.
	LTFLOAT     fDiscReleaseAngle;

	//
	// Cluster information
	//

	// the shard emission horizontal spread
	float fHorizontalSpread;

	// the shard emission horizontal perturb
	float fHorizontalPerturb;

	// the shard emission vertical spread
	float fVerticalSpread;

	// the number of shards
	uint8 nNumberOfShards;

#ifdef _TRONBUILD
	// The subroutine of a player weapon changes its damage and, for some
	// weapons, the number of vectors (0: the value of the weapon).
	float fDamageMultiplier;
	uint8 nVectorsPerRound;

	// The installed version of the subroutine of the weapon (0-2), 0xff without one.
	uint8 nSubroutineVersion;
	bool  bSubroutineCorrupt;

	// The vector range of the subroutine (Energy_claw), 0 for the range of the weapon.
	float fRange;
	// The Suffusion charge multiplies the instant damage (retail fire info +0x168).
	float fChargeDamageMultiplier;
	// The player option "Disc auto aims at enemies" (retail fire info +0x164).
	bool  bDiscAutoAim;
	// Retail fire info +0x68: the subroutine part of the fire message.
	SubroutineFireData subroutineFire;
#endif
};



#endif //_WeaponFireInfo_h_INCLUDED_
