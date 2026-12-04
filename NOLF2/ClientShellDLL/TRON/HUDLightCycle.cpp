#include "Stdafx.h"
#include "HUDLightCycle.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "LightCycleClientMgr.h"
#include "LightCycleButeMgr.h"
#include "RetailStrings.h"
#include "LightCycleGame.h"
#include "CircuitButeMgr.h"
#include "ClientUtilities.h"
#include <stdio.h>

namespace
{
	const uint32 kTextColor = 0xFFFFFFFF;
	// A rider that crashed stays in the roster, dimmed. Not taken from retail.
	const uint32 kCrashedColor = 0x60FFFFFF;
	const uint32 kBoostedSpeedColor = 0xFFFF0000;

	// Retail CRES string IDs of the circuit intro.
	enum
	{
		kStrTrailLength = 9695,
		kStrCurrentWave = 9696,
		kStrCurrentLives = 9697,
		kStrGameSpeed = 9698,
		kStrFirstSpeedName = 9664,
		kStrFirstTrailName = 9668,
	};

	std::string HudText(int nId)
	{
		char szText[256];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("HUDLightCycle: the retail string %d is missing", nId);
			return std::string();
		}
		TextColorRuns runs;
		return StripTextColorTags(szText, runs);
	}
}

CHUDLightCycle::CHUDLightCycle()
{
	m_UpdateFlags = kHUDNone;
	m_pSpeedStr = LTNULL;
	m_nShownSpeed = -1;
	m_SpeedPos = LTIntPt(42, 8);
	m_nTextHeight = 24;
	m_nVBorder = 3;
	m_nHBorder = -28;
	m_nFrameWidth = 32;
	m_nFrameHeight = 28;
	m_IconPos = LTIntPt(320, 32);
	for (int i = 0; i < kLCPowerup_Count; i++) m_ahIcons[i] = LTNULL;
	m_nRosterFont = 4;
	m_RosterPos = LTIntPt(6, 42);
	m_nRosterTextHeight = 14;
	m_nRosterTextOffset = 4;
	m_nRosterLineOffset = 4;
	m_bRosterIconScaling = true;
	m_RosterIconSize = LTIntPt(32, 16);
	m_LivesIconPos = LTIntPt(625, 0);
	m_nLivesTextOffset = 4;
	m_nLivesTextHeight = 16;
	m_pLivesStr = LTNULL;
	m_nShownLives = -1;
	m_IntroPos = LTIntPt(320, 8);
	m_nIntroVBorder = 6;
	m_nIntroHBorder = 10;
	m_nIntroTitleHeight = 22;
	m_nIntroEntryHeight = 16;
	m_nIntroTitleSpace = 6;
	m_nIntroEntrySpace = 6;
	m_nIntroHeaderOffset = -100;
	m_nIntroValueOffset = 60;
	m_fIntroTime = 4.0f;
	m_fIntroShownFor = -2.0f;
	m_pIntroTitle = LTNULL;
}

LTBOOL CHUDLightCycle::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDLightCycle::ClearRoster()
{
	for (uint32 i = 0; i < m_Roster.size(); i++)
	{
		if (m_Roster[i].pText) g_pLTClient->GetFontManager()->DestroyPolyString(m_Roster[i].pText);
	}
	m_Roster.clear();
}

void CHUDLightCycle::ClearIntro()
{
	auto* pFonts = g_pLTClient->GetFontManager();
	if (m_pIntroTitle) pFonts->DestroyPolyString(m_pIntroTitle);
	m_pIntroTitle = LTNULL;
	for (uint32 i = 0; i < m_IntroHeaders.size(); i++) pFonts->DestroyPolyString(m_IntroHeaders[i]);
	for (uint32 i = 0; i < m_IntroValues.size(); i++) pFonts->DestroyPolyString(m_IntroValues[i]);
	m_IntroHeaders.clear();
	m_IntroValues.clear();
	m_fIntroShownFor = -2.0f;
}

