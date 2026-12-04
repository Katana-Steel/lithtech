// ----------------------------------------------------------------------- //
//
// MODULE  : HUDChooser.cpp
//
// PURPOSE : HUDItem to display weapon and ammo choices
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDMgr.h"
#include "HUDChooser.h"
#include "PlayerStats.h"
#include "InterfaceMgr.h"
#include "PlayerMgr.h"
#include "ClientWeaponMgr.h"
#include "TronLayoutMgr.h"
#include "HUDWeapon.h"
#include "SubroutineMgr.h"
#include "TRONPlayerStats.h"
#include "WeaponChooser.h"

namespace
{
	// Retail reads the chooser textures from HUDLayout0 only.
	const char* const kTexTag = "HUDLayout0";
	const float kBoxPolySize = 64.0f;
	const float kTabWidth = 32.0f;
	const float kStateTime = 0.25f;
	const int kTextGap = 10;

	HTEXTURE LoadChooserTexture(const char* szKey, bool bRequired)
	{
		char szName[128] = "";
		g_pLayoutMgr->GetString(kTexTag, szKey, szName, sizeof(szName));
		if (!szName[0])
		{
			if (bRequired)
				g_pLTClient->CPrint("ERROR CHUDWpnChooser: no texture for %s", szKey);
			return LTNULL;
		}
		HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(szName);
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDWpnChooser: cannot load %s '%s'", szKey, szName);
		return hTex;
	}

	// Retail samples the texel centres at the edges.
	void SetTexelUV(LT_POLYGT4* pPoly, HTEXTURE hTex)
	{
		uint32 w = 0, h = 0;
		float u = 0.0f, v = 0.0f;
		if (hTex && g_pTexInterface->GetTextureDims(hTex, w, h) == LT_OK && w && h)
		{
			u = 0.5f / (float)w;
			v = 0.5f / (float)h;
		}
		g_pDrawPrim->SetUVWH(pPoly, u, v, 1.0f - 2.0f * u, 1.0f - 2.0f * v);
	}

	HTEXTURE LoadIcon(const std::string& icon, const char* szWeapon)
	{
		HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(icon.c_str());
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDWpnChooser: weapon %s has no icon '%s'", szWeapon, icon.c_str());
		return hTex;
	}
}

//******************************************************************************************
//**
//** HUD Weapon Chooser display (retail CSHELL.DLL: Init 10022c90, Render 10023480,
//** Update 10023a20, UpdateLayout 10023ce0, state step 10023300)
//**
//******************************************************************************************
CHUDWpnChooser::CHUDWpnChooser()
{
	m_UpdateFlags = kHUDChooser;
	m_fTextSize = 20.0f;
	m_TextColor = argbWhite;
	m_nTitleHeight = 0;
	m_fScale = 1.0f;
	m_nScreenWidth = 0;
	m_bDraw = LTFALSE;
	m_nClass = 0;
	m_nSelected = WMGR_INVALID_ID;
	m_nFlyingWeapon = WMGR_INVALID_ID;
	m_eState = kHidden;
	m_fStateTime = 0.0f;
	m_fLastTime = 0.0f;
	m_fFlyStartX = 0.0f;
	m_fFlyStartY = 0.0f;
	memset(m_nCount, 0, sizeof(m_nCount));
	memset(m_nWeaponID, WMGR_INVALID_ID, sizeof(m_nWeaponID));
	memset(m_hIcon, 0, sizeof(m_hIcon));
	memset(m_hIconUnselected, 0, sizeof(m_hIconUnselected));
	m_hBoxTex = m_hBoxTexHi = LTNULL;
	m_hCorruptTex = m_hCorruptTexHi = LTNULL;
	m_hEmptyTex = m_hEmptyTexHi = LTNULL;
	memset(m_hTabTex, 0, sizeof(m_hTabTex));
	memset(m_hTabTexHi, 0, sizeof(m_hTabTexHi));
	m_pStr = LTNULL;
}

CHUDWpnChooser::~CHUDWpnChooser()
{
	if (m_pStr)
	{
		g_pFontManager->DestroyPolyString(m_pStr);
		m_pStr = LTNULL;
	}
}

