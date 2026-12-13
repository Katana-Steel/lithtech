// ScreenHostMission.cpp: implementation of the CScreenHostMission class.
//
//////////////////////////////////////////////////////////////////////
#include "Stdafx.h"
#include "ScreenHostMission.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientRes.h"
#include "NetDefs.h"
#include "ProfileMgr.h"
#include "ClientMultiplayerMgr.h"
#include "WinUtil.h"

#include "GameClientShell.h"
#include "ProfileUtils.h"
#ifdef __LINUX
#include <filesystem>
#endif

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

namespace
{
	std::string	sOldFN;

	LTBOOL bCreate = LTFALSE;

	void DeleteCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenHostMission *pThisScreen = (CScreenHostMission *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_HOST_MISSION);
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_CONFIRM,(uintptr_t)pData,CMD_DELETE);
	}
	void CreateCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenHostMission *pThisScreen = (CScreenHostMission *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_HOST_MISSION);
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_CONFIRM,(uintptr_t)pData,CMD_CREATE);
	}
	void LoadCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenHostMission *pThisScreen = (CScreenHostMission *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_HOST_MISSION);
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_CONFIRM,(uintptr_t)pData,CMD_LOAD);
	}
	void EditCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenHostMission *pThisScreen = (CScreenHostMission *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_HOST_MISSION);
		if (bReturn && pThisScreen)
			pThisScreen->SendCommand(CMD_EDIT,(uintptr_t)pData,0);
	};

	std::string GetCoopCampaignDir()
	{
		return GetCampaignDir( g_pProfileMgr->GetCurrentProfileName( ), eGameTypeCooperative );
	}

	int kDlgHt = 240;
	int kDlgWd = 240;
	uint32 nCommand = 0;

}

CScreenHostMission::CScreenHostMission()
{
	m_pCurrent = LTNULL;
	m_pLoad = LTNULL;
	m_pDelete = LTNULL;
	m_pRename = LTNULL;
	m_pLevels = LTNULL;

}

CScreenHostMission::~CScreenHostMission()
{
}

// Build the screen
LTBOOL CScreenHostMission::Build()
{
	// Set the title's text
	CreateTitle(IDS_TITLE_HOST_CAMPAIGN);

	// Get edit controls position and create it.
	LTIntPt pos = g_pLayoutMgr->GetScreenCustomPoint((eScreenID)m_nScreenID,"MissionNamePos");
	m_pCurrent = AddTextItem(" ", LTNULL, LTNULL, pos, LTTRUE);

	AddTextItem(IDS_CREATE, CMD_CREATE, IDS_HELP_CAMPAIGN_CREATE);

	AddTextItem(IDS_LOAD, CMD_LOAD, IDS_HELP_CAMPAIGN_LOAD);

	m_pRename = AddTextItem(IDS_RENAME, CMD_RENAME, IDS_HELP_CAMPAIGN_RENAME);

	m_pDelete = AddTextItem(IDS_DELETE, CMD_DELETE, IDS_HELP_CAMPAIGN_DELETE);

	m_pLevels = AddTextItem(IDS_HOST_MISSIONS, CMD_SET_LEVELS, IDS_HELP_HOST_MISSIONS);



	char szBack[128] = "";
	g_pLayoutMgr->GetDialogFrame(szBack,sizeof(szBack));

	m_pDlg = debug_new(CLTGUIWindow);
	m_pDlg->Create(g_pInterfaceResMgr->GetTexture(szBack),kDlgHt,kDlgWd);

	LTIntPt tmp(8,8);

	CLTGUITextCtrl *pCtrl = CreateTextItem(IDS_CAMPAIGN_LIST, LTNULL, LTNULL, kDefaultPos, LTTRUE);
	m_pDlg->AddControl(pCtrl, tmp);

	tmp.y += 24;

	
	CLTGUITextCtrl *pCancel = CreateTextItem(IDS_CANCEL, CMD_CANCEL, LTNULL);
	pCancel->SetScale(1.0f);
	LTIntPt cancelPos((kDlgWd - pCancel->GetWidth()) / 2, (kDlgHt - pCancel->GetHeight()) - 8);

	// The list must end above Cancel. If they overlap, the list takes the clicks on Cancel.
	m_pListCtrl = debug_new(CLTGUIListCtrl);
    if (m_pListCtrl->Create(cancelPos.y - 8 - tmp.y))
	{
		HTEXTURE hUp = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowup.dtx");
		HTEXTURE hUpH = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowup_h.dtx");
		HTEXTURE hDown = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowdn.dtx");
		HTEXTURE hDownH = g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowdn_h.dtx");
		m_pListCtrl->UseArrows(kDlgWd-48,1.0f,hUp,hUpH,hDown,hDownH);
		m_pListCtrl->SetIndent(LTIntPt(4,4));
		m_pListCtrl->SetFrameWidth(2);

		m_pDlg->AddControl(m_pListCtrl, tmp);

	}

	m_pDlg->AddControl(pCancel, cancelPos);

	pos.x = 320 - m_pDlg->GetBaseWidth() / 2;
	pos.y = 240 - m_pDlg->GetBaseHeight() / 2;


	m_pDlg->SetBasePos(pos);
	m_pDlg->SetScale(g_pInterfaceResMgr->GetYRatio());
	m_pDlg->Show(LTFALSE);

	m_pDlg->SetSelection(1);
	AddControl(m_pDlg);

	UseBack(LTTRUE);


	// Make sure to call the base class
	return CBaseScreen::Build();
}