CUIPolyString* CHUDLightCycle::CreateText(const char* szText, int nHeight, float fY)
{
	CUIPolyString* pStr = g_pLTClient->GetFontManager()->CreatePolyString(g_pInterfaceResMgr->GetFont(m_nRosterFont), szText, 0.0f, 0.0f);
	if (pStr)
	{
		pStr->SetCharScreenHeight((uint8)(nHeight * fY));
		pStr->SetColor(kTextColor);
	}
	return pStr;
}

void CHUDLightCycle::Term()
{
	ClearRoster();
	ClearIntro();
	if (m_pLivesStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pLivesStr);
		m_pLivesStr = LTNULL;
	}
	m_nShownLives = -1;
	if (m_pSpeedStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pSpeedStr);
		m_pSpeedStr = LTNULL;
	}
}

void CHUDLightCycle::UpdateLayout()
{
	char szTag[32];
	sprintf(szTag, "HUDLayout%d", GetConsoleInt("HUDLayout", 0));

	m_SpeedPos = g_pLayoutMgr->GetPoint(szTag, "SpeedometerPos");
	m_nTextHeight = g_pLayoutMgr->GetInt(szTag, "SpeedometerTextHeight", 24);
	m_nVBorder = g_pLayoutMgr->GetInt(szTag, "SpeedometerVBorder", 3);
	m_nHBorder = g_pLayoutMgr->GetInt(szTag, "SpeedometerHBorder", -28);
	m_nFrameWidth = g_pLayoutMgr->GetInt(szTag, "SpeedometerFrameWidth", 32);
	m_nFrameHeight = g_pLayoutMgr->GetInt(szTag, "SpeedometerFrameHeight", 28);
	m_IconPos = g_pLayoutMgr->GetPoint(szTag, "PowerupIconPos");
	m_RosterPos = g_pLayoutMgr->GetPoint(szTag, "RosterPosition");
	m_nRosterTextHeight = g_pLayoutMgr->GetInt(szTag, "RosterTextHeight", 14);
	m_nRosterTextOffset = g_pLayoutMgr->GetInt(szTag, "RosterTextOffset", 4);
	m_nRosterLineOffset = g_pLayoutMgr->GetInt(szTag, "RosterLineOffset", 4);
	m_bRosterIconScaling = g_pLayoutMgr->GetInt(szTag, "RosterEnableIconScaling", 1) != 0;
	m_RosterIconSize = g_pLayoutMgr->GetPoint(szTag, "RosterIconBaseSizeIfScalingIsEnabled");
	m_LivesIconPos = g_pLayoutMgr->GetPoint(szTag, "LivesIconPos");
	m_nLivesTextOffset = g_pLayoutMgr->GetInt(szTag, "LivesTextOffset", 4);
	m_nLivesTextHeight = g_pLayoutMgr->GetInt(szTag, "LivesTextHeight", 16);
	m_IntroPos = g_pLayoutMgr->GetPoint(szTag, "IntroMasterPos");
	m_nIntroVBorder = g_pLayoutMgr->GetInt(szTag, "IntroVFrameBorder", 6);
	m_nIntroHBorder = g_pLayoutMgr->GetInt(szTag, "IntroHFrameBorder", 10);
	m_nIntroTitleHeight = g_pLayoutMgr->GetInt(szTag, "IntroTitleHeight", 22);
	m_nIntroEntryHeight = g_pLayoutMgr->GetInt(szTag, "IntroEntryHeight", 16);
	m_nIntroTitleSpace = g_pLayoutMgr->GetInt(szTag, "IntroTitleSpace", 6);
	m_nIntroEntrySpace = g_pLayoutMgr->GetInt(szTag, "IntroEntrySpace", 6);
	m_nIntroHeaderOffset = g_pLayoutMgr->GetInt(szTag, "IntroHeaderOffset", -100);
	m_nIntroValueOffset = g_pLayoutMgr->GetInt(szTag, "IntroValueOffset", 60);
	m_fIntroTime = g_pLayoutMgr->GetFloat(szTag, "IntroValueTime", 4.0f);

	char szName[128];
	g_pLayoutMgr->GetString(szTag, "SpeedometerTexturedFrameName", szName, sizeof(szName));
	m_Frame.Load(szName);
	szName[0] = 0;
	g_pLayoutMgr->GetString(szTag, "IntroTexturedFrameName", szName, sizeof(szName));
	m_IntroFrame.Load(szName);

	for (int i = 0; i < kLCPowerup_Count; i++)
	{
		char szKey[32];
		sprintf(szKey, "PowerupIconTexture%d", i);
		szName[0] = '\0';
		g_pLayoutMgr->GetString(szTag, szKey, szName, sizeof(szName));
		m_ahIcons[i] = szName[0] ? g_pInterfaceResMgr->GetTexture(szName) : LTNULL;
	}

	Term();
	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(szTag, "SpeedometerFontNum", 4);
	m_nRosterFont = nFont;
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_pSpeedStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "0", 0.0f, 0.0f);
	if (m_pSpeedStr)
	{
		m_pSpeedStr->SetCharScreenHeight((uint8)(m_nTextHeight * g_pInterfaceResMgr->GetYRatio()));
		m_pSpeedStr->SetColor(kTextColor);
	}
	m_nShownSpeed = -1;
}

