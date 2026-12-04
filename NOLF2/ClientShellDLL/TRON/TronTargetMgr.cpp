// ----------------------------------------------------------------------- //
//
// MODULE  : TronTargetMgr.cpp
//
// PURPOSE : Implementation of class to handle tracking whjat the player is aimed at.
//			 Derived from TargetMgr.cpp
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientRes.h"
#include "UtilitySubroutines.h"
#include "TronTargetMgr.h"
#include "TronPlayerMgr.h"
#include "GameClientShell.h"
#include "CharacterFX.h"
#include "BodyFX.h"
#include "PickupItemFX.h"
#include "PlayerMgr.h"
#include "VarTrack.h"
#include "ActivateObjectFX.h"
#include "ModelButeMgr.h"

extern VarTrack g_vtActivationDistance;
extern VarTrack g_vtTargetDistance;

static VarTrack s_vtActivationDistanceLong;

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::CTronTargetMgr
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronTargetMgr::CTronTargetMgr() : CTargetMgr()
{
	m_hQueriedTarget = LTNULL;
	m_hDownloadTarget = LTNULL;
	m_nDownloadProp = 0;
	m_bShowPSets = false;
	m_nTargetPSets = 0;
	m_bInnocentTarget = false;
	m_hInfoQueried = LTNULL;
	m_hInfoTarget = LTNULL;
	m_nInfoStringID = 0;
	m_hTalkQueried = LTNULL;
	m_hTalkTarget = LTNULL;
	m_fTalkQueryTime = 0.0f;
	m_nTalkIcon = 0;
	m_nTalkStringID = 0;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::~CTronTargetMgr
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CTronTargetMgr::~CTronTargetMgr()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::Update
//
//	PURPOSE:	See what the crosshair is pointed at this frame
//
// ----------------------------------------------------------------------- //
void CTronTargetMgr::Update()
{
	if (m_bFirstUpdate)
	{
		FirstUpdate();
		m_bFirstUpdate = false;
	}

	m_bShowPSets = false;
	m_nTargetPSets = 0;
	m_bInnocentTarget = false;

	static const bool s_bDebugPosition = getenv("LT_DEBUG_TARGET") != nullptr;
	static float s_fNextPositionTrace = 0.0f;
	if (s_bDebugPosition && g_pLTClient->GetTime() >= s_fNextPositionTrace)
	{
		s_fNextPositionTrace = g_pLTClient->GetTime() + 1.0f;
		LTVector vCamPos;
		LTRotation rCamRot;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vCamPos);
		g_pLTClient->GetObjectRotation(g_pPlayerMgr->GetCamera(), &rCamRot);
		LTVector vForward = rCamRot.Forward();
		g_pLTClient->CPrint("LTPOS pos=(%.0f %.0f %.0f) forward=(%.2f %.2f %.2f)", VEC_EXPAND(vCamPos), VEC_EXPAND(vForward));
		CSpecialFXList* pChars = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		for (int i = 0; pChars && i < pChars->GetSize(); ++i)
		{
			CCharacterFX* pChar = (CCharacterFX*)(*pChars)[i];
			if (!pChar || pChar->m_cs.bIsPlayer) continue;
			LTVector vCharPos;
			g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vCharPos);
			if ((vCharPos - vCamPos).Mag() < 1500.0f)
				g_pLTClient->CPrint("LTCHAR pos=(%.0f %.0f %.0f) dead=%d model=%s class=%d", VEC_EXPAND(vCharPos), (int)pChar->IsPlayerDead(), g_pModelButeMgr->GetModelName(pChar->GetModelId()), (int)pChar->m_cs.eCrosshairCharacterClass);
		}
	}

	if (m_hLockedTarget && m_hTarget == m_hLockedTarget)
	{

		// are we transferring energy?
		if (g_pTronPlayerMgr->IsTransferringEnergy())
		{
			// don't change anything.
			SetTargetStringID(IDS_TRANSFERRING_ENERGY);
			return;
		}

		//are we disabling a GadgetTarget?
		if (g_pPlayerMgr->IsDisabling())
		{
			SetGadgetTarget( true );
			return;
		}

		//are we searching something?
		if (g_pPlayerMgr->IsSearching())
		{
			m_bSearchTarget = true;
			SetTargetStringID(IDS_TARGET_SEARCHING);
			return;
		}
	}

	// The server answers the energy query of a target some frames later. Keep the last
	// answer for that target, or DoActivate never sees the energy that the target needs.
	HOBJECT hPrevTarget = m_hTarget;
	bool bPrevEnergyRequired = m_bEnergyRequired;
	int nPrevEnergyRequired = m_nEnergyRequired;

	//clear our targeting info
	m_hTarget = NULL;
	m_fTargetRange = 10000.0f;
	m_fActivationRange = g_vtActivationDistance.GetFloat();
	m_szString[0] = 0;
	m_szDebugString[0] = 0;
	m_nString = 0;

	m_ActivationData.Init();

	m_bEnergyRequired = false;
	m_nEnergyRequired = 0;

	m_bSearchTarget = false;
	m_bMoveTarget = false;
	m_bCanActivate = true;

	//see what we've looking at
	float fDistAway = 10000.0f;
	CheckForIntersect(fDistAway);
	if (!m_hTarget) //nothing to see here
	{
		UtilitySubroutines::UpdateProfiler(LTNULL, 0, 0.0f);
		m_hQueriedTarget = LTNULL;
		m_hDownloadTarget = LTNULL;
		m_hInfoQueried = LTNULL;
		m_hTalkQueried = LTNULL;
		return;
	}
	m_fTargetRange = fDistAway;


	//if its a body's hitbox, check the body instead
	CBodyFX* pBody = g_pGameClientShell->GetSFXMgr()->GetBodyFromHitBox(m_hTarget);
	if (pBody)
	{
		m_hTarget = pBody->GetServerObj();
		m_ActivationData.m_hTarget = m_hTarget;
		if (!m_hTarget) return;
	}

	// The ray hits the hitbox of a character. The user flags are on the character.
	CCharacterFX* pHitCharacter = g_pGameClientShell->GetSFXMgr()->GetCharacterFromHitBox(m_hTarget);
	if (pHitCharacter)
	{
		m_hTarget = pHitCharacter->GetServerObj();
		m_ActivationData.m_hTarget = m_hTarget;
		if (!m_hTarget) return;
	}


	uint32 dwUserFlags = 0;
    g_pCommonLT->GetObjectFlags(m_hTarget, OFT_User, dwUserFlags);
	UtilitySubroutines::UpdateProfiler(m_hTarget, dwUserFlags, fDistAway);

	if (!s_vtActivationDistanceLong.IsInitted())
		s_vtActivationDistanceLong.Init(g_pLTClient, "ActivationDistanceLong", LTNULL, 200.0f);
	if ((dwUserFlags & USRFLG_CAN_ACTIVATE) && (dwUserFlags & USRFLG_LONG_ACTIVATION))
		m_fActivationRange = s_vtActivationDistanceLong.GetFloat();

	static const bool s_bDebugTarget = getenv("LT_DEBUG_TARGET") != nullptr;
	static HOBJECT s_hLastTarget = LTNULL;
	static float s_fLastTargetDist = 0.0f;
	if (s_bDebugTarget && (m_hTarget != s_hLastTarget || fabsf(fDistAway - s_fLastTargetDist) > 20.0f))
	{
		s_hLastTarget = m_hTarget;
		s_fLastTargetDist = fDistAway;
		uint32 nType = 0;
		g_pCommonLT->GetObjectType(m_hTarget, &nType);
		g_pLTClient->CPrint("LTTARGET obj=%p type=%u user=0x%08x dist=%.1f activate=%.1f", (void*)m_hTarget, nType, dwUserFlags, fDistAway, m_fActivationRange);
	}

	// An InfoString box: its string is the whole prompt.
	if ((dwUserFlags & USRFLG_INFO_STRING) && !(dwUserFlags & (USRFLG_CHARACTER | USRFLG_CAN_ACTIVATE)))
	{
		if (fDistAway <= g_vtTargetDistance.GetFloat())
			SetInfoStringTarget();
		else
			SetTargetStringID(0);
		return;
	}

	// Retail: an object in range that can be activated and asks for permission sets shows them
	// in the ring around the reticle.
	const uint32 dwPSetFlags = USRFLG_PSET_1 | USRFLG_PSET_2 | USRFLG_PSET_3 | USRFLG_PSET_4 |
		USRFLG_PSET_5 | USRFLG_PSET_6 | USRFLG_PSET_7 | USRFLG_PSET_8;
	if (fDistAway <= m_fActivationRange && (dwUserFlags & USRFLG_CAN_ACTIVATE) &&
		(dwUserFlags & (dwPSetFlags | USRFLG_PSET_RING)))
	{
		m_bShowPSets = true;
		m_nTargetPSets = (uint8)((dwUserFlags & dwPSetFlags) >> 13);
	}

	// Retail Tron offers no action on a body: no carry and no search.
	// The body derezzes into a core dump, and the player searches the core dump.
	if (pBody)
	{
		SetTargetStringID(0);
		return;
	}

	// is this a gadget target
	// Tron has no gadgets. The Tron PSet user flags use the bits of the NOLF2 gadget flags,
	// so a gadget test here hid the prompt of a target that asks for PSets (the SecRezzer).


	//are we aiming at a person?
	if (dwUserFlags & USRFLG_CHARACTER)
	{
		CCharacterFX* const pFX = (CCharacterFX*)g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, m_hTarget);

		//display debug info if we have any 
		if( pFX && pFX->GetInfoString() && *pFX->GetInfoString() )
		{
			SAFE_STRCPY(m_szDebugString,pFX->GetInfoString());			
		}
		else
		{
			m_szDebugString[0] = '\0';
		}

		// Retail CSHELL.DLL 100ae2b0 marks a friend or a neutral before the talk prompt, and
		// shows no text for it: only the reticle changes.
		WEAPON const* pWeaponData = g_pWeaponMgr->GetWeapon(g_pPlayerStats->GetCurrentWeapon());
		if (pFX && pWeaponData && pWeaponData->bLooksDangerous && fDistAway <= g_vtTargetDistance.GetFloat())
			m_bInnocentTarget = (pFX->m_cs.eCrosshairCharacterClass != BAD);

		// is this a person we can talk to?
		if ((dwUserFlags & USRFLG_CAN_ACTIVATE) && fDistAway <= m_fActivationRange)
		{
			SetTalkIconTarget();
			return;
		}
	}
