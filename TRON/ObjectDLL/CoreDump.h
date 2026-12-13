/****************************************************************************
;
;	MODULE:			CoreDump.h
;
;	PURPOSE:		Core Dump object class for TRON
;
;	HISTORY:		03/22/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2001, Monolith Productions, Inc.
;
****************************************************************************/


#ifndef _COREDUMP_H_
#define _COREDUMP_H_

#include "GameBase.h"
#include "GeneralInventory.h"
#include "ActivateTypeMgr.h"
#include "TronItem.h"

// The core dump that a dead program leaves, as the retail object.lto does it:
// - a looping ribbon effect that fades and goes away after 29.9 seconds,
// - a tetra model with one visible piece for each item (up to 3),
// - the whole object goes away after 50 seconds,
// - the player activates it to get its energy and hit points, then takes its items one by one
//   in the item window ([DecisionWindow4]). The timers stop while the window is open.
// The energy decays by 1 unit each second, and the hit points decay with it.
class CoreDump : public GameBase
{
	public :

		CoreDump();
		~CoreDump();

		void SetInventory(GEN_INVENTORY_LIST& lst) { m_lstInventory = lst; }
		float GetHitPoints() const { return m_fCurrentHitPoints; }
		float GetEnergy() const { return m_fCurrentEnergy; }
		int GetNumItems() const;
		// The test bot reads the permission sets that the items give, one bit for each set.
		uint8 GetPSetItems() const;
		void SetTronItems(const TronItemArray& aItems);
		// Call it after SetInventory and SetTronItems: it shows the core dump with one tetra for each item.
		void Init(float fEnergy, float fHitPoints);

		// The client sends the row of the item window that the player picks, or a row
		// past the end when the player closes the window.
		// Handles a reply of the item window (MID_DECISION): a finished slot, or a close code.
		void HandleChoose(uint8 nCode);

	protected :

        virtual uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

        void Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags);
        void Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags);
		void LoadOldFormat(ILTMessage_Read *pMsg, float fTotalEnergy);
		void HandleActivate(HOBJECT hSender);

		void InitialUpdate();
		void RollFalseConditions();
		void Update();
		void Show();
		void CreateRibbons();
		void CreateTetras();
		void RemoveRibbons();
		void UpdateTetraColor(float fTime);
		void Destroy();
		int  GetNumTronItems() const;
		void ShowWindow(bool bShow);
		void HideTetraPiecesAfterItemCount();
		void HideTetraPiece(int nPiece);

		float m_fTotalEnergy;
		float m_fCurrentEnergy;
		float m_fTotalHitPoints;
		float m_fCurrentHitPoints;

		float m_fRibbonsEndTime;
		float m_fTetrasEndTime;
		float m_fShowTime;

		LTObjRef m_hRibbons;
		LTObjRef m_hTetras;

		GEN_INVENTORY_LIST		m_lstInventory;	// General inventory items (see GeneralInventory.h)
		TronItemArray			m_aTronItems;
		// For each item: the condition index that a failed virus scan can show.
		std::vector<uint8>		m_aFalseConditions;
		bool					m_bWindowOpen;
		CActivateTypeHandler	m_ActivateTypeHandler;
};

#endif // _COREDUMP_H_
