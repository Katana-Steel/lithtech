// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCustomMaps.cpp
//
// PURPOSE : Custom Play tab of the light cycle screens: the play list of the custom configuration
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenLightCycleCustomMaps.h"
#include "LightCycleCustomConfig.h"
#include "LightCycleGame.h"
#include "ScreenCommands.h"
#include "LayoutMgr.h"
#include <algorithm>

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrAdd = 9632,
		kStrHelpAdd = 9633,
		kStrAddAll = 9634,
		kStrHelpAddAll = 9635,
		kStrRemove = 9636,
		kStrHelpRemove = 9637,
		kStrRemoveAll = 9638,
		kStrHelpRemoveAll = 9639,
	};

	enum
	{
		CMD_LCM_ADD = CMD_CUSTOM + 0x50,
		CMD_LCM_ADD_ALL,
		CMD_LCM_REMOVE,
		CMD_LCM_REMOVE_ALL,
	};

	const uint8 kMapFontSize = 16;
	const int kListArrowSpace = 32;

	// The list keeps its selected map, so Add and Remove can use it.
	class CMapListCtrl : public CLTGUIListCtrl
	{
	public:
		void OnSelChange()
		{
			if (IsSelected())
				CLTGUIListCtrl::OnSelChange();
		}
	};

	// "Worlds\RetailLightCycle\Zone\Map0.dat" and "LC_01s01.dat" show as "Map0" and "LC_01s01".
	std::string MapLabel(const std::string& sMap)
	{
		size_t nSlash = sMap.find_last_of('\\');
		std::string sLabel = sMap.substr(nSlash == std::string::npos ? 0 : nSlash + 1);
		if (sLabel.size() > 4 && !stricmp(sLabel.c_str() + sLabel.size() - 4, ".dat"))
			sLabel.resize(sLabel.size() - 4);
		return sLabel;
	}
}

CScreenLightCycleCustomMaps::CScreenLightCycleCustomMaps() : CBaseScreenLightCycleCustom(kTabCustomMaps)
{
	m_pRemove = LTNULL;
	m_pRemoveAll = LTNULL;
	m_pAvailList = LTNULL;
	m_pSelectList = LTNULL;
	m_nAvailWidth = 0;
	m_nSelectWidth = 0;
}

