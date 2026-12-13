// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenJoinServerList.cpp
//
// PURPOSE : Server List tab of the retail join screens (Internet and LAN)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenJoinServerList.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"

#include <algorithm>

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrServerName = 385,
		kStrPlayers = 386,
		kStrPing = 387,
		kStrMap = 389,
		kStrStatusIdle = 3436,
		kStrStatusQuerying = 3438,
		kStrPingAny = 3439,
		kStrPlayersAny = 3443,
		kStrPlayersOne = 3444,
		kStrPlayersNotFull = 3445,
		kStrPlayersSome = 3446,
		kStrFilters = 3449,
		kStrTypeAny = 3450,
		kStrDiscArena = 3451,
		kStrPlayersLabel = 3455,
		kStrTypeLabel = 3454,
		kStrHelpRefresh = 3942,
		kStrHelpSortName = 3943,
		kStrHelpSortPing = 3944,
		kStrHelpSortPlayers = 3945,
		kStrType = 3946,
		kStrHelpSortType = 3947,
		kStrHelpSortMap = 3948,
		kStrJoinIP = 3954,
		kStrHelpJoinIP = 3955,
		kStrPort = 3956,
		kStrHelpPort = 3957,
	};

	// The retail command values of the server list.
	enum
	{
		CMD_SL_REFRESH = 0x434,
		CMD_SL_SORT_NAME = 0x435,
		CMD_SL_SORT_PING,
		CMD_SL_SORT_PLAYERS,
		CMD_SL_SORT_TYPE,
		CMD_SL_SORT_MAP,
		CMD_SL_JOIN_IP = 0x43b,
		CMD_SL_PORT = 0x43c,
		CMD_SL_PING_FILTER = 0x43d,
		CMD_SL_PLAYER_FILTER = 0x43e,
		CMD_SL_TYPE_FILTER = 0x43f,
		CMD_SL_SELECT_SERVER = CMD_CUSTOM + 1,
	};

	const uint8 kHeaderFontSize = 14;
	const uint8 kFirstRetailGameType = 5;
	const int kPingLimits[] = { 0, 100, 200, 400 };
	enum { kPlayersAny, kPlayersNotFull, kPlayersOneOrMore, kPlayersSome };

	const char* const kColumnAttributes[CScreenJoinServerList::kNumColumns] =
	{
		"LockColumn", "DedicatedColumn", "NameColumn", "PingColumn", "PlayersColumn", "TypeColumn", "MapColumn"
	};

	CScreenJoinServerList* GetServerListScreen()
	{
		return (CScreenJoinServerList*)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_JOIN_SERVER_LIST);
	}

	void EditAddressCallBack(LTBOOL bReturn, void *pData)
	{
		if (bReturn && pData && GetServerListScreen())
			GetServerListScreen()->OnEditAddress((const char*)pData);
	}

	void EditPortCallBack(LTBOOL bReturn, void *pData)
	{
		if (bReturn && pData && GetServerListScreen())
			GetServerListScreen()->OnEditPort((const char*)pData);
	}
}

CScreenJoinServerList::CScreenJoinServerList() : CBaseScreenJoin(kTabServerList)
{
	memset(m_nColumnX, 0, sizeof(m_nColumnX));
	m_nSortColumn = kColName;
	m_bSortUp = true;
	m_nPingFilter = 0;
	m_nPlayerFilter = 0;
	m_nTypeFilter = 0;
	m_pServerList = LTNULL;
	m_pStatus = LTNULL;
	m_pJoinIP = LTNULL;
	m_pPort = LTNULL;
}

