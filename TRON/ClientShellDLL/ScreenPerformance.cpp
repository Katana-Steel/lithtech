// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenPerformance.cpp
//
// PURPOSE : Interface screen for setting performance options
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenPerformance.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientRes.h"
#include "RetailStrings.h"

#include "GameClientShell.h"
extern CGameClientShell* g_pGameClientShell;

namespace
{
	// Retail help strings (CRES) of the rows.
	enum
	{
		kStrHelpTextureRes = 282,
		kStrHelpPolyGridBump = 278,
		kStrHelpPolyGridFresnel = 280,
		kStrHelpAnisotropic = 315,
		kStrHelpEnvironmentMap = 169,
		kStrHelpDetailTextures = 167,
		kStrHelpTripleBuffer = 173,
		kStrHelpTracers = 330,
		kStrHelpEnvDetail = 337,
		kStrPrecache = 555,
		kStrHelpPrecache = 561,
		kStrDetailLow = 346,
		kStrDetailMedium = 347,
		kStrDetailHigh = 348,
	};

	int kGap = 200;
	int kWidth = 0;
	int kNumCfg;

	int nInitVal[kNumTextureGroups];
	int nInitTB;
	int nInitEBM;
	int nInitEM;
	int nInitDT;



}



//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenPerformance::CScreenPerformance()
{
	m_pPerformance = LTNULL;
	m_pTextureRes = LTNULL;
	m_pDisplayItem = LTNULL;
	m_pSFXItem = LTNULL;
	m_pDisplay = LTNULL;
	m_pSFX = LTNULL;
	m_pDisplayLabel = LTNULL;
	m_pSFXLabel = LTNULL;
	m_pDisplayFrame = LTNULL;
	m_pSFXFrame = LTNULL;
	m_nOverall = 0;

	memset(&m_sCfg,0,sizeof(m_sCfg));


}

CScreenPerformance::~CScreenPerformance()
{

}

