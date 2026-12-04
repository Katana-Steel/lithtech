// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalSeekerHitch.h
//
// PURPOSE : The Tron AI goal of the Seeker boss: go to a SeekerHitch node
//           and play the activity of its SmartObject.
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_SEEKER_HITCH_H__
#define __AIGOAL_SEEKER_HITCH_H__

#include "AIGoalAbstractUseObject.h"

class CAIGoalSeekerHitch : public CAIGoalAbstractUseObject
{
	typedef CAIGoalAbstractUseObject super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalSeekerHitch, kGoal_SeekerHitch);

		CAIGoalSeekerHitch( );
};

#endif