LTBOOL CScreenJoinServerList::Build()
{
	if (!CBaseScreenJoin::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;
	for (int i = 0; i < kNumColumns; i++)
		m_nColumnX[i] = g_pLayoutMgr->GetScreenCustomInt(eId, kColumnAttributes[i]);

	LTIntPt tablePos = g_pLayoutMgr->GetScreenCustomPoint(eId, "TablePos");
	CreateRefreshButton(CMD_SL_REFRESH, kStrHelpRefresh, LTIntPt(tablePos.x + m_nColumnX[kColLock], tablePos.y));

	struct Header { int nColumn; int nStr; uint32 nCommand; int nHelp; };
	const Header kHeaders[] =
	{
		{ kColName, kStrServerName, CMD_SL_SORT_NAME, kStrHelpSortName },
		{ kColPing, kStrPing, CMD_SL_SORT_PING, kStrHelpSortPing },
		{ kColPlayers, kStrPlayers, CMD_SL_SORT_PLAYERS, kStrHelpSortPlayers },
		{ kColType, kStrType, CMD_SL_SORT_TYPE, kStrHelpSortType },
		{ kColMap, kStrMap, CMD_SL_SORT_MAP, kStrHelpSortMap },
	};
	for (const Header& header : kHeaders)
	{
		CLTGUITextCtrl* pHeader = AddTextItem(RetailText(header.nStr).c_str(), header.nCommand, header.nHelp,
			LTIntPt(tablePos.x + m_nColumnX[header.nColumn], tablePos.y), LTTRUE);
		pHeader->SetFont(LTNULL, kHeaderFontSize);
		UseRetailHelp(header.nHelp);
	}

	LTRect rcList = g_pLayoutMgr->GetScreenCustomRect(eId, "ListRect");
	CLTGUIFrame* pFrame = debug_new(CLTGUIFrame);
	pFrame->Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame_solid.dtx"),
		(uint16)(rcList.right - rcList.left), (uint16)(rcList.bottom - rcList.top));
	pFrame->SetBasePos(LTIntPt(rcList.left, rcList.top));
	pFrame->Enable(LTFALSE);
	AddControl(pFrame);
	m_pServerList = AddList(LTIntPt(rcList.left, rcList.top), (uint16)(rcList.bottom - rcList.top), LTTRUE,
		(uint16)(rcList.right - rcList.left - 20));
	m_pServerList->SetIndent(LTIntPt(tablePos.x - rcList.left, 4));
	m_pServerList->SetScrollWrap(LTFALSE);

	CLTGUITextCtrl* pFilters = AddTextItem(RetailText(kStrFilters).c_str(), LTNULL, LTNULL,
		g_pLayoutMgr->GetScreenCustomPoint(eId, "FilterPos"), LTTRUE);
	pFilters->Enable(LTFALSE);

	CLTGUICycleCtrl* pPing = AddCycle("", LTNULL, 0, &m_nPingFilter, g_pLayoutMgr->GetScreenCustomPoint(eId, "FilterPingPos"), LTTRUE);
	for (int i = 0; i < 4; i++)
		pPing->AddString(RetailText(kStrPingAny + i).c_str());
	pPing->NotifyOnChange(CMD_SL_PING_FILTER, this);

	CLTGUICycleCtrl* pPlayers = AddCycle(RetailText(kStrPlayersLabel).c_str(), LTNULL, 0, &m_nPlayerFilter,
		g_pLayoutMgr->GetScreenCustomPoint(eId, "FilterPlayerPos"), LTTRUE);
	const int kPlayerStrings[] = { kStrPlayersAny, kStrPlayersNotFull, kStrPlayersOne, kStrPlayersSome };
	for (int nStr : kPlayerStrings)
		pPlayers->AddString(RetailText(nStr).c_str());
	pPlayers->NotifyOnChange(CMD_SL_PLAYER_FILTER, this);

	CLTGUICycleCtrl* pType = AddCycle(RetailText(kStrTypeLabel).c_str(), LTNULL, 0, &m_nTypeFilter,
		g_pLayoutMgr->GetScreenCustomPoint(eId, "FilterTypePos"), LTTRUE);
	for (int i = 0; i < 4; i++)
		pType->AddString(RetailText(kStrTypeAny + i).c_str());
	pType->NotifyOnChange(CMD_SL_TYPE_FILTER, this);

	m_pStatus = AddTextItem(RetailText(kStrStatusIdle).c_str(), LTNULL, LTNULL,
		g_pLayoutMgr->GetScreenCustomPoint(eId, "StatusPos"), LTTRUE);
	m_pStatus->Enable(LTFALSE);

	LTIntPt portPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "PortPos");
	int nIPWidth = g_pLayoutMgr->GetScreenCustomInt(eId, "IPColumnWidth");
	int nPortWidth = g_pLayoutMgr->GetScreenCustomInt(eId, "PortColumnWidth");
	// Retail puts both items at PortPos. OnFocus shows one of them.
	m_pJoinIP = AddColumnCtrl(CMD_SL_JOIN_IP, kStrHelpJoinIP, portPos, LTTRUE);
	m_pJoinIP->AddColumn(RetailText(kStrJoinIP).c_str(), (uint16)nIPWidth);
	UseRetailHelp(kStrHelpJoinIP);

	m_pPort = AddColumnCtrl(CMD_SL_PORT, kStrHelpPort, portPos, LTTRUE);
	m_pPort->AddColumn(RetailText(kStrPort).c_str(), (uint16)nPortWidth);
	char szPort[16];
	snprintf(szPort, sizeof(szPort), "%u", s_nScanPort);
	m_pPort->AddColumn(szPort, 50);
	UseRetailHelp(kStrHelpPort);

	static bool s_bLogged = false;
	if (!s_bLogged)
		g_pLTClient->CPrint("JoinServerList: LAN sessions have no map or dedicated flag, so the Map column stays empty. The lock and dedicated icons and the sort arrows are not drawn.");
	s_bLogged = true;
	return LTTRUE;
}

