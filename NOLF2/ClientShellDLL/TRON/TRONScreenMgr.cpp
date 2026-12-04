// ----------------------------------------------------------------------- //
//
// MODULE  : TronScreenMgr.cpp
//
// PURPOSE : Interface screen manager
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#include "Stdafx.h"
#include "TRONScreenMgr.h"

//screens
#include "BaseScreen.h"
#include "ScreenMain.h"

//under main
#include "ScreenSingle.h"
#include "ScreenMulti.h"
#include "ScreenOptions.h"
#include "ScreenProfile.h"

//under single
#include "ScreenLoad.h"
#include "ScreenSave.h"

//under multi
#include "ScreenPlayer.h"
#include "ScreenHost.h"
#include "ScreenHostConnection.h"
#include "ScreenHostGame.h"
#include "ScreenHostMaps.h"
#include "ScreenLightCycleCircuit.h"
#include "ScreenLightCycleVictory.h"
#include "ScreenLightCyclePlayerConfig.h"
#include "ScreenLightCycleCustomMaps.h"
#include "ScreenLightCycleCustomGame.h"
#include "ScreenJoinServerList.h"
#include "ScreenServerInfo.h"
#include "ScreenJoin.h"
#include "ScreenJoinLAN.h"

//under options
#include "ScreenDisplay.h"
#include "ScreenAudio.h"
#include "ScreenControls.h"
#include "ScreenGame.h"
#include "ScreenPerformance.h"

//under multi/host
#include "ScreenHostMission.h"
#include "ScreenHostLevels.h"

//under options/game
#include "ScreenCrosshair.h"

//under options/controls
#include "ScreenMouse.h"
#include "ScreenKeyboard.h"
#include "ScreenConfigure.h"

//Player management screens
#include "ScreenSubroutines.h"
#include "ScreenRatings.h"

#include "ScreenFailure.h"
#include "ScreenEndMission.h"
#include "ScreenPreload.h"
#include "ScreenPostload.h"

#include "GameClientShell.h"
extern CGameClientShell* g_pGameClientShell;


static char s_aScreenName[SCREEN_ID_UNASSIGNED+1][32] =
{
#define INCLUDE_AS_STRING
#include "ScreenEnum.h"
#undef INCLUDE_AS_STRING

};


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CTronScreenMgr::CTronScreenMgr()
{
	m_eCurrentScreenID = SCREEN_ID_NONE;
	m_eLastScreenID = SCREEN_ID_NONE;
}

CTronScreenMgr::~CTronScreenMgr()
{
}


//////////////////////////////////////////////////////////////////////
// Function name	: CTronScreenMgr::Init
// Description	    :
// Return type      : LTBOOL
//////////////////////////////////////////////////////////////////////

LTBOOL CTronScreenMgr::Init()
{
	//build screen array
	m_screenArray.reserve(SCREEN_ID_UNASSIGNED);

	for (int nID = SCREEN_ID_MAIN; nID < SCREEN_ID_UNASSIGNED; ++nID)
	{
		AddScreen((eScreenID)nID);
	}

    return CScreenMgr::Init();
}


void CTronScreenMgr::SwitchToScreen(CBaseScreen *pNewScreen)
{

	CScreenMgr::SwitchToScreen(pNewScreen);

	// Do any special case work for each screen
	if (m_eCurrentScreenID == SCREEN_ID_MAIN)
	{
		m_nHistoryLen = 0;
		m_eScreenHistory[0] = SCREEN_ID_NONE;

		// add a custom cursor
		g_pCursorMgr->UseSprite("Interface\\cursor.dtx");
		g_pCursorMgr->UseGlowSprite("Interface\\cursor_glow.dtx");
		g_pCursorMgr->SetCenter(32,32);
	}

}




