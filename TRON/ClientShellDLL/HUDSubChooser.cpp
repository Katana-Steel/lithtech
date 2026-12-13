// HUD item that shows the installed utility subroutines (retail CHUDSubChooser).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "HUDSubChooser.h"
#include "SubroutineMgr.h"
#include "RetailStrings.h"
#include "CommandIDs.h"

namespace
{
	const char* const kTag = "SubroutineChooser";
	const int kRightOffset = 42;	// retail 1003bb75
	const int kNameGap = 8;			// retail 1003bcd6

	HTEXTURE LoadLayoutTexture(const char* szTexKey, const char* szUVKey, LT_POLYFT4 & uvPoly)
	{
		char szTex[128] = "";
		g_pLayoutMgr->GetString(kTag, szTexKey, szTex, sizeof(szTex));
		HTEXTURE hTex = szTex[0] ? g_pInterfaceResMgr->GetTexture(szTex) : LTNULL;
		uint32 nW = 0, nH = 0;
		if (!hTex || g_pTexInterface->GetTextureDims(hTex, nW, nH) != LT_OK || !nW || !nH)
		{
			g_pLTClient->CPrint("CHUDSubChooser: cannot load %s %s. It is not drawn.", szTexKey, szTex);
			return LTNULL;
		}
		LTRect rc = g_pLayoutMgr->GetRect(kTag, szUVKey);
		g_pDrawPrim->SetUVWH(&uvPoly, (float)rc.left / (float)nW, (float)rc.top / (float)nH,
			(float)(rc.right - rc.left) / (float)nW, (float)(rc.bottom - rc.top) / (float)nH);
		return hTex;
	}

	void DrawPoly(HTEXTURE hTex, LT_POLYFT4* pPoly)
	{
		if (!hTex)
			return;
		g_pDrawPrim->SetTexture(hTex);
		g_pDrawPrim->DrawPrim(pPoly);
	}
}

CHUDSubChooser::CHUDSubChooser()
{
	m_UpdateFlags = kHUDUtility;
	m_nUtilities = 0;
	m_nScreenWidth = 0;
	m_nScreenHeight = 0;
	m_hBack = m_hBadBack = LTNULL;
	m_nFontSize = 14;
	m_nBoxWidth = m_nBoxHeight = 32;
	m_nCursorHeight = 32;
	m_nSpacing = 34;
	for (Utility & util : m_Utilities)
	{
		util.pRecord = LTNULL;
		util.hIcon = LTNULL;
		util.pName = LTNULL;
		util.bInstalled = util.bCorrupt = false;
	}
}

// Retail 1003b440: the layout, then one entry for each utility subroutine of the attributes.
LTBOOL CHUDSubChooser::Init()
{
	UpdateLayout();

	m_nUtilities = 0;
	for (uint16 i = 0; g_pSubroutineMgr && i < g_pSubroutineMgr->GetNumSubroutines(); ++i)
	{
		const TronSubroutine * pRecord = g_pSubroutineMgr->GetSubroutineByIndex(i);
		if (!pRecord || pRecord->eFunction != FUNCTION_UTILITY)
			continue;
		if (m_nUtilities >= kMaxUtilities)
		{
			g_pLTClient->CPrint("CHUDSubChooser: more than %d utility subroutines. %s is not shown.", (int)kMaxUtilities, pRecord->szName);
			continue;
		}
		Utility & util = m_Utilities[m_nUtilities++];
		util.pRecord = pRecord;
		char szIcon[256];
		sprintf(szIcon, "%s_on.dtx", pRecord->szHUDIcon);
		util.hIcon = pRecord->szHUDIcon[0] ? g_pInterfaceResMgr->GetTexture(szIcon) : LTNULL;
		if (!util.hIcon)
			g_pLTClient->CPrint("CHUDSubChooser: utility %s has no HUD icon %s.", pRecord->szName, szIcon);
		g_pDrawPrim->SetRGBA(&util.IconPoly, argbWhite);
		g_pDrawPrim->SetUVWH(&util.IconPoly, 0.0f, 0.0f, 1.0f, 1.0f);
		g_pDrawPrim->SetRGBA(&util.BackPoly, argbWhite);
		g_pDrawPrim->SetRGBA(&util.BadBackPoly, argbWhite);
	}
	UpdateLayout();
	return LTTRUE;
}

void CHUDSubChooser::Term()
{
	DestroyNames();
}

void CHUDSubChooser::DestroyNames()
{
	for (Utility & util : m_Utilities)
	{
		if (util.pName)
			g_pFontManager->DestroyPolyString(util.pName);
		util.pName = LTNULL;
	}
}

