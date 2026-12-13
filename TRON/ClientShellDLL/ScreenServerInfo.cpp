// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenServerInfo.cpp
//
// PURPOSE : Server Info tab of the retail join screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenServerInfo.h"
#include "ScreenCommands.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrServerName = 385,
		kStrNoServer = 3240,
		kStrGameType = 3930,
		kStrHelpRefresh = 3942,
		kStrPlayers = 3949,
		kStrAddress = 3950,
		kStrMapName = 3951,
	};

	enum
	{
		CMD_SI_REFRESH = 0x434,
	};

	const int kRowStrings[] = { kStrServerName, kStrAddress, kStrPlayers, kStrMapName, kStrGameType };
}

CScreenServerInfo::CScreenServerInfo() : CBaseScreenJoin(kTabServerInfo)
{
	m_pNoServer = LTNULL;
	m_pPlayersHeader = LTNULL;
	m_pPlayers = LTNULL;
	for (int i = 0; i < kNumRows; i++)
		m_pRows[i] = LTNULL;
}

LTBOOL CScreenServerInfo::Build()
{
	if (!CBaseScreenJoin::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;
	CreateRefreshButton(CMD_SI_REFRESH, kStrHelpRefresh, g_pLayoutMgr->GetScreenCustomPoint(eId, "RefreshPos"));

	LTIntPt leftPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "LeftColumnPos");
	LTIntPt rightPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "RightColumnPos");
	uint16 nLeftPlayerWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "LeftPlayerWidth");
	uint16 nRightPlayerWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "RightPlayerWidth");
	uint16 nLeftInfoWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "LeftInfoWidth");
	uint16 nRightInfoWidth = (uint16)g_pLayoutMgr->GetScreenCustomInt(eId, "RightInfoWidth");

	m_pNoServer = AddTextItem(RetailText(kStrNoServer).c_str(), LTNULL, LTNULL, leftPos, LTTRUE);
	m_pNoServer->Enable(LTFALSE);

	m_pPlayersHeader = AddColumnCtrl(LTNULL, LTNULL, leftPos, LTTRUE);
	m_pPlayersHeader->AddColumn(RetailText(kStrPlayers).c_str(), nLeftPlayerWidth);
	m_pPlayersHeader->AddColumn(" ", nRightPlayerWidth);
	m_pPlayersHeader->Enable(LTFALSE);
	m_pPlayers = AddList(LTIntPt(leftPos.x, leftPos.y + m_pPlayersHeader->GetBaseHeight()), (uint16)(GetPageBottom() - leftPos.y), LTTRUE,
		(uint16)(nLeftPlayerWidth + nRightPlayerWidth));

	LTIntPt rowPos = rightPos;
	for (int i = 0; i < kNumRows; i++)
	{
		m_pRows[i] = AddColumnCtrl(LTNULL, LTNULL, rowPos, LTTRUE);
		m_pRows[i]->AddColumn(RetailText(kRowStrings[i]).c_str(), nLeftInfoWidth);
		m_pRows[i]->AddColumn(" ", nRightInfoWidth, LTTRUE);
		m_pRows[i]->Enable(LTFALSE);
		rowPos.y += m_pRows[i]->GetBaseHeight();
	}
	return LTTRUE;
}

void CScreenServerInfo::ShowServer()
{
	const JoinServer* pServer = GetSelectedServer();
	m_pNoServer->Show(pServer == LTNULL);
	m_pPlayersHeader->Show(pServer != LTNULL);
	m_pPlayers->Show(pServer != LTNULL);
	for (int i = 0; i < kNumRows; i++)
		m_pRows[i]->Show(pServer != LTNULL);
	UpdateJoinButton();
	if (!pServer)
		return;

	char szPlayers[32];
	snprintf(szPlayers, sizeof(szPlayers), "%u/%u", pServer->nPlayers, pServer->nMaxPlayers);
	m_pRows[kRowName]->SetString(1, pServer->sName.c_str());
	m_pRows[kRowAddress]->SetString(1, pServer->GetAddress().c_str());
	m_pRows[kRowPlayers]->SetString(1, szPlayers);
	m_pRows[kRowMap]->SetString(1, " ");
	m_pRows[kRowGameType]->SetString(1, " ");
	g_pLTClient->CPrint("ServerInfo: the port does not query the player list, map, game type or options of %s.", pServer->GetAddress().c_str());
}

void CScreenServerInfo::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
		ShowServer();
	CBaseScreenJoin::OnFocus(bFocus);
}

uint32 CScreenServerInfo::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_SI_REFRESH)
	{
		const JoinServer* pServer = GetSelectedServer();
		if (pServer && !s_bInternet)
		{
			std::string sAddress = pServer->GetAddress();
			QueryLANServers(s_nScanPort);
			if (s_nSelected < 0)
				g_pLTClient->CPrint("ServerInfo: %s does not answer the LAN query.", sAddress.c_str());
		}
		ShowServer();
		return 1;
	}
	return CBaseScreenJoin::OnCommand(dwCommand, dwParam1, dwParam2);
}