void CScreenJoinServerList::SetStatus(int nStr)
{
	m_pStatus->SetString(RetailText(nStr).c_str());
}

void CScreenJoinServerList::FindServers()
{
	m_pServerList->ClearSelection();
	m_pServerList->RemoveAll();
	m_RowServers.clear();
	if (s_bInternet)
	{
		s_Servers.clear();
		SelectServer(-1);
		SetStatus(kStrStatusIdle);
		g_pLTClient->CPrint("JoinServerList: the port has no Internet server directory. The Internet list stays empty.");
		UpdateJoinButton();
		return;
	}
	SetStatus(kStrStatusQuerying);
	g_pInterfaceResMgr->DrawMessage(RetailText(kStrStatusQuerying).c_str());
	QueryLANServers(s_nScanPort);
	g_pLTClient->ClearInput();
	SetStatus(kStrStatusIdle);
	g_pLTClient->CPrint("JoinServerList: %d LAN server(s) on port %u.", (int)s_Servers.size(), s_nScanPort);
	FillList();
}

bool CScreenJoinServerList::PassesFilters(const JoinServer& server) const
{
	if (m_nPingFilter > 0 && m_nPingFilter < ARRAY_LEN(kPingLimits) && server.nPing >= (uint32)kPingLimits[m_nPingFilter])
		return false;
	switch (m_nPlayerFilter)
	{
	case kPlayersNotFull: if (server.nPlayers >= server.nMaxPlayers) return false; break;
	case kPlayersOneOrMore: if (server.nPlayers < 1) return false; break;
	case kPlayersSome: if (server.nPlayers < 1 || server.nPlayers >= server.nMaxPlayers) return false; break;
	default: break;
	}
	// The type filter entries are the retail game types 5, 6 and 7 in order.
	return m_nTypeFilter == 0 || server.nGameType == m_nTypeFilter + kFirstRetailGameType - 1;
}

void CScreenJoinServerList::FillList()
{
	std::string sSelected = s_sSelectedAddress;
	m_pServerList->ClearSelection();
	m_pServerList->RemoveAll();
	m_RowServers.clear();

	for (int i = 0; i < (int)s_Servers.size(); i++)
	{
		if (PassesFilters(s_Servers[i]))
			m_RowServers.push_back(i);
	}
	int nSort = m_nSortColumn;
	bool bUp = m_bSortUp;
	std::stable_sort(m_RowServers.begin(), m_RowServers.end(), [nSort, bUp](int a, int b)
	{
		const JoinServer& sa = s_Servers[bUp ? a : b];
		const JoinServer& sb = s_Servers[bUp ? b : a];
		switch (nSort)
		{
		case kColPing: return sa.nPing < sb.nPing;
		case kColPlayers: return sa.nPlayers < sb.nPlayers;
		case kColName: return stricmp(sa.sName.c_str(), sb.sName.c_str()) < 0;
		case kColType: return sa.nGameType < sb.nGameType;
		default: return false;
		}
	});

	uint16 nSelectRow = CLTGUIListCtrl::kNoSelection;
	for (size_t r = 0; r < m_RowServers.size(); r++)
	{
		const JoinServer& server = s_Servers[m_RowServers[r]];
		CLTGUIColumnCtrl* pRow = CreateColumnCtrl(CMD_SL_SELECT_SERVER, LTNULL);
		pRow->SetFont(LTNULL, kHeaderFontSize);
		char szPing[16], szPlayers[32];
		snprintf(szPing, sizeof(szPing), "%u", server.nPing);
		snprintf(szPlayers, sizeof(szPlayers), "%u/%u", server.nPlayers, server.nMaxPlayers);
		std::string sType;
		if (server.nGameType >= kFirstRetailGameType && server.nGameType < kFirstRetailGameType + 3)
			sType = RetailText(kStrDiscArena + server.nGameType - kFirstRetailGameType);
		else
			g_pLTClient->CPrint("JoinServerList: %s has game type %d, not a Tron game type. Its type column is empty.", server.GetAddress().c_str(), server.nGameType);
		const char* kTexts[kNumColumns] = { "", "", server.sName.c_str(), szPing, szPlayers, sType.c_str(), "" };
		for (int c = 0; c < kNumColumns; c++)
		{
			int nWidth = (c + 1 < kNumColumns ? m_nColumnX[c + 1] : m_nColumnX[c] + 120) - m_nColumnX[c];
			pRow->AddColumn(kTexts[c], (uint16)std::max(nWidth, 1), LTTRUE);
		}
		pRow->SetParam1((uint32)m_RowServers[r]);
		m_pServerList->AddControl(pRow);
		if (server.GetAddress() == sSelected)
			nSelectRow = (uint16)r;
	}
	SelectServer(nSelectRow != CLTGUIListCtrl::kNoSelection ? m_RowServers[nSelectRow] : -1);
	if (nSelectRow != CLTGUIListCtrl::kNoSelection)
		m_pServerList->SetSelection(nSelectRow);
	UpdateJoinButton();
}