uint32 CScreenHostMission::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch (dwCommand)
	{
	case CMD_OK:
		{
			m_pDlg->Show(LTFALSE);
			SetCapture(LTNULL);
			HandleDlgCommand(nCommand,(uint16)dwParam1);
			SetSelection(1);
		}
		break;
	case CMD_CANCEL:
		{
			m_pDlg->Show(LTFALSE);
			SetCapture(LTNULL);
			SetSelection(1);
		}
		break;

	case CMD_SET_LEVELS:
		{
			if (m_pProfile->m_ServerGameOptions.IsDefaultCampaign())
				return 0;
			else
				g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_HOST_LEVELS);
		}
		break;


	case CMD_LOAD:
		{
			m_pDefaultTextCtrl->Show(LTTRUE);
			m_pListCtrl->SetStartIndex(0);
			m_pDlg->Show(LTTRUE);
			SetCapture(m_pDlg);
			nCommand = dwCommand;
		}
		break;
	case CMD_CONFIRM:
		{
			uint16 nIndex = (uint16)dwParam1;
			if (dwParam2 == CMD_DELETE)
			{
				if (nIndex != m_nDefaultCampaign && nIndex < m_pListCtrl->GetNumControls()) 
				{
					StringSet::iterator iter = m_CampaignList.begin();
					for (int i = 0; i < nIndex && iter != m_CampaignList.end(); ++i, ++iter);

					if (iter != m_CampaignList.end())
					{
						DeleteCampaign(*iter);

					}
				}
			}
			else if (dwParam2 == CMD_LOAD)
			{
				if (nIndex < m_pListCtrl->GetNumControls()) 
				{
					StringSet::iterator iter = m_CampaignList.begin();
					for (int i = 0; i < nIndex && iter != m_CampaignList.end(); ++i, ++iter);

					if (iter != m_CampaignList.end())
					{
						SetCampaignName(*iter);
					}

				}
			}
			else if (dwParam2 == CMD_CREATE)
			{
				m_sOldCampaign = m_pProfile->m_ServerGameOptions.GetCampaignName();
				std::string sNew = m_sOldCampaign;
				if (sNew.compare(DEFAULT_CAMPAIGN) == 0)
					sNew = m_pProfile->m_sName;
				bCreate = LTTRUE;

				//show edit box here	
				MBCreate mb;
				mb.eType = LTMB_EDIT;
				mb.pFn = EditCallBack;
				mb.pString = sNew.c_str();
				mb.nMaxChars = MAX_PROFILE_NAME;
				mb.eInput = CLTGUIEditCtrl::kInputFileFriendly;
				g_pInterfaceMgr->ShowMessageBox(IDS_ENTER_CAMPAIGN_NAME,&mb);
			}
		}
		break;
	case CMD_DELETE:
		{
			m_pDefaultTextCtrl->Show(LTFALSE);
			m_pListCtrl->SetStartIndex(0);
			m_pDlg->Show(LTTRUE);
			SetCapture(m_pDlg);
			nCommand = dwCommand;
		}
		break;
	case CMD_CREATE:
		{
			if (g_pLTClient->IsConnected())
			{
				MBCreate mb;
				mb.eType = LTMB_YESNO;
				mb.pFn = CreateCallBack,
				g_pInterfaceMgr->ShowMessageBox(IDS_CONFIRM_NEWPROFILE,&mb);
			}
			else
				SendCommand(CMD_CONFIRM,0,CMD_CREATE);
		}
		break;
	case CMD_RENAME:
		{
			m_pDefaultTextCtrl->Show(LTFALSE);
			m_pListCtrl->SetStartIndex(0);
			m_pDlg->Show(LTTRUE);
			SetCapture(m_pDlg);
			nCommand = dwCommand;
		}
		break;
	case CMD_EDIT:
		{
			std::string campaignName = (char *)dwParam1;
			StringSet::iterator iter = m_CampaignList.find(campaignName);
			if (iter != m_CampaignList.end())
				campaignName = (*iter);

			if (bCreate)
			{
				NewCampaign(campaignName);
			}
			else
			{
				RenameCampaign(sOldFN,campaignName);
			}
			
		}
		break;
	default:
		return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
	}

	return 1;
};

