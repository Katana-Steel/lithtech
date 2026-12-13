// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenMulti.cpp
//
// PURPOSE : Interface screen for hosting and joining multi player games
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenMulti.h"
#include "BaseScreenJoin.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "GameClientShell.h"
#include "ClientSaveLoadMgr.h"
#include "RetailStrings.h"

namespace
{
	// Retail CRES string IDs of the multiplayer menu.
	enum
	{
		kStrTitle = 23,
		kStrPlayerSetup = 224,
		kStrJoinInternet = 225,
		kStrHost = 226,
		kStrHelpPlayerSetup = 227,
		kStrHelpJoinInternet = 228,
		kStrHelpHost = 229,
		kStrJoinLAN = 599,
		kStrHelpJoinLAN = 606,
	};

	std::string RetailText(int nId)
	{
		char szText[256];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("ScreenMulti: retail string %d is missing.", nId);
			return std::string();
		}
		return szText;
	}
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenMulti::CScreenMulti()
{
}

CScreenMulti::~CScreenMulti()
{

}

// Build the screen
LTBOOL CScreenMulti::Build()
{

	CreateTitle(RetailText(kStrTitle).c_str());

	// Retail order: Player setup, Join Internet game, Join LAN game, Host.
	AddTextItem(RetailText(kStrPlayerSetup).c_str(), CMD_PLAYER, kStrHelpPlayerSetup);
	AddTextItem(RetailText(kStrJoinInternet).c_str(), CMD_JOIN, kStrHelpJoinInternet);
	AddTextItem(RetailText(kStrJoinLAN).c_str(), CMD_JOIN_LAN, kStrHelpJoinLAN);
	AddTextItem(RetailText(kStrHost).c_str(), CMD_HOST, kStrHelpHost);

 	// Make sure to call the base class
	return CBaseScreen::Build();
}

uint32 CScreenMulti::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwCommand)
	{
	case CMD_PLAYER:
		{
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_PLAYER);
			break;
		}
	case CMD_JOIN:
	case CMD_JOIN_LAN:
		{
			// Retail opens one server list screen with an Internet or LAN flag.
			CBaseScreenJoin::SetInternet(dwCommand == CMD_JOIN);
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_JOIN_SERVER_LIST);
			break;
		}
	case CMD_HOST:
		{
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_HOST_CONNECTION);
			break;
		}
	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}
	return 1;
};


void CScreenMulti::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	bool bRetailHelp = (dwHelpId == kStrHelpPlayerSetup || dwHelpId == kStrHelpJoinInternet ||
		dwHelpId == kStrHelpJoinLAN || dwHelpId == kStrHelpHost);
	if (bRetailHelp && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

// Change in focus
void    CScreenMulti::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		// Switch save/load to use mp folders.  If we go back to the
		// mainscreen, it will switch back to sp folders.
		g_pClientSaveLoadMgr->SetUseMultiplayerFolders( true );

        UpdateData(LTFALSE);
	}
	else
	{
		UpdateData();
	}
	CBaseScreen::OnFocus(bFocus);
}