LTBOOL CHUDWpnChooser::Init()
{
	memset(m_nCount, 0, sizeof(m_nCount));
	memset(m_nWeaponID, WMGR_INVALID_ID, sizeof(m_nWeaponID));
	memset(m_hIcon, 0, sizeof(m_hIcon));
	memset(m_hIconUnselected, 0, sizeof(m_hIconUnselected));

	uint8 nFirst = g_pWeaponMgr->GetFirstWeaponCommandId();
	uint8 nLast = g_pWeaponMgr->GetLastWeaponCommandId();
	for (int nCommand = nFirst; nCommand <= nLast; nCommand++)
	{
		uint8 nWpn = g_pWeaponMgr->GetWeaponId(nCommand);
		uint8 nClass = FindWeaponClass(nWpn);
		if (nClass >= kMaxClasses || m_nCount[nClass] >= kMaxItemsPerClass)
			continue;

		uint8 nSlot = m_nCount[nClass]++;
		m_nWeaponID[nClass][nSlot] = nWpn;

		// Class 0 holds the empty hand. It has no icon and Render skips it.
		const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(nWpn);
		if (!pWeapon || nClass == 0)
			continue;
		m_hIcon[nClass][nSlot] = LoadIcon(pWeapon->GetNormalIcon(), pWeapon->szName);
		m_hIconUnselected[nClass][nSlot] = LoadIcon(pWeapon->GetUnselectedIcon(), pWeapon->szName);
	}

	UpdateLayout();

	for (uint8 c = 0; c < kMaxClasses; c++)
	{
		for (uint8 i = 0; i < m_nCount[c]; i++)
		{
			g_pDrawPrim->SetRGBA(&m_BoxPoly[c][i], argbWhite);
			SetTexelUV(&m_BoxPoly[c][i], m_hBoxTex);
			g_pDrawPrim->SetRGBA(&m_IconPoly[c][i], argbWhite);
			SetTexelUV(&m_IconPoly[c][i], m_hIconUnselected[c][i]);
		}
	}

	uint8 nFont = g_pLayoutMgr->GetHUDFont();
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_pStr = g_pFontManager->CreateFormattedPolyString(pFont, "", 0.0f, 0.0f);
	m_pStr->SetColor(m_TextColor);

	m_eState = kHidden;
	m_fLastTime = g_pLTClient->GetTime();
	return LTTRUE;
}

// Returns the 0-based class of a player weapon, or kMaxClasses.
uint8 CHUDWpnChooser::FindWeaponClass(uint8 nWeaponID) const
{
	if (!g_pWeaponMgr->IsPlayerWeapon(nWeaponID))
		return kMaxClasses;
	uint8 nClass = g_pWeaponMgr->GetWeaponClass(nWeaponID);
	return nClass ? nClass - 1 : kMaxClasses;
}

// Retail CSHELL.DLL 100abaa0. The port has no energy cost per shot, so a weapon
// always has energy. CHUDWeapon logs this at start.
void CHUDWpnChooser::GetWeaponStatus(uint8 nWeaponID, bool& bHave, bool& bCorrupt, bool& bHasEnergy) const
{
	bHave = g_pTronPlayerStats->IsWeaponAvailable(nWeaponID);
	bCorrupt = false;
	bHasEnergy = true;

	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(nWeaponID);
	if (pWeapon && pWeapon->szSubroutineNeeded && pWeapon->szSubroutineNeeded[0])
	{
		const PlayerSubroutine* pSub = g_pSubroutineMgr->FindOwnedSubroutine(pWeapon->szSubroutineNeeded);
		bCorrupt = pSub && pSub->eState == SUBSTATE_CORRUPT;
	}
}

