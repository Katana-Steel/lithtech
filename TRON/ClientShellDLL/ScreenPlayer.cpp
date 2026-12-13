// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenPlayer.cpp
//
// PURPOSE : Interface screen for player setup
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenPlayer.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientUtilities.h"
#include "ModelButeMgr.h"
#include "RetailStrings.h"
#include "NetDefs.h"

#include "GameClientShell.h"
extern CGameClientShell* g_pGameClientShell;
extern bool g_bLAN;

namespace
{
	// The retail CRES.DLL string ids of this screen.
	enum
	{
		kStrTitle				= 19,
		kStrBandwidth56k		= 112,
		kStrBandwidthCable		= 113,
		kStrBandwidthDSLHigh	= 114,
		kStrBandwidthT1			= 115,
		kStrBandwidthT3			= 116,
		kStrBandwidth			= 117,
		kStrHelpBandwidth		= 118,
		kStrHelpBandwidthCustom	= 120,
		kStrBandwidthCustom		= 121,
		kStrCustom				= 50,
		kStrBandwidthInvalid	= 498,
		kStrPlayerName			= 504,
		kStrHelpPlayerModel		= 507,
		kStrHelpPlayerName		= 508,
		kStrPlayerModel			= 550,
		kStrBandwidthDSLLow		= 646,
		kStrColor				= 3432,
		kStrHelpColor			= 3433,
		kStrModelName			= 3500,
		kStrColorName			= 3501,
		kStrGameType			= 3930,
		kStrHelpGameType		= 3931,
		kStrGameTypeDisc		= 3987,
		kStrGameTypeLightCycle	= 3988,
	};

	enum
	{
		kGameTypeDisc = 0,
		kGameTypeLightCycle = 1,
	};

	enum
	{
		CMD_GAME_TYPE = CMD_CUSTOM + 1,
		CMD_MODEL_LEFT,
		CMD_MODEL_RIGHT,
		CMD_COLOR_LEFT,
		CMD_COLOR_RIGHT,
	};

	// Retail limits of the name and of the custom bandwidth (kbps).
	const uint32 kMaxNameChars = 15;
	const uint32 kMaxBandwidthChars = 8;
	const int kMinCustomBandwidth = 16;
	const int kMaxCustomBandwidth = 20000;

	const uint8 kNumBandwidthPresets = eBandwidth_Custom;

	std::string RetailText(int nId)
	{
		char szText[256];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("ScreenPlayer: retail string %d is missing.", nId);
			return std::string();
		}
		return szText;
	}

	CScreenPlayer* GetPlayerScreen()
	{
		return (CScreenPlayer *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_PLAYER);
	}

	void EditNameCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenPlayer *pThisScreen = GetPlayerScreen();
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_OK,(uintptr_t)pData,CMD_EDIT_NAME);
	}

	void EditBandwidthCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenPlayer *pThisScreen = GetPlayerScreen();
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_OK,(uintptr_t)pData,CMD_EDIT_BANDWIDTH);
	}
}

CScreenPlayer::CScreenPlayer()
{
	m_nGameType = kGameTypeDisc;
	m_pGameType = LTNULL;
	m_pName = LTNULL;
	m_nBandwidth = 0;
	m_pBandwidthCycle = LTNULL;
	m_pBandwidth = LTNULL;
	m_pModel = LTNULL;
	m_pColor = LTNULL;
	m_pModelLeft = LTNULL;
	m_pModelRight = LTNULL;
	m_pColorLeft = LTNULL;
	m_pColorRight = LTNULL;
	m_nModel = 0;
	m_nColor = 0;
	m_nOldDynamicLight = 0;
}

CScreenPlayer::~CScreenPlayer()
{
}

CLTGUIButton* CScreenPlayer::AddArrow(uint32 nCommand, bool bLeft, const char* szPosAttribute)
{
	HTEXTURE hNormal = g_pInterfaceResMgr->GetTexture(bLeft ? "interface\\menu\\sprtex\\arrowlt.dtx" : "interface\\menu\\sprtex\\arrowrt.dtx");
	HTEXTURE hSelected = g_pInterfaceResMgr->GetTexture(bLeft ? "interface\\menu\\sprtex\\arrowlt_h.dtx" : "interface\\menu\\sprtex\\arrowrt_h.dtx");

	CLTGUIButton* pArrow = debug_new(CLTGUIButton);
	if (!pArrow)
		return LTNULL;

	pArrow->Create(nCommand, LTNULL, hNormal, hSelected);
	pArrow->SetBasePos(g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, szPosAttribute));
	pArrow->ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
	AddControl(pArrow);
	pArrow->SetCommandHandler(this);
	return pArrow;
}

