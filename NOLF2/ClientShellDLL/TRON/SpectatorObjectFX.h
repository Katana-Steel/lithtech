// ----------------------------------------------------------------------- //
//
// MODULE  : SpectatorObjectFX.h
//
// PURPOSE : Retail Tron SFX 62 (CSpectatorObjectFX): the client side of a
//           SpectatorObject, a spectator camera point
//
// ----------------------------------------------------------------------- //

#ifndef __SPECTATOR_OBJECT_FX_H__
#define __SPECTATOR_OBJECT_FX_H__

#include "SpecialFX.h"

// SFX message: bool Primary. Server message: bool Primary, then the rotation as Euler angles.
class CSpectatorObjectFX : public CSpecialFX
{
	public:

		CSpectatorObjectFX();

		virtual LTBOOL	Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg );
		virtual LTBOOL	OnServerMessage( ILTMessage_Read *pMsg );
		virtual uint32	GetSFXID() { return SFX_SPECTATOROBJECT_ID; }

		bool			IsPrimary() const { return m_bPrimary; }
		const LTVector&	GetRotationEuler() const { return m_vRotationEuler; }

	private:

		void	Read( ILTMessage_Read *pMsg );

		bool		m_bPrimary;
		LTVector	m_vRotationEuler;
};

#endif // __SPECTATOR_OBJECT_FX_H__