// Retail CSHELL.DLL 10023300. When the chooser opens, the icon of the current
// weapon flies from the CHUDWeapon box to its place in the rows.
void CHUDWpnChooser::UpdateState()
{
	float fTime = g_pLTClient->GetTime();
	float fDelta = fTime - m_fLastTime;
	m_fLastTime = fTime;

	bool bOpen = g_pInterfaceMgr->GetWeaponChooser()->IsOpen();
	m_bDraw = bOpen;

	switch (m_eState)
	{
	case kIntro:
		if (!bOpen)
		{
			m_eState = kOutro;
			m_fStateTime = kStateTime - m_fStateTime;
		}
		else if ((m_fStateTime += fDelta) >= kStateTime)
			m_eState = kShown;
		break;

	case kShown:
		if (!bOpen)
		{
			m_eState = kOutro;
			m_fStateTime = 0.0f;
		}
		break;

	case kOutro:
	case kHidden:
		if (bOpen)
		{
			m_fStateTime = (m_eState == kOutro) ? kStateTime - m_fStateTime : 0.0f;
			m_eState = kIntro;
			if (!g_pHUDWeapon || !g_pHUDWeapon->GetIconPos(m_fFlyStartX, m_fFlyStartY))
				g_pLTClient->CPrint("ERROR CHUDWpnChooser: no CHUDWeapon box to start the icon from");
			m_nFlyingWeapon = g_pPlayerStats->GetCurWeapon();
		}
		else if (m_eState == kOutro && (m_fStateTime += fDelta) >= kStateTime)
			m_eState = kHidden;
		break;
	}
}

void CHUDWpnChooser::Render()
{
	UpdateState();
	if (m_eState == kHidden)
		return;

	SetRenderState();

	float fFrac = 1.0f;
	if (m_eState != kShown)
	{
		fFrac = m_fStateTime / kStateTime;
		if (m_eState == kOutro)
			fFrac = 1.0f - fFrac;
	}
	if (fFrac < 0.0f)
		fFrac = 0.0f;
	else if (fFrac > 1.0f)
		fFrac = 1.0f;
	uint32 nAlpha = (uint32)(fFrac * 255.0f);
	uint32 argbFade = (nAlpha << 24) | 0x00FFFFFF;

	int nRow = 0;
	for (uint8 c = 1; c < kMaxClasses; c++)
	{
		if (!m_nCount[c])
			continue;

		bool bHave[kMaxItemsPerClass], bCorrupt[kMaxItemsPerClass], bHasEnergy[kMaxItemsPerClass];
		bool bAnyOwned = false;
		bool bSelectedInRow = false;

		float fRowX = (float)((int)m_nScreenWidth - m_Margin.x + m_Spacing.x);
		float fRowY = (float)(m_nTitleHeight + m_Margin.y + nRow * (m_BoxSize.y + m_Spacing.y));
		for (uint8 i = 0; i < m_nCount[c]; i++)
		{
			GetWeaponStatus(m_nWeaponID[c][i], bHave[i], bCorrupt[i], bHasEnergy[i]);
			if (bHave[i])
			{
				fRowX -= (float)(m_BoxSize.x + m_Spacing.x);
				bAnyOwned = true;
			}
		}
		int nRowLeft = (int)(fRowX + 0.5f);

		float fOffset = 0.0f;
		for (uint8 i = 0; i < m_nCount[c]; i++)
		{
			uint8 nWpn = m_nWeaponID[c][i];
			float x = fRowX + fOffset;
			g_pDrawPrim->SetXYWH(&m_BoxPoly[c][i], x, fRowY, kBoxPolySize, kBoxPolySize);

			float fIconX = x + (float)m_IconOffset.x;
			float fIconY = fRowY + (float)m_IconOffset.y;
			bool bFlying = (nWpn == m_nFlyingWeapon && m_eState == kIntro) ||
				(nWpn == m_nSelected && m_eState == kOutro);
			if (bFlying)
			{
				fIconX = m_fFlyStartX + (fIconX - m_fFlyStartX) * fFrac;
				fIconY = m_fFlyStartY + (fIconY - m_fFlyStartY) * fFrac;
				g_pDrawPrim->SetRGBA(&m_IconPoly[c][i], argbWhite);
			}
			else
				g_pDrawPrim->SetRGBA(&m_IconPoly[c][i], argbFade);
			g_pDrawPrim->SetXYWH(&m_IconPoly[c][i], fIconX, fIconY, kBoxPolySize, kBoxPolySize);

			if (nWpn == m_nSelected)
			{
				float fTextW = 0.0f, fTextH = 0.0f;
				m_pStr->GetDims(&fTextW, &fTextH);
				float fTextX = (float)(nRowLeft - kTextGap) - fTextW;
				float fTextY = (float)((int)(fRowY + 0.5f) + m_BoxSize.y) - fTextH;
				m_pStr->SetPosition(fTextX, fTextY);
				bSelectedInRow = true;
			}

			if (bHave[i])
				fOffset += (float)(m_BoxSize.x + m_Spacing.x);
		}

		if (bAnyOwned)
		{
			HTEXTURE hTab = bSelectedInRow ? m_hTabTexHi[c] : m_hTabTex[c];
			if (hTab)
			{
				g_pDrawPrim->SetTexture(hTab);
				g_pDrawPrim->SetXYWH(&m_TabPoly[c], fRowX - kTabWidth, fRowY, kTabWidth, kBoxPolySize);
				g_pDrawPrim->SetRGBA(&m_TabPoly[c], argbFade);
				g_pDrawPrim->DrawPrim(&m_TabPoly[c], 1);
			}
		}

		for (uint8 i = 0; i < m_nCount[c]; i++)
		{
			if (!bHave[i])
				continue;
			bool bSelected = (m_nWeaponID[c][i] == m_nSelected);

			HTEXTURE hBox = bSelected ? m_hBoxTexHi : m_hBoxTex;
			if (bCorrupt[i])
				hBox = bSelected ? m_hCorruptTexHi : m_hCorruptTex;
			if (!bHasEnergy[i])
				hBox = bSelected ? m_hEmptyTexHi : m_hEmptyTex;

			g_pDrawPrim->SetRGBA(&m_BoxPoly[c][i], argbFade);
			g_pDrawPrim->SetTexture(hBox);
			g_pDrawPrim->DrawPrim(&m_BoxPoly[c][i], 1);

			g_pDrawPrim->SetTexture(bSelected ? m_hIcon[c][i] : m_hIconUnselected[c][i]);
			g_pDrawPrim->DrawPrim(&m_IconPoly[c][i], 1);
		}

		m_pStr->SetColor((nAlpha << 24) | (m_TextColor & 0x00FFFFFF));
		nRow++;
	}

	m_pStr->Render();
}

