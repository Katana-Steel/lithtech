// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCircuit.cpp
//
// PURPOSE : Circuit Play tab of the light cycle screens
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenLightCycleCircuit.h"
#include "LightCycleGame.h"
#include "CircuitButeMgr.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrLives = 9725,
		kStrPermitted = 9726,
		kStrWaves = 9727,
		kStrSuperLightCycle = 9717,
		kStrLightCycle = 9718,
		kStrNotValid = 9747,
		kStrHelpCircuitList = 3495,
		kStrHelpRegular = 3496,
		kStrHelpSuper = 3497,
		kStrHelpLives = 3498,
		kStrHelpWaves = 3499,
	};

	const uint32 CMD_LC_SELECT_CIRCUIT = 0x440;

	uint32 LayoutColor(eScreenID eId, const char* szAttribute, uint32 nDefault)
	{
		LTVector v = g_pLayoutMgr->GetScreenCustomVector(eId, szAttribute);
		if (v.x == 0.0f && v.y == 0.0f && v.z == 0.0f) return nDefault;
		return SET_ARGB(0xFF, (uint8)v.x, (uint8)v.y, (uint8)v.z);
	}
}

CScreenLightCycleCircuit::CScreenLightCycleCircuit() : CBaseScreenLightCycle(kTabCircuit)
{
	m_pList = LTNULL;
	m_pRegular = LTNULL;
	m_pSuper = LTNULL;
	m_pLives = LTNULL;
	m_pWaves = LTNULL;
	m_pImage = LTNULL;
}

LTBOOL CScreenLightCycleCircuit::Build()
{
	if (!CBaseScreenLightCycle::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;

	LTRect rcAvail = g_pLayoutMgr->GetScreenCustomRect(eId, "AvailRect");
	CLTGUIFrame* pListFrame = debug_new(CLTGUIFrame);
	pListFrame->Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame_solid.dtx"),
		(uint16)(rcAvail.right - rcAvail.left), (uint16)(rcAvail.bottom - rcAvail.top));
	pListFrame->SetBasePos(LTIntPt(rcAvail.left, rcAvail.top));
	pListFrame->Enable(LTFALSE);
	AddControl(pListFrame);

	m_pList = AddList(LTIntPt(rcAvail.left, rcAvail.top), (uint16)(rcAvail.bottom - rcAvail.top),
		LTTRUE, (uint16)(rcAvail.right - rcAvail.left - 32));
	m_pList->SetIndent(LTIntPt(5, 5));
	m_pList->SetFrameWidth(1);

	AddTextItem(RetailText(kStrPermitted).c_str(), LTNULL, kStrHelpCircuitList, g_pLayoutMgr->GetScreenCustomPoint(eId, "RestrictionPos"), LTTRUE);
	m_RetailHelp.Use(kStrHelpCircuitList);

	LTIntPt regularPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "RegularPos");
	LTIntPt superPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "SuperPos");
	LTIntPt restrictionPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "RestrictionPos");
	AddTextItem(RetailText(kStrLightCycle).c_str(), LTNULL, kStrHelpRegular, regularPos, LTTRUE);
	AddTextItem(RetailText(kStrSuperLightCycle).c_str(), LTNULL, kStrHelpSuper, superPos, LTTRUE);
	m_RetailHelp.Use(kStrHelpRegular);
	m_RetailHelp.Use(kStrHelpSuper);
	m_pRegular = AddTextItem(" ", LTNULL, kStrHelpRegular, LTIntPt(regularPos.x, restrictionPos.y), LTTRUE);
	m_pSuper = AddTextItem(" ", LTNULL, kStrHelpSuper, LTIntPt(superPos.x, restrictionPos.y), LTTRUE);

	m_pLives = AddTextItem(" ", LTNULL, kStrHelpLives, g_pLayoutMgr->GetScreenCustomPoint(eId, "LivesPos"), LTTRUE);
	m_pWaves = AddTextItem(" ", LTNULL, kStrHelpWaves, g_pLayoutMgr->GetScreenCustomPoint(eId, "WavesPos"), LTTRUE);
	m_RetailHelp.Use(kStrHelpLives);
	m_RetailHelp.Use(kStrHelpWaves);

	LTRect rcImage = g_pLayoutMgr->GetScreenCustomRect(eId, "ImageRect");
	m_ImageSize = LTIntPt(rcImage.right - rcImage.left, rcImage.bottom - rcImage.top);
	m_pImage = debug_new(CLTGUIFrame);
	m_pImage->Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame_solid.dtx"), (uint16)m_ImageSize.x, (uint16)m_ImageSize.y, LTTRUE);
	m_pImage->SetBasePos(g_pLayoutMgr->GetScreenCustomPoint(eId, "ImagePos"));
	m_pImage->Enable(LTFALSE);
	AddControl(m_pImage);

	return LTTRUE;
}