/*	Don't allow SEARCHING in Tron
	//is this a searchable object?
	if (dwUserFlags & USRFLG_CAN_SEARCH && (fDistAway <= m_fActivationRange))
	{
		m_bSearchTarget = true;
		m_ActivationData.m_nType = MID_ACTIVATE_SEARCH;
		SetTargetStringID(IDS_TARGET_SEARCH);
		return;

	}
*/
	//can we pick up or activate it?
	if (dwUserFlags & USRFLG_CAN_ACTIVATE && (fDistAway <= m_fActivationRange))
	{

		// Retail CRES has no "use" or "pick up" string (NOLF2 ids 948 and 949), so those targets show no text.
		CPickupItemFX* const pFX = (CPickupItemFX*)g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_PICKUPITEM_ID, m_hTarget);
		if (pFX)
			SetTargetStringID(0);
		else
		{
			if (dwUserFlags & USRFLG_REQUIRES_ENERGY)
			{
				// This object requires energy! Send a message off to find out how much it needs
				CAutoMessage cMsg;
				cMsg.Writeuint8(MID_OBJECT_MESSAGE);
				cMsg.WriteObject(m_hTarget);
				cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
				cMsg.Writeuint8(1);
				cMsg.Writeuint8(TARGET_PROP_ENERGY_REQUIRED);
				g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
				SetTargetStringID(IDS_TRANSFER_ENERGY);
				if (m_hTarget == hPrevTarget)
				{
					m_bEnergyRequired = bPrevEnergyRequired;
					m_nEnergyRequired = nPrevEnergyRequired;
				}
			}
			else if (!SetDownloadTarget() && !SetActivateTypeTarget())
			{
				SetTargetStringID(0);
			}
		}
		// A level string replaces the prompt of an activatable object, for example a binary bit.
		if (dwUserFlags & USRFLG_INFO_STRING)
			SetInfoStringTarget();
		return;
	}


	//we can't do anything with out target
	SetTargetStringID(0);
	return;

}



// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronTargetMgr::HandleTargetPropertiesMessage
//
//	PURPOSE:	Special handler that processes additional information
//				about an object under the crosshair
//
// ----------------------------------------------------------------------- //
void CTronTargetMgr::HandleTargetPropertiesMessage(ILTMessage_Read *pMsg)
{
	// discard props if the crosshair is not over anything anymore
	if (!m_hTarget)
		return;

	HOBJECT hObj = pMsg->ReadObject();

	if (!hObj)
		return;

	// see if this is still a legitimate target object.
	if (hObj != m_hTarget)
		return;

	// if it is, then see what useful information we can grab from it
	uint8 nProps = pMsg->Readuint8();

	// The server writes all the properties in one sub-message, with one size before them.
	pMsg->Readuint16();

	for (int i = 0; i < nProps; i++)
	{
		uint8 iProp = pMsg->Readuint8();

		switch(iProp)
		{
		case TARGET_PROP_ENERGY_REQUIRED:
			{
				m_bEnergyRequired = true;
				m_nEnergyRequired = pMsg->Readuint32();
				// Note that we don't need to queue an update to the crosshair because it
				// automatically updates every frame
				break;
			}

		case TARGET_PROP_TALK_ICON:
			{
				m_hTalkTarget = hObj;
				m_nTalkIcon = pMsg->Readuint8();
				m_nTalkStringID = m_nTalkIcon ? pMsg->Readuint32() : 0;
				break;
			}

		case TARGET_PROP_STRING_OVERRIDE:
			{
				m_hInfoTarget = hObj;
				m_nInfoStringID = pMsg->Readuint32();
				break;
			}

		case TARGET_PROP_PROFILE:
			{
				UtilitySubroutines::ReadProfile(hObj, pMsg);
				break;
			}

		case TARGET_PROP_DOWNLOAD_ENERGY:
		case TARGET_PROP_DOWNLOAD_HEALTH:
			{
				m_hDownloadTarget = hObj;
				m_nDownloadProp = iProp;
				pMsg->Readuint32();
				break;
			}

		default:
			{
				break;
			}
		}
	}
}
/*
Andy
let the playermgr lock the target when a transfer starts
let the crosshair know when a a transfer starts

	IDS_REQUIRES_ENERGY				"Requires %d energy"
	IDS_INSUFFICIENT_ENERGY			"You do not have enough energy to complete this transfer."
	IDS_TRANSFER_ENERGY_SUCCESS		"Energy transfer successful."

*/