void CHUDWpnChooser::Update()
{
	CWeaponChooser* pChooser = g_pInterfaceMgr->GetWeaponChooser();
	m_bDraw = pChooser->IsOpen();
	if (!m_bDraw)
		return;

	uint32 nScreenWidth = g_pInterfaceResMgr->GetScreenWidth();
	if (nScreenWidth != m_nScreenWidth)
	{
		m_nScreenWidth = nScreenWidth;
		m_fScale = (nScreenWidth < 1024) ? (float)nScreenWidth / 1024.0f : 1.0f;
		m_pStr->SetCharScreenHeight((uint8)(m_fTextSize * m_fScale));
	}

	uint8 nClass = pChooser->GetCurrentClass();
	m_nSelected = pChooser->GetCurrentSelection();
	m_nClass = nClass ? nClass - 1 : FindWeaponClass(m_nSelected);

	if (m_nClass >= kMaxClasses)
	{
		m_bDraw = LTFALSE;
		pChooser->Close();
		return;
	}

	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(m_nSelected);
	m_pStr->SetText(pWeapon && pWeapon->szLongName ? pWeapon->szLongName : "");
}

void CHUDWpnChooser::UpdateLayout()
{
	CTronLayoutMgr* pLayout = (CTronLayoutMgr*)g_pLayoutMgr;
	int nLayout = GetConsoleInt("HUDLayout", 0);

	m_hBoxTex = LoadChooserTexture("ChooserTex", true);
	m_hBoxTexHi = LoadChooserTexture("ChooserTexHi", true);
	m_hCorruptTex = LoadChooserTexture("ChooserCorruptTex", true);
	m_hCorruptTexHi = LoadChooserTexture("ChooserCorruptTexHi", true);
	m_hEmptyTex = LoadChooserTexture("ChooserEmptyTex", true);
	m_hEmptyTexHi = LoadChooserTexture("ChooserEmptyTexHi", true);

	m_TextColor = g_pLayoutMgr->GetChooserTextColor(nLayout, argbWhite);
	m_fTextSize = (float)g_pLayoutMgr->GetChooserTextSize(nLayout, 20);

	for (uint8 c = 0; c < kMaxClasses; c++)
	{
		char szKey[32];
		// ClassNumber0 is empty in retail data: class 0 has no tab.
		sprintf(szKey, "ClassNumber%d", c);
		m_hTabTex[c] = LoadChooserTexture(szKey, false);
		sprintf(szKey, "ClassNumberHi%d", c);
		m_hTabTexHi[c] = LoadChooserTexture(szKey, false);
		g_pDrawPrim->SetRGBA(&m_TabPoly[c], argbWhite);
		g_pDrawPrim->SetUVWH(&m_TabPoly[c], 0.0f, 0.0f, 1.0f, 1.0f);
	}

	m_BoxSize = pLayout->GetHUDPoint(nLayout, "ChooserBoxSize");
	m_Spacing = pLayout->GetHUDPoint(nLayout, "ChooserSpacing");
	m_IconOffset = pLayout->GetHUDPoint(nLayout, "ChooserIconOffset");
	m_Margin = pLayout->GetHUDPoint(nLayout, "ChooserMargin");
	m_nTitleHeight = pLayout->GetHUDInt(nLayout, "ChooserTitleHeight");
}



