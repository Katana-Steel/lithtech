/****************************************************************************
;
;	MODULE:			PatchRoutine.h
;
;	PURPOSE:		Patch routine class for TRON
;
;	HISTORY:		02/12/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#ifndef _PATCHROUTINE_H_
#define _PATCHROUTINE_H_

#include "GameBase.h"

class CTronPlayerObj;

// A floating health or energy patch. The player activates it to drain it.
// It has no model: a looping ClientFX shows it.
class PatchRoutine : public GameBase
{
	public :

		PatchRoutine();
		~PatchRoutine();
		// -1 if the patch never runs out. A patch gives health or energy, never both.
		int GetHealth() const { return m_bInfinite && m_nTotalHealth ? -1 : m_nCurrentHealth; }
		int GetEnergy() const { return m_bInfinite && m_nTotalEnergy ? -1 : m_nCurrentEnergy; }

	protected :

        virtual uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
        virtual uint32 ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		virtual bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		void Reset() { m_nCurrentHealth = m_nTotalHealth; m_nCurrentEnergy = m_nTotalEnergy; }

	private :

        void Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags);
        void Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags);
		void HandleActivate(HOBJECT hSender);
		void HandleStopActivate();
		void Update();

        LTBOOL ReadProp(ObjectCreateStruct *pData);

		void StartIdle();
		void MoveAboveFloor();
		void StartTransferFX();
		void Remove();
		HOBJECT CreateLoopingFX(const char* szFXName);

		// We're giving this object total and current values just in case
		// a recharge or reset feature is added
		int m_nTotalHealth;
		int m_nTotalEnergy;
		int	m_nCurrentHealth;
		int m_nCurrentEnergy;

		// Health or Energy -1 in the level gives a patch that never runs out.
		bool m_bInfinite;
		bool m_bFromWorldFile;
		bool m_bNeedIdle;
		float m_fDistAboveFloor;
		float m_fDrainCarry;

		uint8 m_bActive;
		LTObjRef m_hPlayer;
		LTObjRef m_hIdleFX;
		LTObjRef m_hTransferFX;
};

#endif
