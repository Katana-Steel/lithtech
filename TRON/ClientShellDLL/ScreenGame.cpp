// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenGame.cpp
//
// PURPOSE : Interface screen for setting gameplay options
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenGame.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientRes.h"

#include "GameClientShell.h"
#include "GameSettings.h"


namespace
{
	// Retail CRES string IDs of the game options (CSHELL 0x1005b3a0).
	enum
	{
		kStrHelpDifficulty = 150,
		kStrHelpAlwaysRun = 160,
		kStrInsane = 378,
		kStrDiscAutoAim = 3245,
		kStrHelpDiscAutoAim = 3246,
	};

	int kGap = 0;
	int kWidth = 0;
}

//extern VarTrack	g_vtSubtitles;
VarTrack	g_vtSubtitles;
extern VarTrack g_vtHUDLayout;

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenGame::CScreenGame()
{
	m_nDifficulty = 2;
    m_nSubtitles  = 0;
    m_bGore = LTFALSE;
	m_bAlwaysRun = LTTRUE;
	m_nLayout = 0;
	m_nHeadBob = 0;
	m_nWeaponSway = 0;
	m_nPickupMsgDur = 0;
	m_bObjMessages = LTTRUE;
	m_bLCThirdPersonCam = LTTRUE;
	m_nLCCamSpeed = 2;
	m_nLCCamLag = 5;
	m_bLCDialog = LTTRUE;
	m_bDiscAutoAim = LTFALSE;
}

CScreenGame::~CScreenGame()
{

}

// Build the screen
LTBOOL CScreenGame::Build()
{

	CreateTitle(IDS_TITLE_GAME_OPTIONS);

	kGap = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_GAME,"ColumnWidth");
	kWidth = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_GAME,"SliderWidth");

	// The rows of the retail screen (CSHELL 0x1005b3a7..0x1005b8e5). Retail has no crosshair,
	// blood or objective message rows.
	CLTGUICycleCtrl* pCycle = AddCycle(IDS_DISPLAY_SUBTITLES,IDS_HELP_SUBTITLES,kGap,&m_nSubtitles);
	char szTmp[64];
    FormatString(IDS_OFF,szTmp,sizeof(szTmp));
	pCycle->AddString(szTmp);

    FormatString(IDS_ON,szTmp,sizeof(szTmp));
	pCycle->AddString(szTmp);

	char szYes[16];
	char szNo[16];
	FormatString(IDS_YES,szYes,sizeof(szYes));
	FormatString(IDS_NO,szNo,sizeof(szNo));

	//always run
	CLTGUIToggle* pToggle = AddToggle(IDS_ADVCONTROLS_RUNLOCK, kStrHelpAlwaysRun, kGap, &m_bAlwaysRun );
	m_RetailHelp.Use(kStrHelpAlwaysRun);
	pToggle->SetOnString(szYes);
	pToggle->SetOffString(szNo);

	// Add the Difficulty option
	m_pDifficultyCtrl = AddCycle(IDS_TRON_DIFFICULTY,kStrHelpDifficulty,kGap,&m_nDifficulty);
	m_RetailHelp.Use(kStrHelpDifficulty);

    FormatString(IDS_NEW_EASY,szTmp,sizeof(szTmp));
	m_pDifficultyCtrl->AddString(szTmp);
	
	FormatString(IDS_NEW_MEDIUM,szTmp,sizeof(szTmp));
	m_pDifficultyCtrl->AddString(szTmp);
	
	FormatString(IDS_NEW_HARD,szTmp,sizeof(szTmp));
	m_pDifficultyCtrl->AddString(szTmp);

	m_pDifficultyCtrl->AddString(RetailString(kStrInsane).c_str());

	// Retail Tron has one HUD layout, and its LayoutName (385) is the string "Server name".
	// A cycle with one wrong choice tells the player nothing, so show the row only for more layouts.
	if (g_pLayoutMgr->GetNumHUDLayouts() > 1)
	{
		pCycle = AddCycle(IDS_HUDLAYOUT,IDS_HELP_HUDLAYOUT,kGap,&m_nLayout);
		for (int hl = 0; hl < g_pLayoutMgr->GetNumHUDLayouts(); hl++)
		{
			char szTmpBuffer[128];
			FormatString(g_pLayoutMgr->GetLayoutName(hl),szTmpBuffer,sizeof(szTmpBuffer));
			pCycle->AddString(szTmpBuffer);
		}
	}
	else
	{
		g_pLTClient->CPrint("CScreenGame: the layout has %d HUD layout, so the Heads-up display row is hidden.", g_pLayoutMgr->GetNumHUDLayouts());
	}


	CLTGUISlider *pSlider=AddSlider(IDS_HEADBOB, IDS_HELP_HEADBOB, kGap, kWidth, -1, &m_nHeadBob);
	pSlider->SetSliderRange(0, 10);
	pSlider->SetSliderIncrement(1);

	pSlider=AddSlider(IDS_WEAPONSWAY, IDS_HELP_WEAPONSWAY, kGap, kWidth, -1, &m_nWeaponSway);
	pSlider->SetSliderRange(0, 10);
	pSlider->SetSliderIncrement(1);

	pSlider=AddSlider(IDS_PICKUP_MSG_DUR, IDS_HELP_PICKUP_MSG_DUR, kGap, kWidth, -1, &m_nPickupMsgDur);
	pSlider->SetSliderRange(0, 10);
	pSlider->SetSliderIncrement(1);

	pToggle = AddToggle(RetailString(kStrDiscAutoAim).c_str(), kStrHelpDiscAutoAim, kGap, &m_bDiscAutoAim);
	m_RetailHelp.Use(kStrHelpDiscAutoAim);
	pToggle->SetOnString(szYes);
	pToggle->SetOffString(szNo);

	pToggle = AddToggle(IDS_LC_THIRDPERSON_CAM, IDS_HELP_LC_THIRDPERSON_CAM, kGap, &m_bLCThirdPersonCam );
	pToggle->SetOnString(szYes);
	pToggle->SetOffString(szNo);

	pSlider=AddSlider(IDS_LC_CAM_SPEED, IDS_HELP_LC_CAM_SPEED, kGap, kWidth, -1, &m_nLCCamSpeed);
	pSlider->SetSliderRange(0, 40);
	pSlider->SetSliderIncrement(1);

	pSlider=AddSlider(IDS_LC_CAM_DELAY, IDS_HELP_LC_CAM_DELAY, kGap, kWidth, -1, &m_nLCCamLag);
	pSlider->SetSliderRange(0, 11);
	pSlider->SetSliderIncrement(1);

	pToggle = AddToggle(IDS_LC_DIALOG, IDS_HELP_LC_DIALOG, kGap, &m_bLCDialog );
	pToggle->SetOnString(szYes);
	pToggle->SetOffString(szNo);

	// Make sure to call the base class
	if (! CBaseScreen::Build()) return LTFALSE;

	UseBack(LTTRUE,LTTRUE);
	return LTTRUE;
}