//******************************************************************************************
//**
//** HUD Weapon Chooser display
//**
//******************************************************************************************

CHUDAmmoChooser::CHUDAmmoChooser()
{
	m_UpdateFlags = kHUDChooser;
	m_bDraw = LTFALSE;
	m_fScale = 0.0f;
	m_fTexScale = 0.0f;
	m_nScreenWidth = 0;
	m_pStr = LTNULL;
	m_pWpnStr = LTNULL;
}

CHUDAmmoChooser::~CHUDAmmoChooser()
{
 	if (m_pStr)
	{
		g_pFontManager->DestroyPolyString(m_pStr);
        m_pStr=LTNULL;
	}
 	if (m_pWpnStr)
	{
		g_pFontManager->DestroyPolyString(m_pWpnStr);
        m_pWpnStr=LTNULL;
	}

}


LTBOOL CHUDAmmoChooser::Init()
{

	UpdateLayout();


	g_pDrawPrim->SetRGBA( &m_WeaponPoly, argbWhite );
	g_pDrawPrim->SetUVWH( &m_WeaponPoly, 0.0f, 0.0f, m_fTexScale, m_fTexScale );

	m_hWeaponIcon = NULL;

	for (int i = 0; i < kMaxAmmoTypes; ++i )
	{
		g_pDrawPrim->SetRGBA( &m_AmmoPoly[i], argbWhite );
		g_pDrawPrim->SetUVWH( &m_AmmoPoly[i], 0.0f, 0.0f, m_fTexScale, m_fTexScale );

		m_hAmmoIcon[i] = NULL;

	}

	uint8 nFont = g_pLayoutMgr->GetHUDFont();
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);

	m_pStr = g_pFontManager->CreateFormattedPolyString(pFont,"",0.0f, 0.0f);
	m_pStr->SetColor(m_TextColor);

	m_pWpnStr = g_pFontManager->CreateFormattedPolyString(pFont,"",0.0f, 0.0f);
	m_pWpnStr->SetColor(m_TextColor);


	return LTTRUE;
}


void CHUDAmmoChooser::Render()
{
	if (!m_bDraw) return;

	SetRenderState();

	g_pDrawPrim->SetTexture( m_hWeaponIcon );
	g_pDrawPrim->DrawPrim( &m_WeaponPoly, 1 );

	for (uint8 n = 0; m_hAmmoIcon[n] && n < kMaxAmmoTypes; n++)
	{
		g_pDrawPrim->SetTexture( m_hAmmoIcon[n] );
		g_pDrawPrim->DrawPrim( &m_AmmoPoly[n], 1 );
	}

	m_pStr->Render();
	m_pWpnStr->Render();
}