// Build the screen
LTBOOL CScreenPlayer::Build()
{
	CreateTitle(RetailText(kStrTitle).c_str());

	m_pGameType = AddCycle(RetailText(kStrGameType).c_str(), kStrHelpGameType, 200, &m_nGameType,
		g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "GameTypePos"));
	m_pGameType->AddString(RetailText(kStrGameTypeDisc).c_str());
	m_pGameType->AddString(RetailText(kStrGameTypeLightCycle).c_str());
	m_pGameType->NotifyOnChange(CMD_GAME_TYPE, this);

	m_pName = AddColumnCtrl(CMD_EDIT_NAME, kStrHelpPlayerName, g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "NamePos"));
	m_pName->AddColumn(RetailText(kStrPlayerName).c_str(), g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PLAYER, "NameColumn"));
	m_pName->AddColumn(" ", g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PLAYER, "NameWidth"), LTTRUE);

	m_pBandwidthCycle = AddCycle(RetailText(kStrBandwidth).c_str(), kStrHelpBandwidth,
		g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PLAYER, "BandwidthColumn"), &m_nBandwidth,
		g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "BandwidthPos"));
	// The retail order of the presets. It is the order of g_BandwidthClient.
	const int aBandwidthStrings[] = { kStrBandwidth56k, kStrBandwidthCable, kStrBandwidthDSLLow,
		kStrBandwidthDSLHigh, kStrBandwidthT1, kStrBandwidthT3, kStrCustom };
	for (int i = 0; i < (int)ARRAY_LEN(aBandwidthStrings); i++)
		m_pBandwidthCycle->AddString(RetailText(aBandwidthStrings[i]).c_str());

	m_pBandwidth = AddColumnCtrl(CMD_EDIT_BANDWIDTH, kStrHelpBandwidthCustom, g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "Band2Pos"));
	m_pBandwidth->AddColumn(RetailText(kStrBandwidthCustom).c_str(), g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PLAYER, "Band2Column"));
	m_pBandwidth->AddColumn(" ", g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_PLAYER, "Band2Width"), LTTRUE);

	m_pModel = AddTextItem(RetailText(kStrPlayerModel).c_str(), LTNULL, kStrHelpPlayerModel, g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "ModelTextPos"));
	m_pColor = AddTextItem(RetailText(kStrColor).c_str(), LTNULL, kStrHelpColor, g_pLayoutMgr->GetScreenCustomPoint(SCREEN_ID_PLAYER, "ColorTextPos"));

	m_pModelLeft = AddArrow(CMD_MODEL_LEFT, true, "ModelLeftArrowPos");
	m_pModelRight = AddArrow(CMD_MODEL_RIGHT, false, "ModelRightArrowPos");
	m_pColorLeft = AddArrow(CMD_COLOR_LEFT, true, "ColorLeftArrowPos");
	m_pColorRight = AddArrow(CMD_COLOR_RIGHT, false, "ColorRightArrowPos");

	if (!g_pModelButeMgr->GetNumTronMPModels())
		g_pLTClient->CPrint("ScreenPlayer: ModelButes has no [MultiplayerModels] model. The model and color choice is empty.");

 	// Make sure to call the base class
	return CBaseScreen::Build();
}

