// ----------------------------------------------------------------------- //
//
// MODULE  : AIHumanStateSeekerHitchDown.cpp
//
// PURPOSE : The Tron AI state of the Seeker boss after its hitch: it stands
//           and plays its stunned animation.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIHumanStateSeekerHitchDown.h"
#include "AIHuman.h"
#include "AnimationMgr.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(State, CAIHumanStateSeekerHitchDown, kState_HumanSeekerHitchDown);

void CAIHumanStateSeekerHitchDown::UpdateAnimation()
{
	GetAnimationContext()->SetProp(kAPG_Posture, kAP_Stand);
	GetAnimationContext()->SetProp(kAPG_Action, kAP_Stunned);
}