void CHUDAmmoChooser::Update()
{
	m_bDraw = !!g_pInterfaceMgr->IsChoosingAmmo();
	if (!m_bDraw) return;
	IClientWeaponBase *pClientWeapon = g_pPlayerMgr->GetCurrentClientWeapon();
	if ( !pClientWeapon )
	{
		m_bDraw = LTFALSE;
		g_pInterfaceMgr->GetAmmoChooser()->Close();
		return;
	}
	
	WEAPON const *pWeapon = pClientWeapon->GetWeapon();
	if (!pWeapon || pWeapon->nNumAmmoIds <= 1)
	{
		m_bDraw = LTFALSE;
		g_pInterfaceMgr->GetAmmoChooser()->Close();
		return;
	}

	if (g_pInterfaceResMgr->GetScreenWidth() != m_nScreenWidth)
	{
		m_nScreenWidth = g_pInterfaceResMgr->GetScreenWidth();
		if (m_nScreenWidth < 1024)
			m_fScale = (float)m_nScreenWidth / 1024.0f;
		else
			m_fScale = 1.0f;

		uint8 h = (uint8)(m_fTextHeight * m_fScale);
		m_pStr->SetCharScreenHeight(h);
		m_pWpnStr->SetCharScreenHeight(h);

		uint16 w = ((uint16)(m_nScreenWidth) / 2) - 20;
		m_pStr->SetWrapWidth(w);
		m_pWpnStr->SetWrapWidth(w);

	}


	float fHeight = m_fIconHt * m_fScale;

	std::string icon = pWeapon->GetNormalIcon();
	m_hWeaponIcon = g_pInterfaceResMgr->GetTexture( icon.c_str() );

	uint32 tw,th;
	g_pTexInterface->GetTextureDims(m_hWeaponIcon,tw,th);

	float fWidth = (float)tw * ( fHeight / (float)th );
	float x = ((float)m_nScreenWidth / 2.0f);
	g_pDrawPrim->SetXYWH( &m_WeaponPoly, x-fWidth, 0.0f, fWidth, fHeight );

	uint8 nSlot = 0;
	uint8 nCurrAmmo = g_pInterfaceMgr->GetAmmoChooser()->GetCurrentSelection();
	float y = fHeight;
	

	m_pWpnStr->SetText(pWeapon->szShortName);
	m_pWpnStr->SetPosition(x+2.0f,2.0f);

	for (uint8 n = 0; n < pWeapon->nNumAmmoIds && n < kMaxAmmoTypes; n++)
	{
		uint8 nAmmoID = pWeapon->aAmmoIds[n];
		if (g_pPlayerStats->GetAmmoCount(nAmmoID) <= 0) continue;
		AMMO const *pAmmo = g_pWeaponMgr->GetAmmo(nAmmoID);
		if (!pAmmo) continue;

	
		icon = "";
		if (nAmmoID == nCurrAmmo)
		{
			icon = pAmmo->GetNormalIcon();
		}
		else
		{
			icon = pAmmo->GetUnselectedIcon();
		}

		m_hAmmoIcon[nSlot] = g_pInterfaceResMgr->GetTexture( icon.c_str() );
		if (!m_hAmmoIcon[nSlot]) continue;

		uint32 tw,th;
		g_pTexInterface->GetTextureDims(m_hAmmoIcon[nSlot],tw,th);
		float fWidth = (float)tw * ( fHeight / (float)th );

		g_pDrawPrim->SetXYWH( &m_AmmoPoly[nSlot], x-fWidth, y, fWidth, fHeight );

		
		char szTmp[256] = "";

		if (pWeapon->bInfiniteAmmo)
			LTStrCpy(szTmp,pAmmo->szShortName,sizeof(szTmp));
		else
			sprintf(szTmp,"(%d/%d) %s",g_pPlayerStats->GetAmmoCount(nAmmoID), pAmmo->GetMaxAmount(LTNULL), pAmmo->szShortName );
		if (nAmmoID == nCurrAmmo)
		{
			m_pStr->SetText( szTmp);
			m_pStr->SetPosition(x+2.0f,y+2.0f);
		}

		nSlot++;
		y += fHeight;

	}
	m_hAmmoIcon[nSlot] = NULL;
		
}

void CHUDAmmoChooser::UpdateLayout()
{
	int nCurrentLayout = GetConsoleInt("HUDLayout",0);


	m_fIconHt = (float)g_pLayoutMgr->GetChooserIconHeight(nCurrentLayout,48);
	m_TextColor = g_pLayoutMgr->GetChooserTextColor(nCurrentLayout,argbWhite);
	m_fTextHeight = (float)g_pLayoutMgr->GetChooserTextSize(nCurrentLayout,20);
	m_fTexScale = g_pLayoutMgr->GetChooserTextureScale(nCurrentLayout,0.75f);


}

