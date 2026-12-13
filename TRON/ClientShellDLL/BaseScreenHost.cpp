// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenHost.cpp
//
// PURPOSE : Frame of the retail host screens: server configurations, tabs and Launch
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "BaseScreenHost.h"
#include "HostConfig.h"
#include "RetailStrings.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "ProfileMgr.h"

#include <algorithm>

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrTitle = 32,
		kStrLaunch = 409,
		kStrHelpLaunch = 530,
		kStrConfiguration = 3912,
		kStrHelpConfiguration = 3913,
		kStrTabConnection = 3917,
		kStrGameType = 3920,
		kStrDiscArena = 3921,
		kStrDiscTournament = 3922,
		kStrLightCycles = 3923,
		kStrCreate = 3932,
		kStrHelpCreate = 3933,
		kStrRename = 3934,
		kStrHelpRename = 3935,
		kStrDelete = 3936,
		kStrHelpDelete = 3937,
		kStrEnterName = 3938,
		kStrDeleteConfirm = 3939,
		kStrConfigTitle = 3986,
	};

	// The retail command values of the host frame.
	enum
	{
		CMD_HOST_SELECT_CONFIG = 0x432,
		CMD_HOST_TAB = 0x433,
		CMD_HOST_CREATE = 0x436,
		CMD_HOST_RENAME = 0x437,
		CMD_HOST_DELETE = 0x438,
		CMD_HOST_LAUNCH = 0x2a,
	};

	const char* const kLayoutTag = "ScreenHost";
	const uint32 kMaxConfigNameChars = 24;

	const eScreenID kTabScreens[CBaseScreenHost::kNumTabs] =
	{
		SCREEN_ID_HOST_CONNECTION, SCREEN_ID_HOST_GAME, SCREEN_ID_HOST_MAPS
	};

	CBaseScreenHost* GetCurrentHostScreen()
	{
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		eScreenID eId = pMgr->GetCurrentScreenID();
		for (int i = 0; i < CBaseScreenHost::kNumTabs; i++)
		{
			if (eId == kTabScreens[i])
				return (CBaseScreenHost*)pMgr->GetScreenFromID(eId);
		}
		return LTNULL;
	}

	void ConfigNameCallBack(LTBOOL bReturn, void *pData)
	{
		CBaseScreenHost* pScreen = GetCurrentHostScreen();
		if (bReturn && pScreen && pData)
			pScreen->OnConfigName((const char*)pData);
	}

	void DeleteConfigCallBack(LTBOOL bReturn, void *pData)
	{
		CBaseScreenHost* pScreen = GetCurrentHostScreen();
		if (bReturn && pScreen)
			pScreen->OnDeleteConfig();
	}

	uint32 LayoutColor(const char* sAttribute, const char* sAlphaAttribute)
	{
		LTVector vColor = g_pLayoutMgr->GetVector(kLayoutTag, sAttribute);
		float fAlpha = g_pLayoutMgr->GetFloat(kLayoutTag, sAlphaAttribute, 1.0f);
		return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	}
}

CBaseScreenHost::CBaseScreenHost(Tab eTab)
{
	m_eTab = eTab;
	m_nColumnWidth = 0;
	m_nFirstTabControl = 0;
	m_bRename = false;
	m_pConfigText = LTNULL;
	m_pGameTypeText = LTNULL;
	for (int i = 0; i < kNumTabs; i++)
		m_pTabs[i] = LTNULL;
	m_pTabFrame = LTNULL;
	m_pBodyFrame = LTNULL;
	m_pLaunch = LTNULL;
	m_pListFrame = LTNULL;
	m_pConfigList = LTNULL;
	m_pRename = LTNULL;
	m_pDelete = LTNULL;
}

CBaseScreenHost::~CBaseScreenHost()
{
}

