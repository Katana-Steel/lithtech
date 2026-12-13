// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenLightCycleCustom.cpp
//
// PURPOSE : Custom Play and Custom Settings tabs of the light cycle screens:
//           the custom configuration and the custom game start
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "BaseScreenLightCycleCustom.h"
#include "LightCycleCustomConfig.h"
#include "LightCycleGame.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrConfiguration = 9655,
		kStrCreate = 9656,
		kStrHelpCreate = 9657,
		kStrRename = 9658,
		kStrHelpRename = 9659,
		kStrDelete = 9660,
		kStrHelpDelete = 9661,
		kStrEnterName = 9662,
		kStrDeleteConfirm = 9663,
	};

	enum
	{
		CMD_LCC_CONFIG = CMD_CUSTOM + 0x40,
		CMD_LCC_CREATE,
		CMD_LCC_RENAME,
		CMD_LCC_DELETE,
	};

	const uint32 kMaxConfigNameChars = 24;
	const int kConfigHeaderWidth = 230;
	const int kConfigIndent = 20;

	CBaseScreenLightCycleCustom* GetCurrentCustomScreen()
	{
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		eScreenID eId = pMgr->GetCurrentScreenID();
		if (eId != SCREEN_ID_LIGHTCYCLE_CUSTOM_MAP && eId != SCREEN_ID_LIGHTCYCLE_CUSTOM_GAME)
			return LTNULL;
		return (CBaseScreenLightCycleCustom*)pMgr->GetScreenFromID(eId);
	}

	void ConfigNameCallBack(LTBOOL bReturn, void *pData)
	{
		CBaseScreenLightCycleCustom* pScreen = GetCurrentCustomScreen();
		if (bReturn && pScreen && pData)
			pScreen->OnConfigName((const char*)pData);
	}

	void DeleteConfigCallBack(LTBOOL bReturn, void * /*pData*/)
	{
		CBaseScreenLightCycleCustom* pScreen = GetCurrentCustomScreen();
		if (bReturn && pScreen)
			pScreen->OnDeleteConfig();
	}

	// The default configuration has no retail name. The port shows its name without the dot.
	const char* DisplayName(const std::string& sName)
	{
		return CLightCycleCustomConfig::IsDefault(sName) ? CLightCycleCustomConfig::kDefaultName + 1 : sName.c_str();
	}
}

CBaseScreenLightCycleCustom::CBaseScreenLightCycleCustom(Tab eTab) : CBaseScreenLightCycle(eTab)
{
	m_pConfig = LTNULL;
	m_nConfig = 0;
	m_pRename = LTNULL;
	m_pDelete = LTNULL;
	m_bRename = false;
}

LTBOOL CBaseScreenLightCycleCustom::Build()
{
	if (!CBaseScreenLightCycle::Build())
		return LTFALSE;

	// The retail ConfigurationPos of the frame is under the player name. The port puts the row at the top of the tab body.
	LTRect rcBody = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID, "TabBodyRect");
	LTIntPt pos(rcBody.left + kConfigIndent, rcBody.top + 2);
	m_pConfig = AddCycle(RetailText(kStrConfiguration).c_str(), LTNULL, kConfigHeaderWidth, &m_nConfig, pos);
	m_pConfig->NotifyOnChange(CMD_LCC_CONFIG, this);
	return LTTRUE;
}

void CBaseScreenLightCycleCustom::AddConfigCommands(LTIntPt pos)
{
	CLTGUITextCtrl* pCreate = AddTextItem(RetailText(kStrCreate, true).c_str(), CMD_LCC_CREATE, kStrHelpCreate, pos);
	pos.y += pCreate->GetBaseHeight();
	m_pRename = AddTextItem(RetailText(kStrRename, true).c_str(), CMD_LCC_RENAME, kStrHelpRename, pos);
	pos.y += m_pRename->GetBaseHeight();
	m_pDelete = AddTextItem(RetailText(kStrDelete, true).c_str(), CMD_LCC_DELETE, kStrHelpDelete, pos);
	m_RetailHelp.Use(kStrHelpCreate);
	m_RetailHelp.Use(kStrHelpRename);
	m_RetailHelp.Use(kStrHelpDelete);
}

