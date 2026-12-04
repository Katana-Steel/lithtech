// ----------------------------------------------------------------------- //
//
// MODULE  : BodyStatePranksterImplode.h
//
// PURPOSE : The body of a character that the Prankster Bit kills
//
// ----------------------------------------------------------------------- //

#ifndef __BODY_STATE_PRANKSTER_IMPLODE_H__
#define __BODY_STATE_PRANKSTER_IMPLODE_H__

#include "BodyState.h"

// Retail OBJECT.LTO vtable 0x1029e334. The body flies to the point of the
// bit and plays its stop animation when it passes that point or hits the world.
class CBodyStatePranksterImplode : public CBodyState
{
	public :

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(State, CBodyStatePranksterImplode, kState_BodyPranksterImplode);

		CBodyStatePranksterImplode( );

		void Init(Body* pBody);
		void InitLoad(Body* pBody);

		void Update();

		void HandleTouch(HOBJECT hObject);

		void Save(ILTMessage_Write *pMsg);
		void Load(ILTMessage_Read *pMsg);

		LTBOOL CanDeactivate() { return LTFALSE; }

	protected :

		void PlayStop();

		bool		m_bStopped;
		LTVector	m_vEndNormal;
		LTFLOAT		m_fEndDist;

		HMODELANIM	m_hAniLoop;
		HMODELANIM	m_hAniStop;
};

#endif // __BODY_STATE_PRANKSTER_IMPLODE_H__
