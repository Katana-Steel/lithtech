// ----------------------------------------------------------------------- //
//
// MODULE  : AIHumanStateSeekerHitchDown.h
//
// PURPOSE : The Tron AI state of the Seeker boss after its hitch: it stands
//           and plays its stunned animation.
//
// ----------------------------------------------------------------------- //

#ifndef __AIHUMAN_STATE_SEEKER_HITCH_DOWN_H__
#define __AIHUMAN_STATE_SEEKER_HITCH_DOWN_H__

#include "AIHumanState.h"

class CAIHumanStateSeekerHitchDown : public CAIHumanState
{
	typedef CAIHumanState super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(State, CAIHumanStateSeekerHitchDown, kState_HumanSeekerHitchDown);

		void UpdateAnimation();
};

#endif