uint32 CScreenGame::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{

	switch(dwCommand)
	{
	case CMD_CROSSHAIR:
		{
			m_pScreenMgr->SetCurrentScreen(SCREEN_ID_CROSSHAIR);
			break;
		}
	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}
	return 1;
};

void CScreenGame::OnFocus(LTBOOL bFocus)
{
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	if (bFocus)
	{
		pProfile->SetGameOptions();
	
		m_nDifficulty = pProfile->m_nDifficulty;
		m_nSubtitles  = pProfile->m_nSubtitles;
		m_bGore = pProfile->m_bGore;
		m_bAlwaysRun = pProfile->m_bAlwaysRun;
		m_nLayout = pProfile->m_nLayout;
		m_nHeadBob = pProfile->m_nHeadBob;
		m_nWeaponSway = pProfile->m_nWeaponSway;
		m_nPickupMsgDur = pProfile->m_nMsgDur;
		m_bObjMessages = pProfile->m_bObjMessages;
		m_bLCThirdPersonCam = pProfile->m_bLCThirdPersonCam;
		m_nLCCamSpeed = pProfile->m_nLCCamSpeed;
		m_nLCCamLag = pProfile->m_nLCCamLag;
		m_bLCDialog = pProfile->m_bLCDialog;
		m_bDiscAutoAim = pProfile->m_bDiscAutoAim;

        UpdateData(LTFALSE);
	}
	else
	{
		UpdateData();

		pProfile->m_nDifficulty = m_nDifficulty;
		pProfile->m_nSubtitles  = m_nSubtitles;
		pProfile->m_bGore = m_bGore;
		pProfile->m_bAlwaysRun = m_bAlwaysRun;
		pProfile->m_nLayout = m_nLayout;
		pProfile->m_nHeadBob = m_nHeadBob;
		pProfile->m_nWeaponSway = m_nWeaponSway;
		pProfile->m_nMsgDur = m_nPickupMsgDur;
		pProfile->m_bObjMessages = m_bObjMessages;
		pProfile->m_bLCThirdPersonCam = m_bLCThirdPersonCam;
		pProfile->m_nLCCamSpeed = m_nLCCamSpeed;
		pProfile->m_nLCCamLag = m_nLCCamLag;
		pProfile->m_bLCDialog = m_bLCDialog;
		pProfile->m_bDiscAutoAim = m_bDiscAutoAim;

		pProfile->ApplyGameOptions();
		pProfile->Save();

	}
	CBaseScreen::OnFocus(bFocus);
}



void CScreenGame::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	if (!m_RetailHelp.Get(dwHelpId, buffer, bufLen))
		CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}