void CScreenHostMission::Escape()
{
	if (m_pDlg->IsVisible())
	{
		m_pDlg->Show(LTFALSE);
		SetCapture(LTNULL);
		g_pInterfaceMgr->RequestInterfaceSound(IS_SELECT);
	}
	else
		CBaseScreen::Escape();
}

LTBOOL	CScreenHostMission::OnLButtonUp(int x, int y)
{
	return CBaseScreen::OnLButtonUp(x,y);
}

LTBOOL	CScreenHostMission::OnRButtonUp(int x, int y)
{
	return CBaseScreen::OnRButtonUp(x,y);
}

void CScreenHostMission::CreateCampaignList()
{
	// Empty the list
	m_pListCtrl->RemoveAll();
	m_CampaignList.clear();


	m_CampaignList.insert(DEFAULT_CAMPAIGN);

	// Get new stuff
#ifdef __LINUX
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(GetCoopCampaignDir(), ec))
	{
		std::string name = entry.path().filename().string();
		if (name.size() > 4 && stricmp(name.c_str() + name.size() - 4, ".txt") == 0 &&
			stricmp(name.c_str(), DEFAULT_CAMPAIGN_FILE) != 0)
		{
			m_CampaignList.insert(name.substr(0, name.find('.')));
		}
	}
#else
	struct _finddata_t file;
	intptr_t hFile;

	std::string directory = GetCoopCampaignDir();
	directory += "*.txt"; 

	// find first file
	if((hFile = _findfirst(directory.c_str(), &file)) != -1L)
	{
		do
		{
			char *pName = strtok(file.name,".");
			m_CampaignList.insert(pName);
		}
		while(_findnext(hFile, &file) == 0);
	}
	_findclose(hFile);
#endif

	// add campaigns to the list control
	for (StringSet::iterator iter = m_CampaignList.begin(); iter != m_CampaignList.end(); ++iter)
	{
		CLTGUITextCtrl* pTextCtrl = NULL;
		uint16 ndx = 0;
		if (iter->compare(DEFAULT_CAMPAIGN) == 0)
		{
			m_pDefaultTextCtrl = CreateTextItem(IDS_HOST_CAMPAIGN_DEFAULT, CMD_OK, LTNULL);
			ndx = m_pListCtrl->AddControl(m_pDefaultTextCtrl);
			m_nDefaultCampaign = ndx;
			m_pDefaultTextCtrl->Show(LTFALSE);
			m_pDefaultTextCtrl->SetParam1(ndx);
		}
		else
		{
			pTextCtrl = CreateTextItem((char *)iter->c_str(), CMD_OK, LTNULL);
			ndx = m_pListCtrl->AddControl(pTextCtrl);
			pTextCtrl->SetParam1(ndx);
		}

		
		

		if (iter->compare(m_pProfile->m_ServerGameOptions.GetCampaignName()) == 0)
			m_pListCtrl->SetSelection(ndx);
	}

}

void CScreenHostMission::UpdateCampaignName()
{
	bool isDefault = m_pProfile->m_ServerGameOptions.IsDefaultCampaign();
	if (!isDefault)
	{
		if (!CWinUtil::FileExist(GetCampaignFile(m_pProfile->m_ServerGameOptions)))
		{
			m_pProfile->m_ServerGameOptions.SetCampaignName(DEFAULT_CAMPAIGN);
			isDefault = true;
		}
	}



	if (isDefault)
	{
		char szTmp[64];
		LoadString(IDS_HOST_CAMPAIGN_DEFAULT,szTmp,sizeof(szTmp));
		m_pCurrent->SetString(FormatTempString(IDS_CURRENT_CAMPAIGN,szTmp));
		m_pLevels->Enable(false);
	}
	else
	{
		m_pCurrent->SetString(FormatTempString(IDS_CURRENT_CAMPAIGN,m_pProfile->m_ServerGameOptions.GetCampaignName()));
		m_pLevels->Enable(true);
	}
}

void CScreenHostMission::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		m_pProfile = g_pProfileMgr->GetCurrentProfile();
		UpdateCampaignName();
		CreateCampaignList();
	}
	CBaseScreen::OnFocus(bFocus);
}



