// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostMaps.cpp
//
// PURPOSE : Maps tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenHostMaps.h"
#include "HostConfig.h"
#include "ScreenCommands.h"
#include "LayoutMgr.h"

#include <algorithm>

namespace
{
	// Retail CRES string IDs. The help text of a command is in the second column.
	enum
	{
		kStrAdd = 230,
		kStrRemove = 231,
		kStrAddAll = 232,
		kStrRemoveAll = 233,
		kStrHelpAdd = 534,
		kStrHelpAddAll = 535,
		kStrHelpRemove = 536,
		kStrHelpRemoveAll = 537,
		kStrMoveUp = 3241,
		kStrHelpMoveUp = 3242,
		kStrMoveDown = 3243,
		kStrHelpMoveDown = 3244,
		kStrAvailable = 3301,
		kStrSelected = 3302,
	};

	enum
	{
		CMD_HM_ADD = CMD_CUSTOM + 1,
		CMD_HM_REMOVE,
		CMD_HM_ADD_ALL,
		CMD_HM_REMOVE_ALL,
		CMD_HM_MOVE_UP,
		CMD_HM_MOVE_DOWN,
	};

	// Retail values of CScreenHostMaps.
	const uint32 kMaxMaps = 50;
	const uint8 kMapFontSize = 16;
	const int kListTitleOffset = 20;
	const int kListArrowSpace = 32;

	const char* const kDiscMapDir = "Worlds\\RetailMultiPlayer\\DiscArena";
	const char* const kLightCycleMapDir = "Worlds\\RetailLightCycle";

	// Retail CScreenHostMaps::SetSelection does not deselect a map list. The list keeps
	// its selected map, so the Add, Remove and Move buttons can use it.
	class CMapListCtrl : public CLTGUIListCtrl
	{
	public:
		void OnSelChange()
		{
			if (IsSelected())
				CLTGUIListCtrl::OnSelChange();
		}
	};

	const char* BaseName(const std::string& sPath)
	{
		size_t nSlash = sPath.find_last_of('\\');
		return sPath.c_str() + (nSlash == std::string::npos ? 0 : nSlash + 1);
	}
}

CScreenHostMaps::CScreenHostMaps() : CBaseScreenHost(kTabMaps)
{
	m_pAdd = LTNULL;
	m_pRemove = LTNULL;
	m_pAddAll = LTNULL;
	m_pRemoveAll = LTNULL;
	m_pAvailList = LTNULL;
	m_pSelectList = LTNULL;
	m_nAvailWidth = 0;
	m_nSelectWidth = 0;
}

CLTGUIListCtrl* CScreenHostMaps::AddMapList(const char* sRect, int nTitle, uint16& nItemWidth)
{
	LTRect rc = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID, sRect);
	CLTGUITextCtrl* pTitle = AddTextItem(RetailText(nTitle).c_str(), LTNULL, LTNULL, LTIntPt(rc.left, rc.top - kListTitleOffset), LTTRUE);
	pTitle->Enable(LTFALSE);

	nItemWidth = (uint16)(rc.right - rc.left - kListArrowSpace);
	CLTGUIListCtrl* pList = debug_new(CMapListCtrl);
	pList->Create((uint16)(rc.bottom - rc.top));
	pList->SetBasePos(LTIntPt(rc.left, rc.top));
	pList->ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
	pList->UseArrows(nItemWidth, 1.0f,
		g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowup.dtx"),
		g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowup_h.dtx"),
		g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowdn.dtx"),
		g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\arrowdn_h.dtx"));
	pList->SetColors(m_SelectedColor, m_NonSelectedColor, m_DisabledColor);
	AddControl(pList);
	pList->SetIndent(LTIntPt(5, 5));
	pList->SetFrameWidth(2);
	pList->SetScrollWrap(LTFALSE);
	return pList;
}

