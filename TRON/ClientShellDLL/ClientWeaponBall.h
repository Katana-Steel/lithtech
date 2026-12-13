// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponBall.h
//
// PURPOSE : The client weapon of the Ball (retail CClientWeaponBall)
//
// ----------------------------------------------------------------------- //

#ifndef  _ClientWeaponBall_h_INCLUDED_
#define  _ClientWeaponBall_h_INCLUDED_

#include "ClientWeapon.h"

// Retail CSHELL.DLL vtable 0x101e17cc. The player holds the fire key to charge
// the throw. The time from the fire key down to the shot sets the speed of the ball.
class CClientWeaponBall : public CClientWeapon
{
public:
	CClientWeaponBall();

	virtual void  Load( ILTMessage_Read *pMsg );
	virtual void  Save( ILTMessage_Write *pMsg );

protected:
	virtual bool  PlayFireAnimation( bool bResetAni );
	virtual void  HandleFireKeyDownTransition();
	virtual void  AddExtraFireMessageInfo( bool bFire, ILTMessage_Write *pMsg );
	virtual uint8 GetFireMessageType() const { return MWEAPFIRE_BALL; }

private:
	float  GetThrowVelocity() const;

	float  m_fFireKeyDownTime;
};

#endif  // _ClientWeaponBall_h_INCLUDED_
