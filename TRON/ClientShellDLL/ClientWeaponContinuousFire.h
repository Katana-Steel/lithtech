// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponContinuousFire.h
//
// PURPOSE : Tron weapons that fire while the fire key stays down: the
//           base class (retail CClientWeaponContinuousFireBase), the PRod
//           and the Energy Claw.
//
// ----------------------------------------------------------------------- //

#ifndef _ClientWeaponContinuousFire_h_INCLUDED_
#define _ClientWeaponContinuousFire_h_INCLUDED_

#include "ClientWeapon.h"


class CClientWeaponContinuousFireBase : public CClientWeapon
{
public:
	CClientWeaponContinuousFireBase();

	virtual WeaponState   Update( bool bFire, FireType eFireType = FT_NORMAL_FIRE );

	// Retail 0x10018a10: the weapon fires while some energy is left.
	virtual bool  HasEnoughEnergy() const;

	virtual void  ClearFiring();

protected:
	// The cost of the ammo is energy per second.
	virtual bool  UsesEnergyPerShot() const { return false; }

	virtual void  Fire( bool bFire );

	// Called after each shot of the continuous fire, with the object that the shot hit.
	virtual void  OnContinuousShot( HOBJECT hObjectImpact, float fShotTime ) {}

	void          StopContinuousFire();
	void          SendContinuousFireRelease();

private:
	void          FireContinuousShot();
	void          DrainEnergy( float fAmount );

	bool          m_bContinuousFire;
	float         m_fNextShotTime;
	float         m_fLastShotTime;
	float         m_fEnergyToSend;
};


class CClientWeaponPRod : public CClientWeaponContinuousFireBase
{
};


class CClientWeaponEnergyClaw : public CClientWeaponContinuousFireBase
{
public:
	CClientWeaponEnergyClaw() : m_nInRangeFX( -1 ) {}

	virtual WeaponState Update( bool bFire, FireType eFireType = FT_NORMAL_FIRE );

protected:
	// Retail 0x1001a850: a character inside the Range of the Energy_claw subroutine shows
	// the PVAttachFX that InRangePVAttachFX names. Else that PVAttachFX is hidden.
	void  UpdateInRangeFX();
	void  SetPVAttachClientFXVisible( int nFX, bool bVisible );

	int   m_nInRangeFX;

	// Retail CEnergyClawFireHelper 0x10193950: a shot that hits a character
	// gives the owner back the energy cost, plus the RechargeRate of the
	// Energy_claw subroutine.
	virtual void  OnContinuousShot( HOBJECT hObjectImpact, float fShotTime );
};

#endif // _ClientWeaponContinuousFire_h_INCLUDED_
