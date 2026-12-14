// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalSeekerHitchDown.h
//
// PURPOSE : The Tron AI goal of the Seeker boss after its hitch: the Seeker
//           stays stunned until a command removes the goal.
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_SEEKER_HITCH_DOWN_H__
#define __AIGOAL_SEEKER_HITCH_DOWN_H__

#include "AIGoalAbstract.h"

class CAIGoalSeekerHitchDown : public CAIGoalAbstract
{
	typedef CAIGoalAbstract super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalSeekerHitchDown, kGoal_SeekerHitchDown);

		virtual void ActivateGoal();
		virtual void RecalcImportance();
};

#endif
