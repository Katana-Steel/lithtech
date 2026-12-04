// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenLightCycle.cpp
//
// PURPOSE : Frame of the retail light cycle screens: title, player, tabs and Launch
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "BaseScreenLightCycle.h"
#include "LightCycleGame.h"
#include "LightCycleButeMgr.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "ProfileMgr.h"
#include "ClientUtilities.h"
#include "ClientMultiplayerMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrTitle = 9652,
		kStrLaunch = 9650,
		kStrHelpLaunch = 9651,
		kStrTabCircuit = 9629,
		kStrTabPlayerConfig = 9676,
		kStrTabCustomMaps = 9631,
		kStrTabCustomGame = 9630,
		kStrPlayerName = 3492,
		kStrHelpPlayerName = 3491,
		kStrCurrentCycle = 9760,
		kStrCycleNameFormat = 9761,
		kStrHelpCurrentCycle = 3493,
		kStrLightCycle = 9626,
		kStrSuperLightCycle = 9627,
	};

	// The retail command values of the light cycle frame (CSHELL.DLL 0x100086c8).
	enum
	{
		CMD_LC_TAB_PLAYER_CONFIG = 0x433,
		CMD_LC_TAB_CIRCUIT = 0x434,
		CMD_LC_TAB_CUSTOM_GAME = 0x435,
		CMD_LC_TAB_CUSTOM_MAPS = 0x436,
		CMD_LC_LAUNCH = 0x2a,
	};

	const char* const kLayoutTag = "ScreenBaseLightCycle";

	const eScreenID kTabScreens[CBaseScreenLightCycle::kNumTabs] =
	{
		SCREEN_ID_LIGHTCYCLE_CIRCUIT, SCREEN_ID_LIGHTCYCLE_PLAYER_CONFIG, SCREEN_ID_LIGHTCYCLE_CUSTOM_MAP, SCREEN_ID_LIGHTCYCLE_CUSTOM_GAME
	};
	const int kTabStrings[CBaseScreenLightCycle::kNumTabs] =
	{
		kStrTabCircuit, kStrTabPlayerConfig, kStrTabCustomMaps, kStrTabCustomGame
	};
	const uint32 kTabCommands[CBaseScreenLightCycle::kNumTabs] =
	{
		CMD_LC_TAB_CIRCUIT, CMD_LC_TAB_PLAYER_CONFIG, CMD_LC_TAB_CUSTOM_MAPS, CMD_LC_TAB_CUSTOM_GAME
	};

	uint32 LayoutColor(const char* sAttribute, const char* sAlphaAttribute)
	{
		LTVector vColor = g_pLayoutMgr->GetVector(kLayoutTag, sAttribute);
		float fAlpha = g_pLayoutMgr->GetFloat(kLayoutTag, sAlphaAttribute, 1.0f);
		return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	}

	// Puts the arguments at the %1!s! and %2!s! inserts of a retail string.
	std::string FormatTwo(const std::string& sFormat, const std::string& s1, const std::string& s2)
	{
		std::string sOut = sFormat;
		size_t n = sOut.find("%1!s!");
		if (n != std::string::npos) sOut.replace(n, 5, s1);
		n = sOut.find("%2!s!");
		if (n != std::string::npos) sOut.replace(n, 5, s2);
		return sOut;
	}
}

CBaseScreenLightCycle::CBaseScreenLightCycle(Tab eTab)
{
	m_eTab = eTab;
	m_pPlayerName = LTNULL;
	m_pCycleName = LTNULL;
	for (int i = 0; i < kNumTabs; i++)
		m_pTabs[i] = LTNULL;
	m_pTabFrame = LTNULL;
	m_pBodyFrame = LTNULL;
	m_pLaunch = LTNULL;
}

CBaseScreenLightCycle::~CBaseScreenLightCycle()
{
}