void CHUDLightCycle::Update()
{
}

void CHUDLightCycle::Render()
{
	CLightCycleClientMgr& cycleMgr = CLightCycleClientMgr::Instance();
	if (!cycleMgr.IsLocalRiding()) return;

	float fX = g_pInterfaceResMgr->GetXRatio();
	float fY = g_pInterfaceResMgr->GetYRatio();

	SetRenderState();

	// Retail CSHELL 0x1002fca9 prints the speed of the cycle with %d. It prints "0" after a crash and while the
	// IntroFX of the player plays.
	int nSpeed = (cycleMgr.IsLocalCrashed() || cycleMgr.IsLocalHeld()) ? 0 : (int)cycleMgr.GetLocalSpeed();
	if (m_pSpeedStr && nSpeed != m_nShownSpeed)
	{
		char szSpeed[16];
		sprintf(szSpeed, "%d", nSpeed);
		m_pSpeedStr->SetText(szSpeed);
		m_nShownSpeed = nSpeed;
	}

	if (m_pSpeedStr)
	{
		// Retail CSHELL 0x1002fd71: red under Turbo or a Turbo Curse, white during the IntroFX. Retail also draws it
		// red if the light cycle manager +0xec is 0x14 or 0x15. That value is not decoded.
		bool bBoosted = !cycleMgr.IsLocalHeld() && cycleMgr.IsLocalTurboOrCursed();
		m_pSpeedStr->SetColor(bBoosted ? kBoostedSpeedColor : kTextColor);
		float fTextW = m_pSpeedStr->GetWidth();
		float l = m_SpeedPos.x * fX;
		float t = m_SpeedPos.y * fY;
		float r = l + LTMAX((float)m_nFrameWidth * fX, fTextW - m_nHBorder * fX);
		float b = t + LTMAX((float)m_nFrameHeight, (float)(m_nTextHeight + 2 * m_nVBorder)) * fY;
		m_Frame.Draw(l, t, r, b);
		m_pSpeedStr->SetPosition(r + m_nHBorder * fX - fTextW, t + m_nVBorder * fY);
		m_pSpeedStr->Render();
	}

	RenderRoster(fX, fY);
	RenderLives(fX, fY);
	RenderIntro(fX, fY);
	RenderCountdown(fX, fY);

	uint8 nPowerup = cycleMgr.GetLocalPowerup();
	if (nPowerup < kLCPowerup_Count && m_ahIcons[nPowerup])
	{
		uint32 w = 0, h = 0;
		g_pTexInterface->GetTextureDims(m_ahIcons[nPowerup], w, h);
		float fW = w * fX, fH = h * fY;
		LT_POLYFT4 poly;
		g_pDrawPrim->SetXYWH(&poly, m_IconPos.x * fX - fW / 2.0f, m_IconPos.y * fY - fH / 2.0f, fW, fH);
		g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
		g_pDrawPrim->SetRGBA(&poly, 0xFFFFFFFF);
		g_pDrawPrim->SetTexture(m_ahIcons[nPowerup]);
		g_pDrawPrim->DrawPrim(&poly);
	}
}