// Shows the retail patch prompt: "Download Energy", or "Downloading Energy" while F is held.
// The first time the crosshair meets a target, asks the server whether the target is a patch.
bool CTronTargetMgr::SetDownloadTarget()
{
	// Forget the old target: the server can remove a patch, and its handle then goes stale.
	if (m_hTarget != m_hQueriedTarget)
	{
		m_hQueriedTarget = m_hTarget;
		m_hDownloadTarget = LTNULL;
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_OBJECT_MESSAGE);
		cMsg.WriteObject(m_hTarget);
		cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
		cMsg.Writeuint8(0);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	}

	if (!m_hDownloadTarget || m_hTarget != m_hDownloadTarget)
		return false;

	const bool bHeld = !!g_pLTClient->IsCommandOn(COMMAND_ID_ACTIVATE);
	if (m_nDownloadProp == TARGET_PROP_DOWNLOAD_HEALTH)
		SetTargetStringID(bHeld ? IDS_DOWNLOADING_HEALTH : IDS_DOWNLOAD_HEALTH);
	else
		SetTargetStringID(bHeld ? IDS_DOWNLOADING_ENERGY : IDS_DOWNLOAD_ENERGY);
	return true;
}

// Shows the level string of the target. Retail asks the server each frame; this asks once per target.
bool CTronTargetMgr::SetInfoStringTarget()
{
	if (m_hTarget != m_hInfoQueried)
	{
		m_hInfoQueried = m_hTarget;
		m_hInfoTarget = LTNULL;
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_OBJECT_MESSAGE);
		cMsg.WriteObject(m_hTarget);
		cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
		cMsg.Writeuint8(1);
		cMsg.Writeuint8(TARGET_PROP_STRING_OVERRIDE);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	}

	if (m_hInfoTarget != m_hTarget || !m_nInfoStringID)
		return false;

	SetTargetStringID((uint16)m_nInfoStringID);
	return true;
}