void CScreenHostMission::HandleDlgCommand(uint32 dwCommand, uint16 nIndex)
{
	switch (dwCommand)
	{
	case CMD_LOAD:
		{
			m_sOldCampaign = m_pProfile->m_ServerGameOptions.GetCampaignName();
			if (nIndex < m_pListCtrl->GetNumControls()) 
			{
				StringSet::iterator iter = m_CampaignList.begin();
				for (int i = 0; i < nIndex && iter != m_CampaignList.end(); ++i, ++iter);

				if (iter != m_CampaignList.end())
				{
					std::string sCampaign = *iter;
					if (g_pLTClient->IsConnected() && stricmp(sCampaign.c_str(),m_pProfile->m_ServerGameOptions.GetCampaignName()) != 0)
					{

						MBCreate mb;
						mb.eType = LTMB_YESNO;
						mb.pFn = LoadCallBack,
						mb.pData = (void *)(uintptr_t)nIndex;
						g_pInterfaceMgr->ShowMessageBox(IDS_CONFIRM_NEWPROFILE,&mb);
					}
					else
						SendCommand(CMD_CONFIRM,nIndex,CMD_LOAD);

				}
			}
		}
		break;
	case CMD_DELETE:
		{
			if (nIndex != m_nDefaultCampaign)
			{
				MBCreate mb;
				mb.eType = LTMB_YESNO;
				mb.pFn = DeleteCallBack,
				mb.pData = (void *)(uintptr_t)nIndex;
				g_pInterfaceMgr->ShowMessageBox(IDS_CONFIRM_DELETE,&mb);
			}
		}
		break;
	case CMD_RENAME:
		m_sOldCampaign = m_pProfile->m_ServerGameOptions.GetCampaignName();
		if (nIndex != m_nDefaultCampaign && nIndex < m_pListCtrl->GetNumControls()) 
		{
			StringSet::iterator iter = m_CampaignList.begin();
			for (int i = 0; i < nIndex && iter != m_CampaignList.end(); ++i, ++iter);

			if (iter != m_CampaignList.end())
			{
				std::string sCampaign = *iter;
				sOldFN = sCampaign;
				bCreate = LTFALSE;
				MBCreate mb;
				mb.eType = LTMB_EDIT;
				mb.pFn = EditCallBack;
				mb.pString = sCampaign.c_str();
				mb.nMaxChars = 16;
				mb.eInput = CLTGUIEditCtrl::kInputFileFriendly;
				g_pInterfaceMgr->ShowMessageBox(IDS_ENTER_CAMPAIGN_NAME,&mb);
			}
		}
		break;
	}

};


void CScreenHostMission::DeleteCampaign(const std::string& campaignName)
{
	std::string fn = GetCoopCampaignDir();
	fn += campaignName; 
	fn += ".txt"; 


	remove(fn.c_str());


	if (stricmp(campaignName.c_str(),m_pProfile->m_ServerGameOptions.GetCampaignName()) == 0)
	{
		SetCampaignName(DEFAULT_CAMPAIGN);
	}

	CreateCampaignList();

}

void CScreenHostMission::NewCampaign(const std::string& campaignName)
{
	std::string fn = GetCoopCampaignDir();

	if( !CWinUtil::DirExist( fn.c_str() ))
	{
		if( !CWinUtil::CreateDir( fn.c_str() ))
		{
			//TODO: error message
			return;
		}
	}
	
	
	fn += campaignName; 
	fn += ".txt";

	if (CWinUtil::FileExist(fn.c_str()))
	{
		MBCreate mb;
		mb.eType = LTMB_OK;
		g_pInterfaceMgr->ShowMessageBox(IDS_CAMPAIGN_EXISTS,&mb);
		return;
	}


	char szString[256];
	char szNum[12];

	CWinUtil::WinWritePrivateProfileString( "MissionList", "LoopMissions", "0", fn.c_str());

	CWinUtil::WinWritePrivateProfileString( "MissionList", "MissionSourceFile", g_pMissionButeMgr->GetAttributeFile(), fn.c_str());

	for (int n = 0; n < g_pMissionButeMgr->GetNumMissions(); n++)
	{
		snprintf(szString, sizeof(szString), "Mission%d", n);
		snprintf(szNum, sizeof(szNum), "%d", n);
		CWinUtil::WinWritePrivateProfileString( "MissionList", szString, szNum, fn.c_str());
	}



	SetCampaignName(campaignName);

	CreateCampaignList();

	g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_HOST_LEVELS);


}

void CScreenHostMission::RenameCampaign(const std::string& oldName,const std::string& newName)
{
	if (!newName.length()) return;

	std::string ofn = GetCoopCampaignDir();
	ofn += oldName; 
	ofn += ".txt"; 

	std::string nfn = GetCoopCampaignDir();
	nfn += newName; 
	nfn += ".txt"; 

	rename(ofn.c_str(),nfn.c_str());

	if (oldName.compare(m_pProfile->m_ServerGameOptions.GetCampaignName()) == 0)
	{
		SetCampaignName(newName);
	}

	CreateCampaignList();


}


void CScreenHostMission::SetCampaignName(const std::string& newName)
{
	if (newName.compare(m_pProfile->m_ServerGameOptions.GetCampaignName()) == 0)
		return;

	m_pProfile->m_ServerGameOptions.SetCampaignName(newName.c_str());

	UpdateCampaignName();

};
