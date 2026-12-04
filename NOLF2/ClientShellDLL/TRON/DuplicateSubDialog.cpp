#include "Stdafx.h"
#include "DuplicateSubDialog.h"
#include "InterfaceResMgr.h"
#include "RetailStrings.h"

namespace
{
	// Retail CRES strings.
	const int kHeaderId = 3253;		// "DUPLICATE CODE DETECTED!"
	const int kBuildLabelId = 3254;	// "build"
	const int kConditionLabelId = 3255;	// "condition"
	const int kKeepId = 3256;		// "KEEP"
	const int kCleanId = 3257;		// "clean"; 3258 is "corrupt"
	const int kAlphaId = 3412;		// "Alpha"; 3413 "Beta", 3414 "Gold"

	// Retail colours of 0x1001cd60, 0x1001daf1 and 0x1001ea48.
	const uint32 kHeaderColor = 0xFF4081F3;
	const uint32 kLabelColor = 0xFF5AAFFF;
	const uint32 kCorruptColor = 0xFFC5F925;
	const uint32 kHotColor = 0xFFFFFFFF;
	const uint32 kBorderColor = 0xFF004BEE;
	const uint32 kFillColor = 0xE0000000;
	const uint32 kButtonColor = 0xFF002474;

	// The layout is not the retail layout. It is in 640x480 units.
	const float kLeft = 150.0f, kTop = 130.0f, kRight = 490.0f, kBottom = 330.0f;
	const float kOwnedX = 235.0f, kNewX = 405.0f;
	const float kIconSize = 64.0f;

	// Retail table 0x1020d1b8.
	const char* const s_aRings[] =
	{
		"Interface\\Subroutines\\icons\\skins\\opt_ring_alpha.dtx",
		"Interface\\Subroutines\\icons\\skins\\opt_ring_beta.dtx",
		"Interface\\Subroutines\\icons\\skins\\opt_ring_gold.dtx",
	};

	CUIPolyString* MakeString(float fHeight)
	{
		CUIPolyString* pStr = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(0), " ", 0.0f, 0.0f);
		if (pStr)
			pStr->SetCharScreenHeight((uint8)(fHeight * g_pInterfaceResMgr->GetYRatio()));
		return pStr;
	}

	void FreeString(CUIPolyString* &pStr)
	{
		if (pStr)
			g_pFontManager->DestroyPolyString(pStr);
		pStr = LTNULL;
	}

	void SetPlainText(CUIPolyString* pStr, const std::string &sText, TextColorRuns &runs)
	{
		pStr->SetText(StripTextColorTags(sText.c_str(), runs).c_str());
	}

	void DrawRect(float l, float t, float r, float b, uint32 argb)
	{
		LT_POLYG4 poly;
		g_pDrawPrim->SetXYWH(&poly, l, t, r - l, b - t);
		g_pDrawPrim->SetRGBA(&poly, argb);
		g_pDrawPrim->SetTexture(LTNULL);
		g_pDrawPrim->DrawPrim(&poly);
	}

	void DrawFrame(float l, float t, float r, float b, float w, uint32 argb)
	{
		DrawRect(l, t, r, t + w, argb);
		DrawRect(l, b - w, r, b, argb);
		DrawRect(l, t, l + w, b, argb);
		DrawRect(r - w, t, r, b, argb);
	}

	void DrawTexture(HTEXTURE hTex, float x, float y, float w, float h)
	{
		if (!hTex)
			return;
		LT_POLYFT4 poly;
		g_pDrawPrim->SetRGBA(&poly, 0xFFFFFFFF);
		g_pDrawPrim->SetXYWH(&poly, x, y, w, h);
		g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
		g_pDrawPrim->SetTexture(hTex);
		g_pDrawPrim->DrawPrim(&poly);
	}

	void CenterString(CUIPolyString* pStr, float fCenterX, float y)
	{
		pStr->SetPosition(fCenterX - pStr->GetWidth() * 0.5f, y);
	}

	const char* VersionName(SubVersion eVersion)
	{
		switch (eVersion)
		{
			case VERSION_BETA: return "beta";
			case VERSION_GOLD: return "gold";
			default: return "alpha";
		}
	}
}

