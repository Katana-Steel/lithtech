// HUD item that shows the working procedurals (retail CHUDProcedurals, CSHELL.DLL vtable 101e304c).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "SubroutineMgr.h"
#include "RetailStrings.h"
#include "CommandIDs.h"

namespace
{
	const char* const kTag = "ProceduralHUD";

	HTEXTURE LoadLayoutTexture(const char* szAttribute)
	{
		char szTex[128] = "";
		g_pLayoutMgr->GetString(kTag, szAttribute, szTex, sizeof(szTex));
		HTEXTURE hTex = szTex[0] ? g_pInterfaceResMgr->GetTexture(szTex) : LTNULL;
		if (!hTex)
			g_pLTClient->CPrint("CHUDProcedurals: cannot load %s %s. It is not drawn.", szAttribute, szTex);
		return hTex;
	}

	int LayoutInt(const char* szAttribute, int nDefault)
	{
		return g_pLayoutMgr->GetInt(kTag, szAttribute, nDefault);
	}

	void InitPoly(LT_POLYFT4* pPoly)
	{
		g_pDrawPrim->SetRGBA(pPoly, argbWhite);
		g_pDrawPrim->SetUVWH(pPoly, 0.0f, 0.0f, 1.0f, 1.0f);
	}

	void DrawPoly(HTEXTURE hTex, LT_POLYFT4* pPoly)
	{
		if (!hTex)
			return;
		g_pDrawPrim->SetTexture(hTex);
		g_pDrawPrim->DrawPrim(pPoly);
	}
}

CHUDProcedurals::CHUDProcedurals()
{
	m_UpdateFlags = kHUDProcedurals;
	m_nActive = 0;
	m_fScale = 0.0f;
	m_hFrame = m_hEmptyBar = m_hFullBar = LTNULL;
	m_nFont = 0;
	m_nFontSize = 22;
	m_nColor = argbWhite;
	m_nSpacing = 40;
	m_nTopBound = 60;
	m_nNextY = 60;
	m_nIconWidth = m_nIconHeight = 32;
	m_nIconOffset = 42;
	m_nBarXOffset = 68;
	m_nBarYOffset = 0;
	m_nBarWidth = 64;
	m_nBarHeight = 32;
	m_nTextXOffset = 10;
	m_nTextYOffset = 16;
	for (Slot & slot : m_Slots)
	{
		slot.bActive = false;
		slot.bLogged = false;
		slot.hIcon = LTNULL;
		slot.pText = LTNULL;
	}
}

LTBOOL CHUDProcedurals::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDProcedurals::Term()
{
	for (Slot & slot : m_Slots)
	{
		if (slot.pText)
		{
			g_pFontManager->DestroyPolyString(slot.pText);
			slot.pText = LTNULL;
		}
	}
}

// Retail 10031cd0: the frame, the icon and the bar of each working procedural. The text
// shows only while the progress key (command 158) is down.
// Retail 10031cd0 draws nothing in a multiplayer game, and nothing while the weapon chooser is
// open: CTronWeaponChooser 100af490 clears the flag +0x14 when it opens, and 100af440 sets it
// again when it closes.
void CHUDProcedurals::Render()
{
	if (!m_nActive || !IsVisible() || IsMultiplayerGame() || g_pInterfaceMgr->IsChoosingWeapon())
		return;

	bool bShowText = g_pLTClient->IsCommandOn(COMMAND_ID_TOGGLE_PROGRESS) != LTFALSE;

	SetRenderState();
	for (Slot & slot : m_Slots)
	{
		if (!slot.bActive)
			continue;
		DrawPoly(m_hFrame, &slot.FramePoly);
		DrawPoly(slot.hIcon, &slot.IconPoly);
		DrawPoly(m_hEmptyBar, &slot.EmptyPoly);
		DrawPoly(m_hFullBar, &slot.FullPoly);
		if (bShowText && slot.pText)
			slot.pText->Render();
	}
}

