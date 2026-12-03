// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostConnection.cpp
//
// PURPOSE : Connection tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenHostConnection.h"
#include "HostConfig.h"
#include "RetailStrings.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "ProfileMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrCustom = 50,
		kStrYes = 53,
		kStrNo = 54,
		kStrBandwidth56k = 112,
		kStrBandwidthCable = 113,
		kStrBandwidthDSLHigh = 114,
		kStrBandwidthT1 = 115,
		kStrBandwidthT3 = 116,
		kStrBandwidth = 117,
		kStrHelpBandwidth = 118,
		kStrHelpBandwidthCustom = 120,
		kStrBandwidthCustom = 121,
		kStrServerName = 385,
		kStrBandwidthInvalid = 498,
		kStrHelpServerName = 526,
		kStrBandwidthDSLLow = 646,
		kStrPort = 680,
		kStrHelpPort = 681,
		kStrPassword = 762,
		kStrHelpPassword = 763,
		kStrLANOnly = 3908,
		kStrHelpLANOnly = 3909,
		kStrLock = 3914,
		kStrHelpLock = 3915,
	};

	enum
	{
		CMD_HC_NAME = CMD_CUSTOM + 1,
		CMD_HC_PASSWORD,
		CMD_HC_PORT,
		CMD_HC_BANDWIDTH,
		CMD_HC_LOCK_CHANGED,
		CMD_HC_BANDWIDTH_CHANGED,
	};

	// The retail cycle order of the bandwidth presets, as values of the port BandwidthSettings.
	const uint8 kRetailBandwidthPresets[eBandwidth_Custom] =
	{
		eBandwidth_56K, eBandwidth_Cable, eBandwidth_DSL_Low, eBandwidth_DSL_High, eBandwidth_T1, eBandwidth_LAN
	};

	// Retail width of the value column.
	const int kValueWidth = 160;
	const uint32 kMaxPortChars = 5;
	const uint32 kMaxBandwidthChars = 5;

	void EditCallBack(uint32 nCommand, LTBOOL bReturn, void *pData)
	{
		CScreenMgr* pMgr = g_pInterfaceMgr->GetScreenMgr();
		if (!bReturn || !pData || pMgr->GetCurrentScreenID() != SCREEN_ID_HOST_CONNECTION)
			return;
		CScreenHostConnection* pScreen = (CScreenHostConnection*)pMgr->GetScreenFromID(SCREEN_ID_HOST_CONNECTION);
		pScreen->HandleEdit(nCommand, (const char*)pData);
	}
	void EditNameCallBack(LTBOOL bReturn, void *pData) { EditCallBack(CMD_HC_NAME, bReturn, pData); }
	void EditPasswordCallBack(LTBOOL bReturn, void *pData) { EditCallBack(CMD_HC_PASSWORD, bReturn, pData); }
	void EditPortCallBack(LTBOOL bReturn, void *pData) { EditCallBack(CMD_HC_PORT, bReturn, pData); }
	void EditBandwidthCallBack(LTBOOL bReturn, void *pData) { EditCallBack(CMD_HC_BANDWIDTH, bReturn, pData); }
}

CScreenHostConnection::CScreenHostConnection() : CBaseScreenHost(kTabConnection)
{
	m_pName = LTNULL;
	m_pLANOnly = LTNULL;
	m_pLocked = LTNULL;
	m_pPassword = LTNULL;
	m_pPort = LTNULL;
	m_pBandwidthCycle = LTNULL;
	m_pBandwidth = LTNULL;
	m_bLANOnly = LTFALSE;
	m_bLocked = LTFALSE;
	m_nBandwidth = 0;
}

