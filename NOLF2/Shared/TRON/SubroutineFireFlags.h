// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineFireFlags.h
//
// PURPOSE : The subroutine part of the fire message (retail CSHELL
//           0x10097250, OBJECT.LTO 0x1007fb30)
//
// ----------------------------------------------------------------------- //

#ifndef __SUBROUTINE_FIRE_FLAGS_H__
#define __SUBROUTINE_FIRE_FLAGS_H__

#include "iltmessage.h"

// The subroutines of the message, in the retail order (CSHELL 0x101e4854).
enum SubroutineFireSlot
{
	kSubFire_Sequencer = 0,
	kSubFire_Cluster,
	kSubFire_Suffusion,
	kSubFire_LOL,
	kSubFire_BallLauncher,
	kSubFire_DrunkenDims,
	kSubFire_EnergyClaw,
	kSubFire_PranksterBit,
	kSubFire_MegaHurtz,
	kSubFire_Corrode,
	kSubFire_PrimitiveCharge,
	kNumSubroutineFireSlots
};

inline const char* GetSubroutineFireName( int nSlot )
{
	static const char* const s_aNames[kNumSubroutineFireSlots] =
	{
		"Sequencer", "Cluster", "Suffusion", "LOL", "Ball_launcher", "Drunken_dims",
		"Energy_claw", "Prankster_bit", "MegaHurtz", "Corrode", "Primitive_charge"
	};
	return ( nSlot >= 0 && nSlot < kNumSubroutineFireSlots ) ? s_aNames[nSlot] : "";
}

// Retail sends two flags for each subroutine: the subroutine acts on the shot,
// and it is corrupt. For a weapon subroutine, the first flag means that the
// weapon needs it. For a utility subroutine, it means that it is installed.
//
// Retail then sends the record entry of each set flag. The port sends only the
// utility values. The values of the weapon subroutine come before, in the
// fields of CClientWeapon::SendFireMessage.
struct SubroutineFireData
{
	SubroutineFireData() { Clear(); }

	void Clear()
	{
		for ( int i = 0; i < kNumSubroutineFireSlots; ++i )
		{
			abActive[i] = false;
			abCorrupt[i] = false;
		}
		fMegaHurtzDamageMultiplier = 1.0f;
		fMegaHurtzEnergyUseMultiplier = 0.0f;
		fCorrodeDuration = 0.0f;
		fCorrodeAmount = 0.0f;
		fCorrodeEnergyUseMultiplier = 0.0f;
		fPrimitiveChargeDamageMultiplier = 1.0f;
		fPrimitiveChargeEnergyUseMultiplier = 0.0f;
	}

	void Write( ILTMessage_Write *pMsg ) const
	{
		for ( int i = 0; i < kNumSubroutineFireSlots; ++i )
		{
			pMsg->Writebool( abActive[i] );
			pMsg->Writebool( abCorrupt[i] );
		}
		if ( abActive[kSubFire_MegaHurtz] )
		{
			pMsg->Writefloat( fMegaHurtzDamageMultiplier );
			pMsg->Writefloat( fMegaHurtzEnergyUseMultiplier );
		}
		if ( abActive[kSubFire_Corrode] )
		{
			pMsg->Writefloat( fCorrodeDuration );
			pMsg->Writefloat( fCorrodeAmount );
			pMsg->Writefloat( fCorrodeEnergyUseMultiplier );
		}
		if ( abActive[kSubFire_PrimitiveCharge] )
		{
			pMsg->Writefloat( fPrimitiveChargeDamageMultiplier );
			pMsg->Writefloat( fPrimitiveChargeEnergyUseMultiplier );
		}
	}

	void Read( ILTMessage_Read *pMsg )
	{
		Clear();
		for ( int i = 0; i < kNumSubroutineFireSlots; ++i )
		{
			abActive[i] = pMsg->Readbool();
			abCorrupt[i] = pMsg->Readbool();
		}
		if ( abActive[kSubFire_MegaHurtz] )
		{
			fMegaHurtzDamageMultiplier = pMsg->Readfloat();
			fMegaHurtzEnergyUseMultiplier = pMsg->Readfloat();
		}
		if ( abActive[kSubFire_Corrode] )
		{
			fCorrodeDuration = pMsg->Readfloat();
			fCorrodeAmount = pMsg->Readfloat();
			fCorrodeEnergyUseMultiplier = pMsg->Readfloat();
		}
		if ( abActive[kSubFire_PrimitiveCharge] )
		{
			fPrimitiveChargeDamageMultiplier = pMsg->Readfloat();
			fPrimitiveChargeEnergyUseMultiplier = pMsg->Readfloat();
		}
	}

	bool	abActive[kNumSubroutineFireSlots];
	bool	abCorrupt[kNumSubroutineFireSlots];

	// The record entries of the utility subroutines, in the retail field order.
	float	fMegaHurtzDamageMultiplier;
	float	fMegaHurtzEnergyUseMultiplier;
	float	fCorrodeDuration;
	float	fCorrodeAmount;
	float	fCorrodeEnergyUseMultiplier;
	float	fPrimitiveChargeDamageMultiplier;
	float	fPrimitiveChargeEnergyUseMultiplier;
};

#endif // __SUBROUTINE_FIRE_FLAGS_H__