// Retail 10031e20: the first three procedurals of the attributes. A working one takes the
// next place of the column, from TopBound down by Spacing. The values are screen pixels.
void CHUDProcedurals::Update()
{
	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		m_fScale = g_pInterfaceResMgr->GetXRatio();
		UpdateLayout();
	}

	m_nActive = 0;
	m_nNextY = m_nTopBound;
	if (!g_pSubroutineMgr)
		return;

	float fScreenW = (float)g_pInterfaceResMgr->GetScreenWidth();
	int y = m_nTopBound;
	int nProcs = LTMIN((int)kMaxProcedurals, g_pSubroutineMgr->GetNumProcedurals());
	for (int i = 0; i < kMaxProcedurals; ++i)
	{
		Slot & slot = m_Slots[i];
		Procedural * pProc = (i < nProcs) ? g_pSubroutineMgr->GetProcedural(i) : LTNULL;
		slot.bActive = pProc && pProc->pSub;
		if (!slot.bActive)
			continue;

		float fProgress = LTCLAMP(pProc->pSub->fPercentDone, 0.0f, 1.0f);
		slot.hIcon = pProc->szIndicatorIcon[0] ? g_pInterfaceResMgr->GetTexture(pProc->szIndicatorIcon) : LTNULL;
		char szText[256] = "";
		bool bText = pProc->nVerbId && LoadRetailString(pProc->nVerbId, szText, sizeof(szText));
		if ((!slot.hIcon || !bText) && !slot.bLogged)
		{
			slot.bLogged = true;
			g_pLTClient->CPrint("CHUDProcedurals: procedural %s: IndicatorIcon %s %s, VerbId %u %s.", pProc->szName,
				pProc->szIndicatorIcon, slot.hIcon ? "loaded" : "missing", pProc->nVerbId, bText ? "loaded" : "missing");
		}
		if (!slot.pText)
			slot.pText = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(m_nFont), " ", 0.0f, 0.0f);
		if (slot.pText)
		{
			slot.pText->SetText(szText[0] ? szText : " ");
			slot.pText->SetCharScreenHeight(m_nFontSize);
			slot.pText->SetColor(m_nColor);
		}

		float fIconX = fScreenW - (float)m_nIconOffset;
		float fIconY = (float)y;
		g_pDrawPrim->SetXYWH(&slot.IconPoly, fIconX, fIconY, (float)m_nIconWidth, (float)m_nIconHeight);
		g_pDrawPrim->SetXYWH(&slot.FramePoly, fIconX, fIconY, (float)m_nIconWidth, (float)m_nIconHeight);

		float fBarX = fIconX - (float)m_nBarXOffset;
		float fBarY = fIconY - (float)m_nBarYOffset;
		g_pDrawPrim->SetXYWH(&slot.EmptyPoly, fBarX, fBarY, (float)m_nBarWidth, (float)m_nBarHeight);
		g_pDrawPrim->SetXYWH(&slot.FullPoly, fBarX, fBarY, (float)m_nBarWidth * fProgress, (float)m_nBarHeight);

		if (slot.pText)
		{
			float fTextW = 0.0f, fTextH = 0.0f;
			slot.pText->GetDims(&fTextW, &fTextH);
			int nTextX = (int)fBarX - m_nTextXOffset - (int)fTextW;
			int nTextY = (int)fBarY - m_nTextYOffset - (int)fTextH / 2;
			slot.pText->SetPosition((float)nTextX, (float)nTextY);
		}

		y += m_nSpacing;
		++m_nActive;
	}
	m_nNextY = y;
}

// Retail 10032200 reads [ProceduralHUD]. The defaults are the retail defaults.
void CHUDProcedurals::UpdateLayout()
{
	m_hFrame = LoadLayoutTexture("FrameTex");
	m_hEmptyBar = LoadLayoutTexture("EmptyBarTex");
	m_hFullBar = LoadLayoutTexture("FullBarTex");

	m_nTopBound = LayoutInt("TopBound", 60);
	m_nFont = (uint8)LayoutInt("Font", 0);
	m_nFontSize = (uint8)LayoutInt("FontSize", 22);
	LTVector vColor = g_pLayoutMgr->GetVector(kTag, "Color");
	float fAlpha = g_pLayoutMgr->GetFloat(kTag, "Alpha", 1.0f);
	m_nColor = SET_ARGB((uint8)(LTCLAMP(fAlpha, 0.0f, 1.0f) * 255.0f), (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);
	m_nSpacing = LayoutInt("Spacing", 40);
	m_nIconWidth = LayoutInt("IconWidth", 32);
	m_nIconHeight = LayoutInt("IconHeight", 32);
	m_nIconOffset = LayoutInt("IconOffset", 42);
	m_nBarXOffset = LayoutInt("PBarXOffset", 68);
	m_nBarYOffset = LayoutInt("PBarYOffset", 0);
	m_nBarWidth = LayoutInt("PBarWidth", 64);
	m_nBarHeight = LayoutInt("PBarHeight", 32);
	m_nTextXOffset = LayoutInt("StringXOffset", 10);
	m_nTextYOffset = LayoutInt("StringYOffset", 16);

	for (Slot & slot : m_Slots)
	{
		InitPoly(&slot.IconPoly);
		InitPoly(&slot.FramePoly);
		InitPoly(&slot.EmptyPoly);
		InitPoly(&slot.FullPoly);
		if (slot.pText)
			g_pFontManager->DestroyPolyString(slot.pText);
		slot.pText = LTNULL;
	}
}