// Shows the retail prompt of a talkable AI: "Ask: ", "Say: " or "Listen", then the string of its talk icon.
// Retail asks the server each frame; this asks when the target changes and four times a second.
void CTronTargetMgr::SetTalkIconTarget()
{
	const float fTime = g_pLTClient->GetTime();
	if (m_hTarget != m_hTalkQueried || fTime - m_fTalkQueryTime >= 0.25f)
	{
		if (m_hTarget != m_hTalkQueried)
			m_hTalkTarget = LTNULL;
		m_hTalkQueried = m_hTarget;
		m_fTalkQueryTime = fTime;
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_OBJECT_MESSAGE);
		cMsg.WriteObject(m_hTarget);
		cMsg.Writeuint32(MID_QUERY_TARGET_PROPERTIES);
		cMsg.Writeuint8(1);
		cMsg.Writeuint8(TARGET_PROP_TALK_ICON);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	}

	m_nString = 0;
	m_szString[0] = '\0';
	if (m_hTalkTarget != m_hTarget)
		return;

	static const uint16 s_aPrefixIds[] = { IDS_TALKICON_ASK, IDS_TALKICON_SAY, IDS_TALKICON_LISTEN };
	if (m_nTalkIcon < 1 || m_nTalkIcon > 3)
		return;

	LoadString(s_aPrefixIds[m_nTalkIcon - 1], m_szString, sizeof(m_szString));
	if (m_nTalkStringID)
	{
		const size_t nLen = strlen(m_szString);
		LoadString((uint16)m_nTalkStringID, m_szString + nLen, sizeof(m_szString) - nLen);
	}
}

// Shows the string of the retail activate type of the target (ActivateTypes.txt), as CTargetMgr does.
// Returns false if the target has no activate type with a string for its state.
bool CTronTargetMgr::SetActivateTypeTarget()
{
	CActivateObjectHandler::ActivateObjList::const_iterator iter = CActivateObjectHandler::GetActivateObjectList().begin();
	for (; iter != CActivateObjectHandler::GetActivateObjectList().end(); ++iter)
	{
		CActivateObjectHandler *pActivateObj = *iter;
		if (pActivateObj->GetHOBJECT() != m_hTarget)
			continue;

		ACTIVATETYPE *pType = g_pActivateTypeMgr->GetActivateType(pActivateObj->m_nId);
		if (!pType)
			return false;

		// Retail objects send the state eMaxStates for "no text yet", for example a binary bit without power.
		if (pActivateObj->m_eState >= ACTIVATETYPE::eMaxStates)
			return false;

		uint32 dwStringID = pType->dwStateID[pActivateObj->m_eState];
		if (dwStringID == (uint32)-1)
			return false;

		m_bCanActivate = !pActivateObj->m_bDisabled;
		SetTargetStringID((uint16)dwStringID);
		return true;
	}
	return false;
}