LTBOOL CScreenHostMaps::Build()
{
	if (!CBaseScreenHost::Build())
		return LTFALSE;

	m_nextPos = GetTabCommandPos();
	m_pAdd = AddTextItem(RetailText(kStrAdd).c_str(), CMD_HM_ADD, kStrHelpAdd);
	m_pAddAll = AddTextItem(RetailText(kStrAddAll).c_str(), CMD_HM_ADD_ALL, kStrHelpAddAll);
	m_pRemove = AddTextItem(RetailText(kStrRemove).c_str(), CMD_HM_REMOVE, kStrHelpRemove);
	m_pRemoveAll = AddTextItem(RetailText(kStrRemoveAll).c_str(), CMD_HM_REMOVE_ALL, kStrHelpRemoveAll);
	AddTextItem(RetailText(kStrMoveUp).c_str(), CMD_HM_MOVE_UP, kStrHelpMoveUp);
	AddTextItem(RetailText(kStrMoveDown).c_str(), CMD_HM_MOVE_DOWN, kStrHelpMoveDown);
	const uint32 kHelp[] = { kStrHelpAdd, kStrHelpAddAll, kStrHelpRemove, kStrHelpRemoveAll, kStrHelpMoveUp, kStrHelpMoveDown };
	for (uint32 nHelp : kHelp)
		UseRetailHelp(nHelp);

	m_pAvailList = AddMapList("AvailRect", kStrAvailable, m_nAvailWidth);
	m_pSelectList = AddMapList("SelectRect", kStrSelected, m_nSelectWidth);
	return LTTRUE;
}

const char* CScreenHostMaps::GetSection() const
{
	switch (GetHostConfig().m_nGameType)
	{
	case kHostGameDiscTournament: return "DiscTournament";
	case kHostGameLightCycles: return "LightCycles";
	default: return "DiscArena";
	}
}

void CScreenHostMaps::FillAvailable()
{
	m_AvailMaps.clear();
	m_pAvailList->ClearSelection();
	m_pAvailList->RemoveAll();

	const char* sDir = GetHostConfig().m_nGameType == kHostGameLightCycles ? kLightCycleMapDir : kDiscMapDir;
	char szDir[128];
	SAFE_STRCPY(szDir, sDir);
	FileEntry* pFiles = g_pLTClient->GetFileList(szDir);
	for (FileEntry* pFile = pFiles; pFile; pFile = pFile->m_pNext)
	{
		const char* sFile = pFile->m_pBaseFilename;
		size_t nLen = strlen(sFile);
		if (pFile->m_Type != TYPE_FILE || nLen <= 4 || stricmp(sFile + nLen - 4, ".dat"))
			continue;
		m_AvailMaps.push_back(std::string(sDir) + "\\" + std::string(sFile, nLen - 4));
	}
	g_pLTClient->FreeFileList(pFiles);
	std::sort(m_AvailMaps.begin(), m_AvailMaps.end());
	if (m_AvailMaps.empty())
		g_pLTClient->CPrint("HostMaps: %s has no world file.", sDir);

	for (uint32 i = 0; i < m_AvailMaps.size(); i++)
	{
		CLTGUITextCtrl* pItem = CreateTextItem(BaseName(m_AvailMaps[i]), CMD_HM_ADD, kStrHelpAdd);
		pItem->SetFont(LTNULL, kMapFontSize);
		pItem->SetParam1(i);
		pItem->SetFixedWidth(m_nAvailWidth, LTTRUE);
		m_pAvailList->AddControl(pItem);
	}
}

void CScreenHostMaps::FillSelected(int nSelect)
{
	m_pSelectList->ClearSelection();
	m_pSelectList->RemoveAll();
	for (uint32 nAvail : m_SelectMaps)
	{
		CLTGUITextCtrl* pItem = CreateTextItem(BaseName(m_AvailMaps[nAvail]), CMD_HM_REMOVE, kStrHelpRemove);
		pItem->SetFont(LTNULL, kMapFontSize);
		pItem->SetParam1(nAvail);
		pItem->SetFixedWidth(m_nSelectWidth, LTTRUE);
		m_pSelectList->AddControl(pItem);
	}
	if (nSelect >= 0 && nSelect < (int)m_SelectMaps.size())
		m_pSelectList->SetSelection((uint16)nSelect);
	UpdateButtons();
}