void CHUDLightCycle::RenderRoster(float fX, float fY)
{
	CLightCycleClientMgr& cycleMgr = CLightCycleClientMgr::Instance();
	uint32 nRiders = cycleMgr.GetNumCyclists();

	bool bSame = (m_Roster.size() == nRiders);
	for (uint32 i = 0; i < nRiders && bSame; i++)
	{
		uint8 nColorId; uint32 nNameId; bool bCrashed;
		cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
		bSame = (m_Roster[i].nNameId == nNameId);
	}
	if (!bSame)
	{
		ClearRoster();
		CUIFont* pFont = g_pInterfaceResMgr->GetFont(m_nRosterFont);
		for (uint32 i = 0; i < nRiders; i++)
		{
			uint8 nColorId; uint32 nNameId; bool bCrashed;
			cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
			char szName[64] = "";
			if (nNameId && !LoadRetailString((int)nNameId, szName, sizeof(szName)))
			{
				g_pLTClient->CPrint("HUDLightCycle: the retail string %u of a rider name is missing", nNameId);
			}
			RosterLine line;
			line.nNameId = nNameId;
			line.pText = g_pLTClient->GetFontManager()->CreatePolyString(pFont, szName, 0.0f, 0.0f);
			if (line.pText)
			{
				line.pText->SetCharScreenHeight((uint8)(m_nRosterTextHeight * fY));
			}
			m_Roster.push_back(line);
		}
	}

	float fTop = m_RosterPos.y * fY;
	for (uint32 i = 0; i < nRiders; i++)
	{
		uint8 nColorId; uint32 nNameId; bool bCrashed;
		cycleMgr.GetCyclistInfo(i, nColorId, nNameId, bCrashed);
		uint32 nColor = bCrashed ? kCrashedColor : kTextColor;

		float fIconW = 0.0f, fIconH = (float)m_nRosterTextHeight * fY;
		const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
		HTEXTURE hIcon = (pColor && pColor->szHUDRosterIconTex[0]) ? g_pInterfaceResMgr->GetTexture(pColor->szHUDRosterIconTex) : LTNULL;
		if (hIcon)
		{
			uint32 w = 0, h = 0;
			g_pTexInterface->GetTextureDims(hIcon, w, h);
			if (m_bRosterIconScaling && m_RosterIconSize.x > 0 && m_RosterIconSize.y > 0)
			{
				w = m_RosterIconSize.x;
				h = m_RosterIconSize.y;
			}
			fIconW = w * fX;
			fIconH = h * fY;
			LT_POLYFT4 poly;
			g_pDrawPrim->SetXYWH(&poly, m_RosterPos.x * fX, fTop, fIconW, fIconH);
			g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
			g_pDrawPrim->SetRGBA(&poly, nColor);
			g_pDrawPrim->SetTexture(hIcon);
			g_pDrawPrim->DrawPrim(&poly);
		}

		CUIPolyString* pText = (i < m_Roster.size()) ? m_Roster[i].pText : LTNULL;
		float fLineH = fIconH;
		if (pText)
		{
			float fTextH = (float)m_nRosterTextHeight * fY;
			pText->SetColor(nColor);
			pText->SetPosition(m_RosterPos.x * fX + fIconW + m_nRosterTextOffset * fX, fTop + (fIconH - fTextH) / 2.0f);
			pText->Render();
			fLineH = LTMAX(fLineH, fTextH);
		}
		fTop += fLineH + m_nRosterLineOffset * fY;
	}
}

