// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalRezIn.h
//
// PURPOSE : The Tron AI goal that plays the rez-in animation of a new AI,
//           then chases the player.
//
// ----------------------------------------------------------------------- //

#ifndef __AIGOAL_REZIN_H__
#define __AIGOAL_REZIN_H__

#include "AIGoalChase.h"

// As in retail, the goal is a chase goal that seeks the player and keeps the AI alert.
class CAIGoalRezIn : public CAIGoalChase
{
	typedef CAIGoalChase super;

	public:

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalRezIn, kGoal_RezIn);

		CAIGoalRezIn( );
		~CAIGoalRezIn( );

		virtual void	Save(ILTMessage_Write *pMsg);
		virtual void	Load(ILTMessage_Read *pMsg);

		virtual void	ActivateGoal();
		virtual void	DeactivateGoal();
		virtual void	UpdateGoal();

	protected:

		void			HandleStateRezIn();
		void			StartRezIn();
		void			FinishRezIn();
		void			ShowAI();

	protected:

		bool			m_bStarted;
		bool			m_bHidAI;
		HSTRING			m_hstrAnim;
};

#endif
