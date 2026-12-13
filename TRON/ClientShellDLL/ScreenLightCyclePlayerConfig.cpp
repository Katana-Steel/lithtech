// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCyclePlayerConfig.cpp
//
// PURPOSE : Light Cycles tab of the light cycle screens: the cycle of the player
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenLightCyclePlayerConfig.h"
#include "LightCycleGame.h"
#include "LightCycleButeMgr.h"
#include "CircuitButeMgr.h"
#include "InterfaceMgr.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrType = 9672,
		kStrHelpType = 9673,
		kStrColor = 9674,
		kStrHelpColor = 9675,
		kStrLightCycle = 9626,
		kStrSuperLightCycle = 9627,
		kStrFirstStat = 9678,	// pairs of label and help: turbo speed, max accelerated speed, min speed,
								// turbo acceleration rate, acceleration rate, turn speed loss
		kStrNotValid = 9747,
	};

	const uint32 CMD_LC_CYCLE_CHANGED = 0x441;
	const int kHeaderWidth = 160;
}

CScreenLightCyclePlayerConfig::CScreenLightCyclePlayerConfig() : CBaseScreenLightCycle(kTabPlayerConfig)
{
	m_pType = LTNULL;
	m_pShade = LTNULL;
	m_nType = 0;
	m_nShade = 0;
	for (int i = 0; i < kNumStats; i++) m_pStats[i] = LTNULL;
	m_pIcon = LTNULL;
}

LTBOOL CScreenLightCyclePlayerConfig::Build()
{
	if (!CBaseScreenLightCycle::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;

	LTIntPt iconPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "LightCycleBackgroundPos");
	LTRect rcIcon = g_pLayoutMgr->GetScreenCustomRect(eId, "LightCycleBackgroundRect");
	m_pIcon = debug_new(CLTGUIFrame);
	m_pIcon->Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame_solid.dtx"),
		(uint16)(rcIcon.right - rcIcon.left), (uint16)(rcIcon.bottom - rcIcon.top), LTTRUE);
	m_pIcon->SetBasePos(iconPos);
	m_pIcon->Enable(LTFALSE);
	AddControl(m_pIcon);

	LTIntPt typePos = g_pLayoutMgr->GetScreenCustomPoint(eId, "TypeLeftArrowPos");
	LTIntPt shadePos = g_pLayoutMgr->GetScreenCustomPoint(eId, "ShadeLeftArrowPos");
	m_pType = AddCycle(RetailText(kStrType, true).c_str(), kStrHelpType, kHeaderWidth, &m_nType, typePos);
	m_pType->AddString(RetailText(kStrLightCycle).c_str());
	m_pType->AddString(RetailText(kStrSuperLightCycle).c_str());
	m_pType->NotifyOnChange(CMD_LC_CYCLE_CHANGED, this);

	m_pShade = AddCycle(RetailText(kStrColor, true).c_str(), kStrHelpColor, kHeaderWidth, &m_nShade, shadePos);
	m_RetailHelp.Use(kStrHelpType);
	m_RetailHelp.Use(kStrHelpColor);
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	for (int i = 0; i < pButes->GetNumShades(); i++)
	{
		m_pShade->AddString(RetailText(pButes->GetShade(i)->nNameId).c_str());
	}
	m_pShade->NotifyOnChange(CMD_LC_CYCLE_CHANGED, this);

	LTIntPt statsPos = g_pLayoutMgr->GetScreenCustomPoint(eId, "StatsPos");
	for (int i = 0; i < kNumStats; i++)
	{
		m_RetailHelp.Use(kStrFirstStat + 2 * i + 1);
		m_pStats[i] = AddTextItem(" ", LTNULL, kStrFirstStat + 2 * i + 1, statsPos, LTTRUE);
		statsPos.y += 2 * m_pStats[i]->GetBaseHeight();
	}
	return LTTRUE;
}

