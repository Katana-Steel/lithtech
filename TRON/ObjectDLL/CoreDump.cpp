/****************************************************************************
;
;	MODULE:			CoreDump.cpp
;
;	PURPOSE:		Core Dump object class for TRON
;
;	HISTORY:		03/22/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#include "StdAfx.h"
#include "CoreDump.h"
#include "TronPlayerObj.h"
#include "ObjectMsgs.h"
#include "ParsedMsg.h"
#include "InventoryButeMgr.h"
#include "ModelButeMgr.h"
#include "CharacterMgr.h"
#include "MsgIDs.h"
#include "VersionMgr.h"

BEGIN_CLASS(CoreDump)
END_CLASS_DEFAULT_FLAGS(CoreDump, GameBase, NULL, NULL, CF_HIDDEN)

namespace
{
	const float kRibbonsLifetime = 29.9f;
	const float kTetrasLifetime = 50.0f;
	const float kEnergyDecayPerSecond = 1.0f;
	const float kFadeOutTime = 5.0f;
	const int kMaxTetras = 3;

	// The first saved value of the current format. An energy is never this NaN, so an older save
	// (which starts with the energy) is told apart from it.
	const uint32 kSaveFormatMarker = 0x7fc0dd01;
	// The format with the Tron items.
	const uint32 kSaveFormatMarkerItems = 0x7fc0dd02;

	// Retail sends this radius with the item window.
	const float kWindowRadius = 300.0f;

	bool IsDebug()
	{
		static const bool s_bDebug = getenv("LT_DEBUG_COREDUMP") != nullptr;
		return s_bDebug;
	}

	// The tetra colour goes through these colours in three equal steps of the lifetime.
	const LTVector kTetraColors[] =
	{
		LTVector(255.0f, 255.0f, 64.0f),
		LTVector(255.0f, 128.0f, 64.0f),
		LTVector(128.0f, 96.0f, 32.0f),
		LTVector(32.0f, 32.0f, 96.0f),
	};
}

CoreDump::CoreDump() : GameBase(OT_NORMAL)
{
	m_fTotalEnergy = 0.0f;
	m_fCurrentEnergy = 0.0f;
	m_fTotalHitPoints = 0.0f;
	m_fCurrentHitPoints = 0.0f;
	m_fRibbonsEndTime = 0.0f;
	m_fTetrasEndTime = 0.0f;
	m_fShowTime = 0.0f;
	m_bWindowOpen = false;
	m_ActivateTypeHandler.Init( this );
}

CoreDump::~CoreDump()
{
}

void CoreDump::Init(float fEnergy, float fHitPoints)
{
	m_fTotalEnergy = m_fCurrentEnergy = fEnergy;
	m_fTotalHitPoints = m_fCurrentHitPoints = fHitPoints;

	// Retail creates the object at the death and shows it later. Here the body creates it
	// when the body goes away, which is the moment to show it.
	Show();
}

uint32 CoreDump::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			if( (int)fData != PRECREATE_SAVEGAME )
			{
				ObjectCreateStruct* pStruct = (ObjectCreateStruct*)pData;
				pStruct->m_Flags |= FLAG_RAYHIT | FLAG_FORCECLIENTUPDATE;
				pStruct->m_Flags2 |= FLAG2_SERVERDIMS;
			}
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
            Save((ILTMessage_Write*)pData, (uint32)fData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_LOADOBJECT:
		{
            Load((ILTMessage_Read*)pData, (uint32)fData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_UPDATE:
		{
			Update();
			return LT_OK;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			// The engine does not save the dims.
			LTVector vDims(10.0f, 10.0f, 10.0f);
			g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0);
			if( (int)fData != INITIALUPDATE_SAVEGAME )
			{
				InitialUpdate();
			}
			return dwRet;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void CoreDump::SetTronItems(const TronItemArray& aItems)
{
	m_aTronItems = aItems;
	RollFalseConditions();
}

void CoreDump::RollFalseConditions()
{
	m_aFalseConditions.clear();
	for( const TronItem& item : m_aTronItems )
		m_aFalseConditions.push_back(RollTronItemFalseCondition(TronItemConditionIndex(item.sCondition)));
}

void CoreDump::InitialUpdate()
{
	m_ActivateTypeHandler.SetActivateType( "Open Coredump" );
	m_ActivateTypeHandler.SetState( ACTIVATETYPE::eOn, false );
	m_ActivateTypeHandler.CreateActivateTypeMsg();
}

void CoreDump::Show()
{
	const float fTime = g_pLTServer->GetTime();
	m_fShowTime = fTime;
	m_fRibbonsEndTime = fTime + kRibbonsLifetime;
	m_fTetrasEndTime = fTime + kTetrasLifetime;

	CreateRibbons();
	if( GetNumItems() > 0 )
	{
		CreateTetras();
	}

	if( IsDebug() )
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos(m_hObject, &vPos);
		g_pLTServer->CPrint("LTCOREDUMP show pos=(%.0f %.0f %.0f) items=%d tetras=%d", VEC_EXPAND(vPos), GetNumItems(), m_hTetras ? 1 : 0);
	}

	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_CAN_ACTIVATE, USRFLG_CAN_ACTIVATE);
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_VISIBLE, FLAG_VISIBLE);
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

int CoreDump::GetNumItems() const
{
	int nItems = 0;
	for( GEN_INVENTORY_LIST::const_iterator iter = m_lstInventory.begin(); iter != m_lstInventory.end(); ++iter )
	{
		nItems += iter->nCount;
	}
	nItems += GetNumTronItems();
	return LTMIN( nItems, kMaxTetras );
}

// A taken item leaves an empty slot, so the slot numbers of the open window stay the same.
int CoreDump::GetNumTronItems() const
{
	int nItems = 0;
	for( const TronItem& item : m_aTronItems )
	{
		if( !item.IsEmpty() )
			++nItems;
	}
	return nItems;
}

void CoreDump::CreateRibbons()
{
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	ocs.m_Rotation.Init();
	ocs.m_Pos = vPos;

	HCLASS hClass = g_pLTServer->GetClass("SpecialFX");
	BaseClass* pObj = hClass ? (BaseClass*)g_pLTServer->CreateObjectProps(hClass, &ocs, "FxName CoreDump_RibbonsFade;Loop 1;SmoothShutdown 0") : LTNULL;
	if( !pObj )
	{
		g_pLTServer->CPrint("CoreDump: cannot create the CoreDump_RibbonsFade effect");
		return;
	}
	m_hRibbons = pObj->m_hObject;
}

void CoreDump::CreateTetras()
{
	const ModelId eModelId = g_pModelButeMgr->GetModelId("CoreDump");
	const char* pFilename = (eModelId != eModelIdInvalid) ? g_pModelButeMgr->GetModelFilename(eModelId) : LTNULL;
	if( !pFilename || !pFilename[0] )
	{
		g_pLTServer->CPrint("CoreDump: the CoreDump model is missing from the model attributes");
		return;
	}

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	ocs.m_ObjectType = OT_MODEL;
	ocs.m_Flags = FLAG_VISIBLE;
	g_pLTServer->GetObjectPos(m_hObject, &ocs.m_Pos);
	ocs.m_Rotation.Init();
	SAFE_STRCPY(ocs.m_Filename, pFilename);
	g_pModelButeMgr->CopySkinFilenames(eModelId, 0, ocs.m_SkinNames[0], MAX_CS_FILENAME_LEN+1);
	g_pModelButeMgr->CopyRenderStyleFilenames(eModelId, &ocs);

	HCLASS hClass = g_pLTServer->GetClass("BaseClass");
	BaseClass* pObj = hClass ? (BaseClass*)g_pLTServer->CreateObject(hClass, &ocs) : LTNULL;
	if( !pObj )
	{
		g_pLTServer->CPrint("CoreDump: cannot create the tetra model %s", pFilename);
		return;
	}
	m_hTetras = pObj->m_hObject;

	HideTetraPiecesAfterItemCount();
	UpdateTetraColor(g_pLTServer->GetTime());
}

// One piece for each item.
void CoreDump::HideTetraPiecesAfterItemCount()
{
	for( int nPiece = GetNumItems() + 1; nPiece <= kMaxTetras; ++nPiece )
	{
		HideTetraPiece(nPiece);
	}
}

void CoreDump::HideTetraPiece(int nPiece)
{
	if( !m_hTetras )
		return;

	char szPiece[16];
	sprintf(szPiece, "tetra%d", nPiece);
	HMODELPIECE hPiece = INVALID_MODEL_PIECE;
	if( g_pModelLT->GetPiece(m_hTetras, szPiece, hPiece) != LT_OK )
	{
		g_pLTServer->CPrint("CoreDump: the tetra model has no piece %s", szPiece);
		return;
	}
	const LTRESULT eResult = g_pModelLT->SetPieceHideStatus(m_hTetras, hPiece, LTTRUE);
	if( eResult != LT_OK && eResult != LT_NOCHANGE )
	{
		g_pLTServer->CPrint("CoreDump: cannot hide the tetra piece %s", szPiece);
	}
	else if( IsDebug() )
	{
		g_pLTServer->CPrint("LTCOREDUMP hide %s", szPiece);
	}
}

void CoreDump::RemoveRibbons()
{
	if( !m_hRibbons )
		return;

	SendTriggerMsgToObject(this, m_hRibbons, LTFALSE, "OFF");
	g_pLTServer->RemoveObject(m_hRibbons);
	m_hRibbons = LTNULL;
	PlayClientFX("CoreDump_Ribbons_Destroy", m_hObject);
}

void CoreDump::UpdateTetraColor(float fTime)
{
	if( !m_hTetras )
		return;

	const float fElapsed = LTCLAMP(fTime - m_fShowTime, 0.0f, kTetrasLifetime);
	const float fStep = kTetrasLifetime / 3.0f;
	const int nStep = LTMIN((int)(fElapsed / fStep), 2);
	const float fBlend = (fElapsed - nStep * fStep) / fStep;
	LTVector vColor = kTetraColors[nStep] + (kTetraColors[nStep + 1] - kTetraColors[nStep]) * fBlend;
	vColor /= 255.0f;

	const float fRemaining = m_fTetrasEndTime - fTime;
	const float fAlpha = (fRemaining < kFadeOutTime) ? LTMAX(fRemaining / kFadeOutTime, 0.0f) : 1.0f;
	g_pLTServer->SetObjectColor(m_hTetras, vColor.x, vColor.y, vColor.z, fAlpha);
}

void CoreDump::Update()
{
	// Retail: a core dump with no energy stays until the player takes it.
	if( m_fTotalEnergy <= 0.0f )
	{
		SetNextUpdate(UPDATE_NEVER);
		return;
	}

	// Retail stops the timers while the item window is open.
	if( m_bWindowOpen )
	{
		const float fFrameTime = g_pLTServer->GetFrameTime();
		m_fRibbonsEndTime += fFrameTime;
		m_fTetrasEndTime += fFrameTime;
		m_fShowTime += fFrameTime;
		SetNextUpdate(UPDATE_NEXT_FRAME);
		return;
	}

	const float fTime = g_pLTServer->GetTime();
	m_fCurrentEnergy = LTMAX(m_fCurrentEnergy - kEnergyDecayPerSecond * g_pLTServer->GetFrameTime(), 0.0f);
	m_fCurrentHitPoints = m_fCurrentEnergy / m_fTotalEnergy * m_fTotalHitPoints;

	if( m_hRibbons && fTime >= m_fRibbonsEndTime )
	{
		RemoveRibbons();
	}

	if( fTime >= m_fTetrasEndTime )
	{
		Destroy();
		return;
	}

	UpdateTetraColor(fTime);
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

bool CoreDump::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}

	return GameBase::OnTrigger(hSender, cMsg);
}

void CoreDump::HandleActivate(HOBJECT hSender)
{
	if(!IsPlayer(hSender))
	{
		g_pLTServer->CPrint("ERROR - CoreDump received an activate message from an object other than a player!\n");
		return;
	}

	if( m_bWindowOpen )
	{
		g_pLTServer->CPrint("CoreDump %s: the item window is already open.", GetObjectName(m_hObject));
		return;
	}

	CTronPlayerObj* pPlayer = (CTronPlayerObj*) g_pLTServer->HandleToObject(hSender);
	CDestructible* pDest = pPlayer ? pPlayer->GetDestructible() : LTNULL;
	if( !pDest )
		return;

	RemoveRibbons();

	if( m_fCurrentEnergy > 0.0f )
	{
		pDest->SetEnergy(LTCLAMP(pDest->GetEnergy() + m_fCurrentEnergy, 0.0f, pDest->GetMaxEnergy()));
		m_fCurrentEnergy = 0.0f;
	}
	if( m_fCurrentHitPoints > 0.0f )
	{
		pDest->SetHitPoints(LTCLAMP(pDest->GetHitPoints() + m_fCurrentHitPoints, 0.0f, pDest->GetMaxHitPoints()));
		m_fCurrentHitPoints = 0.0f;
	}

	// Retail core dumps have no general inventory (NOLF2 Item<n> properties). Give it at once.
	for( GEN_INVENTORY_LIST::iterator iter = m_lstInventory.begin(); iter != m_lstInventory.end(); ++iter )
	{
		char* szCmd = g_pInventoryButeMgr->GetItemCommand(iter->nItemID);
		for( int i = 0; i < iter->nCount; i++ )
		{
			if( g_pCmdMgr->IsValidCmd(szCmd) )
			{
				g_pCmdMgr->Process(szCmd, m_hObject, NULL);
			}
		}
	}
	if( !m_lstInventory.empty() )
	{
		g_pLTServer->CPrint("CoreDump %s: %d general inventory item(s) given at once.", GetObjectName(m_hObject), (int)m_lstInventory.size());
		m_lstInventory.clear();
	}

	if( GetNumTronItems() == 0 )
	{
		Destroy();
		return;
	}
	ShowWindow(true);
}

// Sends the item window ([DecisionWindow4]) in the archive bin window format: one entry for each
// of the six slots, with no cost. As for a bin, the client times the download of each item
// and reports each finished slot.
void CoreDump::ShowWindow(bool bShow)
{
	m_bWindowOpen = bShow && GetNumTronItems() > 0;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.Writeuint8(m_bWindowOpen ? LTTRUE : LTFALSE);
	if( m_bWindowOpen )
	{
		cMsg.Writeuint8(LTFALSE);
		cMsg.Writeuint8(kDecisionWindow_CoreDump);
		const VirusScanView view = RollVirusScanView(static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer()), GetObjectName(m_hObject));
		for( int nSlot = 0; nSlot < MAX_DECISION_CHOICES; ++nSlot )
		{
			const bool bPresent = nSlot < (int)m_aTronItems.size() && !m_aTronItems[nSlot].IsEmpty();
			cMsg.Writeuint8(bPresent ? 1 : 0);
			if( !bPresent )
				continue;

			const TronItem& item = m_aTronItems[nSlot];
			const uint8 nFalseCondition = nSlot < (int)m_aFalseConditions.size() ? m_aFalseConditions[nSlot] : TronItemConditionIndex(item.sCondition);
			const uint8 nCondition = GetShownTronItemCondition(view, item.sType, item.sCondition, nFalseCondition);
			cMsg.WriteString(item.sType.c_str());
			cMsg.WriteString(item.sName.c_str());
			cMsg.Writeuint8(TronItemBuildIndex(item.sBuild));
			cMsg.Writeuint8(nCondition);
			cMsg.Writeuint8((uint8)item.nPSet);
			cMsg.Writefloat(0.0f);
		}
		cMsg.WriteObject(m_hObject);
		cMsg.Writefloat(kWindowRadius);
	}
	else
	{
		cMsg.WriteObject(m_hObject);
	}
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// nCode 0 to 5: the client finished the download of that slot. kArchiveBinClose*: the window closed.
void CoreDump::HandleChoose(uint8 nCode)
{
	if( !m_bWindowOpen )
	{
		// After the last item, the client still sends its "each download is done" close.
		if( nCode == kArchiveBinCloseDone )
			return;
		g_pLTServer->CPrint("CoreDump %s: reply %d with no open item window. It is ignored.", GetObjectName(m_hObject), nCode);
		return;
	}

	if( nCode >= MAX_DECISION_CHOICES )
	{
		// The player closed the window or walked away, or each download is done. The core dump stays.
		m_bWindowOpen = false;
		return;
	}

	if( nCode >= m_aTronItems.size() || m_aTronItems[nCode].IsEmpty() )
	{
		g_pLTServer->CPrint("CoreDump %s: the client finished slot %d, but the slot is empty.", GetObjectName(m_hObject), nCode + 1);
		return;
	}

	CPlayerObj* pPlayer = g_pCharacterMgr->FindPlayer();
	if( !pPlayer )
		return;

	TronItem& item = m_aTronItems[nCode];
	TronItem download = item;
	RollVirusScanInfection(static_cast<CTronPlayerObj*>(pPlayer), download.sType, download.sName, download.sCondition, GetObjectName(m_hObject));
	if( !GiveTronItem(this, download, pPlayer->m_hObject) )
		return;

	g_pLTServer->CPrint("CoreDump %s: the player takes item %d (%s %s).", GetObjectName(m_hObject), nCode + 1, item.sType.c_str(), item.sName.c_str());
	item = TronItem();
	HideTetraPiecesAfterItemCount();

	// Retail removes the core dump after its last item. The client closes its window by itself.
	if( GetNumTronItems() == 0 )
	{
		m_bWindowOpen = false;
		Destroy();
	}
}

void CoreDump::Destroy()
{
	RemoveRibbons();
	if( m_hTetras )
	{
		g_pLTServer->RemoveObject(m_hTetras);
		m_hTetras = LTNULL;
		PlayClientFX("CoreDump_Tetras_Destroy", m_hObject);
	}
	g_pLTServer->RemoveObject(m_hObject);
}

void CoreDump::Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags)
{
	if (!pMsg) return;

	SAVE_DWORD(kSaveFormatMarkerItems);
	SAVE_FLOAT(m_fTotalEnergy);
	SAVE_FLOAT(m_fCurrentEnergy);
	SAVE_FLOAT(m_fTotalHitPoints);
	SAVE_FLOAT(m_fCurrentHitPoints);
	SAVE_TIME(m_fRibbonsEndTime);
	SAVE_TIME(m_fTetrasEndTime);
	SAVE_TIME(m_fShowTime);
	SAVE_HOBJECT(m_hRibbons);
	SAVE_HOBJECT(m_hTetras);

	SAVE_DWORD((uint32)m_lstInventory.size());
	for( GEN_INVENTORY_LIST::iterator iter = m_lstInventory.begin(); iter != m_lstInventory.end(); ++iter )
	{
		SAVE_INT(iter->nItemID);
		SAVE_BYTE(iter->nCount);
	}
	SaveTronItems(pMsg, m_aTronItems);

	m_ActivateTypeHandler.Save(pMsg);

	SAVE_BYTE((uint8)m_aFalseConditions.size());
	for( uint8 nFalseCondition : m_aFalseConditions )
		SAVE_BYTE(nFalseCondition);
}

void CoreDump::Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags)
{
	if (!pMsg) return;

	uint32 dwFirst;
	LOAD_DWORD(dwFirst);
	if( dwFirst != kSaveFormatMarker && dwFirst != kSaveFormatMarkerItems )
	{
		float fTotalEnergy;
		memcpy(&fTotalEnergy, &dwFirst, sizeof(fTotalEnergy));
		LoadOldFormat(pMsg, fTotalEnergy);
		return;
	}

	LOAD_FLOAT(m_fTotalEnergy);
	LOAD_FLOAT(m_fCurrentEnergy);
	LOAD_FLOAT(m_fTotalHitPoints);
	LOAD_FLOAT(m_fCurrentHitPoints);
	LOAD_TIME(m_fRibbonsEndTime);
	LOAD_TIME(m_fTetrasEndTime);
	LOAD_TIME(m_fShowTime);
	LOAD_HOBJECT(m_hRibbons);
	LOAD_HOBJECT(m_hTetras);

	uint32 nItems;
	LOAD_DWORD(nItems);
	m_lstInventory.clear();
	for( uint32 i = 0; i < nItems; i++ )
	{
		GEN_INVENTORY_ITEM item;
		LOAD_INT(item.nItemID);
		LOAD_BYTE(item.nCount);
		m_lstInventory.push_back(item);
	}
	if( dwFirst == kSaveFormatMarkerItems )
	{
		LoadTronItems(pMsg, m_aTronItems);
	}
	// The engine does not save the hidden pieces of a model.
	HideTetraPiecesAfterItemCount();

	m_ActivateTypeHandler.Load(pMsg);

	if( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronFalseConditions )
	{
		uint8 nCount;
		LOAD_BYTE(nCount);
		m_aFalseConditions.resize(nCount);
		for( uint8 i = 0; i < nCount; ++i )
			LOAD_BYTE(m_aFalseConditions[i]);
	}
	else
	{
		RollFalseConditions();
		g_pLTServer->CPrint("CoreDump %s: the save is older than the false conditions of the virus scan. They are rolled again.",
			GetObjectName(m_hObject));
	}
}

// Saves before the retail rework hold the energy and four effect objects that do not exist.
void CoreDump::LoadOldFormat(ILTMessage_Read *pMsg, float fTotalEnergy)
{
	m_fTotalEnergy = fTotalEnergy;
	LOAD_FLOAT(m_fCurrentEnergy);
	for( int i = 0; i < 4; i++ )
	{
		HOBJECT hFX;
		LOAD_HOBJECT(hFX);
		if( hFX )
		{
			g_pLTServer->RemoveObject(hFX);
		}
	}
	g_pLTServer->CPrint("CoreDump: old save format, the core dump is shown again with no hit points");
	m_fTotalHitPoints = m_fCurrentHitPoints = 0.0f;
	m_ActivateTypeHandler.SetActivateType( "Open Coredump" );
	Show();
}

uint8 CoreDump::GetPSetItems() const
{
	uint8 nSets = 0;
	for( const TronItem& item : m_aTronItems )
	{
		if( !item.IsEmpty() && stricmp(item.sType.c_str(), "Permission Set") == 0 && item.nPSet >= 1 && item.nPSet <= 8 )
			nSets |= (uint8)(1 << (item.nPSet - 1));
	}
	return nSets;
}