void CScreenJoinServerList::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		m_pJoinIP->Show(s_bInternet);
		m_pJoinIP->Enable(s_bInternet);
		m_pPort->Show(!s_bInternet);
		m_pPort->Enable(!s_bInternet);
		UpdateData(LTFALSE);
		// The two tabs are one screen for the player: a return from Server Info does not query again.
		if (m_pScreenMgr->GetLastScreenID() == SCREEN_ID_SERVER_INFO)
			FillList();
		else
			FindServers();
	}
	else
		UpdateData(LTTRUE);
	CBaseScreenJoin::OnFocus(bFocus);
}

void CScreenJoinServerList::OnEditAddress(const char* sAddress)
{
	if (!sAddress || !sAddress[0])
		return;
	m_sAddress = sAddress;
	std::string sJoin = m_sAddress;
	if (sJoin.find(':') == std::string::npos)
	{
		char szPort[16];
		snprintf(szPort, sizeof(szPort), ":%u", s_nScanPort);
		sJoin += szPort;
	}
	JoinAddress(sJoin);
}

void CScreenJoinServerList::OnEditPort(const char* sPort)
{
	int nPort = sPort ? atoi(sPort) : 0;
	if (nPort <= 0 || nPort > 65535)
	{
		g_pLTClient->CPrint("JoinServerList: port %s is not valid. The port stays %u.", sPort ? sPort : "", s_nScanPort);
		return;
	}
	s_nScanPort = (uint16)nPort;
	m_pPort->SetString(1, sPort);
}

uint32 CScreenJoinServerList::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_SL_REFRESH:
		FindServers();
		break;
	case CMD_SL_SORT_NAME:
	case CMD_SL_SORT_PING:
	case CMD_SL_SORT_PLAYERS:
	case CMD_SL_SORT_TYPE:
	case CMD_SL_SORT_MAP:
		{
			const int kSortColumns[] = { kColName, kColPing, kColPlayers, kColType, kColMap };
			int nColumn = kSortColumns[dwCommand - CMD_SL_SORT_NAME];
			m_bSortUp = nColumn == m_nSortColumn ? !m_bSortUp : true;
			m_nSortColumn = nColumn;
			FillList();
		}
		break;
	case CMD_SL_PING_FILTER:
	case CMD_SL_PLAYER_FILTER:
	case CMD_SL_TYPE_FILTER:
		UpdateData(LTTRUE);
		FillList();
		break;
	case CMD_SL_SELECT_SERVER:
		{
			CLTGUICtrl* pRow = m_pServerList->GetSelectedControl();
			SelectServer(pRow ? (int)pRow->GetParam1() : -1);
			UpdateJoinButton();
		}
		break;
	case CMD_SL_JOIN_IP:
		{
			MBCreate mb;
			mb.eType = LTMB_EDIT;
			mb.pFn = EditAddressCallBack;
			mb.pString = m_sAddress.c_str();
			mb.nMaxChars = 64;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrJoinIP).c_str(), &mb);
		}
		break;
	case CMD_SL_PORT:
		{
			char szPort[16];
			snprintf(szPort, sizeof(szPort), "%u", s_nScanPort);
			MBCreate mb;
			mb.eType = LTMB_EDIT;
			mb.pFn = EditPortCallBack;
			mb.pString = szPort;
			mb.nMaxChars = 5;
			mb.eInput = CLTGUIEditCtrl::kInputNumberOnly;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrPort).c_str(), &mb);
		}
		break;
	default:
		return CBaseScreenJoin::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}
