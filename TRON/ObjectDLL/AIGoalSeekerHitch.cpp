// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalSeekerHitch.cpp
//
// PURPOSE : The Tron AI goal of the Seeker boss: go to a SeekerHitch node
//           and play the activity of its SmartObject.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalSeekerHitch.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalSeekerHitch, kGoal_SeekerHitch);

CAIGoalSeekerHitch::CAIGoalSeekerHitch()
{
	m_bRequiresUpdates = LTTRUE;
}