LTBOOL CScreenHostConnection::Build()
{
	if (!CBaseScreenHost::Build())
		return LTFALSE;

	int nColumn = GetColumnWidth();

	m_pName = AddColumnCtrl(CMD_HC_NAME, kStrHelpServerName);
	m_pName->AddColumn(RetailText(kStrServerName).c_str(), nColumn);
	m_pName->AddColumn(" ", kValueWidth, LTTRUE);
	UseRetailHelp(kStrHelpServerName);

	m_pLANOnly = AddToggle(RetailText(kStrLANOnly).c_str(), kStrHelpLANOnly, nColumn, &m_bLANOnly);
	m_pLANOnly->SetOnString(RetailText(kStrYes).c_str());
	m_pLANOnly->SetOffString(RetailText(kStrNo).c_str());
	UseRetailHelp(kStrHelpLANOnly);

	m_pLocked = AddToggle(RetailText(kStrLock).c_str(), kStrHelpLock, nColumn, &m_bLocked);
	m_pLocked->SetOnString(RetailText(kStrYes).c_str());
	m_pLocked->SetOffString(RetailText(kStrNo).c_str());
	m_pLocked->NotifyOnChange(CMD_HC_LOCK_CHANGED, this);
	UseRetailHelp(kStrHelpLock);

	m_pPassword = AddColumnCtrl(CMD_HC_PASSWORD, kStrHelpPassword);
	m_pPassword->AddColumn(RetailText(kStrPassword).c_str(), nColumn);
	m_pPassword->AddColumn(" ", kValueWidth, LTTRUE);
	UseRetailHelp(kStrHelpPassword);

	m_pPort = AddColumnCtrl(CMD_HC_PORT, kStrHelpPort);
	m_pPort->AddColumn(RetailText(kStrPort).c_str(), nColumn);
	m_pPort->AddColumn(" ", kValueWidth, LTTRUE);
	UseRetailHelp(kStrHelpPort);

	m_pBandwidthCycle = AddCycle(RetailText(kStrBandwidth).c_str(), kStrHelpBandwidth, nColumn, &m_nBandwidth);
	const int aBandwidthStrings[] = { kStrBandwidth56k, kStrBandwidthCable, kStrBandwidthDSLLow,
		kStrBandwidthDSLHigh, kStrBandwidthT1, kStrBandwidthT3, kStrCustom };
	for (int i = 0; i < (int)ARRAY_LEN(aBandwidthStrings); i++)
		m_pBandwidthCycle->AddString(RetailText(aBandwidthStrings[i]).c_str());
	m_pBandwidthCycle->NotifyOnChange(CMD_HC_BANDWIDTH_CHANGED, this);
	UseRetailHelp(kStrHelpBandwidth);

	m_pBandwidth = AddColumnCtrl(CMD_HC_BANDWIDTH, kStrHelpBandwidthCustom);
	m_pBandwidth->AddColumn(RetailText(kStrBandwidthCustom).c_str(), nColumn);
	m_pBandwidth->AddColumn(" ", kValueWidth, LTTRUE);
	UseRetailHelp(kStrHelpBandwidthCustom);

	return LTTRUE;
}

void CScreenHostConnection::LoadTab()
{
	CHostConfig& config = GetHostConfig();
	m_pName->SetString(1, config.m_sServerName.c_str());
	m_pPassword->SetString(1, config.m_sPassword.c_str());
	char szPort[16];
	LTSNPrintF(szPort, sizeof(szPort), "%d", config.m_nPort);
	m_pPort->SetString(1, szPort);
	m_bLANOnly = config.m_bLANOnly;
	m_bLocked = config.m_bLocked;
	m_nBandwidth = config.m_nBandwidth;
	UpdateData(LTFALSE);
	m_pPassword->Enable(m_bLocked);
	UpdateBandwidthText();
}

void CScreenHostConnection::SaveTab()
{
	CHostConfig& config = GetHostConfig();
	config.m_bLANOnly = !!m_bLANOnly;
	config.m_bLocked = !!m_bLocked;
	config.m_nBandwidth = m_nBandwidth;
}

void CScreenHostConnection::UpdateBandwidthText()
{
	CHostConfig& config = GetHostConfig();
	uint16 nValue = (m_nBandwidth < eBandwidth_Custom) ? g_BandwidthServer[kRetailBandwidthPresets[m_nBandwidth]] : config.m_nBandwidthCustom;
	char szValue[16];
	LTSNPrintF(szValue, sizeof(szValue), "%d", nValue);
	m_pBandwidth->SetString(1, szValue);
}

