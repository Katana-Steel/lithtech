// ----------------------------------------------------------------------- //
//
// MODULE  : TronInterfaceMgr.cpp
//
// PURPOSE : Manage all interface related functionality
//
// CREATED : 4/6/99
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "MsgIDs.h"
#include "TronInterfaceMgr.h"
#include "TronPlayerMgr.h"
#include "ClientWeaponMgr.h"
#include "TronTargetMgr.h"
#include "GameClientShell.h"
#include "TronMissionButeMgr.h"
#include "MissionMgr.h"
#include "ClientSoundMgr.h"
#include "ScreenSubroutines.h"
#include "HUDAnnouncementMsgQueue.h"
#include "ScreenMgr.h"

namespace
{
	// Retail CRES 3235: "You have entered a new system with different memory requirements..."
	const uint32 kManageSubsHelpId = 3235;
	const uint8 kManageSubsPopupId = 59;
	// Retail CRES 3822: "%1!d! build points added to version number"
	const int kAnnounceBuildPointsId = 3822;
	// Retail CRES 2557: "Final Version Number: v%1!d!.%2!d!.%3!d!"
	const int kAnnounceFinalVersionId = 2557;

	SubVersion ParseSubVersion(const char* pszState)
	{
		if (!stricmp(pszState, "beta"))
			return VERSION_BETA;
		if (!stricmp(pszState, "gold"))
			return VERSION_GOLD;
		return VERSION_ALPHA;
	}