bool CScreenHostMaps::AddMap(uint32 nAvailIndex)
{
	if (m_SelectMaps.size() >= kMaxMaps || nAvailIndex >= m_AvailMaps.size())
		return false;
	m_SelectMaps.push_back(nAvailIndex);
	return true;
}

void CScreenHostMaps::UpdateButtons()
{
	bool bHasMaps = !m_SelectMaps.empty();
	m_pSelectList->Enable(bHasMaps);
	m_pRemove->Enable(bHasMaps);
	m_pRemoveAll->Enable(bHasMaps);
	if (!bHasMaps)
		SetSelection(GetIndex(m_pAvailList));
}

void CScreenHostMaps::LoadTab()
{
	FillAvailable();
	m_SelectMaps.clear();
	std::vector<std::string> maps;
	GetHostConfig().GetMaps(GetSection(), maps);
	for (const std::string& sMap : maps)
	{
		auto it = std::find_if(m_AvailMaps.begin(), m_AvailMaps.end(),
			[&sMap](const std::string& sAvail) { return !stricmp(sAvail.c_str(), sMap.c_str()); });
		if (it == m_AvailMaps.end())
		{
			g_pLTClient->CPrint("HostMaps: [%s] names %s, but the world file is missing. The map is not in the list.", GetSection(), sMap.c_str());
			continue;
		}
		AddMap((uint32)(it - m_AvailMaps.begin()));
	}
	FillSelected(-1);
}

void CScreenHostMaps::SaveTab()
{
	if (!m_pSelectList)
		return;
	std::vector<std::string> maps;
	for (uint32 nAvail : m_SelectMaps)
		maps.push_back(m_AvailMaps[nAvail]);
	GetHostConfig().SetMaps(GetSection(), maps);
}

void CScreenHostMaps::OnFocus(LTBOOL bFocus)
{
	CBaseScreenHost::OnFocus(bFocus);
	if (!bFocus)
	{
		m_pAvailList->ClearSelection();
		m_pAvailList->RemoveAll();
		m_pSelectList->ClearSelection();
		m_pSelectList->RemoveAll();
		m_AvailMaps.clear();
		m_SelectMaps.clear();
	}
}

uint32 CScreenHostMaps::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	uint16 nSelected = m_pSelectList->GetSelectedIndex();
	bool bValidSelected = nSelected < m_SelectMaps.size();
	switch (dwCommand)
	{
	case CMD_HM_ADD:
		{
			CLTGUICtrl* pItem = m_pAvailList->GetSelectedControl();
			if (pItem && AddMap(pItem->GetParam1()))
				FillSelected(-1);
		}
		break;
	case CMD_HM_ADD_ALL:
		for (uint32 i = 0; i < m_AvailMaps.size() && AddMap(i); i++)
			;
		FillSelected(-1);
		break;
	case CMD_HM_REMOVE:
		if (bValidSelected)
		{
			m_SelectMaps.erase(m_SelectMaps.begin() + nSelected);
			FillSelected(std::min<int>(nSelected, (int)m_SelectMaps.size() - 1));
		}
		break;
	case CMD_HM_REMOVE_ALL:
		m_SelectMaps.clear();
		FillSelected(-1);
		break;
	case CMD_HM_MOVE_UP:
		if (bValidSelected && nSelected > 0)
		{
			std::swap(m_SelectMaps[nSelected], m_SelectMaps[nSelected - 1]);
			FillSelected(nSelected - 1);
		}
		break;
	case CMD_HM_MOVE_DOWN:
		if (bValidSelected && nSelected + 1u < m_SelectMaps.size())
		{
			std::swap(m_SelectMaps[nSelected], m_SelectMaps[nSelected + 1]);
			FillSelected(nSelected + 1);
		}
		break;
	default:
		return CBaseScreenHost::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}
