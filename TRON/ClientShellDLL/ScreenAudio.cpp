// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenAudio.cpp
//
// PURPOSE : Interface screen for setting audio options
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenAudio.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientRes.h"
#include "ProfileMgr.h"

#include "GameClientShell.h"
#include "RetailStrings.h"
#include "Screen4x3.h"


namespace
{
	int kGap = 0;
	int kWidth = 0;

	// Retail CRES strings of the rows that the port string table does not have.
	enum
	{
		kStrHelpMusicQuality = 547,
		kStrEAX = 2558,
		kStrHelpEAX = 2559,
	};

	// Retail enables the EAX row if AO_SOUNDFILTERS is set. The filter calls exist only in the x86 Windows build.
	bool EAXAvailable()
	{
#ifdef USE_EAX20_HARDWARE_FILTERS
		return (g_pInterfaceMgr->GetAdvancedOptions() & AO_SOUNDFILTERS) != 0;
#else
		static bool s_bLogged = false;
		if (!s_bLogged)
		{
			g_pLTClient->CPrint("CScreenAudio: this build has no EAX sound filters. The Enable EAX row is disabled.");
			s_bLogged = true;
		}
		return false;
#endif
	}

	void AreYouSureCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenAudio *pThisScreen = (CScreenAudio *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_AUDIO);
		if (pThisScreen)
		{
			pThisScreen->SendCommand(CMD_CONFIRM,bReturn,(uintptr_t)pData);
		}
	}
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenAudio::CScreenAudio()
{
	m_nSoundVolume=SOUND_DEFAULT_VOL;
	m_nMusicVolume=MUSIC_DEFAULT_VOL;
	m_nSpeechVolume = SPEECH_DEFAULT_VOL;
	m_bSoundQuality=LTFALSE;
	m_bMusicQuality=LTFALSE;
	m_bMusicEnabled=LTFALSE;
	m_bEAX=LTFALSE;
	m_nPerformance=0;

	m_pSoundVolumeCtrl=LTNULL;
	m_pSpeechVolumeCtrl=LTNULL;
	m_pMusicVolumeCtrl=LTNULL;
	m_pSoundQualityCtrl=LTNULL;
	m_pMusicQualityCtrl=LTNULL;
	m_pEAXCtrl=LTNULL;

	m_hEAXTexture=LTNULL;
	m_EAXImagePos = LTIntPt(0,0);
	m_EAXImageRect = LTRect(0,0,0,0);
}

CScreenAudio::~CScreenAudio()
{

}

// Build the screen. Retail CScreenAudio::Build is 10054fc0..1005574e.
LTBOOL CScreenAudio::Build()
{

	CreateTitle(IDS_TITLE_SOUND);
	m_RetailHelp.Use(kStrHelpMusicQuality);
	m_RetailHelp.Use(kStrHelpEAX);

	kGap = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_AUDIO,"ColumnWidth");
	kWidth = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_AUDIO,"SliderWidth");

	uint32 dwAdvancedOptions = g_pInterfaceMgr->GetAdvancedOptions();
	m_bMusicEnabled = (dwAdvancedOptions & AO_MUSIC) != 0;

	m_pSoundVolumeCtrl=AddSlider(IDS_SOUND_FXVOL, IDS_HELP_SOUNDVOL, kGap, kWidth, -1, &m_nSoundVolume);
	m_pSoundVolumeCtrl->Enable( (dwAdvancedOptions & AO_SOUND) );
	m_pSoundVolumeCtrl->SetSliderRange(SOUND_MIN_VOL, SOUND_MAX_VOL);
	m_pSoundVolumeCtrl->SetSliderIncrement(SOUND_SLIDER_INC);

	m_pSpeechVolumeCtrl=AddSlider(IDS_SPEECH_FXVOL, IDS_HELP_SPEECHVOL, kGap, kWidth, -1, &m_nSpeechVolume);
	m_pSpeechVolumeCtrl->Enable( (dwAdvancedOptions & AO_SOUND) );
	m_pSpeechVolumeCtrl->SetSliderRange(SPEECH_MIN_VOL, SPEECH_MAX_VOL);
	m_pSpeechVolumeCtrl->SetSliderIncrement(SPEECH_SLIDER_INC);

	m_pSoundQualityCtrl=AddToggle(IDS_SOUND_QUALITY, IDS_HELP_SOUNDQUAL, kGap, &m_bSoundQuality);
	m_pSoundQualityCtrl->SetOnString(LoadTempString(IDS_SOUND_HIGH));
	m_pSoundQualityCtrl->SetOffString(LoadTempString(IDS_SOUND_LOW));
	m_pSoundQualityCtrl->Enable( (dwAdvancedOptions & AO_SOUND) );

	m_pMusicVolumeCtrl = AddSlider(IDS_SOUND_MUSICVOL, IDS_HELP_MUSICVOL, kGap, kWidth, -1, &m_nMusicVolume);
	m_pMusicVolumeCtrl->Enable( (dwAdvancedOptions & AO_MUSIC) );
	m_pMusicVolumeCtrl->SetSliderRange(MUSIC_MIN_VOL, MUSIC_MAX_VOL);
	m_pMusicVolumeCtrl->SetSliderIncrement(MUSIC_SLIDER_INC);

	m_pMusicQualityCtrl=AddToggle(IDS_MUSIC_QUALITY, kStrHelpMusicQuality, kGap, &m_bMusicQuality);
	m_pMusicQualityCtrl->SetOnString(LoadTempString(IDS_HIGH));
	m_pMusicQualityCtrl->SetOffString(LoadTempString(IDS_NORMAL));
	m_pMusicQualityCtrl->Enable( (dwAdvancedOptions & AO_MUSIC) );

	// Retail reads EAXTogglePos and EAXToggleHeaderWidth, but it does not use them.
	m_pEAXCtrl=AddToggle(kStrEAX, kStrHelpEAX, kGap, &m_bEAX);
	m_pEAXCtrl->SetOnString(LoadTempString(IDS_YES));
	m_pEAXCtrl->SetOffString(LoadTempString(IDS_NO));
	m_pEAXCtrl->Enable( EAXAvailable() && (dwAdvancedOptions & AO_SOUND) );

	m_EAXImagePos = g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_AUDIO,"EAXImagePos");
	m_EAXImageRect = g_pLayoutMgr->GetScreenCustomRect(SCREEN_ID_AUDIO,"EAXImageRect");
	char szTex[128] = "";
	g_pLayoutMgr->GetScreenCustomString(SCREEN_ID_AUDIO,"EAXImageTexture",szTex,sizeof(szTex));
	if (szTex[0])
	{
		m_hEAXTexture = g_pInterfaceResMgr->GetTexture(szTex);
		if (!m_hEAXTexture)
			g_pLTClient->CPrint("CScreenAudio: cannot load the EAX image %s", szTex);
	}

	// Make sure to call the base class
	if (! CBaseScreen::Build()) return LTFALSE;

	UseBack(LTTRUE,LTTRUE);
	return LTTRUE;
}

