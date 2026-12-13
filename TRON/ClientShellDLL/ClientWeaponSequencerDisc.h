// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponSequencerDisc.h
//
// PURPOSE : The client weapon of the Sequencer (retail CClientWeaponSequencerDisc)
//
// ----------------------------------------------------------------------- //

#ifndef  _ClientWeaponSequencerDisc_h_INCLUDED_
#define  _ClientWeaponSequencerDisc_h_INCLUDED_

#include "ClientWeaponDisc.h"

// Retail CSHELL.DLL vtable of CClientWeaponSequencerDisc. The player can have
// MaxAmmoOverride discs away at the same time.
class CClientWeaponSequencerDisc : public CClientWeaponDisc
{
protected:
	virtual bool  HasDiscToThrow() const;
	virtual bool  IsFireBlockedByEnergy() const;
};

#endif  // _ClientWeaponSequencerDisc_h_INCLUDED_
