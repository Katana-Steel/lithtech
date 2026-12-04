// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCustomGame.cpp
//
// PURPOSE : Custom Settings tab of the light cycle screens: speed, trail, opponents and powerups
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ScreenLightCycleCustomGame.h"
#include "LightCycleCustomConfig.h"
#include "LightCycleGame.h"
#include "LayoutMgr.h"

namespace
{
	// Retail CRES string IDs.
	enum
	{
		kStrMaxOpponents = 9616,
		kStrHelpMaxOpponents = 9617,
		kStrOpponentSkill = 9618,
		kStrHelpOpponentSkill = 9619,
		kStrOpponentType = 9624,
		kStrHelpOpponentType = 9625,
		kStrLightCycle = 9626,		// then Super Light Cycle, Mixed
		kStrGameSpeed = 9646,
		kStrHelpGameSpeed = 9647,
		kStrTrailLength = 9648,
		kStrHelpTrailLength = 9649,
		kStrFirstSpeed = 9664,		// Slow, Normal, Fast, Extreme
		kStrFirstTrail = 9668,		// Short, Normal, Long, Extreme
		kStrFirstSkill = 9690,		// Easy, Normal, Advanced, Expert, Mixed
	};

	const int kNumGameValues = 4;
	const int kSettingHeaderWidth = 125;
	const uint8 kSettingFontSize = 14;
	const int kPowerupHeaderWidth = 130;

	// The retail powerup toggles: a label and a help text for each. Retail has no toggle for the Wall Extender.
	struct PowerupToggle
	{
		LightCyclePowerupType	eType;
		int						nStr;
	};
	const PowerupToggle kToggles[] =
	{
		{ kLCPowerup_Shield, 9600 },
		{ kLCPowerup_Turbo, 9602 },
		{ kLCPowerup_TrailSpike, 9604 },
		{ kLCPowerup_Missile, 9606 },
		{ kLCPowerup_TurboCurse, 9608 },
		{ kLCPowerup_Grab, 9610 },
		{ kLCPowerup_TrailReset, 9612 },
		{ kLCPowerup_ForceUse, 9614 },
	};
}

CScreenLightCycleCustomGame::CScreenLightCycleCustomGame() : CBaseScreenLightCycleCustom(kTabCustomGame)
{
	m_nGameSpeed = 1;
	m_nTrailLength = 1;
	m_nMaxOpponents = 3;
	m_nOpponentSkill = 1;
	m_nOpponentType = 0;
	for (int i = 0; i < kLCPowerup_Random; i++)
	{
		m_bPowerups[i] = LTTRUE;
		m_pPowerups[i] = LTNULL;
	}
}