// Retail OnCommand (10055750) only sets the answer. The settings are saved when the screen loses the focus.
uint32 CScreenAudio::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_CONFIRM)
	{
		if (dwParam2 == IDS_CONFIRM_MUSIC)
		{
			m_bMusicQuality = (dwParam1 > 0);
			m_pMusicQualityCtrl->UpdateData(LTFALSE);
		}
		else if (dwParam2 == IDS_CONFIRM_SOUND)
		{
			m_bSoundQuality = (dwParam1 > 0);
			m_pSoundQualityCtrl->UpdateData(LTFALSE);
		}
		return 1;
	}
	return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
};


void CScreenAudio::OnFocus(LTBOOL bFocus)
{
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	if (bFocus)
	{
		pProfile->SetSound();

		m_nSoundVolume = pProfile->m_nSoundVolume;
		m_nMusicVolume = pProfile->m_nMusicVolume;
		m_nSpeechVolume = (int)(100.0f * pProfile->m_fSpeechSoundMultiplier);
		m_bSoundQuality = pProfile->m_bSoundQuality;
		m_bMusicQuality = pProfile->m_bMusicQuality;

		LTBOOL bSoundOn = (LTBOOL)GetConsoleInt("soundenable",1);
		m_pSoundVolumeCtrl->Enable(bSoundOn);
		m_pSpeechVolumeCtrl->Enable(bSoundOn);
		m_pSoundQualityCtrl->Enable(bSoundOn);

		uint32 dwAdvancedOptions = g_pInterfaceMgr->GetAdvancedOptions();
		bool bFilters = EAXAvailable();
		m_pEAXCtrl->Enable(bFilters && bSoundOn);
		m_bEAX = bFilters ? pProfile->m_bSoundFilters : LTFALSE;

		if (!GetConsoleInt("MusicActive",0))
			m_nMusicVolume = MUSIC_MIN_VOL;

		m_pMusicVolumeCtrl->Enable(m_bMusicEnabled);
		UpdateMusicQualityEnable();

		m_nPerformance = g_pPerformanceMgr->GetPerformanceCfg(false);

		UpdateData(LTFALSE);
	}
	else
	{
		SaveSoundSettings();

		//sound setting can affect performance sttings so update them here...
		g_pPerformanceMgr->GetPerformanceOptions(&pProfile->m_sPerformance);
		pProfile->Save();
	}
	CBaseScreen::OnFocus(bFocus);
}

void CScreenAudio::UpdateMusicQualityEnable()
{
	m_pMusicQualityCtrl->Enable(m_bMusicEnabled && m_nMusicVolume > MUSIC_MIN_VOL);
}

