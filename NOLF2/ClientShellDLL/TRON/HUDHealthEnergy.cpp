// ----------------------------------------------------------------------- //
//
// MODULE  : HUDHealthEnergy.cpp
//
// PURPOSE : HUDItem to display health cache and energy
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "HUDHealthEnergy.h"
#include "PlayerStats.h"
#include "InterfaceMgr.h"
#include "TronLayoutMgr.h"
#include "TronPlayerMgr.h"
#include <algorithm>

//******************************************************************************************
//**
//** HUD health cache and energy display
//**
//******************************************************************************************

// The retail HUD reads its geometry from [HUDLayout<n>] in LAYOUT.TXT.
// Texture rects are in pixels of INTERFACE/HUD/HUD.DTX. Offsets are in screen pixels,
// they are not scaled, and they start at the bottom centre of the screen.
// The health group goes right from the centre. The energy group is its mirror image.

namespace
{
	const uint32 argbTransWhite		= 0x80FFFFFF;
	const uint32 argbBar			= 0xC0FFFFFF;
}

CHUDHealthEnergy::CHUDHealthEnergy()
{
	m_UpdateFlags = kHUDHealth | kHUDEnergy;
	m_fScale = 0.0f;
	m_iHealth = m_iHealthMax = m_iEnergy = m_iEnergyMax = 0;
	m_iHealthWidth = m_iEnergyWidth = 0;
	m_hHUDTex = LTNULL;
	m_fTexWidth = m_fTexHeight = 1.0f;
	m_iFontNum = 0;
	m_iFontSize = 0;
	m_pHealthStr = LTNULL;
	m_pEnergyStr = LTNULL;
}


LTBOOL CHUDHealthEnergy::Init()
{
	m_hHUDTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\hud.dtx");
	uint32 w = 0, h = 0;
	if (m_hHUDTex && g_pTexInterface->GetTextureDims(m_hHUDTex, w, h) == LT_OK && w && h)
	{
		m_fTexWidth = (float)w;
		m_fTexHeight = (float)h;
	}
	else
	{
		g_pLTClient->CPrint("ERROR CHUDHealthEnergy: cannot load interface\\hud\\hud.dtx");
	}

	g_pDrawPrim->SetRGBA(&m_HealthBG, argbTransWhite);
	g_pDrawPrim->SetRGBA(&m_EnergyBG, argbTransWhite);
	g_pDrawPrim->SetRGBA(&m_HealthBar, argbBar);
	g_pDrawPrim->SetRGBA(&m_EnergyBar, argbBar);
	g_pDrawPrim->SetRGBA(&m_EnergyTransfer, argbBar);

	UpdateLayout();
	return LTTRUE;
}

void CHUDHealthEnergy::Term()
{
	if (m_pHealthStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pHealthStr);
		m_pHealthStr = LTNULL;
	}
	if (m_pEnergyStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pEnergyStr);
		m_pEnergyStr = LTNULL;
	}
}

void CHUDHealthEnergy::Render()
{
	if (!IsVisible())
		return;

	if (!m_hHUDTex)
		return;

	SetRenderState();

	DrawHUDPrim(m_HealthBG);
	DrawHUDPrim(m_EnergyBG);
	DrawHUDPrim(m_HealthBar);
	DrawHUDPrim(m_EnergyBar);

	if (g_pTronPlayerMgr->IsTransferringEnergy())
		DrawHUDPrim(m_EnergyTransfer);

	if (m_pHealthStr)
		m_pHealthStr->Render();
	if (m_pEnergyStr)
		m_pEnergyStr->Render();
}

void CHUDHealthEnergy::Update()
{
	if (g_pInterfaceResMgr->GetXRatio() != m_fScale)
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}

	m_iHealth = g_pPlayerStats->GetHealth();
	m_iEnergy = g_pTronPlayerStats->GetEnergy();
	m_iHealthMax = g_pPlayerStats->GetMaxHealth();
	m_iEnergyMax = g_pTronPlayerStats->GetMaxEnergy();

	float fHealth = m_iHealthMax ? std::min(1.0f, (float)m_iHealth / (float)m_iHealthMax) : 0.0f;
	float fEnergy = m_iEnergyMax ? std::min(1.0f, (float)m_iEnergy / (float)m_iEnergyMax) : 0.0f;

	// The health bar shrinks to its left edge, the energy bar to its right edge.
	m_HealthBar.verts[1].x = m_HealthBar.verts[2].x = m_HealthBar.verts[0].x + m_iHealthWidth * fHealth;
	m_EnergyBar.verts[0].x = m_EnergyBar.verts[3].x = m_EnergyBar.verts[1].x - m_iEnergyWidth * fEnergy;

	char buf[16];
	if (m_pHealthStr)
	{
		snprintf(buf, sizeof(buf), "%u", m_iHealth);
		m_pHealthStr->SetText(buf);
		PlaceText(m_pHealthStr, m_HealthTextOffset, true);
	}
	if (m_pEnergyStr)
	{
		snprintf(buf, sizeof(buf), "%u", m_iEnergy);
		m_pEnergyStr->SetText(buf);
		PlaceText(m_pEnergyStr, m_EnergyTextOffset, false);
	}

	// During an energy transfer, the deficit bar shows the energy that the transfer takes.
	if (g_pTronPlayerMgr->IsTransferringEnergy() && m_iEnergyMax)
	{
		float fDrain = (float)g_pTronPlayerMgr->GetEnergyRequired() * g_pTronPlayerMgr->GetPercentEnergyTransferred();
		float fDrainWidth = std::min((float)m_iEnergyWidth, m_iEnergyWidth * fDrain / (float)m_iEnergyMax);
		m_EnergyTransfer.verts[0].x = m_EnergyTransfer.verts[3].x = m_EnergyBar.verts[0].x;
		m_EnergyTransfer.verts[1].x = m_EnergyTransfer.verts[2].x = m_EnergyBar.verts[0].x + fDrainWidth;
	}
}