void CScreenPlayer::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	CLTGUICtrl* pCtrl = GetControl(nControlIndex);
	bool bRetailHelp = (pCtrl == m_pGameType || pCtrl == m_pName || pCtrl == m_pBandwidthCycle ||
		pCtrl == m_pBandwidth || pCtrl == m_pModel || pCtrl == m_pColor);
	if (bRetailHelp && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

uint32 CScreenPlayer::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwCommand)
	{
	case CMD_OK:
		HandleCallback(dwParam1, dwParam2);
		break;

	case CMD_EDIT_NAME:
		{
			MBCreate mb;
			mb.eType = LTMB_EDIT;
			mb.pFn = EditNameCallBack;
			mb.eInput = CLTGUIEditCtrl::kInputSprintfFriendly;
			mb.pString = m_sPlayerName.c_str();
			mb.nMaxChars = kMaxNameChars;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrPlayerName).c_str(), &mb);
		} break;

	case CMD_EDIT_BANDWIDTH:
		{
			MBCreate mb;
			mb.eType = LTMB_EDIT;
			mb.pFn = EditBandwidthCallBack;
			mb.pString = m_sBandwidth.c_str();
			mb.nMaxChars = kMaxBandwidthChars;
			mb.eInput = CLTGUIEditCtrl::kInputNumberOnly;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrBandwidthCustom).c_str(), &mb);
		} break;

	case CMD_GAME_TYPE:
		m_pGameType->UpdateData(LTTRUE);
		UpdateGameType();
		break;

	case CMD_MODEL_LEFT:	StepModel(-1); break;
	case CMD_MODEL_RIGHT:	StepModel(1); break;
	case CMD_COLOR_LEFT:	StepColor(-1); break;
	case CMD_COLOR_RIGHT:	StepColor(1); break;

	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}
	return 1;
}

void CScreenPlayer::HandleCallback(uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwParam2)
	{
	case CMD_EDIT_BANDWIDTH:
		{
			const char *pszBandwidth = (const char *)dwParam1;
			int nBandwidth = atoi(pszBandwidth);
			if (nBandwidth >= kMinCustomBandwidth && nBandwidth <= kMaxCustomBandwidth)
			{
				m_sBandwidth = std::string(pszBandwidth).substr(0, kMaxBandwidthChars);
				m_nBandwidth = eBandwidth_Custom;
				m_pBandwidthCycle->UpdateData(LTFALSE);
				m_pBandwidth->SetString(1, m_sBandwidth.c_str());
			}
			else
			{
				char szText[256];
				FormatRetailString(kStrBandwidthInvalid, szText, sizeof(szText), kMinCustomBandwidth, kMaxCustomBandwidth);
				MBCreate mb;
				g_pInterfaceMgr->ShowMessageBox(szText, &mb);
			}
		}
		break;
	case CMD_EDIT_NAME:
		{
			const char* pName = ((const char *)dwParam1);
			if (pName && strlen(pName))
			{
				m_sPlayerName = pName;
				m_pName->SetString(1,m_sPlayerName.c_str());
			}
		} break;
	}
	UpdateData();
}

// Change in focus
void CScreenPlayer::OnFocus(LTBOOL bFocus)
{
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();

	if (bFocus)
	{
		// The retail screen lights the character with the dynamic lights on.
		m_nOldDynamicLight = GetConsoleInt("DynamicLight", 0);
		WriteConsoleInt("DynamicLight", 1);

		for (int i = 0; i < g_pModelButeMgr->GetNumTronMPModels(); i++)
		{
			HMODELDB hDummy = LTNULL;
			g_pILTModelClient->CacheModelDB(g_pModelButeMgr->GetModelFilename(g_pModelButeMgr->GetTronMPModel(i)->eModel), hDummy);
		}

		m_sPlayerName = pProfile->m_sPlayerName;
		m_pName->SetString(1, m_sPlayerName.c_str());

		m_nModel = pProfile->m_nCPPlayerModel;
		if (m_nModel >= g_pModelButeMgr->GetNumTronMPModels())
			m_nModel = 0;
		m_nColor = pProfile->m_nPlayerColor;
		if (m_nColor >= CModelButeMgr::kNumTronMPColors)
			m_nColor = 0;

		m_nBandwidth = pProfile->m_nBandwidthClient;
		if (m_nBandwidth > eBandwidth_Custom)
			m_nBandwidth = eBandwidth_Custom;
		UpdateBandwidth();

        UpdateData(LTFALSE);
	}
	else
	{
		WriteConsoleInt("DynamicLight", m_nOldDynamicLight);
		UpdateData();

		pProfile->m_sPlayerName = m_sPlayerName;
		pProfile->m_nCPPlayerModel = (uint8)m_nModel;
		pProfile->m_nPlayerColor = (uint8)m_nColor;
		pProfile->m_nBandwidthClient = m_nBandwidth;
		pProfile->m_nBandwidthClientCustom = (uint16)atol(m_sBandwidth.c_str());
		pProfile->Save();
		pProfile->ApplyMultiplayer(g_bLAN);

		for (int i = 0; i < g_pModelButeMgr->GetNumTronMPModels(); i++)
			g_pILTModelClient->UncacheModelDB(g_pModelButeMgr->GetModelFilename(g_pModelButeMgr->GetTronMPModel(i)->eModel));
	}

	CBaseScreen::OnFocus(bFocus);

	if (bFocus)
		UpdateGameType();
}

