// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleVictory.cpp
//
// PURPOSE : Screen after a won light cycle circuit
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenLightCycleVictory.h"
#include "LightCycleGame.h"
#include "CircuitButeMgr.h"
#include "LightCycleShared.h"
#include "RetailStrings.h"
#include "ClientUtilities.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"
#include "GameClientShell.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrAllCircuits = 2561,
		kStrHelp = 2562,
		kStrUnlockedPowerups = 9749,
		kStrFirstPowerupName = 9750,
	};

	// The player can leave the screen after this time. Not taken from retail.
	const float kMinDelay = 1.0f;

	std::string Text(int nId)
	{
		char szText[512];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("LightCycleVictory: retail string %d is missing.", nId);
			return std::string();
		}
		TextColorRuns runs;
		return StripTextColorTags(szText, runs);
	}
}

CScreenLightCycleVictory::CScreenLightCycleVictory()
{
	m_pText = LTNULL;
	m_pHelp = LTNULL;
	m_fStartTime = 0.0f;
	m_fEndTime = 0.0f;
}

LTBOOL CScreenLightCycleVictory::Build()
{
	CreateTitle(nullptr);
	eScreenID eId = (eScreenID)m_nScreenID;

	LTRect rcText = g_pLayoutMgr->GetScreenCustomRect(eId, "VictoryStringRect");
	int nSize = g_pLayoutMgr->GetScreenCustomInt(eId, "VictoryStringSize");
	m_pText = AddTextItem(" ", LTNULL, LTNULL, LTIntPt(rcText.left, rcText.top), LTTRUE);
	if (nSize > 0) m_pText->SetFont(LTNULL, (uint8)nSize);
	m_pText->SetFixedWidth((uint16)(rcText.right - rcText.left));

	int nHelpSize = g_pLayoutMgr->GetScreenCustomInt(eId, "HelpStringSize");
	m_pHelp = AddTextItem(Text(kStrHelp).c_str(), LTNULL, LTNULL, g_pLayoutMgr->GetScreenCustomPoint(eId, "HelpStringPos"), LTTRUE);
	if (nHelpSize > 0) m_pHelp->SetFont(LTNULL, (uint8)nHelpSize);

	if (!CBaseScreen::Build()) return LTFALSE;
	UseBack(LTFALSE);
	return LTTRUE;
}

void CScreenLightCycleVictory::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		CLightCycleGame& game = CLightCycleGame::Instance();
		CCircuitButeMgr* pCircuits = CCircuitButeMgr::Instance();
		const CIRCUIT* pCircuit = pCircuits->GetCircuit(game.GetVictoryCircuit());
		std::string sText;
		if (pCircuit && pCircuit->nCircuitCompleteId)
			sText = Text(pCircuit->nCircuitCompleteId);

		bool bAll = true;
		for (int i = 0; i < pCircuits->GetNumCircuits(); i++)
		{
			if (!game.IsCircuitCompleted(i)) bAll = false;
		}
		if (bAll)
			sText += "\n" + Text(kStrAllCircuits);

		std::string sPowerups;
		const std::set<std::string>& unlocks = game.GetNewUnlocks();
		for (std::set<std::string>::const_iterator it = unlocks.begin(); it != unlocks.end(); ++it)
		{
			for (int n = 0; n < kLCPowerup_Count; n++)
			{
				if (!stricmp(it->c_str(), g_aszLCPowerupNames[n]))
					sPowerups += "\n" + Text(kStrFirstPowerupName + n);
			}
		}
		if (!sPowerups.empty())
			sText += "\n\n" + Text(kStrUnlockedPowerups) + sPowerups;

		m_pText->SetString(sText.empty() ? " " : sText.c_str());

		float fDelay = g_pLayoutMgr->GetScreenCustomFloat((eScreenID)m_nScreenID, "Delay");
		m_fStartTime = g_pLTClient->GetTime();
		m_fEndTime = m_fStartTime + (fDelay > 0.0f ? fDelay : 10.0f);
	}
	CBaseScreen::OnFocus(bFocus);
}

void CScreenLightCycleVictory::Escape()
{
	CLightCycleGame::Instance().ReturnToMenu();
}

LTBOOL CScreenLightCycleVictory::HandleKeyDown(int key, int rep)
{
	if (g_pLTClient->GetTime() > m_fStartTime + kMinDelay)
	{
		Escape();
		return LTTRUE;
	}
	return LTFALSE;
}

LTBOOL CScreenLightCycleVictory::OnLButtonDown(int x, int y)
{
	return HandleKeyDown(0, 0);
}

LTBOOL CScreenLightCycleVictory::Render(HSURFACE hDestSurf)
{
	CBaseScreen::Render(hDestSurf);
	if (g_pLTClient->GetTime() >= m_fEndTime)
		Escape();
	return LTTRUE;
}