CDuplicateSubDialog::CDuplicateSubDialog() : m_bInit(false), m_bOpen(false), m_hSprite(LTNULL), m_pHeader(LTNULL), m_pName(LTNULL)
{
	Side* aSides[] = { &m_Owned, &m_New };
	for (Side* pSide : aSides)
	{
		pSide->eVersion = VERSION_ALPHA;
		pSide->bCorrupt = false;
		pSide->hRing = LTNULL;
		pSide->pBuild = pSide->pCondition = pSide->pKeep = LTNULL;
		pSide->bHot = false;
	}
}

CDuplicateSubDialog::~CDuplicateSubDialog()
{
	Term();
}

float CDuplicateSubDialog::X(float x) const
{
	return x * g_pInterfaceResMgr->GetXRatio();
}

float CDuplicateSubDialog::Y(float y) const
{
	return y * g_pInterfaceResMgr->GetYRatio();
}

void CDuplicateSubDialog::Init()
{
	if (m_bInit)
		return;
	m_bInit = true;
	m_pHeader = MakeString(16.0f);
	m_pName = MakeString(14.0f);
	Side* aSides[] = { &m_Owned, &m_New };
	for (Side* pSide : aSides)
	{
		pSide->pBuild = MakeString(12.0f);
		pSide->pCondition = MakeString(12.0f);
		pSide->pKeep = MakeString(14.0f);
	}
}

void CDuplicateSubDialog::Term()
{
	if (!m_bInit)
		return;
	m_bInit = false;
	FreeString(m_pHeader);
	FreeString(m_pName);
	Side* aSides[] = { &m_Owned, &m_New };
	for (Side* pSide : aSides)
	{
		FreeString(pSide->pBuild);
		FreeString(pSide->pCondition);
		FreeString(pSide->pKeep);
	}
}

void CDuplicateSubDialog::Open(const PlayerSubroutine* pOwned, SubVersion eNewVersion, bool bNewInfected)
{
	Init();
	if (!m_pHeader || !m_pName || !m_Owned.pBuild || !m_New.pBuild || !pOwned || !pOwned->pTronSubroutine)
	{
		g_pLTClient->CPrint("CDuplicateSubDialog: the dialog cannot open. The player keeps the owned copy.");
		return;
	}

	const TronSubroutine* pTemplate = pOwned->pTronSubroutine;
	m_sName = pTemplate->szName;
	m_hSprite = g_pInterfaceResMgr->GetTexture(pTemplate->szSprite);

	TextColorRuns runs;
	m_pHeader->SetText(StripTextColorTags(RetailString(kHeaderId).c_str(), runs).c_str());
	char szName[128] = "";
	if (!LoadRetailString(pTemplate->nNameId, szName, sizeof(szName)))
		SAFE_STRCPY(szName, pTemplate->szName);
	SetPlainText(m_pName, szName, runs);

	SetSide(m_Owned, kOwnedX, pOwned->eVersion, pOwned->eState == SUBSTATE_CORRUPT);
	SetSide(m_New, kNewX, eNewVersion, bNewInfected);
	m_bOpen = true;
	g_pLTClient->CPrint("CDuplicateSubDialog: %s", Describe().c_str());
}

void CDuplicateSubDialog::SetSide(Side &side, float fCenterX, SubVersion eVersion, bool bCorrupt)
{
	side.eVersion = eVersion;
	side.bCorrupt = bCorrupt;
	side.bHot = false;
	side.hRing = g_pInterfaceResMgr->GetTexture(s_aRings[eVersion < LAST_VERSION ? eVersion : 0]);

	TextColorRuns runs;
	SetPlainText(side.pBuild, RetailString(kBuildLabelId) + ": " + RetailString(kAlphaId + (eVersion < LAST_VERSION ? eVersion : 0)), side.BuildRuns);
	SetPlainText(side.pCondition, RetailString(kConditionLabelId) + ": " + RetailString(kCleanId + (bCorrupt ? 1 : 0)), runs);
	SetPlainText(side.pKeep, RetailString(kKeepId), runs);

	side.KeepRect = LTRect((int)X(fCenterX - 40.0f), (int)Y(292.0f), (int)X(fCenterX + 40.0f), (int)Y(316.0f));
}