// Outside a BeginDrawPrim block, each DrawPrim clears the texture when it ends.
void CHUDHealthEnergy::DrawHUDPrim(LT_POLYFT4 &poly)
{
	g_pDrawPrim->SetTexture(m_hHUDTex);
	g_pDrawPrim->DrawPrim(&poly);
}

void CHUDHealthEnergy::SetBar(LT_POLYFT4 &poly, const LTRect &texRect, float x, float y, float w, float h)
{
	g_pDrawPrim->SetXYWH(&poly, x, y, w, h);
	g_pDrawPrim->SetUVWH(&poly, texRect.left / m_fTexWidth, texRect.top / m_fTexHeight,
		(texRect.right - texRect.left) / m_fTexWidth, (texRect.bottom - texRect.top) / m_fTexHeight);
}

void CHUDHealthEnergy::PlaceText(CUIPolyString *pStr, LTIntPt offset, bool bRightJustify)
{
	float fCentreX = 320.0f * g_pInterfaceResMgr->GetXRatio();
	float fBottom = 480.0f * g_pInterfaceResMgr->GetYRatio();
	float x = fCentreX + offset.x - (bRightJustify ? pStr->GetWidth() : 0.0f);
	float y = fBottom + offset.y - pStr->GetHeight() / 2.0f;
	pStr->SetPosition(x, y);
}

void CHUDHealthEnergy::UpdateLayout()
{
	CTronLayoutMgr *pLayout = (CTronLayoutMgr *)g_pLayoutMgr;
	int nLayout = GetConsoleInt("HUDLayout",0);

	float fCentreX = 320.0f * g_pInterfaceResMgr->GetXRatio();
	float fBottom = 480.0f * g_pInterfaceResMgr->GetYRatio();

	float fBarHeight = (float)pLayout->GetHUDInt(nLayout, "BarHeight");
	m_iHealthWidth = pLayout->GetHUDInt(nLayout, "HealthBarWidth");
	m_iEnergyWidth = pLayout->GetHUDInt(nLayout, "EnergyBarWidth");

	LTRect rTex = pLayout->GetHUDRect(nLayout, "HealthBGTex");
	LTIntPt off = pLayout->GetHUDPoint(nLayout, "HealthBGOffset");
	SetBar(m_HealthBG, rTex, fCentreX + off.x, fBottom + off.y,
		(float)(rTex.right - rTex.left), (float)(rTex.bottom - rTex.top));

	rTex = pLayout->GetHUDRect(nLayout, "EnergyBGTex");
	off = pLayout->GetHUDPoint(nLayout, "EnergyBGOffset");
	float fWidth = (float)(rTex.right - rTex.left);
	SetBar(m_EnergyBG, rTex, fCentreX - off.x - fWidth, fBottom + off.y,
		fWidth, (float)(rTex.bottom - rTex.top));

	rTex = pLayout->GetHUDRect(nLayout, "HealthTex");
	off = pLayout->GetHUDPoint(nLayout, "HealthFGOffset");
	SetBar(m_HealthBar, rTex, fCentreX + off.x, fBottom + off.y, (float)m_iHealthWidth, fBarHeight);

	rTex = pLayout->GetHUDRect(nLayout, "EnergyTex");
	off = pLayout->GetHUDPoint(nLayout, "EnergyFGOffset");
	SetBar(m_EnergyBar, rTex, fCentreX + off.x - m_iEnergyWidth, fBottom + off.y, (float)m_iEnergyWidth, fBarHeight);

	rTex = pLayout->GetHUDRect(nLayout, "EnergyDeficitTex");
	SetBar(m_EnergyTransfer, rTex, fCentreX + off.x - m_iEnergyWidth, fBottom + off.y, 0.0f, fBarHeight);

	m_HealthTextOffset = pLayout->GetHUDPoint(nLayout, "HealthTextOffset");
	m_EnergyTextOffset = pLayout->GetHUDPoint(nLayout, "EnergyTextOffset");

	m_iFontNum = pLayout->GetHealthEnergyFont(nLayout);
	m_iFontSize = pLayout->GetHUDInt(nLayout, "HealthEnergyFontSize");
	CUIFont *pFont = g_pInterfaceResMgr->GetFont(m_iFontNum);

	Term();
	m_pHealthStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "", 0.0f, 0.0f);
	m_pEnergyStr = g_pLTClient->GetFontManager()->CreatePolyString(pFont, "", 0.0f, 0.0f);
	for (CUIPolyString *pStr : {m_pHealthStr, m_pEnergyStr})
	{
		if (!pStr)
			continue;
		if (m_iFontSize > 0)
			pStr->SetCharScreenHeight((uint8)m_iFontSize);
		pStr->SetColor(argbBar);
	}
}