void CHUDLightCycle::RenderLives(float fX, float fY)
{
	CLightCycleGame& game = CLightCycleGame::Instance();
	if (!game.IsCircuit()) return;

	int nLives = game.GetLives();
	if (!m_pLivesStr || nLives != m_nShownLives)
	{
		char szLives[16];
		sprintf(szLives, "%d", nLives);
		if (m_pLivesStr) g_pLTClient->GetFontManager()->DestroyPolyString(m_pLivesStr);
		m_pLivesStr = CreateText(szLives, m_nLivesTextHeight, fY);
		m_nShownLives = nLives;
	}

	// LivesIconPos is the upper right corner of the icon. The count is left of it.
	float fRight = m_LivesIconPos.x * fX;
	float fTop = m_LivesIconPos.y * fY;
	float fIconW = 0.0f, fIconH = (float)m_nLivesTextHeight * fY;
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(game.GetPlayerCycle().c_str());
	HTEXTURE hIcon = (pColor && pColor->szHUDLivesIconTex[0]) ? g_pInterfaceResMgr->GetTexture(pColor->szHUDLivesIconTex) : LTNULL;
	if (hIcon)
	{
		uint32 w = 0, h = 0;
		g_pTexInterface->GetTextureDims(hIcon, w, h);
		fIconW = w * fX;
		fIconH = h * fY;
		LT_POLYFT4 poly;
		g_pDrawPrim->SetXYWH(&poly, fRight - fIconW, fTop, fIconW, fIconH);
		g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
		g_pDrawPrim->SetRGBA(&poly, kTextColor);
		g_pDrawPrim->SetTexture(hIcon);
		g_pDrawPrim->DrawPrim(&poly);
	}
	if (m_pLivesStr)
	{
		float fTextH = (float)m_nLivesTextHeight * fY;
		m_pLivesStr->SetPosition(fRight - fIconW - m_nLivesTextOffset * fX - m_pLivesStr->GetWidth(), fTop + (fIconH - fTextH) / 2.0f);
		m_pLivesStr->Render();
	}
}

void CHUDLightCycle::RenderIntro(float fX, float fY)
{
	CLightCycleGame& game = CLightCycleGame::Instance();
	float fStart = game.GetWaveStartTime();
	if (game.GetMode() == kLCGameMode_None || fStart < 0.0f) return;
	float fNow = g_pLTClient->GetTime();
	if (fNow - fStart > m_fIntroTime) return;

	if (m_fIntroShownFor != fStart)
	{
		ClearIntro();
		m_fIntroShownFor = fStart;
		const CIRCUIT* pCircuit = game.IsCircuit() ? CCircuitButeMgr::Instance()->GetCircuit(game.GetCircuit()) : NULL;
		m_pIntroTitle = CreateText(pCircuit ? HudText(pCircuit->nCircuitNameId).c_str() : " ", m_nIntroTitleHeight, fY);

		char szValue[32];
		std::vector<std::pair<std::string, std::string> > entries;
		if (game.IsCircuit())
		{
			sprintf(szValue, "%d / %d", game.GetWave() + 1, game.GetWaveCount());
			entries.push_back(std::make_pair(HudText(kStrCurrentWave), std::string(szValue)));
			sprintf(szValue, "%d", game.GetLives());
			entries.push_back(std::make_pair(HudText(kStrCurrentLives), std::string(szValue)));
		}
		if (game.GetSpeedId() >= 0)
			entries.push_back(std::make_pair(HudText(kStrGameSpeed), HudText(kStrFirstSpeedName + game.GetSpeedId())));
		if (game.GetTrailId() >= 0)
			entries.push_back(std::make_pair(HudText(kStrTrailLength), HudText(kStrFirstTrailName + game.GetTrailId())));
		for (uint32 i = 0; i < entries.size(); i++)
		{
			m_IntroHeaders.push_back(CreateText(entries[i].first.c_str(), m_nIntroEntryHeight, fY));
			m_IntroValues.push_back(CreateText(entries[i].second.c_str(), m_nIntroEntryHeight, fY));
		}
	}

	// IntroMasterPos is the top middle of the frame.
	float fCenter = m_IntroPos.x * fX;
	float fHeight = (float)(2 * m_nIntroVBorder + m_nIntroTitleHeight + m_nIntroTitleSpace);
	fHeight += m_IntroHeaders.size() * (float)(m_nIntroEntryHeight + m_nIntroEntrySpace);
	float fHalfW = (float)LTMAX(-m_nIntroHeaderOffset, m_nIntroValueOffset) + m_nIntroHBorder + 60.0f;
	if (m_pIntroTitle) fHalfW = LTMAX(fHalfW * fX, m_pIntroTitle->GetWidth() / 2.0f + m_nIntroHBorder * fX) / fX;
	float fTop = m_IntroPos.y * fY;
	m_IntroFrame.Draw(fCenter - fHalfW * fX, fTop, fCenter + fHalfW * fX, fTop + fHeight * fY);

	float fLine = fTop + m_nIntroVBorder * fY;
	if (m_pIntroTitle)
	{
		m_pIntroTitle->SetPosition(fCenter - m_pIntroTitle->GetWidth() / 2.0f, fLine);
		m_pIntroTitle->Render();
	}
	fLine += (m_nIntroTitleHeight + m_nIntroTitleSpace) * fY;
	for (uint32 i = 0; i < m_IntroHeaders.size(); i++)
	{
		if (m_IntroHeaders[i])
		{
			m_IntroHeaders[i]->SetPosition(fCenter + m_nIntroHeaderOffset * fX, fLine);
			m_IntroHeaders[i]->Render();
		}
		if (m_IntroValues[i])
		{
			m_IntroValues[i]->SetPosition(fCenter + m_nIntroValueOffset * fX, fLine);
			m_IntroValues[i]->Render();
		}
		fLine += (m_nIntroEntryHeight + m_nIntroEntrySpace) * fY;
	}
}

