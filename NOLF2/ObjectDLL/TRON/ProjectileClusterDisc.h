// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectileClusterDisc.h
//
// PURPOSE : TRON Disc cluster class - definition
//
// CREATED : 04/15/01
//
// (c) 1997-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#include "ProjectileDisc.h"


// Retail CClusterDisc (vtable 0x10290524): a disc that bursts into an explosion when it hits an
// object that is not the main world, or when it returns without a hit after a short flight.
class CClusterDisc : public CDisc
{
public:
	~CClusterDisc();

	CClusterDisc();

protected:
	virtual LTBOOL      Setup( CWeapon const*, WeaponFireInfo const& );

	virtual void        EnterReturnMode( HOBJECT hObj );

	void                Burst();

	void                CreateBurstExplosion();

	virtual void        Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags );
	virtual void        Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags );

	uint8               m_nBurstExplosionAmmoId = WMGR_INVALID_ID;

	LTFLOAT             m_fBurstStartTime = 0.0f;
	LTFLOAT             m_fExplosionSuppressTime = 0.0f;
};
