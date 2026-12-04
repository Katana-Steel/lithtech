// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponPrankster.h
//
// PURPOSE : The client weapon of the Prankster Bit (retail CClientWeaponPrankster)
//
// ----------------------------------------------------------------------- //

#ifndef  _ClientWeaponPrankster_h_INCLUDED_
#define  _ClientWeaponPrankster_h_INCLUDED_

#include "ClientWeapon.h"

// Retail CSHELL.DLL vtable 0x101e2648. The player holds the fire key to fire
// the bit and steer it. When the fire key goes up, the bit detonates. The
// weapon stays hidden until the server removes the bit.
class CClientWeaponPrankster : public CClientWeapon
{
public:
	CClientWeaponPrankster();

	virtual bool  OnMessage( uint8 messageID, ILTMessage_Read *pMsg );
	virtual void  Select();
	virtual void  OnPlayerStateDead();

	virtual void  Load( ILTMessage_Read *pMsg );
	virtual void  Save( ILTMessage_Write *pMsg );

protected:
	virtual WeaponState UpdateModelState( bool bFire );
	virtual bool  PlayFireAnimation( bool bResetAni );
	virtual void  HandleFireKeyDownTransition();
	virtual void  HandleFireKeyUpTransition();
	virtual bool  IsFireBlockedByEnergy() const;

private:
	// The retail values of the state at +0x208.
	enum EBitState
	{
		kBit_Ready = 0,
		kBit_FireRequested = 1,
		kBit_Flying = 3,
		kBit_DetonateSent = 4,
	};

	void  SendDetonateMessage();

	EBitState  m_eBitState;
};

#endif  // _ClientWeaponPrankster_h_INCLUDED_