// Up and down skip the arrows. Left and right change the selected choice.
LTBOOL CScreenPlayer::OnUp()
{
	CLTGUIButton* aArrows[] = { m_pModelLeft, m_pModelRight, m_pColorLeft, m_pColorRight };
	LTBOOL aEnabled[4];
	for (int i = 0; i < 4; i++) { aEnabled[i] = aArrows[i]->IsEnabled(); aArrows[i]->Enable(LTFALSE); }
	LTBOOL bHandled = CBaseScreen::OnUp();
	for (int i = 0; i < 4; i++) aArrows[i]->Enable(aEnabled[i]);
	return bHandled;
}

LTBOOL CScreenPlayer::OnDown()
{
	CLTGUIButton* aArrows[] = { m_pModelLeft, m_pModelRight, m_pColorLeft, m_pColorRight };
	LTBOOL aEnabled[4];
	for (int i = 0; i < 4; i++) { aEnabled[i] = aArrows[i]->IsEnabled(); aArrows[i]->Enable(LTFALSE); }
	LTBOOL bHandled = CBaseScreen::OnDown();
	for (int i = 0; i < 4; i++) aArrows[i]->Enable(aEnabled[i]);
	return bHandled;
}

LTBOOL CScreenPlayer::OnLeft()
{
	CLTGUICtrl *pCtrl = GetSelectedControl();
	if (pCtrl == m_pModel) { StepModel(-1); return LTTRUE; }
	if (pCtrl == m_pColor) { StepColor(-1); return LTTRUE; }
	if (pCtrl == m_pBandwidthCycle) { StepBandwidth(-1); return LTTRUE; }

	return CBaseScreen::OnLeft();
}

LTBOOL CScreenPlayer::OnRight()
{
	CLTGUICtrl *pCtrl = GetSelectedControl();
	if (pCtrl == m_pModel) { StepModel(1); return LTTRUE; }
	if (pCtrl == m_pColor) { StepColor(1); return LTTRUE; }
	if (pCtrl == m_pBandwidthCycle) { StepBandwidth(1); return LTTRUE; }

	return CBaseScreen::OnRight();
}

LTBOOL CScreenPlayer::OnLButtonUp(int x, int y)
{
	if (GetSelectedControl() == m_pBandwidthCycle)
	{
		StepBandwidth(1);
		return LTTRUE;
	}
	return CBaseScreen::OnLButtonUp(x, y);
}

LTBOOL CScreenPlayer::OnRButtonUp(int x, int y)
{
	if (GetSelectedControl() == m_pBandwidthCycle)
	{
		StepBandwidth(-1);
		return LTTRUE;
	}
	return CBaseScreen::OnRButtonUp(x, y);
}

// As retail: the text of a choice lights up while the cursor is on one of its arrows.
LTBOOL CScreenPlayer::OnMouseMove(int x, int y)
{
	LTBOOL bHandled = CBaseScreen::OnMouseMove(x, y);
	CLTGUICtrl *pCtrl = GetSelectedControl();
	if (pCtrl != m_pModel)
		m_pModel->Select(LTFALSE);
	if (pCtrl != m_pColor)
		m_pColor->Select(LTFALSE);
	if (pCtrl == m_pModelLeft || pCtrl == m_pModelRight)
		m_pModel->Select(LTTRUE);
	else if (pCtrl == m_pColorLeft || pCtrl == m_pColorRight)
		m_pColor->Select(LTTRUE);
	return bHandled;
}

// The retail arrows go round the presets only. "Custom" comes from the custom bandwidth edit.
void CScreenPlayer::StepBandwidth(int nStep)
{
	int nBandwidth = m_pBandwidthCycle->GetSelIndex();
	if (nBandwidth >= kNumBandwidthPresets)
		nBandwidth = (nStep > 0) ? kNumBandwidthPresets - 1 : 0;
	nBandwidth = (nBandwidth + nStep + kNumBandwidthPresets) % kNumBandwidthPresets;
	m_nBandwidth = (uint8)nBandwidth;
	m_pBandwidthCycle->SetSelIndex(m_nBandwidth);
	UpdateBandwidth();
	g_pInterfaceMgr->RequestInterfaceSound(IS_CHANGE);
}