void CDuplicateSubDialog::Close()
{
	m_bOpen = false;
}

void CDuplicateSubDialog::OnMouseMove(int x, int y)
{
	Side* aSides[] = { &m_Owned, &m_New };
	for (Side* pSide : aSides)
	{
		const LTRect &r = pSide->KeepRect;
		pSide->bHot = x >= r.left && x <= r.right && y >= r.top && y < r.bottom;
	}
}

CDuplicateSubDialog::Choice CDuplicateSubDialog::OnClick(int x, int y)
{
	if (!m_bOpen)
		return kNoChoice;
	OnMouseMove(x, y);
	if (m_Owned.bHot)
		return kKeepOwned;
	if (m_New.bHot)
		return kKeepNew;
	return kNoChoice;
}

bool CDuplicateSubDialog::GetKeepCenter(Choice eChoice, int &x, int &y) const
{
	if (!m_bOpen || eChoice == kNoChoice)
		return false;
	const LTRect &r = (eChoice == kKeepOwned ? m_Owned : m_New).KeepRect;
	x = (r.left + r.right) / 2;
	y = (r.top + r.bottom) / 2;
	return true;
}

std::string CDuplicateSubDialog::Describe() const
{
	if (!m_bOpen)
		return "closed";
	char szBuf[256];
	LTSNPrintF(szBuf, sizeof(szBuf), "%s owned %s %s, new %s %s", m_sName.c_str(),
		VersionName(m_Owned.eVersion), m_Owned.bCorrupt ? "corrupt" : "clean",
		VersionName(m_New.eVersion), m_New.bCorrupt ? "corrupt" : "clean");
	return szBuf;
}

void CDuplicateSubDialog::RenderSide(const Side &side)
{
	float fCenterX = (side.KeepRect.left + side.KeepRect.right) * 0.5f;
	float fIcon = X(kIconSize);
	float fIconY = Y(185.0f);
	DrawTexture(m_hSprite, fCenterX - fIcon * 0.5f, fIconY, fIcon, Y(kIconSize));
	DrawTexture(side.hRing, fCenterX - fIcon * 0.5f, fIconY, fIcon, Y(kIconSize));

	side.pBuild->SetColor(kLabelColor);
	ApplyTextColorRuns(side.pBuild, side.BuildRuns);
	CenterString(side.pBuild, fCenterX, Y(255.0f));
	side.pBuild->Render();

	side.pCondition->SetColor(side.bCorrupt ? kCorruptColor : kLabelColor);
	CenterString(side.pCondition, fCenterX, Y(271.0f));
	side.pCondition->Render();

	const LTRect &r = side.KeepRect;
	DrawRect((float)r.left, (float)r.top, (float)r.right, (float)r.bottom, kButtonColor);
	DrawFrame((float)r.left, (float)r.top, (float)r.right, (float)r.bottom, 1.0f, kBorderColor);
	side.pKeep->SetColor(side.bHot ? kHotColor : kLabelColor);
	CenterString(side.pKeep, fCenterX, (r.top + r.bottom) * 0.5f - side.pKeep->GetHeight() * 0.5f);
	side.pKeep->Render();
}

void CDuplicateSubDialog::Render()
{
	if (!m_bOpen)
		return;

	g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
	g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ);
	g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
	g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
	g_pDrawPrim->SetColorOp(DRAWPRIM_MODULATE);
	g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);

	DrawRect(X(kLeft), Y(kTop), X(kRight), Y(kBottom), kFillColor);
	DrawFrame(X(kLeft), Y(kTop), X(kRight), Y(kBottom), 2.0f, kBorderColor);

	float fCenterX = X((kLeft + kRight) * 0.5f);
	m_pHeader->SetColor(kHeaderColor);
	CenterString(m_pHeader, fCenterX, Y(140.0f));
	m_pHeader->Render();
	m_pName->SetColor(kHotColor);
	CenterString(m_pName, fCenterX, Y(162.0f));
	m_pName->Render();

	RenderSide(m_Owned);
	RenderSide(m_New);
}
