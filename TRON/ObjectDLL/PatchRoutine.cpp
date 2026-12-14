/****************************************************************************
;
;	MODULE:			PatchRoutine.cpp
;
;	PURPOSE:		Patch routine class for TRON
;
;	HISTORY:		02/12/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#include "StdAfx.h"
#include "PatchRoutine.h"
#include "TronPlayerObj.h"
#include "ObjectMsgs.h"
#include "ParsedMsg.h"
#include "VersionMgr.h"

BEGIN_CLASS(PatchRoutine)
	ADD_LONGINTPROP(Health,0)
	ADD_LONGINTPROP(Energy,0)
	ADD_REALPROP(DistAboveFloor,60.0f)
END_CLASS_DEFAULT(PatchRoutine, GameBase, NULL, NULL)

// The drain rate in units per second
#define PATCH_ROUTINE_DRAIN_AMOUNT_PER_SECOND 40.0f

// The retail object keeps these dims. The ray of the activation must hit them.
#define PATCH_ROUTINE_DIMS 20.0f

// The drain stops when the player goes farther than this.
#define PATCH_ROUTINE_MAX_DRAIN_DIST 200.0f

#define PATCH_ROUTINE_INFINITE 0x7fffffff

PatchRoutine::PatchRoutine() : GameBase()
{
	m_nTotalHealth = 0;
	m_nTotalEnergy = 0;
	m_nCurrentHealth = 0;
	m_nCurrentEnergy = 0;
	m_bInfinite = false;
	m_bFromWorldFile = false;
	m_bNeedIdle = false;
	m_fDistAboveFloor = 60.0f;
	m_fDrainCarry = 0.0f;
	m_bActive = false;
}

PatchRoutine::~PatchRoutine()
{
}

uint32 PatchRoutine::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			LTRESULT ret = GameBase::EngineMessageFn(messageID, pData, fData);

			if((fData == PRECREATE_WORLDFILE) || (fData == PRECREATE_STRINGPROP))
			{
				ReadProp((ObjectCreateStruct*)pData);
				m_bFromWorldFile = true;
			}

			return ret;
		}

		case MID_SAVEOBJECT:
		{
            Save((ILTMessage_Write*)pData, (uint32)fData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_LOADOBJECT:
		{
            Load((ILTMessage_Read*)pData, (uint32)fData);
			LTRESULT ret = GameBase::EngineMessageFn(messageID, pData, fData);
			if(m_bNeedIdle)
			{
				SetNextUpdate(UPDATE_NEXT_FRAME);
			}
			return ret;
		}

		case MID_UPDATE:
		{
			Update();
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_INITIALUPDATE:
		{
			LTRESULT ret = GameBase::EngineMessageFn(messageID, pData, fData);
			// The engine does not save the dims. The activation ray needs them.
			LTVector vDims(PATCH_ROUTINE_DIMS, PATCH_ROUTINE_DIMS, PATCH_ROUTINE_DIMS);
			g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0);

			// On a save load this message comes before Load.
			if(fData != INITIALUPDATE_SAVEGAME)
			{
				StartIdle();
				SetNextUpdate(UPDATE_NEVER);
			}
			return ret;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

// The client asks what the patch gives, to show the retail prompt, and stops the download when F is released.
uint32 PatchRoutine::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	uint32 messageID = pMsg->Readuint32();
	switch(messageID)
	{
		case MID_QUERY_TARGET_PROPERTIES:
		{
			CPlayerObj* pPlayer = IsPlayer(hSender) ? (CPlayerObj*)g_pLTServer->HandleToObject(hSender) : LTNULL;
			if(!pPlayer || (!m_nCurrentHealth && !m_nCurrentEnergy))
				return LT_OK;

			CAutoMessage cProps;
			cProps.Writeuint8(m_nCurrentHealth ? TARGET_PROP_DOWNLOAD_HEALTH : TARGET_PROP_DOWNLOAD_ENERGY);
			cProps.Writeuint32(m_nCurrentHealth ? m_nCurrentHealth : m_nCurrentEnergy);

			CAutoMessage cMsg;
			cMsg.Writeuint8(MID_QUERY_TARGET_PROPERTIES);
			cMsg.WriteObject(m_hObject);
			cMsg.Writeuint8(1);
			cMsg.WriteMessage(cProps.Read());
			g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
			return LT_OK;
		}

		case MID_STOP_ENERGY_TRANSFER:
		{
			if(m_bActive && hSender == m_hPlayer)
				HandleStopActivate();
			return LT_OK;
		}
	}

	return GameBase::ObjectMessageFn(hSender, pMsg);
}

LTBOOL PatchRoutine::ReadProp(ObjectCreateStruct *pData)
{
    if (!pData) return LTFALSE;

	pData->m_Flags |= FLAG_RAYHIT | FLAG_SOLID | FLAG_FORCECLIENTUPDATE;
	pData->m_Flags2 |= FLAG2_SERVERDIMS;

	GenericProp genProp;
	if ( g_pLTServer->GetPropGeneric("Health", &genProp) == LT_OK )
	{
		m_nTotalHealth = genProp.m_Long;
		if(m_nTotalHealth == -1)
		{
			m_bInfinite = true;
			m_nTotalHealth = PATCH_ROUTINE_INFINITE;
		}
	}

	if ( g_pLTServer->GetPropGeneric("Energy", &genProp) == LT_OK )
	{
		m_nTotalEnergy = genProp.m_Long;
		if(m_nTotalEnergy == -1)
		{
			m_bInfinite = true;
			m_nTotalEnergy = PATCH_ROUTINE_INFINITE;
		}
	}

	if ( g_pLTServer->GetPropGeneric("DistAboveFloor", &genProp) == LT_OK )
	{
		m_fDistAboveFloor = genProp.m_Float;
	}

	if(m_nTotalEnergy && m_nTotalHealth)
	{
		g_pLTServer->CPrint("ERROR - A PatchRoutine object was found that had both energy and health specified. Bad level designer. BAD!!!\n");
	}

	Reset();

	return LTTRUE;
}

void PatchRoutine::Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags)
{
	if (!pMsg) return;

	SAVE_DWORD(m_nTotalHealth);
	SAVE_DWORD(m_nTotalEnergy);
	SAVE_DWORD(m_nCurrentHealth);
	SAVE_DWORD(m_nCurrentEnergy);
	SAVE_bool(m_bInfinite);
	SAVE_bool(m_bFromWorldFile);
	SAVE_FLOAT(m_fDistAboveFloor);
	SAVE_HOBJECT(m_hIdleFX);

	// The transfer stops at a save: the player must activate the patch again.
}

void PatchRoutine::Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags)
{
	if (!pMsg) return;

	LOAD_DWORD(m_nTotalHealth);
	LOAD_DWORD(m_nTotalEnergy);
	LOAD_DWORD(m_nCurrentHealth);
	LOAD_DWORD(m_nCurrentEnergy);

	if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronPatchRoutine )
	{
		LOAD_bool(m_bInfinite);
		LOAD_bool(m_bFromWorldFile);
		LOAD_FLOAT(m_fDistAboveFloor);
		LOAD_HOBJECT(m_hIdleFX);
	}
	else
	{
		// An older save has no effect object. The next update creates it.
		// Every PatchRoutine of an older save comes from the level file.
		m_bFromWorldFile = true;
		m_hIdleFX = LTNULL;
		m_bNeedIdle = true;
	}

	m_bActive = false;
	m_hPlayer = LTNULL;
}

bool PatchRoutine::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");
	static CParsedMsg::CToken s_cTok_StopActivate("STOPACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
	}
	else if (cMsg.GetArg(0) == s_cTok_StopActivate)
	{
		HandleStopActivate();
	}
	else
		return GameBase::OnTrigger(hSender, cMsg);

	return true;
}

HOBJECT PatchRoutine::CreateLoopingFX(const char* szFXName)
{
	HCLASS hClass = g_pLTServer->GetClass("SpecialFX");
	if(!hClass)
	{
		g_pLTServer->CPrint("PatchRoutine %s: no SpecialFX class for %s.", GetObjectName(m_hObject), szFXName);
		return LTNULL;
	}

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	g_pLTServer->GetObjectPos(m_hObject, &ocs.m_Pos);
	g_pLTServer->GetObjectRotation(m_hObject, &ocs.m_Rotation);

	char szProps[256];
	LTSNPrintF(szProps, sizeof(szProps), "FxName %s;Loop 1;SmoothShutdown 0", szFXName);

	BaseClass* pObj = (BaseClass*)g_pLTServer->CreateObjectProps(hClass, &ocs, szProps);
	if(!pObj)
	{
		g_pLTServer->CPrint("PatchRoutine %s: could not create the effect %s.", GetObjectName(m_hObject), szFXName);
		return LTNULL;
	}

	return pObj->m_hObject;
}

namespace
{
	// A level can put a patch on a platform, a bridge or an archive bin. Those floors are objects.
	bool PatchFloorFilterFn(HOBJECT hObj, void *pUserData)
	{
		return hObj != (HOBJECT)pUserData && !IsCharacter(hObj);
	}
}

void PatchRoutine::MoveAboveFloor()
{
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos;
	IQuery.m_To = vPos - LTVector(0.0f, 10000.0f, 0.0f);
	IQuery.m_Flags = INTERSECT_HPOLY | INTERSECT_OBJECTS | IGNORE_NONSOLID;
	IQuery.m_FilterFn = PatchFloorFilterFn;
	IQuery.m_pUserData = m_hObject;

	if(!g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		g_pLTServer->CPrint("PatchRoutine %s: no floor under the patch. It stays where the level put it.", GetObjectName(m_hObject));
		return;
	}

	vPos.y = IInfo.m_Point.y + m_fDistAboveFloor + PATCH_ROUTINE_DIMS + 0.1f;
	g_pLTServer->SetObjectPos(m_hObject, &vPos);
}

void PatchRoutine::StartIdle()
{
	if(!m_nCurrentHealth && !m_nCurrentEnergy)
	{
		return;
	}

	if(m_bFromWorldFile)
	{
		MoveAboveFloor();
	}

	const char* szFX;
	if(m_nCurrentHealth)
	{
		szFX = m_bInfinite ? "WORLDS_PatchRoutine_Health_Idle_Infinite" : "WORLDS_PatchRoutine_Health_Idle";
	}
	else
	{
		szFX = m_bInfinite ? "WORLDS_PatchRoutine_Energy_Idle_Infinite" : "WORLDS_PatchRoutine_Energy_Idle";
	}

	if(m_hIdleFX)
	{
		g_pLTServer->RemoveObject(m_hIdleFX);
	}
	m_hIdleFX = CreateLoopingFX(szFX);

	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_CAN_ACTIVATE, USRFLG_CAN_ACTIVATE);
}

void PatchRoutine::StartTransferFX()
{
	if(m_hTransferFX)
	{
		return;
	}

	const char* szFX;
	if(m_nCurrentHealth)
	{
		szFX = m_bInfinite ? "WORLDS_PatchRoutine_Health_Transfer_Infinite" : "WORLDS_PatchRoutine_Health_Transfer";
	}
	else
	{
		szFX = m_bInfinite ? "WORLDS_PatchRoutine_Energy_Transfer_Infinite" : "WORLDS_PatchRoutine_Energy_Transfer";
	}

	m_hTransferFX = CreateLoopingFX(szFX);
}

void PatchRoutine::Remove()
{
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, 0, USRFLG_CAN_ACTIVATE);

	if(m_hIdleFX)
	{
		g_pLTServer->RemoveObject(m_hIdleFX);
		m_hIdleFX = LTNULL;
	}
	if(m_hTransferFX)
	{
		g_pLTServer->RemoveObject(m_hTransferFX);
		m_hTransferFX = LTNULL;
	}

	LTVector vPos;
	LTRotation rRot;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);

	char szFX[64];
	LTStrCpy(szFX, m_nTotalHealth > 0 ? "WORLDS_PatchRoutine_Health_Remove" : "WORLDS_PatchRoutine_Energy_Remove", sizeof(szFX));
	PlayClientFX(szFX, LTNULL, &vPos, &rRot, 0);

	g_pLTServer->RemoveObject(m_hObject);
}

void PatchRoutine::HandleActivate(HOBJECT hSender)
{
	if(m_bActive)
	{
		return;
	}

	if(!IsPlayer(hSender))
	{
		g_pLTServer->CPrint("ERROR - PatchRoutine received an activate message from an object other than a player!\n");
		return;
	}

	if(!m_nCurrentHealth && !m_nCurrentEnergy)
	{
		g_pLTServer->CPrint("ERROR - PatchRoutine received an activate message and it had nothing to give!\n");
		return;
	}

	CTronPlayerObj* pPlayer = (CTronPlayerObj*) g_pLTServer->HandleToObject(hSender);
	CDestructible* pDest = pPlayer ? pPlayer->GetDestructible() : LTNULL;
	if(!pDest)
	{
		return;
	}

	if(m_nCurrentHealth)
	{
		if(pDest->GetHitPoints() >= pDest->GetMaxHitPoints())
			return;
	}
	else
	{
		if(pDest->GetEnergy() >= pDest->GetMaxEnergy())
			return;
	}

	m_hPlayer = hSender;
	m_bActive = true;
	m_fDrainCarry = 0.0f;
	StartTransferFX();

	SetNextUpdate(UPDATE_NEXT_FRAME);
}

void PatchRoutine::HandleStopActivate()
{
	SetNextUpdate(UPDATE_NEVER);

	m_hPlayer = LTNULL;
	m_bActive = false;

	if(m_hTransferFX)
	{
		g_pLTServer->RemoveObject(m_hTransferFX);
		m_hTransferFX = LTNULL;
	}
}

void PatchRoutine::Update()
{
	if(m_bNeedIdle)
	{
		m_bNeedIdle = false;
		StartIdle();
		if(!m_bActive)
		{
			SetNextUpdate(UPDATE_NEVER);
			return;
		}
	}

	CTronPlayerObj* pPlayer = (CTronPlayerObj*) g_pLTServer->HandleToObject(m_hPlayer);
	if(!m_bActive || !pPlayer)
	{
		HandleStopActivate();
		return;
	}

	// The drain also stops when the player walks away.
	LTVector vPatchPos, vPlayerPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPatchPos);
	g_pLTServer->GetObjectPos(m_hPlayer, &vPlayerPos);
	if(vPatchPos.Dist(vPlayerPos) > PATCH_ROUTINE_MAX_DRAIN_DIST)
	{
		HandleStopActivate();
		return;
	}

	CDestructible* pDest = pPlayer->GetDestructible();

	m_fDrainCarry += PATCH_ROUTINE_DRAIN_AMOUNT_PER_SECOND * g_pLTServer->GetFrameTime();
	int nAmount = (int)m_fDrainCarry;
	m_fDrainCarry -= (float)nAmount;

	SetNextUpdate(UPDATE_NEXT_FRAME);

	int* pnCurrent = m_nCurrentHealth ? &m_nCurrentHealth : &m_nCurrentEnergy;
	bool bHealth = (pnCurrent == &m_nCurrentHealth);

	int nMax = bHealth ? (int)pDest->GetMaxHitPoints() : (int)pDest->GetMaxEnergy();
	int nCur = bHealth ? (int)pDest->GetHitPoints() : (int)pDest->GetEnergy();
	int nCanTake = nMax - nCur;

	if(nCanTake <= 0)
	{
		HandleStopActivate();
		return;
	}

	if(nCanTake > nAmount)
		nCanTake = nAmount;
	if(nCanTake > *pnCurrent)
		nCanTake = *pnCurrent;

	if(nCanTake > 0)
	{
		if(!m_bInfinite)
		{
			*pnCurrent -= nCanTake;
		}

		if(bHealth)
			pDest->SetHitPoints((float)(nCur + nCanTake));
		else
			pDest->SetEnergy((float)(nCur + nCanTake));
	}

	if(*pnCurrent <= 0)
	{
		HandleStopActivate();
		Remove();
	}
}
