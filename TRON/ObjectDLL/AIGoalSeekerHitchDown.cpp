// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalSeekerHitchDown.cpp
//
// PURPOSE : The Tron AI goal of the Seeker boss after its hitch: the Seeker
//           stays stunned until a command removes the goal.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalSeekerHitchDown.h"
#include "AI.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalSeekerHitchDown, kGoal_SeekerHitchDown);

// The level adds this goal to the Seeker by command. It has no attractor
// and no sense trigger, so it holds a constant importance.
static const LTFLOAT s_fSeekerHitchDownImportance = 600.f;

void CAIGoalSeekerHitchDown::ActivateGoal()
{
	super::ActivateGoal();

	m_pAI->SetState( kState_HumanSeekerHitchDown );
}

void CAIGoalSeekerHitchDown::RecalcImportance()
{
	super::RecalcImportance();

	m_fCurImportance = s_fSeekerHitchDownImportance;
}
