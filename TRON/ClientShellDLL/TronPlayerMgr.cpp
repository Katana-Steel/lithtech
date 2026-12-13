// ----------------------------------------------------------------------- //
//
// MODULE  : PlayerMgr.cpp
//
// PURPOSE : Implementation of class to handle managment of missions and worlds.
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronPlayerMgr.h"
#include "ClientWeaponMgr.h"
#include "TRONPlayerStats.h" // needed for energy transfer data
#include "HUDMgr.h"
#include "SubroutineMgr.h"
#include "RatingMgr.h"
#include "ClientSoundMgr.h"
#include "HUDMessageQueue.h"
#include "ClientRes.h"
#include "LightCycleClientMgr.h"
#include "TestBot.h"
#include "VersionMgr.h"
#include "UtilitySubroutines.h"

CTronPlayerMgr* g_pTronPlayerMgr = NULL;

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::CTronPlayerMgr
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronPlayerMgr::CTronPlayerMgr() : CPlayerMgr()
{
	m_bTransferringEnergy = false;
	m_fEnergyTransferred = 0.0f;
	m_fEnergyRequired = 0.0f;
	m_hTransferReplyTo = LTNULL;
	m_hTransferSound = LTNULL;
	m_bCamFX = false;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::~CTronPlayerMgr
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CTronPlayerMgr::~CTronPlayerMgr()
{
	g_pTronPlayerMgr = NULL;
}


LTBOOL CTronPlayerMgr::Init()
{
	g_pTronPlayerMgr = this;

	m_bTransferringEnergy = false;

	return CPlayerMgr::Init();
}

void CTronPlayerMgr::Term()
{
	StopEnergyTransfer();
	g_pTronPlayerMgr = NULL;

	CPlayerMgr::Term();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::OnCommandOn()
//
//	PURPOSE:	Handle client commands
//
// ----------------------------------------------------------------------- //

LTBOOL CTronPlayerMgr::OnCommandOn(int command)
{
	if ((command == COMMAND_ID_ZOOM_IN || command == COMMAND_ID_ZOOM_OUT) && HandleTriangulateZoom(command))
		return LTTRUE;

	return CPlayerMgr::OnCommandOn(command);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::OnCommandOff()
//
//	PURPOSE:	Handle command off notification
//
// ----------------------------------------------------------------------- //

LTBOOL CTronPlayerMgr::OnCommandOff(int command)
{
	
	switch (command)
	{
		case COMMAND_ID_ACTIVATE :
		{
            if (m_bTransferringEnergy)
			{
				// The player released F before the end: the transfer stops and takes no energy.
				HOBJECT hReplyTo = m_hTransferReplyTo;
				StopEnergyTransfer();
				g_pClientSoundMgr->PlaySoundLocal("get_done");
				SendEnergyTransferResult(hReplyTo, MID_STOP_ENERGY_TRANSFER);
				return LTTRUE;
			}

			// A patch downloads while F is held.
			HOBJECT hPatch = GetTronTargetMgr()->GetDownloadTarget();
			if (hPatch && hPatch == m_pTargetMgr->GetTargetObject())
			{
				CAutoMessage cMsg;
				cMsg.Writeuint8(MID_OBJECT_MESSAGE);
				cMsg.WriteObject(hPatch);
				cMsg.Writeuint32(MID_STOP_ENERGY_TRANSFER);
				g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
			}
		}
		break;

        default : 
			break;
	}

	return CPlayerMgr::OnCommandOff(command);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::OnMessage()
//
//	PURPOSE:	Handle client messages specific to TRON
//
// ----------------------------------------------------------------------- //

LTBOOL CTronPlayerMgr::OnMessage(uint8 messageID, ILTMessage_Read *pMsg)
{
	switch(messageID)
	{
		case MID_START_ENERGY_TRANSFER:		HandleMsgStartEnergyTransfer	(pMsg);			break;
		case MID_LIGHT_CYCLE_INFO:			CLightCycleClientMgr::Instance().OnMessage(pMsg);	break;
		case MID_CONSOLEVAR_RAMP:			m_ConsoleVarRamps.HandleMsg		(pMsg);			break;
		case MID_CAMFX:						m_bCamFX = (pMsg->Readuint8() != 0);			break;
		case MID_HIT_BY_CORRUPTION:			g_pSubroutineMgr->HitByCorruption();			break;
		case MID_TESTBOT:					CTestBot::Instance().OnMessage(pMsg);			break;
		default:							return CPlayerMgr::OnMessage(messageID, pMsg);	break;
	}
	
	return LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::Pause()
//
//	PURPOSE:	Note the pausing and unpausing of the game.
//
// ----------------------------------------------------------------------- //

void CTronPlayerMgr::Save(ILTMessage_Write *pMsg, SaveDataState eSaveDataState)
{
	CPlayerMgr::Save(pMsg, eSaveDataState);
	m_ConsoleVarRamps.Save(pMsg, eSaveDataState);
	// Retail 0x100a72b0.
	pMsg->Writebool(m_pClientWeaponMgr->AreWeaponsLocked());
}

void CTronPlayerMgr::Load(ILTMessage_Read *pMsg, SaveDataState eLoadDataState)
{
	CPlayerMgr::Load(pMsg, eLoadDataState);
	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronConsoleVarRamps)
		m_ConsoleVarRamps.Load(pMsg);
	else
		m_ConsoleVarRamps.Clear();

	// Retail 0x100a7310.
	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronWeaponLock)
	{
		const bool bLocked = pMsg->Readbool();
		m_pClientWeaponMgr->SetWeaponsLocked(bLocked);
		if (bLocked)
			g_pLTClient->CPrint("CTronPlayerMgr::Load: the weapons are locked.");
	}
	else
	{
		g_pLTClient->CPrint("CTronPlayerMgr::Load: the save is older than save version %d and has no weapon lock. The weapons are not locked.",
			(int)CVersionMgr::kSaveVersion__TronWeaponLock);
	}
}

void CTronPlayerMgr::Pause(LTBOOL bPause)
{
	m_bPause = bPause;
	if (!m_bPause)
	{
		m_fLastUpdateTime = g_pLTClient->GetTime();
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::Update()
//
//	PURPOSE:	Handle client updates
//
// ----------------------------------------------------------------------- //

// Retail CRES string: "You do not have the required permissions."
#define IDS_REQUIRED_PERMISSIONS	3430
// Retail CRES string: "You do not have enough energy to complete this transfer."
#define IDS_INSUFFICIENT_ENERGY		3803

// As retail, the player hears of missing permission sets here. The activation still goes to the
// server, which refuses it and runs the InvalidPSetCommand of the object.
void CTronPlayerMgr::DoActivate()
{
	CTronTargetMgr* pTargetMgr = GetTronTargetMgr();
	static const bool s_bDebugTarget = getenv("LT_DEBUG_TARGET") != nullptr;
	if (s_bDebugTarget && pTargetMgr)
	{
		CActivationData data = pTargetMgr->GetActivationData();
		g_pLTClient->CPrint("LTACTIVATE target=%p type=%u dist=%.1f inrange=%d", (void*)data.m_hTarget,
			(unsigned)data.m_nType, pTargetMgr->GetTargetRange(), (int)pTargetMgr->IsTargetInRange());
	}
	if (pTargetMgr && pTargetMgr->IsShowingPSets())
	{
		uint8 nHave = 0, nRequired = 0;
		g_pTronPlayerStats->GetPermissions(nHave, nRequired);
		if (pTargetMgr->GetTargetPSets() & ~nHave)
			g_pPickupMsgs->AddMessage(IDS_REQUIRED_PERMISSIONS, "");
	}

	// As retail, a target that needs more energy than the player has gets no activation.
	if (pTargetMgr && pTargetMgr->IsEnergyRequired())
	{
		float fAvailable = (float)g_pTronPlayerStats->GetEnergy() - m_fEnergyTransferred;
		if (fAvailable < (float)pTargetMgr->GetEnergyRequired())
		{
			g_pPickupMsgs->AddMessage(IDS_INSUFFICIENT_ENERGY, "");
			g_pClientSoundMgr->PlaySoundLocal("insufficient_energy");
			return;
		}
	}

	CPlayerMgr::DoActivate();
}

void CTronPlayerMgr::Update()
{
	CPlayerMgr::Update();

	if (m_bPause)	// if paused, that's all we do.
		return;

	CLightCycleClientMgr::Instance().Update();
	m_ConsoleVarRamps.Update();
	UtilitySubroutines::Update();

	if (m_bTransferringEnergy)
	{
		float fNow = g_pLTClient->GetTime();
		float fDeltaTime = fNow - m_fLastUpdateTime;
		m_fLastUpdateTime = fNow;

		// Retail rate: 5 to 20 energy per second by the transfer rating, 50 at a surge.
		float fEnergyPerSecond = InterpolateRating<float>(Rating_TransferRate, 5.0f, 20.0f, 50.0f);

		m_fEnergyTransferred += fEnergyPerSecond * fDeltaTime;
		g_pHUDMgr->QueueUpdate(kHUDEnergyTrans);
		g_pHUDMgr->QueueUpdate(kHUDEnergy);
		if (m_fEnergyTransferred > m_fEnergyRequired)
		{
			// The server takes the energy from the player when it gets the complete message.
			HOBJECT hReplyTo = m_hTransferReplyTo;
			StopEnergyTransfer();
			SendEnergyTransferResult(hReplyTo, MID_ENERGY_TRANSFER_COMPLETE);
		}
	}
}

void CTronPlayerMgr::InitTargetMgr()
{
	m_pTargetMgr = debug_new( CTronTargetMgr );				 
	ASSERT( 0 != m_pTargetMgr );
}

// Retail layout: uint8 type (0 = binary bit), the object that gets the result, the object to lock, uint32 energy.
void CTronPlayerMgr::HandleMsgStartEnergyTransfer(ILTMessage_Read * pMsg)
{
	uint8 nType = pMsg->Readuint8();
	HOBJECT hReplyTo = pMsg->ReadObject();
	HOBJECT hLockTarget = pMsg->ReadObject();
	int iEnergyRequired = (int)pMsg->Readuint32();
	if (!hReplyTo || !hLockTarget)
	{
		g_pLTClient->CPrint("CTronPlayerMgr: energy transfer start without its objects, ignored.");
		return;
	}
	if (nType != kEnergyTransfer_BinaryBit)
	{
		g_pLTClient->CPrint("CTronPlayerMgr: energy transfer type %d is not supported, ignored.", nType);
		SendEnergyTransferResult(hReplyTo, MID_STOP_ENERGY_TRANSFER);
		return;
	}

	if (iEnergyRequired > (int)g_pTronPlayerStats->GetEnergy())
	{
		SendEnergyTransferResult(hReplyTo, MID_STOP_ENERGY_TRANSFER);
		g_pPickupMsgs->AddMessage(LoadTempString(IDS_INSUFFICIENT_ENERGY), "");
		g_pClientSoundMgr->PlaySoundLocal("insufficient_energy");
		return;
	}

	StopEnergyTransfer();
	m_bTransferringEnergy = true;
	m_fEnergyTransferred = 0.0f;
	m_fEnergyRequired = (float)iEnergyRequired;
	m_hTransferReplyTo = hReplyTo;
	m_hTransferSound = g_pClientSoundMgr->PlaySoundLocal("bitpanel_dl", SOUNDPRIORITY_MISC_LOW, PLAYSOUND_GETHANDLE | PLAYSOUND_LOOP);

	// The target stays locked until the player releases the activate key.
	m_pTargetMgr->LockTarget(hLockTarget);

	m_fLastUpdateTime = g_pLTClient->GetTime();
}

void CTronPlayerMgr::StopEnergyTransfer()
{
	if (m_hTransferSound)
		g_pLTClient->SoundMgr()->KillSound(m_hTransferSound);
	m_hTransferSound = LTNULL;
	if (m_bTransferringEnergy && m_pTargetMgr)
		m_pTargetMgr->LockTarget(LTNULL);
	m_bTransferringEnergy = false;
	m_fEnergyTransferred = 0.0f;
	m_hTransferReplyTo = LTNULL;
}

void CTronPlayerMgr::SendEnergyTransferResult(HOBJECT hReplyTo, uint32 nResult)
{
	if (!hReplyTo)
		return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_OBJECT_MESSAGE);
	cMsg.WriteObject(hReplyTo);
	cMsg.Writeuint32(nResult);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

float CTronPlayerMgr::GetPercentEnergyTransferred()
{
	if (!m_bTransferringEnergy)
		return 0.0f;

	if (m_fEnergyRequired < 1.0f)
		return 0.0f;

	return (m_fEnergyTransferred / m_fEnergyRequired);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::GetJumpVelocity
//
//	PURPOSE:	Gets the player's jump velocity which is dependent
//				on certain subroutines
//
// ----------------------------------------------------------------------- //
float CTronPlayerMgr::GetJumpVelocity(float fJumpVel, float fSuperJumpVel)
{
	// Check for existence of the jump enhancing subroutine
	if(g_pSubroutineMgr->IsUtilitySubroutineActive("YAmp"))
	{
		float fDelta = fSuperJumpVel - fJumpVel;

		// Retail 100a66a0: a corrupt YAmp gives half the extra jump.
		const PlayerSubroutine *pYAmp = g_pSubroutineMgr->FindInstalledSubroutine("YAmp");
		if (pYAmp && pYAmp->eState == SUBSTATE_CORRUPT)
			fDelta *= 0.5f;

		switch(g_pSubroutineMgr->GetActiveSubroutineVersion("YAmp"))
		{
			case VERSION_ALPHA:
			{
				return(fJumpVel + (fDelta * 0.33f));
			}
			case VERSION_BETA:
			{
				return(fJumpVel + (fDelta * 0.66f));
			}
			case VERSION_GOLD:
			{
				return(fJumpVel + fDelta);
			}
			default:
				break;
		}
	}

	return fJumpVel;
}

void CTronPlayerMgr::OnEnterWorld()
{
	CPlayerMgr::OnEnterWorld();
	m_bCamFX = false;
	// Retail 0x100a4411. The client data loads after this, so a saved lock comes back.
	m_pClientWeaponMgr->SetWeaponsLocked(false);
	CLightCycleClientMgr::Instance().OnEnterWorld();
	UtilitySubroutines::MarkDirty();
	CTestBot::Instance().OnEnterWorld();
}

void CTronPlayerMgr::OnExitWorld()
{
	CLightCycleClientMgr::Instance().OnExitWorld();
	CPlayerMgr::OnExitWorld();
}