	CScreenSubroutines* GetSubroutineScreen()
	{
		return (CScreenSubroutines*)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_SUBROUTINES);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::CTronInterfaceMgr
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronInterfaceMgr::CTronInterfaceMgr() : CInterfaceMgr()
{
	m_hOptimizer = LTNULL;
	m_bOptimizerUsed = false;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::~CTronInterfaceMgr
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CTronInterfaceMgr::~CTronInterfaceMgr()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::Init
//
//	PURPOSE:	One-time initialization
//
// ----------------------------------------------------------------------- //

LTBOOL CTronInterfaceMgr::Init()
{
	m_SubroutineMgr.Init("attributes\\subroutines.txt");
	m_bDisplayProgress = false;
	m_IOCamera.Init();

	return CInterfaceMgr::Init();
}

void CTronInterfaceMgr::Term()
{
	m_IOCamera.Term();
	CInterfaceMgr::Term();
}
// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::OnExitWorld()
//
//	PURPOSE:	Handle exiting a world
//
// ----------------------------------------------------------------------- //

void CTronInterfaceMgr::OnExitWorld()
{
	m_hOptimizer = LTNULL;
	m_bOptimizerUsed = false;
	m_IOCamera.OnExitWorld();
	g_pMissionText->Clear();
	g_pChatInput->OnExitWorld();
	g_pSubtitles->Clear();

	m_bDisplayProgress = false;

	if (m_DuplicateDlg.IsOpen())
	{
		g_pLTClient->CPrint("CTronInterfaceMgr: the world ends with the duplicate dialog open. The player keeps the owned copy of %s.", m_DuplicateSub.sName.c_str());
		CloseDuplicateDialog();
	}

	if (!m_aPendingEmails.empty())
	{
		g_pLTClient->CPrint("CTronInterfaceMgr: the world ends before %d new emails show. They stay in the Emails menu.", (int)m_aPendingEmails.size());
		m_aPendingEmails.clear();
	}

	// Now handle the base class
	CInterfaceMgr::OnExitWorld();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::OnCommandOn()
//
//	PURPOSE:	Handle command on
//
// ----------------------------------------------------------------------- //
LTBOOL CTronInterfaceMgr::OnCommandOn(int command)
{
    if (g_pChatInput->IsVisible()) return LTTRUE;
	if (IsDuplicateDialogOpen()) return LTTRUE;

	// Take appropriate action

	switch (command)
	{
		case COMMAND_ID_MESSAGE :
		case COMMAND_ID_TEAM_MESSAGE :
		{
			if (!IsTeamGameType() && (command == COMMAND_ID_TEAM_MESSAGE))
				break;

			if (m_eGameState == GS_PLAYING && !g_pPlayerMgr->IsSpectatorMode())
			{
				if (m_AmmoChooser.IsOpen())
				{
					m_AmmoChooser.Close();
				}
				if (m_WeaponChooser.IsOpen())
				{
					m_WeaponChooser.Close();
				}

                g_pChatInput->Show(true, (command == COMMAND_ID_TEAM_MESSAGE));
                
			}

            return LTTRUE;
		}
		break;

		case COMMAND_ID_SUBROUTINE_MENU :
		{
			if (m_eGameState == GS_PLAYING)
			{
				SwitchToScreen(SCREEN_ID_SUBROUTINES);
				g_pSubroutineMgr->PopulateSubroutineScreen();
				// Retail 1009cd2b: the screen clears the new subroutine and new level pings.
				m_HUD.GetPings()->RemovePing("subroutines");
				m_HUD.GetPings()->RemovePing("ratings");
			}
		}
		break;

		case COMMAND_ID_TOGGLE_PROGRESS :
		{
			if (m_eGameState == GS_PLAYING)
			{
				m_bDisplayProgress = m_bDisplayProgress ? false : true;
				// Retail 1003349b: the objectives display clears the new objective ping.
				if (m_bDisplayProgress)
					m_HUD.GetPings()->RemovePing("objectives");
			}
		}
		break;

		default :
		{
			return CInterfaceMgr::OnCommandOn(command);
		}
		break;
	}
    return LTFALSE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::UpdatePlayerStats()
//
//	PURPOSE:	Handle server messages that affect tron-specific player stats
//
// ----------------------------------------------------------------------- //
void CTronInterfaceMgr::UpdatePlayerStats(uint8 nThing, uint8 nType1, uint8 nType2, LTFLOAT fAmount)
{
	switch (nThing)
	{
		case IC_REGION_CHANGE :
		{
			m_stats.SetRequiredPermissions(nType1);
		}
		break;

		case IC_PSETS_ID : // Permissions from the server
		{
			// CTronPlayerObj::UpdateInterface writes the permission sets in the amount.
			m_stats.SetPermissions((uint8)fAmount);
		}
		break;

		case IC_PERFORMANCE_RATING_ID :
		{
			m_stats.SetPerformanceRating((PerformanceRating)nType1,nType2);
		}
		break;

		case IC_BUILD_POINTS_ID : // When the build points change
		{
			uint16 iPoints = (uint16)fAmount;
			m_stats.SetJetVersion(iPoints);
		}
		break;

		default :
		{
			CInterfaceMgr::UpdatePlayerStats(nThing, nType1, nType2, fAmount);
		}
		break;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::OnMessage
//
//	PURPOSE:	Message from the server
//
// ----------------------------------------------------------------------- //
LTBOOL CTronInterfaceMgr::OnMessage(uint8 messageID, ILTMessage_Read *pMsg)
{
	switch(messageID)
	{
		case MID_SUBROUTINE_OBTAINED:
		{
  			char pName[64];
  			char pState[64];
  			char pCondition[64];
  
  			pMsg->ReadString(pName,64);
			pMsg->ReadString(pState,64);
  			pMsg->ReadString(pCondition,64);

			// Retail 1009e820: an installed Gold Virus_scan disinfects the subroutine during the download.
			if (!stricmp(pCondition, "infected"))
			{
				const PlayerSubroutine* pScan = m_SubroutineMgr.FindInstalledSubroutine("virus_scan");
				if (pScan && pScan->eVersion == VERSION_GOLD)
				{
					g_pLTClient->CPrint("The Gold Virus_scan disinfects the downloaded subroutine %s.", pName);
					SAFE_STRCPY(pCondition, "normal");
				}
			}

			// Retail 1009e820 queues the subroutine. UpdatePlayingState gives it.
			PendingSubroutine sub = { pName, pState, pCondition };
			m_aPendingSubs.push_back(sub);
            return LTTRUE;
		}

		case MID_ADDITIVE_OBTAINED:
		{
			char buf[1024];
			pMsg->ReadString(buf,1024);
			m_stats.GivePlayerAdditive(buf);
			return LTTRUE;
		}

		case MID_PROCEDURAL_OBTAINED:
		{
			char buf[1024];
			pMsg->ReadString(buf,1024);
			m_SubroutineMgr.GivePlayerProcedural(buf);
			return LTTRUE;
		}

		case MID_PRIMITIVE_OBTAINED:
		{
			char buf[1024];
			pMsg->ReadString(buf,1024);
			m_SubroutineMgr.GivePlayerPrimitive(buf);
			return LTTRUE;
		}

		// Retail 1009d2f0 (message 176).
		case MID_PING:
		{
			char szName[128];
			pMsg->ReadString(szName, sizeof(szName));
			bool bOn = pMsg->Readuint8() != 0;
			if (bOn)
				m_HUD.GetPings()->AddPing(szName);
			else
				m_HUD.GetPings()->RemovePing(szName);
			return LTTRUE;
		}

		case MID_NOTE_OBTAINED:
		{
			char szName[128];
			pMsg->ReadString(szName, sizeof(szName));
			OnNoteObtained(szName);
			return LTTRUE;
		}

		// Retail 1009d50e: in play, the subroutines screen opens with the help 3235 in PopupItem59.
		// Retail 1009d660.
		case MID_ANNOUNCEMENT:
		{
			uint32 nStringId = pMsg->Readuint32();
			uint32 nBuildPoints = pMsg->Readuint32();
			g_pClientSoundMgr->PlaySoundLocal("msgfadeout", SOUNDPRIORITY_MISC_MEDIUM);
			if (nStringId)
				g_pAnnouncementMsgs->AddMessage(LoadTempString(nStringId));
			if (nBuildPoints)
				g_pAnnouncementMsgs->AddMessage(FormatTempString(kAnnounceBuildPointsId, nBuildPoints));
			return LTTRUE;
		}

		// Retail 1009d6f4.
		case MID_ANNOUNCEMENT_FINAL_VERSION:
		{
			uint16 nVersion = 0;
			m_stats.GetJetVersion(nVersion);
			g_pAnnouncementMsgs->AddMessage(FormatTempString(kAnnounceFinalVersionId,
				nVersion / 100, (nVersion % 100) / 10, nVersion % 10));
			return LTTRUE;
		}

		case MID_MANAGE_SUBS:
		{
			if (m_eGameState != GS_PLAYING)
			{
				g_pLTClient->CPrint("MANAGESUBS outside of play is ignored, as retail.");
				return LTTRUE;
			}
			GetSubroutineScreen()->SetPendingHelp(kManageSubsHelpId, kManageSubsPopupId, "");
			SwitchToScreen(SCREEN_ID_SUBROUTINES);
			g_pSubroutineMgr->PopulateSubroutineScreen();
			return LTTRUE;
		}

		// Retail sends SETSUBHELP as a note acquire without the help ping (100aa150) and as the
		// next help of the subroutines screen (1009d4ab).
		case MID_SET_SUB_HELP:
		{
			char szName[128];
			pMsg->ReadString(szName, sizeof(szName));
			OnNoteObtained(szName, false);
			const CTronNoteList::Note* pNote = m_stats.GetNoteList()->FindNote(szName);
			if (pNote)
				GetSubroutineScreen()->SetPendingHelp((uint32)pNote->nTextId, (uint8)pNote->nType, pNote->sImage.c_str());
			else
				g_pLTClient->CPrint("SETSUBHELP: the client has no note %s.", szName);
			return LTTRUE;
		}

		case MID_QUERY_TARGET_PROPERTIES:
		{
			g_pTronPlayerMgr->GetTronTargetMgr()->HandleTargetPropertiesMessage(pMsg);
			return LTTRUE;
		}

		case MID_OPTIMIZER:
		{
			OpenOptimizer(pMsg->ReadObject());
			return LTTRUE;
		}

		case MID_IOCAM:
		{
			m_IOCamera.HandleMessage(pMsg);
			return LTTRUE;
		}

		case MID_WEAPON_LOCK:
		{
			g_pPlayerMgr->GetClientWeaponMgr()->SetWeaponsLocked(pMsg->Readuint8() != 0);
			return LTTRUE;
		}

		default:
		{
			// Call the base class
			return CInterfaceMgr::OnMessage(messageID,pMsg);
		}
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::OnEnterWorld()
//
//	PURPOSE:	Handle entering new world
//
// ----------------------------------------------------------------------- //

void CTronInterfaceMgr::OnEnterWorld(LTBOOL bRestoringGame)
{
	// Call down to the base class first
	CInterfaceMgr::OnEnterWorld(bRestoringGame);

	m_bDisplayProgress = false;
	m_HUD.QueueUpdate(kHUDBuildNoteCount);

	// Now do our TRON specific stuff such as...
	// Telling the subroutine manager about the state
	// of system memory.
	TRONMISSION* pMission = (TRONMISSION*)g_pMissionButeMgr->GetMission(g_pMissionMgr->GetCurrentMission());
	char *szMem;
	
	if(pMission)
	{
		szMem = pMission->szSystemMemory;
	}
	else
	{
		szMem = NULL;
	}

	g_pSubroutineMgr->OnEnterWorld(szMem, g_pMissionMgr->IsNewMission());
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronInterfaceMgr::UpdatePlayingState()
//
//	PURPOSE:	Update playing state
//
// ----------------------------------------------------------------------- //

void CTronInterfaceMgr::UpdatePlayingState()
{
	// The player closed the subroutines screen of an optimizer.
	if (m_hOptimizer)
		SendOptimizerReply();
	g_pSubroutineMgr->Update();
	// Retail 1009de5e: one queued subroutine for each frame, the last one first.
	if (!m_aPendingSubs.empty() && !IsDuplicateDialogOpen())
	{
		PendingSubroutine sub = m_aPendingSubs.back();
		m_aPendingSubs.pop_back();
		OnSubroutineObtained(sub);
	}
	CInterfaceMgr::UpdatePlayingState();
	ShowNextEmail();
}

// As retail: the optimizer opens the subroutines screen, only in play.
void CTronInterfaceMgr::OpenOptimizer(HOBJECT hOptimizer)
{
	if (!hOptimizer)
		return;
	if (m_eGameState != GS_PLAYING)
	{
		// Retail does not answer here either; the server keeps the optimizer paused.
		g_pLTClient->CPrint("CTronInterfaceMgr: an optimizer opened outside of play, ignored.");
		return;
	}

	m_hOptimizer = hOptimizer;
	m_bOptimizerUsed = false;
	SwitchToScreen(SCREEN_ID_SUBROUTINES);
	g_pSubroutineMgr->PopulateSubroutineScreen();
}

void CTronInterfaceMgr::SendOptimizerReply()
{
	if (!m_bOptimizerUsed)
		g_pLTClient->CPrint("CTronInterfaceMgr: the subroutines screen closed, no subroutine was optimized.");

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_OBJECT_MESSAGE);
	cMsg.WriteObject(m_hOptimizer);
	cMsg.Writeuint32(MID_OPTIMIZE);
	cMsg.Writebool(m_bOptimizerUsed);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	m_hOptimizer = LTNULL;
	m_bOptimizerUsed = false;
}


// Retail 1009e960.
void CTronInterfaceMgr::OnSubroutineObtained(PendingSubroutine &sub)
{
	char* pName = &sub.sName[0];
	char* pState = &sub.sState[0];
	char* pCondition = &sub.sCondition[0];

	const PlayerSubroutine* pOwned = LTNULL;
	for (const PlayerSubroutine* pSub : m_SubroutineMgr.GetPlayerSubroutines())
	{
		if (pSub->pTronSubroutine && pSub->eState != SUBSTATE_FOREIGN && !stricmp(pSub->pTronSubroutine->szName, pName))
		{
			pOwned = pSub;
			break;
		}
	}

	SubVersion eVersion = ParseSubVersion(pState);
	const bool bForeign = !stricmp(pCondition, "foreign") || !stricmp(pCondition, "noncompatible");
	const bool bInfected = !stricmp(pCondition, "infected");

	if (!pOwned || bForeign || (eVersion > pOwned->eVersion && !bInfected))
	{
		m_SubroutineMgr.GivePlayerSubroutine(pName, pState, pCondition);
		return;
	}

	OpenDuplicateDialog(pOwned, sub);
}

void CTronInterfaceMgr::OnNoteObtained(const char* pszName, bool bHelpPing)
{
	// Retail plays the build note sound also for a build note that the player has.
	CTronNoteList::Note const* pNote = m_stats.GetNoteList()->FindNote(pszName);
	if (pNote && pNote->nType == CTronNoteList::kTypeBuildNote)
		g_pClientSoundMgr->PlayInterfaceSound("snd\\event\\buildnote_pu.WAV");

	bool bNew = false;
	pNote = m_stats.GetNoteList()->Add(pszName, (uint8)g_pMissionMgr->GetCurrentMission(), (uint8)g_pMissionMgr->GetCurrentLevel(), &bNew);
	if (pNote && bNew && pNote->nType == CTronNoteList::kTypeBuildNote)
		m_HUD.QueueUpdate(kHUDBuildNoteCount);
	if (pNote && bNew && pNote->nType == CTronNoteList::kTypeEmail)
		m_aPendingEmails.push_back(*pNote);
	// Retail 100aa150 pings "helpfile" for each new help file.
	if (pNote && bNew && bHelpPing && pNote->nType >= CTronNoteList::kTypeFirstHelp)
		m_HUD.GetPings()->AddPing("helpfile");
}

void CTronInterfaceMgr::ShowNextEmail()
{
	if (m_aPendingEmails.empty() || IsPopupVisible())
		return;

	CTronNoteList::Note note = m_aPendingEmails.back();
	m_aPendingEmails.pop_back();
	ShowPopup((uint32)note.nTextId, (uint8)note.nType, note.sImage.c_str(), true);
}

bool CTronInterfaceMgr::IsDuplicateDialogOpen() const
{
	return m_DuplicateDlg.IsOpen();
}

// Retail 1009ea6b: the game pauses and the cursor shows until the player keeps one copy.
void CTronInterfaceMgr::OpenDuplicateDialog(const PlayerSubroutine* pOwned, const PendingSubroutine &sub)
{
	m_DuplicateSub = sub;
	m_DuplicateDlg.Open(pOwned, ParseSubVersion(sub.sState.c_str()), !stricmp(sub.sCondition.c_str(), "infected"));
	if (!m_DuplicateDlg.IsOpen())
		return;
	g_pGameClientShell->PauseGame(true, false);
	UseCursor(LTTRUE, LTFALSE);
}

void CTronInterfaceMgr::CloseDuplicateDialog()
{
	m_DuplicateDlg.Close();
	g_pGameClientShell->PauseGame(false, false);
	UpdateCursorState();
	g_pLTClient->ClearInput();
}

// Retail 1009ec70.
void CTronInterfaceMgr::OnGameDialogMouse(int x, int y, bool bClick)
{
	if (!bClick)
	{
		m_DuplicateDlg.OnMouseMove(x, y);
		return;
	}
	CDuplicateSubDialog::Choice eChoice = m_DuplicateDlg.OnClick(x, y);
	if (eChoice == CDuplicateSubDialog::kNoChoice)
		return;

	g_pLTClient->CPrint("CTronInterfaceMgr: the player keeps the %s copy of %s.", eChoice == CDuplicateSubDialog::kKeepNew ? "new" : "owned",
		m_DuplicateSub.sName.c_str());
	CloseDuplicateDialog();
	if (eChoice == CDuplicateSubDialog::kKeepNew)
		m_SubroutineMgr.GivePlayerSubroutine(&m_DuplicateSub.sName[0], &m_DuplicateSub.sState[0], &m_DuplicateSub.sCondition[0]);
}

// Retail 1009c9c0: the dialog takes each key.
LTBOOL CTronInterfaceMgr::OnKeyDown(int key, int rep)
{
	if (IsDuplicateDialogOpen())
		return LTTRUE;
	return CInterfaceMgr::OnKeyDown(key, rep);
}