void CScreenPlayer::UpdateBandwidth()
{
	char szValue[16];
	if (m_nBandwidth >= eBandwidth_Custom)
		sprintf(szValue, "%d", g_pProfileMgr->GetCurrentProfile()->m_nBandwidthClientCustom);
	else
		sprintf(szValue, "%d", g_BandwidthClient[m_nBandwidth]);
	m_sBandwidth = szValue;
	m_pBandwidth->SetString(1, m_sBandwidth.c_str());
}

void CScreenPlayer::StepModel(int nStep)
{
	int nCount = g_pModelButeMgr->GetNumTronMPModels();
	if (m_nGameType != kGameTypeDisc || !nCount)
		return;
	m_nModel = (m_nModel + nStep + nCount) % nCount;
	UpdateChar();
	g_pInterfaceMgr->RequestInterfaceSound(IS_CHANGE);
}

void CScreenPlayer::StepColor(int nStep)
{
	const int nCount = CModelButeMgr::kNumTronMPColors;
	if (m_nGameType != kGameTypeDisc)
		return;
	m_nColor = (m_nColor + nStep + nCount) % nCount;
	UpdateChar();
	g_pInterfaceMgr->RequestInterfaceSound(IS_CHANGE);
}

void CScreenPlayer::UpdateGameType()
{
	bool bDisc = (m_nGameType == kGameTypeDisc);
	if (!bDisc)
	{
		g_pLTClient->CPrint("ScreenPlayer: the light cycle model and color choice is not ported. The choice is disabled.");
	}

	m_pModel->Enable(bDisc);
	m_pModelLeft->Enable(bDisc);
	m_pModelRight->Enable(bDisc);
	m_pColor->Enable(bDisc);
	m_pColorLeft->Enable(bDisc);
	m_pColorRight->Enable(bDisc);
	if (!bDisc)
	{
		m_pModel->SetString(RetailText(kStrPlayerModel).c_str());
		m_pColor->SetString(RetailText(kStrColor).c_str());
	}

	// The interface draws each object of its list. The flag FLAG_VISIBLE does not hide it.
	if (m_CharSFX.GetObject())
	{
		if (bDisc)
			g_pInterfaceMgr->AddInterfaceSFX(&m_CharSFX, IFX_NORMAL);
		else
			g_pInterfaceMgr->RemoveInterfaceSFX(&m_CharSFX);
	}

	if (bDisc)
		UpdateChar();
}

void CScreenPlayer::UpdateChar()
{
	const CModelButeMgr::TronMPModel* pModel = g_pModelButeMgr->GetTronMPModel(m_nModel);
	if (!pModel)
		return;

	char szName[128];
	char szText[256];
	LoadRetailString(pModel->nNameId, szName, sizeof(szName));
	if (FormatRetailText(kStrModelName, szText, sizeof(szText), szName))
		m_pModel->SetString(szText);
	LoadRetailString(g_pModelButeMgr->GetTronMPColorNameId(m_nColor), szName, sizeof(szName));
	if (FormatRetailText(kStrColorName, szText, sizeof(szText), szName))
		m_pColor->SetString(szText);

	HOBJECT hChar = m_CharSFX.GetObject();
	if (!hChar)
	{
		g_pLTClient->CPrint("ScreenPlayer: the screen has no MPBase character object. The model is not shown.");
		return;
	}

	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	SAFE_STRCPY(createStruct.m_Filename, g_pModelButeMgr->GetModelFilename(pModel->eModel));
	const std::vector<std::string>& aSkins = pModel->aSkins[m_nColor];
	for (uint32 i = 0; i < aSkins.size() && i < MAX_MODEL_TEXTURES; i++)
		SAFE_STRCPY(createStruct.m_SkinNames[i], aSkins[i].c_str());
	g_pModelButeMgr->CopyRenderStyleFilenames(pModel->eModel, &createStruct);

	g_pLTClient->SetModelAnimation(hChar, 0);
	g_pCommonLT->SetObjectFilenames(hChar, &createStruct);

	HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hChar, "Interface");
	if (hAnim == INVALID_MODEL_ANIM)
		hAnim = g_pLTClient->GetAnimIndex(hChar, "LST");
	if (hAnim == INVALID_MODEL_ANIM)
		hAnim = 0;
	g_pLTClient->SetModelAnimation(hChar, hAnim);
}