// Retail 1003bda0: the installed and corrupt state, and the name, of each utility.
void CHUDSubChooser::Update()
{
	if (m_nScreenWidth != (int)g_pInterfaceResMgr->GetScreenWidth() || m_nScreenHeight != (int)g_pInterfaceResMgr->GetScreenHeight())
	{
		m_nScreenWidth = (int)g_pInterfaceResMgr->GetScreenWidth();
		m_nScreenHeight = (int)g_pInterfaceResMgr->GetScreenHeight();
		DestroyNames();
	}

	uint8 nFontSize = (uint8)((float)m_nFontSize * GetHUDSizeScale());
	for (int i = 0; i < m_nUtilities; ++i)
	{
		Utility & util = m_Utilities[i];
		const PlayerSubroutine * pSub = g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine(util.pRecord->szName) : LTNULL;
		util.bInstalled = pSub != LTNULL;
		util.bCorrupt = pSub && pSub->eState == SUBSTATE_CORRUPT;
		// Test hook: every utility shows, every second one corrupt. It checks the column wrap.
		static const bool s_bShowAll = getenv("LT_DEBUG_UTILHUD") && !strcmp(getenv("LT_DEBUG_UTILHUD"), "all");
		if (s_bShowAll)
		{
			util.bInstalled = true;
			util.bCorrupt = (i & 1) != 0;
		}
		if (!util.bInstalled)
			continue;
		if (getenv("LT_DEBUG_UTILITY"))
			g_pLTClient->CPrint("LTUTILHUD %s installed corrupt=%d", util.pRecord->szName, (int)util.bCorrupt);
		char szName[128] = "";
		if (!LoadRetailString(util.pRecord->nNameId, szName, sizeof(szName)))
			SAFE_STRCPY(szName, util.pRecord->szName);
		if (!util.pName)
			util.pName = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(0), szName, 0.0f, 0.0f);
		if (util.pName)
		{
			util.pName->SetText(szName);
			util.pName->SetCharScreenHeight(nFontSize);
			util.pName->SetColor(argbWhite);
		}
	}
}

// Retail 1003bb60: a column from the right edge, under the working procedurals. A column
// that reaches the armor display goes on to the left.
void CHUDSubChooser::Place()
{
	CTronHUDMgr * pHUD = (CTronHUDMgr *)g_pHUDMgr;
	float x = (float)(m_nScreenWidth - kRightOffset);
	float y0 = (float)pHUD->GetProcedurals()->GetNextY();
	float fBottom = pHUD->GetArmor()->GetTop();
	float fOffset = 0.0f;
	float fMaxNameW = 0.0f;
	bool bShowNames = g_pLTClient->IsCommandOn(COMMAND_ID_TOGGLE_PROGRESS) != LTFALSE;

	for (int i = 0; i < m_nUtilities; ++i)
	{
		Utility & util = m_Utilities[i];
		if (!util.bInstalled)
			continue;
		float y = y0 + fOffset;
		g_pDrawPrim->SetXYWH(&util.IconPoly, x, y, (float)m_nBoxWidth, (float)m_nBoxHeight);
		g_pDrawPrim->SetXYWH(&util.BackPoly, x, y, (float)m_nBoxWidth, (float)m_nBoxHeight);
		g_pDrawPrim->SetXYWH(&util.BadBackPoly, x, y, (float)m_nBoxWidth, (float)m_nBoxHeight);
		if (util.pName)
		{
			float fW = 0.0f, fH = 0.0f;
			util.pName->GetDims(&fW, &fH);
			int nNameY = (int)fOffset + (int)(((float)m_nCursorHeight - fH) * 0.5f) + (int)y0;
			util.pName->SetPosition((float)((int)x - (int)fW - kNameGap), (float)nNameY);
			fMaxNameW = LTMAX(fMaxNameW, fW);
		}

		fOffset += (float)m_nSpacing;
		if (fOffset + (float)m_nBoxHeight + y0 >= fBottom)
		{
			fOffset = 0.0f;
			x -= (float)(m_nBoxWidth + kNameGap);
			if (bShowNames)
				x -= fMaxNameW + (float)kNameGap;
			fMaxNameW = 0.0f;
		}
	}
}

// Retail 1003ba20.
void CHUDSubChooser::Render()
{
	if (!IsVisible() || g_pInterfaceMgr->IsChoosingWeapon() || !m_nUtilities)
		return;

	Place();
	bool bShowNames = g_pLTClient->IsCommandOn(COMMAND_ID_TOGGLE_PROGRESS) != LTFALSE;
	SetRenderState();
	for (int i = 0; i < m_nUtilities; ++i)
	{
		Utility & util = m_Utilities[i];
		if (!util.bInstalled)
			continue;
		if (util.bCorrupt)
			DrawPoly(m_hBadBack, &util.BadBackPoly);
		else
			DrawPoly(m_hBack, &util.BackPoly);
		DrawPoly(util.hIcon, &util.IconPoly);
		if (bShowNames && util.pName)
			util.pName->Render();
	}
}

void CHUDSubChooser::UpdateLayout()
{
	m_nFontSize = (uint8)g_pLayoutMgr->GetInt(kTag, "FontSize", 14);
	LTIntPt box = g_pLayoutMgr->GetPoint(kTag, "BoxSize");
	m_nBoxWidth = box.x;
	m_nBoxHeight = box.y;
	m_nCursorHeight = g_pLayoutMgr->GetPoint(kTag, "CursorSize").y;
	m_nSpacing = g_pLayoutMgr->GetInt(kTag, "Spacing", 34);

	LT_POLYFT4 back, badBack;
	m_hBack = LoadLayoutTexture("BackgroundTex", "BackgroundTexUV", back);
	m_hBadBack = LoadLayoutTexture("BadBackgroundTex", "BadBackgroundTexUV", badBack);
	for (Utility & util : m_Utilities)
	{
		util.BackPoly = back;
		util.BadBackPoly = badBack;
		g_pDrawPrim->SetRGBA(&util.BackPoly, argbWhite);
		g_pDrawPrim->SetRGBA(&util.BadBackPoly, argbWhite);
	}
	m_nScreenWidth = (int)g_pInterfaceResMgr->GetScreenWidth();
	m_nScreenHeight = (int)g_pInterfaceResMgr->GetScreenHeight();
}