std::string CBaseScreenLightCycle::RetailText(int nId, bool bHelp)
{
	char szText[512];
	if (!LoadRetailString(nId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("LightCycleScreen: retail string %d is missing.", nId);
		return std::string();
	}
	if (bHelp)
		m_RetailHelp.Use(nId);
	TextColorRuns runs;
	return StripTextColorTags(szText, runs);
}

void CBaseScreenLightCycle::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	if (!m_RetailHelp.Get(dwHelpId, buffer, bufLen))
		CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

LTBOOL CBaseScreenLightCycle::Build()
{
	CreateTitle(RetailText(kStrTitle).c_str());

	m_pPlayerName = AddTextItem(" ", LTNULL, kStrHelpPlayerName, g_pLayoutMgr->GetPoint(kLayoutTag, "NamePos"), LTTRUE);
	m_RetailHelp.Use(kStrHelpPlayerName);
	m_pCycleName = AddTextItem(" ", LTNULL, kStrHelpCurrentCycle, g_pLayoutMgr->GetPoint(kLayoutTag, "CycleNamePos"), LTTRUE);
	m_RetailHelp.Use(kStrHelpCurrentCycle);

	LTRect rcTabs = g_pLayoutMgr->GetRect(kLayoutTag, "TabRect");
	LTRect rcBody = g_pLayoutMgr->GetRect(kLayoutTag, "BodyRect");
	LTRect rcTabBody = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID, "TabBodyRect");
	if (rcTabBody.right > rcTabBody.left)
		rcBody = rcTabBody;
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
		m_pTabs[i] = AddTextItem(RetailText(kTabStrings[i]).c_str(), kTabCommands[i], LTNULL, pos);
	}

	// Launch: a button as Back, with the retail texture and text of the tab layout.
	char szTex[128];
	g_pLayoutMgr->GetScreenCustomString((eScreenID)m_nScreenID, "LaunchTex", szTex, sizeof(szTex));
	HTEXTURE hLaunch = szTex[0] ? g_pInterfaceResMgr->GetTexture(szTex) : LTNULL;
	g_pLayoutMgr->GetScreenCustomString((eScreenID)m_nScreenID, "LaunchTexH", szTex, sizeof(szTex));
	HTEXTURE hLaunchH = szTex[0] ? g_pInterfaceResMgr->GetTexture(szTex) : LTNULL;
	if (!hLaunch)
	{
		hLaunch = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\menubutton_bg.dtx");
		hLaunchH = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\menubutton_bg_hl.dtx");
	}
	LTIntPt launchPos = g_pLayoutMgr->GetScreenCustomPoint((eScreenID)m_nScreenID, "LaunchPos");
	if (launchPos.x == 0 && launchPos.y == 0)
		launchPos = LTIntPt(500, 440);
	m_pLaunch = debug_new(CLTGUIButton);
	m_pLaunch->Create(CMD_LC_LAUNCH, kStrHelpLaunch, hLaunch, hLaunchH);
	m_RetailHelp.Use(kStrHelpLaunch);
	m_pLaunch->SetFont(g_pInterfaceResMgr->GetFont(g_pLayoutMgr->GetBackFont()), g_pLayoutMgr->GetBackSize());
	m_pLaunch->SetText(RetailText(kStrLaunch).c_str(), LTTRUE);
	m_pLaunch->SetColors(m_SelectedColor, m_NonSelectedColor, m_DisabledColor);
	m_pLaunch->SetBasePos(launchPos);
	m_pLaunch->SetCommandHandler(this);
	AddControl(m_pLaunch);

	m_nextPos = g_pLayoutMgr->GetScreenCustomPoint((eScreenID)m_nScreenID, "CommandPos");
	return CBaseScreen::Build();
}

void CBaseScreenLightCycle::EnableLaunch(bool bEnable)
{
	if (m_pLaunch)
		m_pLaunch->Enable(bEnable);
}

void CBaseScreenLightCycle::UpdateCycleName()
{
	CLightCycleGame& game = CLightCycleGame::Instance();
	CUserProfile* pProfile = g_pProfileMgr->GetCurrentProfile();
	std::string sName = RetailText(kStrPlayerName) + " " + (pProfile ? pProfile->m_sName : std::string());
	m_pPlayerName->SetString(sName.c_str());

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	std::string sShade = game.GetPlayerCycle();
	std::string sType;
	for (int i = 0; i < pButes->GetNumShades(); i++)
	{
		const LIGHTCYCLE_SHADE* pShade = pButes->GetShade(i);
		bool bRegular = !stricmp(pShade->szRegular, game.GetPlayerCycle().c_str());
		bool bSuper = !stricmp(pShade->szSuper, game.GetPlayerCycle().c_str());
		if (bRegular || bSuper)
		{
			sShade = RetailText(pShade->nNameId);
			sType = RetailText(bSuper ? kStrSuperLightCycle : kStrLightCycle);
			break;
		}
	}
	std::string sCycle = RetailText(kStrCurrentCycle) + " " + FormatTwo(RetailText(kStrCycleNameFormat), sShade, sType);
	m_pCycleName->SetString(sCycle.c_str());
}

void CBaseScreenLightCycle::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		// The light cycle screens follow a game that ended. The game must stop before a new one starts.
		if (g_pLTClient->IsConnected())
		{
			g_pInterfaceMgr->StartingNewGame();
			g_pLTClient->Disconnect();
		}
		// A load from another screen must not start the light cycle game.
		g_pClientMultiplayerMgr->GetServerGameOptions().m_LightCycle.Clear();

		CLightCycleGame::Instance().LoadProfile();
		UpdateCycleName();
		for (int i = 0; i < kNumTabs; i++)
		{
			bool bPorted = m_pScreenMgr->GetScreenFromID(kTabScreens[i]) != LTNULL;
			if (!bPorted)
			{
				static bool s_bLogged[kNumTabs] = {};
				if (!s_bLogged[i])
					g_pLTClient->CPrint("LightCycleScreen: the %s tab is not ported. It is disabled.", m_pScreenMgr->GetScreenName(kTabScreens[i]));
				s_bLogged[i] = true;
			}
			m_pTabs[i]->Enable(bPorted && i != m_eTab);
		}
	}
	else
	{
		CLightCycleGame::Instance().SaveProfile();
	}
	CBaseScreen::OnFocus(bFocus);
}

uint32 CBaseScreenLightCycle::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	for (int i = 0; i < kNumTabs; i++)
	{
		if (dwCommand == kTabCommands[i])
		{
			if (i != m_eTab)
				m_pScreenMgr->SetCurrentScreen(kTabScreens[i]);
			return 1;
		}
	}
	if (dwCommand == CMD_LC_LAUNCH)
	{
		UpdateData();
		OnLaunch();
		return 1;
	}
	return CBaseScreen::OnCommand(dwCommand, dwParam1, dwParam2);
}

void CBaseScreenLightCycle::Escape()
{
	// The tabs are one screen for the player: Back and Escape go to the single player menu.
	m_pScreenMgr->SetCurrentScreen(SCREEN_ID_SINGLE);
}
