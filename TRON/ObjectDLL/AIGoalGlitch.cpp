// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalGlitch.cpp
//
// PURPOSE : The Tron AI goal Glitch
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalGlitch.h"
#include "AI.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalGlitch, kGoal_Glitch);

void CAIGoalGlitch::ActivateGoal()
{
	super::ActivateGoal();

	// Retail UpdateGoal 0x101f9240 also plays a glitch animation at the node
	// every 2 to 3 seconds. No retail world has a RepairStation node, so this
	// part is not ported.
	static bool s_bLogged = false;
	if( !s_bLogged )
	{
		s_bLogged = true;
		g_pLTServer->CPrint( "AI %s: goal Glitch uses a RepairStation node. The retail glitch animation at the node is not ported.", m_pAI->GetName() );
	}
}