void CBaseScreenLightCycleCustom::FillConfigs()
{
	CLightCycleCustomConfig::GetNames(m_ConfigNames);
	m_ConfigNames.insert(m_ConfigNames.begin(), CLightCycleCustomConfig::kDefaultName);
	if (m_ConfigNames.size() > CLTGUICycleCtrl::kMaxNumStrings)
	{
		g_pLTClient->CPrint("LightCycleScreen: %d custom configurations. The list shows the first %d.",
			(int)m_ConfigNames.size(), (int)CLTGUICycleCtrl::kMaxNumStrings);
		m_ConfigNames.resize(CLTGUICycleCtrl::kMaxNumStrings);
	}

	const std::string& sCurrent = GetLightCycleCustomConfig().GetName();
	m_pConfig->RemoveAll();
	m_nConfig = 0;
	for (size_t i = 0; i < m_ConfigNames.size(); i++)
	{
		m_pConfig->AddString(DisplayName(m_ConfigNames[i]));
		if (m_ConfigNames[i] == sCurrent)
			m_nConfig = (uint8)i;
	}
	m_pConfig->UpdateData(LTFALSE);

	bool bNamed = !CLightCycleCustomConfig::IsDefault(sCurrent);
	if (m_pRename) m_pRename->Enable(bNamed);
	if (m_pDelete) m_pDelete->Enable(bNamed);
}

void CBaseScreenLightCycleCustom::SelectConfig(const std::string& sName)
{
	CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	config.Load(sName.c_str());
	CLightCycleGame::Instance().SetCustomConfig(config.GetName().c_str());
	FillConfigs();
	LoadTab();
	UpdateData(LTFALSE);
}

void CBaseScreenLightCycleCustom::OnFocus(LTBOOL bFocus)
{
	CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	if (!bFocus)
	{
		UpdateData(LTTRUE);
		SaveTab();
		config.Save();
		CBaseScreenLightCycle::OnFocus(bFocus);
		return;
	}

	CBaseScreenLightCycle::OnFocus(bFocus);
	const std::string& sWanted = CLightCycleGame::Instance().GetCustomConfig();
	if (sWanted != config.GetName())
	{
		if (!config.Load(sWanted.c_str()))
			config.Load(CLightCycleCustomConfig::kDefaultName);
	}
	FillConfigs();
	LoadTab();
	UpdateData(LTFALSE);
}

void CBaseScreenLightCycleCustom::ShowNameEdit(bool bRename)
{
	m_bRename = bRename;
	MBCreate mb;
	mb.eType = LTMB_EDIT;
	mb.pFn = ConfigNameCallBack;
	mb.pString = bRename ? GetLightCycleCustomConfig().GetName().c_str() : "";
	mb.nMaxChars = kMaxConfigNameChars;
	mb.eInput = CLTGUIEditCtrl::kInputFileFriendly;
	g_pInterfaceMgr->ShowMessageBox(RetailText(kStrEnterName).c_str(), &mb);
}

void CBaseScreenLightCycleCustom::OnConfigName(const char* szName)
{
	if (!szName || !szName[0])
		return;
	CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	UpdateData(LTTRUE);
	SaveTab();
	if (m_bRename)
	{
		if (!config.Rename(szName))
			return;
	}
	else
	{
		config.Save();
		if (!config.Create(szName))
			return;
	}
	SelectConfig(config.GetName());
}

void CBaseScreenLightCycleCustom::OnDeleteConfig()
{
	if (!GetLightCycleCustomConfig().Delete())
		return;
	SelectConfig(CLightCycleCustomConfig::kDefaultName);
}

uint32 CBaseScreenLightCycleCustom::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_LCC_CONFIG:
		{
			m_pConfig->UpdateData(LTTRUE);
			if (m_nConfig >= m_ConfigNames.size())
				return 0;
			std::string sName = m_ConfigNames[m_nConfig];
			UpdateData(LTTRUE);
			SaveTab();
			GetLightCycleCustomConfig().Save();
			SelectConfig(sName);
		}
		break;
	case CMD_LCC_CREATE:
		ShowNameEdit(false);
		break;
	case CMD_LCC_RENAME:
		ShowNameEdit(true);
		break;
	case CMD_LCC_DELETE:
		{
			MBCreate mb;
			mb.eType = LTMB_YESNO;
			mb.pFn = DeleteConfigCallBack;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrDeleteConfirm).c_str(), &mb);
		}
		break;
	default:
		return CBaseScreenLightCycle::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}

void CBaseScreenLightCycleCustom::OnLaunch()
{
	SaveTab();
	GetLightCycleCustomConfig().Save();
	CLightCycleGame::Instance().StartCustom();
}