// Retail CSHELL 0x100cf6f0: the countdown 3, 2, 1, 0 of the ride start. Each number shows for a quarter of the
// time and fades out. Retail draws it in the circuit, custom and multiplayer light cycle games only.
void CHUDLightCycle::RenderCountdown(float fX, float fY)
{
	const float kCountdownTime = 4.0f;
	CLightCycleClientMgr& cycleMgr = CLightCycleClientMgr::Instance();
	float fStart = cycleMgr.GetCountdownStart();
	if (fStart < 0.0f || CLightCycleGame::Instance().GetMode() == kLCGameMode_None) return;

	float fElapsed = g_pLTClient->GetTime() - fStart;
	if (fElapsed > kCountdownTime)
	{
		cycleMgr.StopCountdown();
		return;
	}

	float fStep = kCountdownTime * 0.25f;
	int nStep = LTCLAMP((int)(fElapsed / fStep), 0, 3);
	char szTex[64];
	LTSNPrintF(szTex, sizeof(szTex), "interface\\hud\\tronnumber_%d.dtx", 3 - nStep);
	HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(szTex);
	if (!hTex)
	{
		g_pLTClient->CPrint("HUDLightCycle: the countdown texture %s is missing", szTex);
		cycleMgr.StopCountdown();
		return;
	}

	float fAlpha = 1.0f - (fElapsed - nStep * fStep) / fStep;
	uint32 w = 0, h = 0;
	float fU = 0.0f, fV = 0.0f;
	if (g_pTexInterface->GetTextureDims(hTex, w, h) == LT_OK && w && h)
	{
		fU = 0.5f / w;
		fV = 0.5f / h;
	}
	LT_POLYFT4 poly;
	g_pDrawPrim->SetXYWH(&poly, 256.0f * fX, 20.0f * fY, 128.0f * fX, 128.0f * fY);
	g_pDrawPrim->SetUVWH(&poly, fU, fV, 1.0f - 2.0f * fU, 1.0f - 2.0f * fV);
	g_pDrawPrim->SetRGBA(&poly, ((uint32)(LTCLAMP(fAlpha, 0.0f, 1.0f) * 255.0f) << 24) | 0x00FFFFFF);
	g_pDrawPrim->SetTexture(hTex);
	g_pDrawPrim->DrawPrim(&poly);
}