void CScreenHostConnection::ShowEdit(uint32 nCommand)
{
	CHostConfig& config = GetHostConfig();
	char szValue[32];
	MBCreate mb;
	mb.eType = LTMB_EDIT;
	int nTitle = kStrServerName;
	switch (nCommand)
	{
	case CMD_HC_NAME:
		mb.pFn = EditNameCallBack;
		mb.pString = config.m_sServerName.c_str();
		mb.nMaxChars = MAX_SESSION_NAME;
		break;
	case CMD_HC_PASSWORD:
		nTitle = kStrPassword;
		mb.pFn = EditPasswordCallBack;
		mb.pString = config.m_sPassword.c_str();
		mb.nMaxChars = MAX_PASSWORD;
		break;
	case CMD_HC_PORT:
		nTitle = kStrPort;
		LTSNPrintF(szValue, sizeof(szValue), "%d", config.m_nPort);
		mb.pFn = EditPortCallBack;
		mb.pString = szValue;
		mb.nMaxChars = kMaxPortChars;
		mb.eInput = CLTGUIEditCtrl::kInputNumberOnly;
		break;
	case CMD_HC_BANDWIDTH:
		nTitle = kStrBandwidthCustom;
		LTSNPrintF(szValue, sizeof(szValue), "%d", config.m_nBandwidthCustom);
		mb.pFn = EditBandwidthCallBack;
		mb.pString = szValue;
		mb.nMaxChars = kMaxBandwidthChars;
		mb.eInput = CLTGUIEditCtrl::kInputNumberOnly;
		break;
	default:
		return;
	}
	g_pInterfaceMgr->ShowMessageBox(RetailText(nTitle).c_str(), &mb);
}

void CScreenHostConnection::HandleEdit(uint32 nCommand, const char* sText)
{
	CHostConfig& config = GetHostConfig();
	switch (nCommand)
	{
	case CMD_HC_NAME:
		config.m_sServerName = sText;
		m_pName->SetString(1, sText);
		break;
	case CMD_HC_PASSWORD:
		config.m_sPassword = sText;
		m_pPassword->SetString(1, sText);
		break;
	case CMD_HC_PORT:
		{
			int nPort = atoi(sText);
			if (nPort <= 0 || nPort > 65535)
			{
				g_pLTClient->CPrint("HostConnection: port %s is not valid. The port stays %d.", sText, config.m_nPort);
				return;
			}
			config.m_nPort = (uint16)nPort;
			m_pPort->SetString(1, sText);
		}
		break;
	case CMD_HC_BANDWIDTH:
		{
			int nBandwidth = atoi(sText);
			if (nBandwidth < GetMinimumBandwidth() || nBandwidth > GetMaximumBandwidth())
			{
				char szError[256];
				FormatRetailString(kStrBandwidthInvalid, szError, sizeof(szError), GetMinimumBandwidth(), GetMaximumBandwidth());
				MBCreate mb;
				g_pInterfaceMgr->ShowMessageBox(szError, &mb);
				return;
			}
			config.m_nBandwidthCustom = (uint16)nBandwidth;
			m_nBandwidth = eBandwidth_Custom;
			m_pBandwidthCycle->UpdateData(LTFALSE);
			UpdateBandwidthText();
		}
		break;
	}
	config.Save();
}

uint32 CScreenHostConnection::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_HC_NAME:
	case CMD_HC_PASSWORD:
	case CMD_HC_PORT:
	case CMD_HC_BANDWIDTH:
		ShowEdit(dwCommand);
		break;
	// UpdateData(LTFALSE) in LoadTab sends these commands. Read only the control that changed,
	// because the controls after it do not have the new values yet.
	case CMD_HC_LOCK_CHANGED:
		m_pLocked->UpdateData(LTTRUE);
		m_pPassword->Enable(m_bLocked);
		break;
	case CMD_HC_BANDWIDTH_CHANGED:
		m_pBandwidthCycle->UpdateData(LTTRUE);
		UpdateBandwidthText();
		break;
	default:
		return CBaseScreenHost::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}
