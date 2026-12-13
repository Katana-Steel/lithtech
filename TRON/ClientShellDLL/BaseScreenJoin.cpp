// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenJoin.cpp
//
// PURPOSE : Frame of the retail join screens: tabs, Join button and the found servers
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "BaseScreenJoin.h"
#include "RetailStrings.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "ClientMultiplayerMgr.h"
#include "MissionMgr.h"
#include "GameClientShell.h"

#include <algorithm>

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrTitle = 31,
		kStrJoin = 503,
		kStrHelpJoin = 525,
		kStrTabServerList = 3940,
		kStrEndCurrentGame = 690,
	};

	// The retail command values of the join frame.
	enum
	{
		CMD_JOIN_TAB = 0x432,
		CMD_JOIN_JOIN = 0x1f,
	};

	// Retail reads the frame attributes of both tabs from [ScreenJoinServerList].
	const eScreenID kLayoutScreen = SCREEN_ID_JOIN_SERVER_LIST;

	const eScreenID kTabScreens[CBaseScreenJoin::kNumTabs] = { SCREEN_ID_JOIN_SERVER_LIST, SCREEN_ID_SERVER_INFO };

	CBaseScreenJoin* GetCurrentJoinScreen()
	{
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		eScreenID eId = pMgr->GetCurrentScreenID();
		for (int i = 0; i < CBaseScreenJoin::kNumTabs; i++)
		{
			if (eId == kTabScreens[i])
				return (CBaseScreenJoin*)pMgr->GetScreenFromID(eId);
		}
		return LTNULL;
	}

	std::string s_sJoinAddress;

	void EndGameCallBack(LTBOOL bReturn, void *pData)
	{
		CBaseScreenJoin* pScreen = GetCurrentJoinScreen();
		if (bReturn && pScreen)
			pScreen->JoinAddress(s_sJoinAddress);
	}

	uint32 LayoutColor(const char* sAttribute, const char* sAlphaAttribute)
	{
		LTVector vColor = g_pLayoutMgr->GetScreenCustomVector(kLayoutScreen, sAttribute);
		float fAlpha = g_pLayoutMgr->GetScreenCustomFloat(kLayoutScreen, sAlphaAttribute);
		return SET_ARGB((uint8)(fAlpha * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	}

	bool IsCurrentGame(const JoinServer& server)
	{
		return IsMultiplayerGame() && g_pClientMultiplayerMgr->CheckServerAddress(server.sHost.c_str(), server.nPort);
	}
}

std::vector<JoinServer> CBaseScreenJoin::s_Servers;
int CBaseScreenJoin::s_nSelected = -1;
std::string CBaseScreenJoin::s_sSelectedAddress;
bool CBaseScreenJoin::s_bInternet = false;
uint16 CBaseScreenJoin::s_nScanPort = 27888;

std::string JoinServer::GetAddress() const
{
	char szAddress[128];
	snprintf(szAddress, sizeof(szAddress), "%s:%u", sHost.c_str(), nPort);
	return szAddress;
}

CBaseScreenJoin::CBaseScreenJoin(Tab eTab)
{
	m_eTab = eTab;
	for (int i = 0; i < kNumTabs; i++)
		m_pTabs[i] = LTNULL;
	m_pTabFrame = LTNULL;
	m_pBodyFrame = LTNULL;
	m_pJoin = LTNULL;
}

CBaseScreenJoin::~CBaseScreenJoin()
{
}

std::string CBaseScreenJoin::RetailText(int nId, bool bHelpId)
{
	char szText[256];
	if (!LoadRetailString(nId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("JoinScreen: retail string %d is missing.", nId);
		return std::string();
	}
	if (bHelpId)
		UseRetailHelp(nId);
	return szText;
}

void CBaseScreenJoin::UseRetailHelp(uint32 nHelpId)
{
	if (std::find(m_RetailHelp.begin(), m_RetailHelp.end(), nHelpId) == m_RetailHelp.end())
		m_RetailHelp.push_back(nHelpId);
}

void CBaseScreenJoin::GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen)
{
	bool bRetail = std::find(m_RetailHelp.begin(), m_RetailHelp.end(), dwHelpId) != m_RetailHelp.end();
	if (bRetail && LoadRetailString(dwHelpId, buffer, bufLen))
		return;
	CBaseScreen::GetHelpString(dwHelpId, nControlIndex, buffer, bufLen);
}

CLTGUIButton* CBaseScreenJoin::CreateRefreshButton(uint32 nCommand, uint32 nHelpId, LTIntPt pos)
{
	CLTGUIButton* pButton = debug_new(CLTGUIButton);
	pButton->Create(nCommand, nHelpId,
		g_pInterfaceResMgr->GetTexture("interface\\icons\\refresh_normal.dtx"),
		g_pInterfaceResMgr->GetTexture("interface\\icons\\refresh_selected.dtx"),
		g_pInterfaceResMgr->GetTexture("interface\\icons\\refresh_disabled.dtx"));
	UseRetailHelp(nHelpId);
	pButton->SetBasePos(pos);
	pButton->SetCommandHandler(this);
	AddControl(pButton);
	return pButton;
}

LTBOOL CBaseScreenJoin::Build()
{
	CreateTitle(RetailText(kStrTitle).c_str());

	// The tab of this screen and the page under it.
	LTRect rcTabs = g_pLayoutMgr->GetScreenCustomRect(kLayoutScreen, "TabRect");
	LTRect rcBody = g_pLayoutMgr->GetScreenCustomRect(kLayoutScreen, "BodyRect");
	uint32 nTabColor = LayoutColor("TabColor", "TabAlpha");
	int nTabWidth = (rcTabs.right - rcTabs.left) / kNumTabs;
	int nTabLeft = rcTabs.left + m_eTab * nTabWidth;

	m_pTabFrame = debug_new(CLTGUIFrame);
	m_pTabFrame->Create(nTabColor, (uint16)(nTabWidth + 10), (uint16)(rcBody.top - rcTabs.top + 5));
	m_pTabFrame->SetBasePos(LTIntPt(nTabLeft - 10, rcTabs.top - 5));
	m_pTabFrame->Enable(LTFALSE);
	AddControl(m_pTabFrame);

	m_pBodyFrame = debug_new(CLTGUIFrame);
	m_pBodyFrame->Create(nTabColor, (uint16)(rcBody.right - rcBody.left), (uint16)(rcBody.bottom - rcBody.top));
	m_pBodyFrame->SetBasePos(LTIntPt(rcBody.left, rcBody.top));
	m_pBodyFrame->Enable(LTFALSE);
	AddControl(m_pBodyFrame);

	for (int i = 0; i < kNumTabs; i++)
	{
		LTIntPt pos(rcTabs.left + i * nTabWidth, rcTabs.top);
		m_pTabs[i] = AddTextItem(RetailText(kStrTabServerList + i).c_str(), CMD_JOIN_TAB + i, LTNULL, pos);
		m_pTabs[i]->SetFixedWidth((uint16)nTabWidth);
		m_pTabs[i]->Enable(i != m_eTab);
	}

	char szTex[128];
	g_pLayoutMgr->GetScreenCustomString(kLayoutScreen, "LaunchTex", szTex, sizeof(szTex));
	HTEXTURE hJoin = g_pInterfaceResMgr->GetTexture(szTex);
	g_pLayoutMgr->GetScreenCustomString(kLayoutScreen, "LaunchTexH", szTex, sizeof(szTex));
	HTEXTURE hJoinH = g_pInterfaceResMgr->GetTexture(szTex);
	m_pJoin = debug_new(CLTGUIButton);
	m_pJoin->Create(CMD_JOIN_JOIN, kStrHelpJoin, hJoin, hJoinH);
	UseRetailHelp(kStrHelpJoin);
	m_pJoin->SetFont(g_pInterfaceResMgr->GetFont(g_pLayoutMgr->GetBackFont()), g_pLayoutMgr->GetBackSize());
	m_pJoin->SetText(RetailText(kStrJoin).c_str(), LTTRUE);
	m_pJoin->SetColors(m_SelectedColor, m_NonSelectedColor, m_DisabledColor);
	m_pJoin->SetBasePos(g_pLayoutMgr->GetScreenCustomPoint(kLayoutScreen, "LaunchPos"));
	m_pJoin->SetCommandHandler(this);
	AddControl(m_pJoin);

	static bool s_bLogged = false;
	if (!s_bLogged)
		g_pLTClient->CPrint("JoinScreen: the GameSpy logo (GameSpyPos) is not drawn. The port has no GameSpy server directory.");
	s_bLogged = true;

	return CBaseScreen::Build();
}

void CBaseScreenJoin::UpdateJoinButton()
{
	m_pJoin->Enable(GetSelectedServer() != LTNULL);
}

void CBaseScreenJoin::SelectServer(int nServer)
{
	s_nSelected = (nServer >= 0 && nServer < (int)s_Servers.size()) ? nServer : -1;
	s_sSelectedAddress = s_nSelected >= 0 ? s_Servers[s_nSelected].GetAddress() : std::string();
}

const JoinServer* CBaseScreenJoin::GetSelectedServer()
{
	if (s_nSelected < 0 || s_nSelected >= (int)s_Servers.size())
		return LTNULL;
	return &s_Servers[s_nSelected];
}

bool CBaseScreenJoin::QueryLANServers(uint16 nPort)
{
	s_Servers.clear();
	s_nSelected = -1;

	LTRESULT res = g_pLTClient->AddInternetDriver();
	if (res == LT_ERROR)
	{
		g_pLTClient->CPrint("JoinScreen: the network driver does not start. No LAN query.");
		return false;
	}
	bool bOk = false;
	if (g_pClientMultiplayerMgr->SetService())
	{
		char szQuery[16];
		snprintf(szQuery, sizeof(szQuery), "*:%u", nPort);
		NetSession* pList = LTNULL;
		if (g_pLTClient->GetSessionList(pList, szQuery) == LT_OK)
		{
			bOk = true;
			for (NetSession* pSession = pList; pSession; pSession = pSession->m_pNext)
			{
				JoinServer server;
				server.sName = pSession->m_sName;
				server.sHost = pSession->m_HostIP;
				server.nPort = pSession->m_HostPort;
				server.nPlayers = pSession->m_dwCurConnections;
				server.nMaxPlayers = pSession->m_dwMaxConnections;
				server.bPassword = pSession->m_bHasPassword;
				server.nGameType = pSession->m_nGameType;
				server.nPing = pSession->m_Ping;
				s_Servers.push_back(server);
			}
			if (pList)
				g_pLTClient->FreeSessionList(pList);
		}
		else
			g_pLTClient->CPrint("JoinScreen: the LAN query on port %u fails.", nPort);
	}
	else
		g_pLTClient->CPrint("JoinScreen: the TCP/IP service is missing. No LAN query.");

	if (res != LT_ALREADYEXISTS)
		g_pLTClient->RemoveInternetDriver();
	for (size_t i = 0; i < s_Servers.size(); i++)
	{
		if (s_Servers[i].GetAddress() == s_sSelectedAddress)
			s_nSelected = (int)i;
	}
	return bOk;
}

void CBaseScreenJoin::JoinSelected()
{
	const JoinServer* pServer = GetSelectedServer();
	if (!pServer)
		return;

	if (IsCurrentGame(*pServer))
	{
		if (g_pGameClientShell->IsWorldLoaded() && g_pLTClient->GetClientObject())
			g_pInterfaceMgr->ChangeState(GS_PLAYING);
		return;
	}
	if (g_pGameClientShell->IsWorldLoaded())
	{
		s_sJoinAddress = pServer->GetAddress();
		MBCreate mb;
		mb.eType = LTMB_YESNO;
		mb.pFn = EndGameCallBack;
		g_pInterfaceMgr->ShowMessageBox(RetailText(kStrEndCurrentGame).c_str(), &mb);
		return;
	}
	JoinAddress(pServer->GetAddress());
}

void CBaseScreenJoin::JoinAddress(const std::string& sAddress)
{
	g_pLTClient->CPrint("JoinScreen: join %s. The Tron disc and light cycle game types are not ported.", sAddress.c_str());
	bool bOk = g_pClientMultiplayerMgr->SetupClient(sAddress.c_str(), "", "");
	bOk = bOk && g_pMissionMgr->StartGameAsClient();
	if (!bOk)
		g_pInterfaceMgr->LoadFailed();
}

uint32 CBaseScreenJoin::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_JOIN_TAB + kTabServerList:
	case CMD_JOIN_TAB + kTabServerInfo:
		{
			int nTab = dwCommand - CMD_JOIN_TAB;
			if (nTab != m_eTab)
				m_pScreenMgr->SetCurrentScreen(kTabScreens[nTab]);
		}
		break;
	case CMD_JOIN_JOIN:
		JoinSelected();
		break;
	default:
		return CBaseScreen::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}

void CBaseScreenJoin::Escape()
{
	// The tabs are one screen for the player: Back and Escape go to the multiplayer menu.
	m_pScreenMgr->SetCurrentScreen(SCREEN_ID_MULTI);
}