// Build the screen
LTBOOL CScreenPerformance::Build()
{
	kGap = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PERFORMANCE,"ColumnWidth");
	kWidth = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PERFORMANCE,"SliderWidth");
	uint8 nFontSize = g_pLayoutMgr->GetScreenFontSize((eScreenID)m_nScreenID);
	uint8 nListFontSize = (uint8)g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PERFORMANCE,"ListFontSize");
	int nListSpacing = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PERFORMANCE,"ListSpacing");

	CreateTitle(IDS_TITLE_PERFORMANCE);
	m_RetailHelp.Use(kStrHelpTextureRes);
	m_RetailHelp.Use(kStrHelpPolyGridBump);
	m_RetailHelp.Use(kStrHelpPolyGridFresnel);
	m_RetailHelp.Use(kStrHelpAnisotropic);
	m_RetailHelp.Use(kStrHelpEnvironmentMap);
	m_RetailHelp.Use(kStrHelpDetailTextures);
	m_RetailHelp.Use(kStrHelpTripleBuffer);
	m_RetailHelp.Use(kStrHelpTracers);
	m_RetailHelp.Use(kStrHelpEnvDetail);

	m_pPerformance = AddCycle(IDS_PERFORMANCE,IDS_HELP_PERFORMANCE,kGap,&m_nOverall);
	kNumCfg = g_pPerformanceMgr->m_ConfigList.size();

	for (int i = 0; i < kNumCfg; i++)
	{
		m_pPerformance->AddString(g_pPerformanceMgr->m_ConfigList[i]->szNiceName);
	}

	char szTmp[64];
	FormatString(IDS_CUSTOM,szTmp,sizeof(szTmp));
	m_pPerformance->AddString(szTmp);


	// Retail CScreenPerformance::Build (1006fbe0): the main rows are Performance, Texture resolution,
	// Precache assets, Display and Special effects.
	m_RetailHelp.Use(kStrHelpPrecache);
	m_pTextureRes = AddCycle(IDS_TEXTURE_RES, kStrHelpTextureRes, kGap, &m_sCfg.nSettings[kPerform_DetailLevel]);
	m_pTextureRes->AddString(RetailString(kStrDetailLow).c_str());
	m_pTextureRes->AddString(RetailString(kStrDetailMedium).c_str());
	m_pTextureRes->AddString(RetailString(kStrDetailHigh).c_str());

	CLTGUICycleCtrl *pPrecache = AddCycle(RetailString(kStrPrecache).c_str(), kStrHelpPrecache, kGap, &m_sCfg.nSettings[kPerform_PreCacheAssets]);
	pPrecache->AddString(LoadTempString(IDS_OFF));
	pPrecache->AddString(LoadTempString(IDS_ON));

	m_pDisplayItem = AddTextItem(IDS_DISPLAY, CMD_DISPLAY, IDS_HELP_ADVDISPLAY);
	m_pSFXItem = AddTextItem(IDS_SFX, CMD_SFX, IDS_HELP_SFX);

	char szOn[32] = "";
	char szOff[32] = "";
	LoadString(IDS_ON,szOn,sizeof(szOn));
	LoadString(IDS_OFF,szOff,sizeof(szOff));
	char szFrame[128];
	g_pLayoutMgr->GetScreenCustomString(SCREEN_ID_PERFORMANCE,"FrameTexture",szFrame,sizeof(szFrame));
	HTEXTURE hFrame = g_pInterfaceResMgr->GetTexture(szFrame);


	LTRect rect = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID,"DisplayRect");
	int nHeight = (rect.bottom - rect.top) + 16;
	int nWidth = (rect.right - rect.left);
	LTIntPt pos = LTIntPt(rect.left-8,rect.top-8);

	m_pDisplayFrame = debug_new(CLTGUIFrame);
	m_pDisplayFrame->Create(hFrame,nWidth,nHeight,LTTRUE);
	m_pDisplayFrame->SetBasePos(pos);
	m_pDisplayFrame->Show(LTFALSE);
	AddControl(m_pDisplayFrame);

	pos.x += 8;
	pos.y += 8;
	
	m_pDisplayLabel = AddTextItem(IDS_DISPLAY, LTNULL, LTNULL, pos, LTTRUE);
	m_pDisplayLabel->Show(LTFALSE);
	rect.top += (nFontSize+8);	

	int listGap = g_pLayoutMgr->GetScreenCustomInt((eScreenID)m_nScreenID,"DisplayColumn");
	nWidth = (rect.right - rect.left) - 32;
	m_pDisplay = AddList(LTIntPt(rect.left,rect.top),rect.bottom - rect.top, LTTRUE, nWidth);
	if (m_pDisplay)
	{
		m_pDisplay->SetIndent(LTIntPt(8,8));
		m_pDisplay->SetFrameWidth(2);
		m_pDisplay->Show(LTFALSE);
		m_pDisplay->SetItemSpacing(nListSpacing);

		CLTGUICycleCtrl *pCtrl = NULL;

		pCtrl = CreateCycle(IDS_DYNAMICLIGHTS, IDS_HELP_DYNAMICLIGHTS,listGap,&m_sCfg.nSettings[kPerform_DynamicLight]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	


		// The retail CRES.DLL has the screen glow strings with these IDs.
		const int kRetailScreenGlowString = 3265;
		const int kRetailScreenGlowHelp = 3266;
		pCtrl = CreateCycle(kRetailScreenGlowString, kRetailScreenGlowHelp, listGap, &m_sCfg.nSettings[kPerform_ScreenGlowEnable]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);

		pCtrl = CreateCycle(IDS_POLYGRIDBUMP, kStrHelpPolyGridBump,listGap,&m_sCfg.nSettings[kPerform_PolyGridBumpmap]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	
		
		pCtrl = CreateCycle(IDS_POLYGRIDFRES, kStrHelpPolyGridFresnel,listGap,&m_sCfg.nSettings[kPerform_PolyGridFresnel]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	
		

		pCtrl = CreateCycle(IDS_ANISOTROPIC, kStrHelpAnisotropic,listGap,&m_sCfg.nSettings[kPerform_AnisotropicFiltering]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	
		
		pCtrl = CreateCycle(IDS_TRILINEAR, IDS_HELP_TRILINEAR ,listGap,&m_sCfg.nSettings[kPerform_TrilinearFiltering]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	
		
		pCtrl = CreateCycle(IDS_ENVIRONMENT_MAP, kStrHelpEnvironmentMap,listGap,&m_sCfg.nSettings[kPerform_EnvironmentMapping]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	

		pCtrl = CreateCycle(IDS_DETAILTEXTURES, kStrHelpDetailTextures,listGap,&m_sCfg.nSettings[kPerform_DetailTextures]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	

		pCtrl = CreateCycle(IDS_TRIPLE_BUFF, kStrHelpTripleBuffer,listGap, &m_sCfg.nSettings[kPerform_TripleBuffering]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pDisplay->AddControl(pCtrl);	

		uint32 dwAdvancedOptions = g_pInterfaceMgr->GetAdvancedOptions();
		pCtrl->Enable( (dwAdvancedOptions & AO_TRIPLEBUFFER) );




	}

	
	rect = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID,"SFXRect");

	nHeight = (rect.bottom - rect.top) + 16;
	nWidth = (rect.right - rect.left);
	pos = LTIntPt(rect.left-8,rect.top-8);

	m_pSFXFrame = debug_new(CLTGUIFrame);
	m_pSFXFrame->Create(hFrame,nWidth,nHeight,LTTRUE);
	m_pSFXFrame->SetBasePos(pos);
	m_pSFXFrame->Show(LTFALSE);
	AddControl(m_pSFXFrame);

	pos.x += 8;
	pos.y += 8;

	m_pSFXLabel = AddTextItem(IDS_SFX, LTNULL, LTNULL, LTIntPt(rect.left,rect.top), LTTRUE);
	m_pSFXLabel->Show(LTFALSE);
	rect.top += (nFontSize+8);	
	
	listGap = g_pLayoutMgr->GetScreenCustomInt((eScreenID)m_nScreenID,"SFXColumn");
	nWidth = (rect.right - rect.left) - 32;
	m_pSFX = AddList(LTIntPt(rect.left,rect.top),rect.bottom - rect.top, LTTRUE, nWidth);
	if (m_pSFX)
	{
		m_pSFX->SetIndent(LTIntPt(8,8));
		m_pSFX->SetFrameWidth(2);
		m_pSFX->Show(LTFALSE);
		m_pSFX->SetItemSpacing(nListSpacing);

		CLTGUICycleCtrl *pCtrl = CreateCycle(IDS_TRACERS, kStrHelpTracers, listGap, &m_sCfg.nSettings[kPerform_Tracers]);
		pCtrl->AddString(szOff);
		pCtrl->AddString(szOn);
		pCtrl->SetFont(NULL,nListFontSize);
		m_pSFX->AddControl(pCtrl);

		pCtrl = CreateCycle(IDS_ENV_DETAIL, kStrHelpEnvDetail, listGap, &m_sCfg.nSettings[kPerform_EnvironmentalDetail]);
		pCtrl->AddString(LoadTempString(IDS_OFF));
		pCtrl->AddString(LoadTempString(IDS_LOW));
		pCtrl->AddString(LoadTempString(IDS_MEDIUM));
		pCtrl->AddString(LoadTempString(IDS_HIGH));
		pCtrl->SetFont(NULL,nListFontSize);
		m_pSFX->AddControl(pCtrl);

		pCtrl = CreateCycle(IDS_FX_DETAIL, IDS_HELP_FX_DETAIL, listGap, &m_sCfg.nSettings[kPerform_FXDetail]);
		pCtrl->AddString(LoadTempString(IDS_LOW));
		pCtrl->AddString(LoadTempString(IDS_MEDIUM));
		pCtrl->AddString(LoadTempString(IDS_HIGH));
		pCtrl->SetFont(NULL,nListFontSize);
		m_pSFX->AddControl(pCtrl);
	}

	// Make sure to call the base class
	if (! CBaseScreen::Build()) return LTFALSE;

	UseBack(LTTRUE,LTTRUE);
	return LTTRUE;
}

void CScreenPerformance::ShowSubList(CLTGUIListCtrl* pList)
{
	bool bDisplay = (pList == m_pDisplay);
	bool bSFX = (pList == m_pSFX);

	m_pDisplay->Show(bDisplay);
	m_pDisplayLabel->Show(bDisplay);
	m_pDisplayFrame->Show(bDisplay);
	m_pSFX->Show(bSFX);
	m_pSFXLabel->Show(bSFX);
	m_pSFXFrame->Show(bSFX);

	if (!bDisplay)
		m_pDisplay->SetSelection(kNoSelection);
	if (!bSFX)
		m_pSFX->SetSelection(kNoSelection);
}

uint32 CScreenPerformance::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwCommand)
	{
	case CMD_BACK:
		ShowSubList(LTNULL);
		m_pScreenMgr->EscapeCurrentScreen();
		break;
	case CMD_DISPLAY:
		ShowSubList(m_pDisplay);
		SetSelection(GetIndex(m_pDisplay));
		m_pDisplay->SetSelection(1);
		break;
	case CMD_SFX:
		ShowSubList(m_pSFX);
		SetSelection(GetIndex(m_pSFX));
		m_pSFX->SetSelection(1);
		break;
	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}
	return 1;
};


// Change in focus
void    CScreenPerformance::OnFocus(LTBOOL bFocus)
{
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	if (bFocus)
	{
		pProfile->SetPerformance();

		m_nOverall = g_pPerformanceMgr->GetPerformanceCfg(true);
		m_sCfg = pProfile->m_sPerformance;

		// The texture resolution row has only the three retail levels.
		if (m_sCfg.nSettings[kPerform_DetailLevel] >= kNumDetailLevels)
		{
			g_pLTClient->CPrint("CScreenPerformance: the texture details (%d,%d,%d) match no level. The row shows High, and the screen sets the High details when it closes.",
				m_sCfg.nDetails[0], m_sCfg.nDetails[1], m_sCfg.nDetails[2]);
		}

		for (int i = 0; i < kNumTextureGroups; i++)
		{
			nInitVal[i] = pProfile->m_sPerformance.nDetails[i];
		}
		nInitEBM = pProfile->m_sPerformance.nSettings[kPerform_EnvironmentBumpMapping];
		nInitEM = pProfile->m_sPerformance.nSettings[kPerform_EnvironmentMapping];
		nInitDT = pProfile->m_sPerformance.nSettings[kPerform_DetailTextures];
		nInitTB = pProfile->m_sPerformance.nSettings[kPerform_TripleBuffering];

		UpdateData(LTFALSE);
	}
	else
	{
		LTBOOL bRebind = LTFALSE;
		UpdateData();

		g_pPerformanceMgr->SetPerformanceCfg(m_nOverall);
		if (m_nOverall < g_pPerformanceMgr->m_ConfigList.size())
		{
			pProfile->SetPerformance();
		}
		else
		{
			pProfile->m_sPerformance = m_sCfg;
		}


		for (int i = 0; i < kNumTextureGroups; i++)
		{
			if (nInitVal[i] != pProfile->m_sPerformance.nDetails[i])
			{
				bRebind = LTTRUE;
			}
		}
		if ( (nInitTB != pProfile->m_sPerformance.nSettings[kPerform_TripleBuffering]) ||
			 (nInitEBM != pProfile->m_sPerformance.nSettings[kPerform_EnvironmentBumpMapping]) ||
			 (nInitEM != pProfile->m_sPerformance.nSettings[kPerform_EnvironmentMapping]) ||
			 (nInitDT != pProfile->m_sPerformance.nSettings[kPerform_DetailTextures])
			 )

		{
			// Set the renderer mode
			g_pInterfaceMgr->SetSwitchingRenderModes(LTTRUE);
			g_pLTClient->RunConsoleString("RestartRender");
			g_pInterfaceMgr->SetSwitchingRenderModes(LTFALSE);

			//no need to rebind if we restarted renderer
			bRebind = LTFALSE;
		}

		if (bRebind)
		{
			g_pInterfaceResMgr->DrawMessage(IDS_REBINDING_TEXTURES);
			g_pLTClient->RunConsoleString("RebindTextures");
		}


		// The code above restarts the renderer when it is necessary.
		pProfile->ApplyPerformance(false);
		pProfile->Save();

		ShowSubList(LTNULL);
	}
	CBaseScreen::OnFocus(bFocus);
}

// Applies the overall configuration nOverall to the rows. The last index is "Custom".
void CScreenPerformance::SetOverall(int nOverall)
{
	m_pPerformance->SetSelIndex(nOverall);
	m_nOverall = nOverall;
	if (m_nOverall != kNumCfg)
	{
		g_pPerformanceMgr->SetPerformanceCfg(m_nOverall);
		g_pPerformanceMgr->GetPerformanceOptions(&m_sCfg);
		UpdateData(LTFALSE);
	}
}

void CScreenPerformance::OnSettingChanged()
{
	UpdateData(LTTRUE);
	g_pPerformanceMgr->SetPerformanceOptions(&m_sCfg);
	m_nOverall = g_pPerformanceMgr->GetPerformanceCfg(true);
	UpdateData(LTFALSE);
}

LTBOOL CScreenPerformance::OnLeft()
{
	if (GetSelectedControl() == m_pPerformance)
	{
		int nOverall = m_pPerformance->GetSelIndex() - 1;
		if (nOverall < 0)
			nOverall = kNumCfg-1;
		SetOverall(nOverall);
		return LTTRUE;
	}

	LTBOOL bHandled = CBaseScreen::OnLeft();
	if (bHandled)
		OnSettingChanged();
	return bHandled;
}

LTBOOL CScreenPerformance::OnRight()
{
	if (GetSelectedControl() == m_pPerformance)
	{
		int nOverall = m_pPerformance->GetSelIndex() + 1;
		if (nOverall > kNumCfg-1)
			nOverall = 0;
		SetOverall(nOverall);
		return LTTRUE;
	}

	LTBOOL bHandled = CBaseScreen::OnRight();
	if (bHandled)
		OnSettingChanged();
	return bHandled;
}


LTBOOL CScreenPerformance::OnLButtonUp(int x, int y)
{
	uint16 nControlIndex=0;
	if (GetControlUnderPoint(x, y, &nControlIndex) && GetControl(nControlIndex) == m_pPerformance)
	{
		ShowSubList(LTNULL);
		return OnRight();
	}
	LTBOOL bHandled = CBaseScreen::OnLButtonUp(x, y);
	if (bHandled && GetControl(nControlIndex) != m_pDisplayItem && GetControl(nControlIndex) != m_pSFXItem)
		OnSettingChanged();
	return bHandled;
}

LTBOOL CScreenPerformance::OnRButtonUp(int x, int y)
{
	uint16 nControlIndex=0;
	if (GetControlUnderPoint(x, y, &nControlIndex) && GetControl(nControlIndex) == m_pPerformance)
	{
		ShowSubList(LTNULL);
		return OnLeft();
	}
	LTBOOL bHandled = CBaseScreen::OnRButtonUp(x, y);
	if (bHandled && GetControl(nControlIndex) != m_pDisplayItem && GetControl(nControlIndex) != m_pSFXItem)
		OnSettingChanged();
	return bHandled;
}


void CScreenPerformance::Escape()
{
	if (m_pDisplay->IsVisible())
	{
		ShowSubList(LTNULL);
		SetSelection(GetIndex(m_pDisplayItem));
	}
	else if (m_pSFX->IsVisible())
	{
		ShowSubList(LTNULL);
		SetSelection(GetIndex(m_pSFXItem));
	}
	else
	{
		CBaseScreen::Escape();
	}
}

// Calls UpdateData on each control in the screen.
// The texture resolution row sets the level. The level gives the texture details.
void CScreenPerformance::UpdateData(LTBOOL bSaveAndValidate)
{
	if (!bSaveAndValidate && m_sCfg.nSettings[kPerform_DetailLevel] >= kNumDetailLevels)
		m_sCfg.nSettings[kPerform_DetailLevel] = kNumDetailLevels - 1;

	CBaseScreen::UpdateData(bSaveAndValidate);

	if (bSaveAndValidate)
	{
		int nDetails[kNumTextureGroups];
		g_pPerformanceMgr->SetDetailLevels(m_sCfg.nSettings[kPerform_DetailLevel], nDetails);
		for (int i = 0; i < kNumTextureGroups; i++)
		{
			m_sCfg.nDetails[i] = nDetails[i];
		}
	}
}

void CScreenPerformance::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	if (!m_RetailHelp.Get(dwHelpId, buffer, bufLen))
		CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}
