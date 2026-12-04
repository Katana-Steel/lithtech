// HUD item that shows the permission sets of the player (retail CHUDPermissions).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TRONPlayerStats.h"
#include "TronInterfaceMgr.h"

namespace
{
	// Retail flashes a new permission set 8 times, one second each.
	const uint8 kFlashCount = 8;
	const float kFlashTime = 1.0f;

	HTEXTURE LoadPSetTexture(const char* szName, LT_POLYFT4* pPoly)
	{
		HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(szName);
		if (!hTex)
		{
			g_pLTClient->CPrint("ERROR CHUDPermissions: cannot load %s", szName);
			return LTNULL;
		}

		// Retail samples the texel centres at the edges.
		uint32 w = 0, h = 0;
		float u = 0.0f, v = 0.0f;
		if (g_pTexInterface->GetTextureDims(hTex, w, h) == LT_OK && w && h)
		{
			u = 0.5f / (float)w;
			v = 0.5f / (float)h;
		}
		g_pDrawPrim->SetRGBA(pPoly, argbWhite);
		g_pDrawPrim->SetUVWH(pPoly, u, v, 1.0f - 2.0f * u, 1.0f - 2.0f * v);
		return hTex;
	}

	const char* HUDLayoutTag(int nLayout, const char* szAttribute)
	{
		static char s_szTag[32];
		sprintf(s_szTag, "HUDLayout%d", nLayout);
		if (!g_pLayoutMgr->HasValue(s_szTag, szAttribute))
			sprintf(s_szTag, "HUDLayout0");
		return s_szTag;
	}
}

CHUDPermissions::CHUDPermissions()
{
	m_UpdateFlags = kHUDPermissions;

	m_fScale = 0.0f;
	m_nPermissions = 0;
	m_nFlashing = 0;
	m_nFlashCount = 0;
	m_fFlashTime = 0.0f;
	m_hBaseTex = LTNULL;
	for (int i = 0; i < kNumPSets; i++)
		m_hHaveTex[i] = LTNULL;
}

LTBOOL CHUDPermissions::Init()
{
	UpdateLayout();

	m_nPermissions = 0;
	m_nFlashing = 0;
	m_nFlashCount = 0;

	m_hBaseTex = LoadPSetTexture("interface\\hud\\pset_base.dtx", &m_Base);
	for (int i = 0; i < kNumPSets; i++)
	{
		char szName[64];
		sprintf(szName, "interface\\hud\\pset_blue_%d.dtx", i + 1);
		m_hHaveTex[i] = LoadPSetTexture(szName, &m_Have[i]);
	}
	return LTTRUE;
}

void CHUDPermissions::Term()
{
}

void CHUDPermissions::Render()
{
	if (!IsVisible())
		return;

	if (!m_hBaseTex)
		return;

	if (m_nFlashCount)
	{
		m_fFlashTime -= g_pLTClient->GetFrameTime();
		if (m_fFlashTime < 0.0f)
		{
			m_fFlashTime += kFlashTime;
			if (--m_nFlashCount == 0)
				m_nFlashing = 0;
		}
	}

	SetRenderState();
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);

	g_pDrawPrim->SetTexture(m_hBaseTex);
	g_pDrawPrim->DrawPrim(&m_Base);

	for (int i = 0; i < kNumPSets; i++)
	{
		uint8 nBit = (uint8)(1 << i);
		if (!(m_nPermissions & nBit) || !m_hHaveTex[i])
			continue;

		uint8 nAlpha = 0xFF;
		if (m_nFlashing & nBit)
		{
			// Two fade-ins in each second of the flash.
			float fPhase = 2.0f * m_fFlashTime;
			if (fPhase > 1.0f)
				fPhase -= 1.0f;
			nAlpha = (uint8)((1.0f - fPhase) * 255.0f);
		}
		g_pDrawPrim->SetALPHA(&m_Have[i], nAlpha);
		g_pDrawPrim->SetTexture(m_hHaveTex[i]);
		g_pDrawPrim->DrawPrim(&m_Have[i]);
	}
}

void CHUDPermissions::Update()
{
	uint8 nOld = m_nPermissions;
	uint8 nRequired = 0;
	g_pTronPlayerStats->GetPermissions(m_nPermissions, nRequired);

	uint8 nNew = (uint8)(m_nPermissions & ~nOld);
	if (nNew)
	{
		if (!m_nFlashCount)
			m_fFlashTime = kFlashTime;
		m_nFlashCount = kFlashCount;
		m_nFlashing |= nNew;
	}

	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}
}

void CHUDPermissions::UpdateLayout()
{
	int nLayout = GetConsoleInt("HUDLayout", 0);

	LTIntPt offset = g_pLayoutMgr->GetPoint(HUDLayoutTag(nLayout, "PsetOffset"), "PsetOffset");
	float w = (float)g_pLayoutMgr->GetInt(HUDLayoutTag(nLayout, "PsetWidth"), "PsetWidth", 0);
	float h = (float)g_pLayoutMgr->GetInt(HUDLayoutTag(nLayout, "PsetHeight"), "PsetHeight", 0);

	// Retail puts the base at the bottom centre of the screen, at its texture size.
	float x = 320.0f * g_pInterfaceResMgr->GetXRatio() - 0.5f * w + (float)offset.x;
	float y = 480.0f * g_pInterfaceResMgr->GetYRatio() - h + (float)offset.y;

	g_pDrawPrim->SetXYWH(&m_Base, x, y, w, h);
	for (int i = 0; i < kNumPSets; i++)
		g_pDrawPrim->SetXYWH(&m_Have[i], x, y, w, h);
}