void CTronScreenMgr::AddScreen(eScreenID screenID)
{
    CBaseScreen* pScreen = LTNULL;
	switch (screenID)
	{
	case SCREEN_ID_MAIN:
		pScreen = debug_new(CScreenMain);
		break;
	case SCREEN_ID_SINGLE:
		pScreen = debug_new(CScreenSingle);
		break;
	case SCREEN_ID_MULTI:
		pScreen = debug_new(CScreenMulti);
		break;
	case SCREEN_ID_OPTIONS:
		pScreen = debug_new(CScreenOptions);
		break;
	case SCREEN_ID_PROFILE:
		pScreen = debug_new(CScreenProfile);
		break;
	case SCREEN_ID_LOAD:
		pScreen = debug_new(CScreenLoad);
		break;
	case SCREEN_ID_SAVE:
		pScreen = debug_new(CScreenSave);
		break;
	case SCREEN_ID_PLAYER:
		pScreen = debug_new(CScreenPlayer);
		break;
	case SCREEN_ID_HOST:
		pScreen = debug_new(CScreenHost);
		break;
	case SCREEN_ID_HOST_CONNECTION:
		pScreen = debug_new(CScreenHostConnection);
		break;
	case SCREEN_ID_HOST_GAME:
		pScreen = debug_new(CScreenHostGame);
		break;
	case SCREEN_ID_HOST_MAPS:
		pScreen = debug_new(CScreenHostMaps);
		break;
	case SCREEN_ID_JOIN_SERVER_LIST:
		pScreen = debug_new(CScreenJoinServerList);
		break;
	case SCREEN_ID_SERVER_INFO:
		pScreen = debug_new(CScreenServerInfo);
		break;
	case SCREEN_ID_HOST_MISSION:
		pScreen = debug_new(CScreenHostMission);
		break;
	case SCREEN_ID_HOST_LEVELS:
		pScreen = debug_new(CScreenHostLevels);
		break;
	case SCREEN_ID_JOIN:
		pScreen = debug_new(CScreenJoin);
		break;
	case SCREEN_ID_JOIN_LAN:
		pScreen = debug_new(CScreenJoinLAN);
		break;
	case SCREEN_ID_AUDIO:
		pScreen = debug_new(CScreenAudio);
		break;
	case SCREEN_ID_DISPLAY	:
		pScreen = debug_new(CScreenDisplay);
		break;
	case SCREEN_ID_GAME	:
		pScreen = debug_new(CScreenGame);
		break;
	case SCREEN_ID_PERFORMANCE	:
		pScreen = debug_new(CScreenPerformance);
		break;
	case SCREEN_ID_CROSSHAIR:
		pScreen = debug_new(CScreenCrosshair);
		break;
	case SCREEN_ID_CONTROLS:
		pScreen = debug_new(CScreenControls);
		break;
	case SCREEN_ID_MOUSE:
		pScreen = debug_new(CScreenMouse);
		break;
	case SCREEN_ID_KEYBOARD:
		pScreen = debug_new(CScreenKeyboard);
		break;
	case SCREEN_ID_CONFIGURE:
		pScreen = debug_new(CScreenConfigure);
		break;
	case SCREEN_ID_SUBROUTINES:
		pScreen = debug_new(CScreenSubroutines);
		break;
//	case SCREEN_ID_RATINGS:
//		pScreen = debug_new(CScreenRatings);
//		break;
	case SCREEN_ID_FAILURE:
		pScreen = debug_new(CScreenFailure);
		break;
	case SCREEN_ID_END_MISSION:
		pScreen = debug_new(CScreenEndMission);
		break;
	case SCREEN_ID_PRELOAD:
		pScreen = debug_new(CScreenPreload);
		break;
	case SCREEN_ID_POSTLOAD:
		pScreen = debug_new(CScreenPostload);
		break;
	case SCREEN_ID_LIGHTCYCLE_CIRCUIT:
		pScreen = debug_new(CScreenLightCycleCircuit);
		break;
	case SCREEN_ID_LIGHTCYCLE_PLAYER_CONFIG:
		pScreen = debug_new(CScreenLightCyclePlayerConfig);
		break;
	case SCREEN_ID_LIGHTCYCLE_VICTORY:
		pScreen = debug_new(CScreenLightCycleVictory);
		break;
	case SCREEN_ID_LIGHTCYCLE_CUSTOM_MAP:
		pScreen = debug_new(CScreenLightCycleCustomMaps);
		break;
	case SCREEN_ID_LIGHTCYCLE_CUSTOM_GAME:
		pScreen = debug_new(CScreenLightCycleCustomGame);
		break;
	default:
		break;
	}

	if (pScreen)
	{
		pScreen->Init(screenID);
		CScreenMgr::AddScreen(pScreen);
	}

}


const char* CTronScreenMgr::GetScreenName(eScreenID id)
{
	return s_aScreenName[id];
}

// Returns a screen ID (uint16) based on a name
uint16 CTronScreenMgr::GetScreenIDFromName(char * pName)
{
	for (uint16 i=0; i < SCREEN_ID_UNASSIGNED; ++i)
	{
		if (!stricmp(pName, s_aScreenName[i]))
			return (i);
	}
	return 999;
}
