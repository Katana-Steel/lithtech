// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalExitLevelByRezOut.h
//
// PURPOSE : The Tron AI goal that walks to an exit node, plays the
//           animation of the node's SmartObject, and removes the AI.
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_EXIT_LEVEL_BY_REZ_OUT_H__
#define __AIGOAL_EXIT_LEVEL_BY_REZ_OUT_H__

#include "AIGoalExitLevel.h"
#include "AINodeGuard.h"

class AINodeExitLevelByRezOut : public AINodeExitLevel
{
	typedef AINodeExitLevel super;

	public :

		AINodeExitLevelByRezOut();

		virtual void ReadProp(ObjectCreateStruct *pocs);
		virtual void Load(ILTMessage_Read *pMsg);
		virtual void Save(ILTMessage_Write *pMsg);

		EnumAINodeType GetType() { return kNode_ExitLevelByRezOut; }

		// Returns the SmartObject command for this node type, or NULL.
		const char* GetRezOutCommand();

	protected :

		uint32		m_nSmartObjectID;
};

class CAIGoalExitLevelByRezOut : public CAIGoalExitLevel
{
	typedef CAIGoalExitLevel super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalExitLevelByRezOut, kGoal_ExitLevelByRezOut);

		CAIGoalExitLevelByRezOut( );

		virtual void	Save(ILTMessage_Write *pMsg);
		virtual void	Load(ILTMessage_Read *pMsg);

		virtual void	UpdateGoal();
		virtual void	RecalcImportance();

	protected:

		virtual void	HandleStateGoto();

		void			StartRezOut();
		void			RemoveAI();

	protected:

		bool			m_bRezOut;
};

#endif