LTBOOL CScreenLightCycleCustomGame::Build()
{
	if (!CBaseScreenLightCycleCustom::Build())
		return LTFALSE;

	eScreenID eId = (eScreenID)m_nScreenID;
	AddConfigCommands(g_pLayoutMgr->GetScreenCustomPoint(eId, "CommandPos"));

	LTRect rcSettings = g_pLayoutMgr->GetScreenCustomRect(eId, "AvailRect");
	LTIntPt pos(rcSettings.left, rcSettings.top);

	CLTGUICycleCtrl* pCycle = AddCycle(RetailText(kStrGameSpeed, true).c_str(), kStrHelpGameSpeed, kSettingHeaderWidth, &m_nGameSpeed, pos);
	for (int i = 0; i < kNumGameValues; i++)
		pCycle->AddString(RetailText(kStrFirstSpeed + i).c_str());
	pCycle->SetFont(LTNULL, kSettingFontSize);
	pos.y += pCycle->GetBaseHeight();

	pCycle = AddCycle(RetailText(kStrTrailLength, true).c_str(), kStrHelpTrailLength, kSettingHeaderWidth, &m_nTrailLength, pos);
	for (int i = 0; i < kNumGameValues; i++)
		pCycle->AddString(RetailText(kStrFirstTrail + i).c_str());
	pCycle->SetFont(LTNULL, kSettingFontSize);
	pos.y += pCycle->GetBaseHeight();

	pCycle = AddCycle(RetailText(kStrMaxOpponents, true).c_str(), kStrHelpMaxOpponents, kSettingHeaderWidth, &m_nMaxOpponents, pos);
	for (int i = 1; i <= CLightCycleCustomConfig::kMaxOpponents; i++)
	{
		char szCount[8];
		sprintf(szCount, "%d", i);
		pCycle->AddString(szCount);
	}
	pCycle->SetFont(LTNULL, kSettingFontSize);
	pos.y += pCycle->GetBaseHeight();

	pCycle = AddCycle(RetailText(kStrOpponentSkill, true).c_str(), kStrHelpOpponentSkill, kSettingHeaderWidth, &m_nOpponentSkill, pos);
	for (int i = 0; i < CLightCycleCustomConfig::kSkillMixed; i++)
		pCycle->AddString(RetailText(kStrFirstSkill + i).c_str());
	pCycle->SetFont(LTNULL, kSettingFontSize);
	pos.y += pCycle->GetBaseHeight();

	pCycle = AddCycle(RetailText(kStrOpponentType, true).c_str(), kStrHelpOpponentType, kSettingHeaderWidth, &m_nOpponentType, pos);
	for (int i = 0; i <= CLightCycleCustomConfig::kTypeMixed; i++)
		pCycle->AddString(RetailText(kStrLightCycle + i).c_str());
	pCycle->SetFont(LTNULL, kSettingFontSize);

	const int nHelpIds[] = { kStrHelpGameSpeed, kStrHelpTrailLength, kStrHelpMaxOpponents, kStrHelpOpponentSkill, kStrHelpOpponentType };
	for (int nHelp : nHelpIds)
		m_RetailHelp.Use(nHelp);

	LTRect rcPowerups = g_pLayoutMgr->GetScreenCustomRect(eId, "SelectRect");
	LTIntPt indent = g_pLayoutMgr->GetScreenCustomPoint(eId, "LCPowerupListIndent");
	pos = LTIntPt(rcPowerups.left + indent.x, rcPowerups.top + indent.y);
	for (const PowerupToggle& toggle : kToggles)
	{
		m_pPowerups[toggle.eType] = AddToggle(RetailText(toggle.nStr, true).c_str(), toggle.nStr + 1, kPowerupHeaderWidth,
			&m_bPowerups[toggle.eType], pos);
		m_RetailHelp.Use(toggle.nStr + 1);
		pos.y += m_pPowerups[toggle.eType]->GetBaseHeight();
	}
	return LTTRUE;
}

void CScreenLightCycleCustomGame::LoadTab()
{
	const CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	m_nGameSpeed = (uint8)LTMIN(config.m_nGameSpeed, kNumGameValues - 1);
	m_nTrailLength = (uint8)LTMIN(config.m_nTrailLength, kNumGameValues - 1);
	m_nMaxOpponents = (uint8)(LTCLAMP(config.m_nMaxOpponents, 1, CLightCycleCustomConfig::kMaxOpponents) - 1);
	m_nOpponentSkill = (uint8)(LTCLAMP(config.m_nOpponentSkill, 1, CLightCycleCustomConfig::kSkillMixed) - 1);
	m_nOpponentType = (uint8)LTMIN(config.m_nOpponentType, CLightCycleCustomConfig::kTypeMixed);

	// A locked powerup stays off. The victory screen of a circuit unlocks it for custom play.
	uint16 nUnlocked = CLightCycleGame::Instance().GetUnlockedPowerups();
	for (int i = 0; i < kLCPowerup_Random; i++)
	{
		bool bUnlocked = (nUnlocked & (1 << i)) != 0;
		m_bPowerups[i] = bUnlocked && (config.m_nPowerups & (1 << i)) != 0;
		if (m_pPowerups[i])
			m_pPowerups[i]->Enable(bUnlocked);
	}
}

void CScreenLightCycleCustomGame::SaveTab()
{
	CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	config.m_nGameSpeed = m_nGameSpeed;
	config.m_nTrailLength = m_nTrailLength;
	config.m_nMaxOpponents = (uint8)(m_nMaxOpponents + 1);
	config.m_nOpponentSkill = (uint8)(m_nOpponentSkill + 1);
	config.m_nOpponentType = m_nOpponentType;

	// The toggle of a locked powerup is off and disabled. The configuration keeps its value.
	uint16 nUnlocked = CLightCycleGame::Instance().GetUnlockedPowerups();
	for (int i = 0; i < kLCPowerup_Random; i++)
	{
		if (!m_pPowerups[i] || !(nUnlocked & (1 << i)))
			continue;
		if (m_bPowerups[i])
			config.m_nPowerups |= (uint16)(1 << i);
		else
			config.m_nPowerups &= (uint16)~(1 << i);
	}
}
