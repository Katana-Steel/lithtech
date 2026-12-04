// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalGlitch.h
//
// PURPOSE : The Tron AI goal Glitch (retail CAIGoalGlitch)
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_GLITCH_H__
#define __AIGOAL_GLITCH_H__

#include "AIGoalWork.h"

// Retail OBJECT.LTO vtable 0x1029c934, a CAIGoalWork. Its attractor is a
// RepairStation node (AIGOALS.TXT). No retail world places such a node.
class CAIGoalGlitch : public CAIGoalWork
{
	typedef CAIGoalWork super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalGlitch, kGoal_Glitch);

		virtual void ActivateGoal();
};

#endif // __AIGOAL_GLITCH_H__