std::string CBaseScreenHost::RetailText(int nId, bool bHelpId)
{
	char szText[256];
	if (!LoadRetailString(nId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("HostScreen: retail string %d is missing.", nId);
		return std::string();
	}
	if (bHelpId)
		UseRetailHelp(nId);
	return szText;
}

void CBaseScreenHost::UseRetailHelp(uint32 nHelpId)
{
	if (std::find(m_RetailHelp.begin(), m_RetailHelp.end(), nHelpId) == m_RetailHelp.end())
		m_RetailHelp.push_back(nHelpId);
}

void CBaseScreenHost::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	bool bRetail = std::find(m_RetailHelp.begin(), m_RetailHelp.end(), dwHelpId) != m_RetailHelp.end();
	if (bRetail && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

LTIntPt CBaseScreenHost::GetTabCommandPos() const
{
	return g_pLayoutMgr->GetScreenCustomPoint((eScreenID)m_nScreenID, "CommandPos");
}

LTBOOL CBaseScreenHost::Build()
{
	CreateTitle(RetailText(kStrTitle).c_str());
	m_nColumnWidth = g_pLayoutMgr->GetInt(kLayoutTag, "ColumnWidth", 200);

	m_pConfigText = AddTextItem(" ", LTNULL, LTNULL, g_pLayoutMgr->GetPoint(kLayoutTag, "ConfigurationPos"), LTTRUE);
	m_pGameTypeText = AddTextItem(" ", LTNULL, LTNULL, g_pLayoutMgr->GetPoint(kLayoutTag, "GameTypePos"), LTTRUE);

	// The tab of this screen and the page under it. Retail draws them before the tab texts.
	LTRect rcTabs = g_pLayoutMgr->GetRect(kLayoutTag, "TabRect");
	LTRect rcBody = g_pLayoutMgr->GetRect(kLayoutTag, "BodyRect");
	uint32 nTabColor = LayoutColor("TabColor", "TabAlpha");
	int nTabWidth = (rcTabs.right - rcTabs.left) / kNumTabs;
	int nTabLeft = rcTabs.left + m_eTab * nTabWidth;

	m_pTabFrame = debug_new(CLTGUIFrame);
	m_pTabFrame->Create(nTabColor, (uint16)(nTabWidth + 10), (uint16)(rcBody.top - rcTabs.top + 5));
	m_pTabFrame->SetBasePos(LTIntPt(nTabLeft - 10, rcTabs.top - 5));
	m_pTabFrame->Enable(LTFALSE);
	AddControl(m_pTabFrame);

	m_pBodyFrame = debug_new(CLTGUIFrame);
	m_pBodyFrame->Create(nTabColor, (uint16)(rcBody.right - rcBody.left), (uint16)(rcBody.bottom - rcBody.top + 5));
	m_pBodyFrame->SetBasePos(LTIntPt(rcBody.left, rcBody.top - 5));
	m_pBodyFrame->Enable(LTFALSE);
	AddControl(m_pBodyFrame);

	for (int i = 0; i < kNumTabs; i++)
	{
		LTIntPt pos(rcTabs.left + i * nTabWidth, rcTabs.top);
		m_pTabs[i] = AddTextItem(RetailText(kStrTabConnection + i).c_str(), CMD_HOST_TAB + i, LTNULL, pos);
	}

	// Launch: a button as Back, with the retail texture and text.
	char szTex[128];
	g_pLayoutMgr->GetString(kLayoutTag, "LaunchTex", szTex, sizeof(szTex));
	HTEXTURE hLaunch = g_pInterfaceResMgr->GetTexture(szTex);
	g_pLayoutMgr->GetString(kLayoutTag, "LaunchTexH", szTex, sizeof(szTex));
	HTEXTURE hLaunchH = g_pInterfaceResMgr->GetTexture(szTex);
	m_pLaunch = debug_new(CLTGUIButton);
	m_pLaunch->Create(CMD_HOST_LAUNCH, kStrHelpLaunch, hLaunch, hLaunchH);
	UseRetailHelp(kStrHelpLaunch);
	m_pLaunch->SetFont(g_pInterfaceResMgr->GetFont(g_pLayoutMgr->GetBackFont()), g_pLayoutMgr->GetBackSize());
	m_pLaunch->SetText(RetailText(kStrLaunch).c_str(), LTTRUE);
	m_pLaunch->SetColors(m_SelectedColor, m_NonSelectedColor, m_DisabledColor);
	m_pLaunch->SetBasePos(g_pLayoutMgr->GetPoint(kLayoutTag, "LaunchPos"));
	m_pLaunch->SetCommandHandler(this);
	AddControl(m_pLaunch);

	// The list of server configurations, in a frame.
	LTRect rcAvail = g_pLayoutMgr->GetRect(kLayoutTag, "AvailRect");
	m_pListFrame = debug_new(CLTGUIFrame);
	m_pListFrame->Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame_solid.dtx"),
		(uint16)(rcAvail.right - rcAvail.left), (uint16)(rcAvail.bottom - rcAvail.top));
	m_pListFrame->SetBasePos(LTIntPt(rcAvail.left, rcAvail.top));
	m_pListFrame->Enable(LTFALSE);
	AddControl(m_pListFrame);

	m_pConfigList = AddList(LTIntPt(rcAvail.left, rcAvail.top), (uint16)(rcAvail.bottom - rcAvail.top),
		LTTRUE, (uint16)(rcAvail.right - rcAvail.left - 32));
	m_pConfigList->SetIndent(LTIntPt(5, 5));
	m_pConfigList->SetFrameWidth(1);

	AddTextItem(RetailText(kStrConfigTitle).c_str(), LTNULL, LTNULL, g_pLayoutMgr->GetPoint(kLayoutTag, "ConfigTitlePos"), LTTRUE);

	LTIntPt cmdPos = g_pLayoutMgr->GetPoint(kLayoutTag, "CommandPos");
	CLTGUITextCtrl* pCreate = AddTextItem(RetailText(kStrCreate).c_str(), CMD_HOST_CREATE, kStrHelpCreate, cmdPos);
	UseRetailHelp(kStrHelpCreate);
	cmdPos.y += pCreate->GetBaseHeight();
	m_pRename = AddTextItem(RetailText(kStrRename).c_str(), CMD_HOST_RENAME, kStrHelpRename, cmdPos);
	UseRetailHelp(kStrHelpRename);
	cmdPos.y += m_pRename->GetBaseHeight();
	m_pDelete = AddTextItem(RetailText(kStrDelete).c_str(), CMD_HOST_DELETE, kStrHelpDelete, cmdPos);
	UseRetailHelp(kStrHelpDelete);
	UseRetailHelp(kStrHelpConfiguration);

	// The tab screens put their controls after this point.
	m_nextPos = GetTabCommandPos();

	LTBOOL bBuilt = CBaseScreen::Build();
	// CBaseScreen::Build adds Back. The controls of the tab come after it.
	m_nFirstTabControl = (uint16)m_controlArray.size();
	return bBuilt;
}

void CBaseScreenHost::FillConfigList()
{
	m_pConfigList->RemoveAll();
	CHostConfig::GetNames(m_ConfigNames);
	const std::string& sCurrent = GetHostConfig().GetName();
	uint16 nSelect = CLTGUIListCtrl::kNoSelection;
	for (size_t i = 0; i < m_ConfigNames.size(); i++)
	{
		CLTGUITextCtrl* pItem = CreateTextItem(m_ConfigNames[i].c_str(), CMD_HOST_SELECT_CONFIG, kStrHelpConfiguration);
		uint16 nIndex = m_pConfigList->AddControl(pItem);
		if (!stricmp(m_ConfigNames[i].c_str(), sCurrent.c_str()))
			nSelect = nIndex;
	}
	if (nSelect != CLTGUIListCtrl::kNoSelection)
		m_pConfigList->SetSelection(nSelect);

	bool bHasConfig = !sCurrent.empty();
	m_pRename->Enable(bHasConfig);
	m_pDelete->Enable(bHasConfig);
	// The Tron disc and light cycle game types do not exist in the port, so Launch cannot start a retail game.
	m_pLaunch->Enable(LTFALSE);
	static bool s_bLaunchLogged = false;
	if (!s_bLaunchLogged)
		g_pLTClient->CPrint("HostScreen: Launch is disabled. The Tron disc and light cycle game types are not ported.");
	s_bLaunchLogged = true;
	for (int i = 0; i < kNumTabs; i++)
	{
		bool bPorted = m_pScreenMgr->GetScreenFromID(kTabScreens[i]) != LTNULL;
		if (!bPorted)
		{
			static bool s_bLogged[kNumTabs] = {};
			if (!s_bLogged[i])
				g_pLTClient->CPrint("HostScreen: the %s tab is not ported. It is disabled.", m_pScreenMgr->GetScreenName(kTabScreens[i]));
			s_bLogged[i] = true;
		}
		m_pTabs[i]->Enable(bHasConfig && bPorted && i != m_eTab);
	}
}

void CBaseScreenHost::UpdateInfoTexts()
{
	CHostConfig& config = GetHostConfig();
	char szText[256];
	FormatRetailText(kStrConfiguration, szText, sizeof(szText), config.GetName().c_str());
	m_pConfigText->SetString(szText);

	int nGameTypeStr = kStrDiscArena;
	switch (config.m_nGameType)
	{
	case kHostGameDiscArena: nGameTypeStr = kStrDiscArena; break;
	case kHostGameDiscTournament: nGameTypeStr = kStrDiscTournament; break;
	case kHostGameLightCycles: nGameTypeStr = kStrLightCycles; break;
	default:
		g_pLTClient->CPrint("HostScreen: unknown game type %d in %s. It shows as Disc Arena.", config.m_nGameType, config.GetName().c_str());
		break;
	}
	FormatRetailText(kStrGameType, szText, sizeof(szText), RetailText(nGameTypeStr).c_str());
	m_pGameTypeText->SetString(szText);
}

void CBaseScreenHost::SelectConfig(const char* sName)
{
	CHostConfig& config = GetHostConfig();
	if (!config.GetName().empty())
		config.Save();
	config.Load(sName);

	CUserProfile* pProfile = g_pProfileMgr->GetCurrentProfile();
	pProfile->m_sServerConfig = config.GetName();
	pProfile->Save();

	FillConfigList();
	UpdateInfoTexts();
	LoadTab();
	EnableTabControls();
}

void CBaseScreenHost::EnableTabControls()
{
	if (!GetHostConfig().GetName().empty())
		return;
	for (uint16 i = m_nFirstTabControl; i < m_controlArray.size(); i++)
	{
		if (m_controlArray[i] != &s_BackArrow)
			m_controlArray[i]->Enable(LTFALSE);
	}
}

void CBaseScreenHost::OnFocus(LTBOOL bFocus)
{
	CHostConfig& config = GetHostConfig();
	if (bFocus)
	{
			CUserProfile* pProfile = g_pProfileMgr->GetCurrentProfile();
		if (config.GetName().empty() || stricmp(config.GetName().c_str(), pProfile->m_sServerConfig.c_str()))
		{
			std::vector<std::string> names;
			CHostConfig::GetNames(names);
			std::string sName = pProfile->m_sServerConfig;
			bool bFound = std::find(names.begin(), names.end(), sName) != names.end();
			if (!bFound && names.empty() && !sName.empty())
			{
				g_pLTClient->CPrint("HostScreen: ServerData has no configuration. It gets %s, the configuration of the profile.", sName.c_str());
				config.Create(sName.c_str());
			}
			else if (!bFound)
			{
				if (!sName.empty())
					g_pLTClient->CPrint("HostScreen: the profile names the configuration %s, but ServerData does not have it.", sName.c_str());
				sName = names.empty() ? std::string() : names[0];
			}
			config.Load(sName.c_str());
			pProfile->m_sServerConfig = config.GetName();
		}
		FillConfigList();
		UpdateInfoTexts();
		LoadTab();
		EnableTabControls();
		UpdateData(LTFALSE);
	}
	else
	{
		UpdateData();
		SaveTab();
		config.Save();
	}
	CBaseScreen::OnFocus(bFocus);

	if (bFocus && !config.GetName().empty())
	{
		// The first control of the tab, as retail.
		SetSelection(m_nFirstTabControl, LTTRUE);
	}
}

void CBaseScreenHost::ShowNameEdit(bool bRename)
{
	m_bRename = bRename;
	MBCreate mb;
	mb.eType = LTMB_EDIT;
	mb.pFn = ConfigNameCallBack;
	mb.pString = bRename ? GetHostConfig().GetName().c_str() : "";
	mb.nMaxChars = kMaxConfigNameChars;
	mb.eInput = CLTGUIEditCtrl::kInputFileFriendly;
	g_pInterfaceMgr->ShowMessageBox(RetailText(kStrEnterName).c_str(), &mb);
}

void CBaseScreenHost::OnConfigName(const char* sName)
{
	if (!sName || !sName[0])
		return;
	CHostConfig& config = GetHostConfig();
	if (m_bRename)
	{
		UpdateData();
		SaveTab();
		if (!config.Rename(sName))
			return;
	}
	else
	{
		if (!config.GetName().empty())
		{
			UpdateData();
			SaveTab();
			config.Save();
		}
		if (!config.Create(sName))
			return;
	}
	SelectConfig(config.GetName().c_str());
}

void CBaseScreenHost::OnDeleteConfig()
{
	if (!GetHostConfig().Delete())
		return;
	std::vector<std::string> names;
	CHostConfig::GetNames(names);
	SelectConfig(names.empty() ? "" : names[0].c_str());
}

uint32 CBaseScreenHost::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_HOST_SELECT_CONFIG:
		{
			uint16 nIndex = m_pConfigList->GetSelectedIndex();
			if (nIndex >= m_ConfigNames.size())
				return 0;
			std::string sName = m_ConfigNames[nIndex];
			UpdateData();
			SaveTab();
			SelectConfig(sName.c_str());
		}
		break;
	case CMD_HOST_TAB + kTabConnection:
	case CMD_HOST_TAB + kTabGame:
	case CMD_HOST_TAB + kTabMaps:
		{
			int nTab = dwCommand - CMD_HOST_TAB;
			if (nTab != m_eTab)
				m_pScreenMgr->SetCurrentScreen(kTabScreens[nTab]);
		}
		break;
	case CMD_HOST_CREATE:
		ShowNameEdit(false);
		break;
	case CMD_HOST_RENAME:
		ShowNameEdit(true);
		break;
	case CMD_HOST_DELETE:
		{
			MBCreate mb;
			mb.eType = LTMB_YESNO;
			mb.pFn = DeleteConfigCallBack;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrDeleteConfirm).c_str(), &mb);
		}
		break;
	default:
		return CBaseScreen::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}

void CBaseScreenHost::Escape()
{
	// The tabs are one screen for the player: Back and Escape go to the multiplayer menu.
	m_pScreenMgr->SetCurrentScreen(SCREEN_ID_MULTI);
}