CLTGUIListCtrl* CScreenLightCycleCustomMaps::AddMapList(const char* szRect, uint16& nItemWidth)
{
	LTRect rc = g_pLayoutMgr->GetScreenCustomRect((eScreenID)m_nScreenID, szRect);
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

LTBOOL CScreenLightCycleCustomMaps::Build()
{
	if (!CBaseScreenLightCycleCustom::Build())
		return LTFALSE;

	m_nextPos = g_pLayoutMgr->GetScreenCustomPoint((eScreenID)m_nScreenID, "CommandPos");
	AddTextItem(RetailText(kStrAdd, true).c_str(), CMD_LCM_ADD, kStrHelpAdd);
	AddTextItem(RetailText(kStrAddAll, true).c_str(), CMD_LCM_ADD_ALL, kStrHelpAddAll);
	m_pRemove = AddTextItem(RetailText(kStrRemove, true).c_str(), CMD_LCM_REMOVE, kStrHelpRemove);
	m_pRemoveAll = AddTextItem(RetailText(kStrRemoveAll, true).c_str(), CMD_LCM_REMOVE_ALL, kStrHelpRemoveAll);

	m_pAvailList = AddMapList("AvailRect", m_nAvailWidth);
	m_pSelectList = AddMapList("SelectRect", m_nSelectWidth);
	return LTTRUE;
}

void CScreenLightCycleCustomMaps::FillAvailable()
{
	CLightCycleGame::Instance().GetUnlockedMaps(m_AvailMaps);
	m_pAvailList->ClearSelection();
	m_pAvailList->RemoveAll();
	for (uint32 i = 0; i < m_AvailMaps.size(); i++)
	{
		CLTGUITextCtrl* pItem = CreateTextItem(MapLabel(m_AvailMaps[i]).c_str(), CMD_LCM_ADD, kStrHelpAdd);
		pItem->SetFont(LTNULL, kMapFontSize);
		pItem->SetParam1(i);
		pItem->SetFixedWidth(m_nAvailWidth, LTTRUE);
		m_pAvailList->AddControl(pItem);
	}
}

void CScreenLightCycleCustomMaps::FillSelected(int nSelect)
{
	m_pSelectList->ClearSelection();
	m_pSelectList->RemoveAll();
	for (uint32 nAvail : m_SelectMaps)
	{
		CLTGUITextCtrl* pItem = CreateTextItem(MapLabel(m_AvailMaps[nAvail]).c_str(), CMD_LCM_REMOVE, kStrHelpRemove);
		pItem->SetFont(LTNULL, kMapFontSize);
		pItem->SetParam1(nAvail);
		pItem->SetFixedWidth(m_nSelectWidth, LTTRUE);
		m_pSelectList->AddControl(pItem);
	}
	if (nSelect >= 0 && nSelect < (int)m_SelectMaps.size())
		m_pSelectList->SetSelection((uint16)nSelect);
	UpdateButtons();
}

bool CScreenLightCycleCustomMaps::AddMap(uint32 nAvailIndex)
{
	if (m_SelectMaps.size() >= CLightCycleCustomConfig::kMaxMaps || nAvailIndex >= m_AvailMaps.size())
		return false;
	m_SelectMaps.push_back(nAvailIndex);
	return true;
}

void CScreenLightCycleCustomMaps::UpdateButtons()
{
	bool bHasMaps = !m_SelectMaps.empty();
	m_pSelectList->Enable(bHasMaps);
	m_pRemove->Enable(bHasMaps);
	m_pRemoveAll->Enable(bHasMaps);
	EnableLaunch(bHasMaps);
}

void CScreenLightCycleCustomMaps::LoadTab()
{
	FillAvailable();
	m_SelectMaps.clear();
	const CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	for (const std::string& sMap : config.m_Maps)
	{
		auto it = std::find_if(m_AvailMaps.begin(), m_AvailMaps.end(),
			[&sMap](const std::string& sAvail) { return !stricmp(sAvail.c_str(), sMap.c_str()); });
		if (it == m_AvailMaps.end())
		{
			g_pLTClient->CPrint("LightCycleScreen: the configuration %s names %s, which is locked. The world is not in the play list.",
				config.GetName().c_str(), sMap.c_str());
			continue;
		}
		AddMap((uint32)(it - m_AvailMaps.begin()));
	}
	FillSelected(-1);
}

void CScreenLightCycleCustomMaps::SaveTab()
{
	CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	config.m_Maps.clear();
	for (uint32 nAvail : m_SelectMaps)
		config.m_Maps.push_back(m_AvailMaps[nAvail]);
}

uint32 CScreenLightCycleCustomMaps::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	uint16 nSelected = m_pSelectList->GetSelectedIndex();
	bool bValidSelected = nSelected < m_SelectMaps.size();
	switch (dwCommand)
	{
	case CMD_LCM_ADD:
		{
			CLTGUICtrl* pItem = m_pAvailList->GetSelectedControl();
			if (pItem && AddMap(pItem->GetParam1()))
				FillSelected(-1);
		}
		break;
	case CMD_LCM_ADD_ALL:
		for (uint32 i = 0; i < m_AvailMaps.size() && AddMap(i); i++)
			;
		FillSelected(-1);
		break;
	case CMD_LCM_REMOVE:
		if (bValidSelected)
		{
			m_SelectMaps.erase(m_SelectMaps.begin() + nSelected);
			FillSelected(std::min<int>(nSelected, (int)m_SelectMaps.size() - 1));
		}
		break;
	case CMD_LCM_REMOVE_ALL:
		m_SelectMaps.clear();
		FillSelected(-1);
		break;
	default:
		return CBaseScreenLightCycleCustom::OnCommand(dwCommand, dwParam1, dwParam2);
	}
	return 1;
}