// Retail 10055a80: ask before the high quality is turned on with a low performance configuration.
void CScreenAudio::ConfirmQualityChange(bool bMusic)
{
	UpdateData(LTTRUE);

	bool bAsk = bMusic ? (m_bMusicQuality && m_nPerformance < 2) : (m_bSoundQuality && m_nPerformance == 0);
	if (!bAsk)
		return;

	MBCreate mb;
	mb.eType = LTMB_YESNO;
	mb.pFn = AreYouSureCallBack;
	mb.pData = (void *)(uintptr_t)(bMusic ? IDS_CONFIRM_MUSIC : IDS_CONFIRM_SOUND);
	g_pInterfaceMgr->ShowMessageBox(bMusic ? IDS_CONFIRM_MUSIC : IDS_CONFIRM_SOUND,&mb,0,LTFALSE);
}

// Save the sound settings. Retail 10055b60.
void CScreenAudio::SaveSoundSettings()
{
	UpdateData(LTTRUE);

	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	pProfile->m_nSoundVolume = m_nSoundVolume;
	pProfile->m_nMusicVolume = m_nMusicVolume;

	WriteConsoleInt("MusicActive", (m_nMusicVolume > MUSIC_MIN_VOL) && m_bMusicEnabled);
	pProfile->m_fSpeechSoundMultiplier = m_nSpeechVolume / 100.0f;
	pProfile->m_bSoundQuality = m_bSoundQuality;
	pProfile->m_bMusicQuality = m_bMusicQuality;
	pProfile->m_bSoundFilters = m_bEAX;

	pProfile->ApplySound();
}

// Retail 10055c20 and the other input handlers: the quality toggles ask first,
// the music volume changes the music quality state, the other rows save at once.
void CScreenAudio::OnControlChanged(CLTGUICtrl* pCtrl)
{
	if (pCtrl == m_pMusicQualityCtrl)
		ConfirmQualityChange(true);
	else if (pCtrl == m_pSoundQualityCtrl)
		ConfirmQualityChange(false);
	else
	{
		if (pCtrl == m_pMusicVolumeCtrl)
		{
			UpdateData(LTTRUE);
			UpdateMusicQualityEnable();
		}
		SaveSoundSettings();
	}
	g_pInterfaceMgr->RequestInterfaceSound(IS_SELECT);
}

// Override the left and right controls so that the volumes can be changed
LTBOOL CScreenAudio::OnLeft()
{
	LTBOOL handled = LTFALSE;
	CLTGUICtrl* pCtrl = GetSelectedControl();
	if (pCtrl)
		handled = pCtrl->OnLeft();
	if (handled)
		OnControlChanged(pCtrl);
	return handled;
}

LTBOOL CScreenAudio::OnRight()
{
	LTBOOL handled = CBaseScreen::OnRight();
	if (handled)
		OnControlChanged(GetSelectedControl());
	return handled;
}


LTBOOL CScreenAudio::OnEnter()
{
	LTBOOL handled = CBaseScreen::OnEnter();
	if (handled)
		OnControlChanged(GetSelectedControl());
	return handled;
}

LTBOOL CScreenAudio::OnLButtonUp(int x, int y)
{
	LTBOOL handled = CBaseScreen::OnLButtonUp(x, y);
	if (handled)
		OnControlChanged(GetSelectedControl());
	return handled;
}

LTBOOL CScreenAudio::OnRButtonUp(int x, int y)
{
	LTBOOL handled = CBaseScreen::OnRButtonUp(x, y);
	if (handled)
		OnControlChanged(GetSelectedControl());
	return handled;
}

// Retail 100559d0 draws the EAX image after the controls.
LTBOOL CScreenAudio::Render(HSURFACE hDestSurf)
{
	LTBOOL bResult = CBaseScreen::Render(hDestSurf);
	if (!m_hEAXTexture)
		return bResult;

	float x = To4x3ScreenX((float)m_EAXImagePos.x);
	float y = To4x3ScreenY((float)m_EAXImagePos.y);
	float w = (float)(m_EAXImageRect.right - m_EAXImageRect.left) * Get4x3Scale();
	float h = (float)(m_EAXImageRect.bottom - m_EAXImageRect.top) * Get4x3Scale();

	LT_POLYGT4 poly;
	g_pDrawPrim->SetRGBA(&poly, argbWhite);
	g_pDrawPrim->SetXYWH(&poly, x, y, w, h);
	g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);

	g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
	g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ);
	g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
	g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
	g_pDrawPrim->SetColorOp(DRAWPRIM_MODULATE);
	g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
	g_pDrawPrim->SetTexture(m_hEAXTexture);
	g_pDrawPrim->DrawPrim(&poly, 1);
	return bResult;
}

void CScreenAudio::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	if (!m_RetailHelp.Get(dwHelpId, buffer, bufLen))
		CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}
