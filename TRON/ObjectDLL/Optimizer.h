// The retail Code Optimization Ware: a creature that rides a KeyFramer.
// On use it opens the subroutines screen of the player, where the player can optimize one subroutine.

#ifndef __OPTIMIZER_H__
#define __OPTIMIZER_H__

#include "GameBase.h"
#include "ActivateTypeMgr.h"
#include <string>

class Optimizer : public GameBase
{
	public:

		Optimizer();
		virtual ~Optimizer();

	protected:

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual uint32	ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private:

		enum State
		{
			kState_StartIdle = 0,
			kState_Idle,
			kState_StartOptimize,
			kState_WaitForClient,
			kState_StartDeath,
			kState_Dead,
		};

		void	ReadProp(ObjectCreateStruct *pStruct);
		void	InitialUpdate();
		void	Update();
		void	HandleActivate(HOBJECT hSender);
		void	HandleModelString(ArgList* pArgList);
		void	CreateSFXMsg();
		void	PlayAnim(const char* szAnim, bool bLoop);
		void	SetDeadSkins();
		void	SetDimsFromAnim();
		void	SendKeyFramer(const char* szMsg);
		void	StartLoopingSound();
		void	KillLoopingSound();
		bool	IsVisible();

		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		State			m_eState;
		std::string		m_sKeyFramer;
		LTObjRef		m_hKeyFramer;
		uint8			m_byPSets;
		std::string		m_sOnActivate;
		std::string		m_sOnOptimize;
		bool			m_bOptimizeDone;		// OnOptimize runs once
		bool			m_bResumeKeyFramer;		// A save load stopped a use: resume the KeyFramer at the next update
		std::string		m_sInvalidPSetCommand;
		uint8			m_nModelId;
		std::string		m_sLoopSound;
		HLTSOUND		m_hLoopSound;
		CActivateTypeHandler	m_ActivateTypeHandler;
};

#endif