void CScreenLightCyclePlayerConfig::OnFocus(LTBOOL bFocus)
{
	if (bFocus)
	{
		CLightCycleGame::Instance().LoadProfile();
		const std::string& sCycle = CLightCycleGame::Instance().GetPlayerCycle();
		CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
		m_nType = 0;
		m_nShade = 0;
		for (int i = 0; i < pButes->GetNumShades(); i++)
		{
			const LIGHTCYCLE_SHADE* pShade = pButes->GetShade(i);
			if (!stricmp(pShade->szRegular, sCycle.c_str())) { m_nShade = (uint8)i; m_nType = 0; }
			if (!stricmp(pShade->szSuper, sCycle.c_str())) { m_nShade = (uint8)i; m_nType = 1; }
		}
		UpdateStats();
	}
	CBaseScreenLightCycle::OnFocus(bFocus);
	if (bFocus)
	{
		UpdateData(LTFALSE);
		SetSelection(GetIndex(m_pType));
	}
}

void CScreenLightCyclePlayerConfig::ApplySelection()
{
	const LIGHTCYCLE_SHADE* pShade = CLightCycleButeMgr::Instance()->GetShade(m_nShade);
	if (!pShade) return;
	CLightCycleGame::Instance().SetPlayerCycle(m_nType ? pShade->szSuper : pShade->szRegular);
	UpdateCycleName();
	UpdateStats();
}

void CScreenLightCyclePlayerConfig::UpdateStats()
{
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_COLOR* pColor = pButes->GetColor(CLightCycleGame::Instance().GetPlayerCycle().c_str());
	LIGHTCYCLE_SPEEDS speeds;
	memset(&speeds, 0, sizeof(speeds));
	// The menu shows the speeds of the cycle without a game speed scalar.
	float fScalar = pButes->GetSpeedScalar();
	float fTrail = pButes->GetMaxTrailLength(NULL);
	// The menu shows the cycles of the light cycle game, which use the CycleMod of their color.
	pButes->SetColorMods(true);
	pButes->SetGameSettings(1.0f, fTrail);
	bool bSpeeds = pColor && pButes->GetSpeeds(pColor, speeds);
	pButes->SetGameSettings(fScalar, fTrail);
	pButes->SetColorMods(CLightCycleGame::Instance().GetMode() != kLCGameMode_None);

	const float aValues[kNumStats] =
	{
		speeds.fMaxTurboSpeed, speeds.fBaseSpeed + speeds.fMaxManualSpeedAdd, speeds.fMinSpeed,
		speeds.fTurboAccelRate, speeds.fNormalAccelRate, speeds.fTurnSpeedLossPercent * 100.0f
	};
	for (int i = 0; i < kNumStats; i++)
	{
		char szValue[32];
		sprintf(szValue, i == kNumStats - 1 ? " %.0f%%" : " %.0f", aValues[i]);
		std::string sText = RetailText(kStrFirstStat + 2 * i) + (bSpeeds ? szValue : "");
		m_pStats[i]->SetString(sText.c_str());
	}

	HTEXTURE hIcon = (pColor && pColor->szHUDLivesIconTex[0]) ? g_pInterfaceResMgr->GetTexture(pColor->szHUDLivesIconTex) : LTNULL;
	if (hIcon)
	{
		m_pIcon->SetFrame(hIcon);
		m_pIcon->Show(LTTRUE);
	}
	else
	{
		m_pIcon->Show(LTFALSE);
	}
}

uint32 CScreenLightCyclePlayerConfig::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_LC_CYCLE_CHANGED)
	{
		m_pType->UpdateData(LTTRUE);
		m_pShade->UpdateData(LTTRUE);
		ApplySelection();
		return 1;
	}
	return CBaseScreenLightCycle::OnCommand(dwCommand, dwParam1, dwParam2);
}

void CScreenLightCyclePlayerConfig::OnLaunch()
{
	CLightCycleGame& game = CLightCycleGame::Instance();
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(game.GetSelectedCircuit());
	if (!pCircuit) return;
	if (!pCircuit->IsCycleAllowed(game.GetPlayerCycle().c_str()))
	{
		MBCreate mb;
		mb.eType = LTMB_OK;
		g_pInterfaceMgr->ShowMessageBox(RetailText(kStrNotValid).c_str(), &mb);
		return;
	}
	game.StartCircuit(game.GetSelectedCircuit());
}