void CScreenLightCycleCircuit::FillList()
{
	eScreenID eId = (eScreenID)m_nScreenID;
	uint32 nCompleted = LayoutColor(eId, "CompletedCircuitColor", m_NonSelectedColor);
	uint32 nUncompleted = LayoutColor(eId, "UncompletedCircuitColor", m_NonSelectedColor);

	CLightCycleGame& game = CLightCycleGame::Instance();
	CCircuitButeMgr* pCircuits = CCircuitButeMgr::Instance();
	m_pList->RemoveAll();
	m_ListCircuits.clear();
	uint16 nSelect = CLTGUIListCtrl::kNoSelection;
	for (int i = 0; i < pCircuits->GetNumCircuits(); i++)
	{
		const CIRCUIT* pCircuit = pCircuits->GetCircuit(i);
		if (game.IsCircuitLocked(i)) continue;
		CLTGUITextCtrl* pItem = CreateTextItem(RetailText(pCircuit->nCircuitNameId).c_str(), CMD_LC_SELECT_CIRCUIT, kStrHelpCircuitList);
		pItem->SetParam1((uint32)i);
		pItem->SetColors(m_SelectedColor, game.IsCircuitCompleted(i) ? nCompleted : nUncompleted, m_DisabledColor);
		uint16 nIndex = m_pList->AddControl(pItem);
		m_ListCircuits.push_back(i);
		if (i == game.GetSelectedCircuit())
			nSelect = nIndex;
	}
	if (nSelect == CLTGUIListCtrl::kNoSelection && !m_ListCircuits.empty())
	{
		nSelect = 0;
	}
	if (nSelect != CLTGUIListCtrl::kNoSelection)
	{
		m_pList->SetSelection(nSelect);
		ShowCircuit(m_ListCircuits[nSelect]);
	}
	else
	{
		g_pLTClient->CPrint("LightCycleScreen: no circuit is unlocked.");
		ShowCircuit(-1);
	}
}

void CScreenLightCycleCircuit::ShowCircuit(int nCircuit)
{
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(nCircuit);
	EnableLaunch(pCircuit != NULL);
	if (!pCircuit)
	{
		m_pRegular->SetString(" ");
		m_pSuper->SetString(" ");
		m_pLives->SetString(" ");
		m_pWaves->SetString(" ");
		m_pImage->Show(LTFALSE);
		return;
	}
	CLightCycleGame::Instance().SetSelectedCircuit(nCircuit);

	m_pRegular->SetString(RetailText(pCircuit->nStandardCycleRestrictionId).c_str());
	m_pSuper->SetString(RetailText(pCircuit->nSuperCycleRestrictionId).c_str());

	char szText[256];
	FormatRetailString(kStrLives, szText, sizeof(szText), pCircuit->nInitialLives, 0);
	TextColorRuns runs;
	m_pLives->SetString(StripTextColorTags(szText, runs).c_str());
	FormatRetailString(kStrWaves, szText, sizeof(szText), (int)pCircuit->Waves.size(), 0);
	m_pWaves->SetString(StripTextColorTags(szText, runs).c_str());

	HTEXTURE hImage = pCircuit->sImage.empty() ? LTNULL : g_pInterfaceResMgr->GetTexture(pCircuit->sImage.c_str());
	if (!hImage)
	{
		g_pLTClient->CPrint("LightCycleScreen: circuit %d has no image %s.", nCircuit, pCircuit->sImage.c_str());
		m_pImage->Show(LTFALSE);
		return;
	}
	m_pImage->SetFrame(hImage);
	m_pImage->SetSize((uint16)m_ImageSize.x, (uint16)m_ImageSize.y);
	m_pImage->Show(LTTRUE);
}

void CScreenLightCycleCircuit::OnFocus(LTBOOL bFocus)
{
	CBaseScreenLightCycle::OnFocus(bFocus);
	if (bFocus)
	{
		FillList();
		SetSelection(GetIndex(m_pList));
	}
}

uint32 CScreenLightCycleCircuit::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_LC_SELECT_CIRCUIT)
	{
		uint16 nIndex = m_pList->GetSelectedIndex();
		if (nIndex < m_ListCircuits.size())
			ShowCircuit(m_ListCircuits[nIndex]);
		return 1;
	}
	return CBaseScreenLightCycle::OnCommand(dwCommand, dwParam1, dwParam2);
}

void CScreenLightCycleCircuit::OnLaunch()
{
	CLightCycleGame& game = CLightCycleGame::Instance();
	int nCircuit = game.GetSelectedCircuit();
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(nCircuit);
	if (!pCircuit)
		return;

	if (!pCircuit->IsCycleAllowed(game.GetPlayerCycle().c_str()))
	{
		MBCreate mb;
		mb.eType = LTMB_OK;
		g_pInterfaceMgr->ShowMessageBox(RetailText(kStrNotValid).c_str(), &mb);
		return;
	}
	game.StartCircuit(nCircuit);
}
