// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponSuffusion.h
//
// PURPOSE : The client weapon of the Suffusion (retail CClientWeaponSuffusion)
//
// ----------------------------------------------------------------------- //

#ifndef  _ClientWeaponSuffusion_h_INCLUDED_
#define  _ClientWeaponSuffusion_h_INCLUDED_

#include "ClientWeapon.h"

// Retail CSHELL.DLL vtable of CClientWeaponSuffusion. The pre-fire animation
// charges the shot. The charge adds damage and vectors to the shot. The charge
// costs one shot of energy at its start, and drains more energy until it is full.
class CClientWeaponSuffusion : public CClientWeapon
{
public:
	CClientWeaponSuffusion();

	virtual void  Load( ILTMessage_Read *pMsg );
	virtual void  Save( ILTMessage_Write *pMsg );

	virtual WeaponState Update( bool bFire, FireType eFireType = FT_NORMAL_FIRE );

	virtual void  Select();
	virtual bool  HasEnoughEnergy() const;

	virtual uint8 GetFireMessageType() const { return MWEAPFIRE_SUFFUSION; }
	virtual bool  IsFireAni( uint32 dwAni, bool bCheckNormalOnly = false ) const;

protected:
	virtual void  InitAnimations( bool bAllowSelectOverride = false );
	virtual bool  PlayFireAnimation( bool bResetAni );
	virtual bool  PlayDeselectAnimation();
	virtual void  HandleFireKeyDownTransition() {}
	virtual void  AddExtraFireMessageInfo( bool bFire, ILTMessage_Write *pMsg );
	virtual bool  UsesEnergyPerShot() const { return false; }

private:
	bool  StartFireSequence();
	void  StartCharge();
	void  StopCharge();
	float GetChargeOfCurrentAnimation() const;

	HMODELANIM m_nPostFullChargeFireAni;
	float      m_fCharge;
	float      m_fChargeStartTime;
	// The energy per second that the charge drains, and the drain that is active now.
	float      m_fChargeEnergyPerSecond;
	float      m_fEnergyDrainRate;
};

#endif  // _ClientWeaponSuffusion_h_INCLUDED_
