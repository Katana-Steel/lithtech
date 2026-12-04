// HUD item that shows the current weapon at the top right (retail CHUDWeapon).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "HUDWeapon.h"
#include "TRONPlayerStats.h"
#include "TronInterfaceMgr.h"
#include "TronLayoutMgr.h"
#include "SubroutineMgr.h"
#include "WeaponChooser.h"
#include "ClientWeapon.h"
#include "ClientWeaponMgr.h"
#include "PlayerMgr.h"

namespace
{
	// Retail reads the box textures from HUDLayout0 only.
	const char* const kTexTag = "HUDLayout0";
	const float kIconSize = 64.0f;
	const uint8 kCountFontSize = 20;

	HTEXTURE LoadLayoutTexture(const char* szKey)
	{
		char szName[128] = "";
		g_pLayoutMgr->GetString(kTexTag, szKey, szName, sizeof(szName));
		HTEXTURE hTex = szName[0] ? g_pInterfaceResMgr->GetTexture(szName) : LTNULL;
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDWeapon: cannot load %s '%s'", szKey, szName);
		return hTex;
	}
}

CHUDWeapon* g_pHUDWeapon = LTNULL;

CHUDWeapon::CHUDWeapon()
{
	m_UpdateFlags = kHUDWeapons;

	m_fScale = 0.0f;
	m_nWeaponID = WMGR_INVALID_ID;
	m_eState = kHidden;
	m_fStateTime = 0.0f;
	m_fAnimTime = 0.25f;
	m_hBaseTex = LTNULL;
	m_hCorruptTex = LTNULL;
	m_hWeaponTex = LTNULL;
	m_pCountStr = LTNULL;
	m_nShotCount = 0;
	m_CountOffset = LTIntPt(0, 0);
}

LTBOOL CHUDWeapon::Init()
{
	g_pHUDWeapon = this;
	g_pDrawPrim->SetRGBA(&m_BasePrim, argbWhite);
	g_pDrawPrim->SetRGBA(&m_WeaponPrim, argbWhite);
	g_pDrawPrim->SetUVWH(&m_WeaponPrim, 0.0f, 0.0f, 1.0f, 1.0f);

	UpdateLayout();

	m_eState = kHidden;
	m_fStateTime = 0.0f;
	m_nWeaponID = WMGR_INVALID_ID;

	// Retail subtracts the energy that installed utility subroutines reserve (SubroutineMgr +0x11a4).
	g_pLTClient->CPrint("CHUDWeapon: the port has no reserved subroutine energy. The shot count uses the full energy.");
	if (getenv("LT_DEBUG_SHOTCOUNT"))
		g_pLTClient->CPrint("CHUDWeapon: LT_DEBUG_SHOTCOUNT forces the shot count to %s", getenv("LT_DEBUG_SHOTCOUNT"));
	return LTTRUE;
}

void CHUDWeapon::Term()
{
	if (m_pCountStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pCountStr);
		m_pCountStr = LTNULL;
	}
	if (g_pHUDWeapon == this)
		g_pHUDWeapon = LTNULL;
}

// Retail CSHELL.DLL 1003eba0: the box hides while the weapon chooser is open.
void CHUDWeapon::UpdateState()
{
	bool bVisible = !g_pInterfaceMgr->GetWeaponChooser()->IsOpen();
	float fFrameTime = g_pLTClient->GetFrameTime();

	switch (m_eState)
	{
	case kFadingIn:
		if (!bVisible)
		{
			m_eState = kFadingOut;
			m_fStateTime = m_fAnimTime - m_fStateTime;
		}
		else if ((m_fStateTime += fFrameTime) >= m_fAnimTime)
			m_eState = kShown;
		break;

	case kShown:
		if (!bVisible)
		{
			m_eState = kFadingOut;
			m_fStateTime = 0.0f;
		}
		break;

	case kFadingOut:
		if (bVisible)
		{
			m_eState = kFadingIn;
			m_fStateTime = m_fAnimTime - m_fStateTime;
		}
		else if ((m_fStateTime += fFrameTime) >= m_fAnimTime)
			m_eState = kHidden;
		break;

	case kHidden:
		if (bVisible)
		{
			m_eState = kFadingIn;
			m_fStateTime = 0.0f;
		}
		break;
	}
}

bool CHUDWeapon::GetIconPos(float& x, float& y) const
{
	x = m_WeaponPrim.verts[0].x;
	y = m_WeaponPrim.verts[0].y;
	return true;
}

bool CHUDWeapon::IsWeaponCorrupt() const
{
	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(m_nWeaponID);
	if (!pWeapon || !pWeapon->szSubroutineNeeded || !pWeapon->szSubroutineNeeded[0])
		return false;
	const PlayerSubroutine* pSub = g_pSubroutineMgr->FindOwnedSubroutine(pWeapon->szSubroutineNeeded);
	return pSub && pSub->eState == SUBSTATE_CORRUPT;
}

void CHUDWeapon::Render()
{
	if (!IsVisible())
		return;

	UpdateState();

	// Retail draws the box only when it is fully shown.
	if (m_eState != kShown)
		return;

	HTEXTURE hBase = IsWeaponCorrupt() ? m_hCorruptTex : m_hBaseTex;
	if (!hBase)
		return;

	SetRenderState();
	g_pDrawPrim->SetTexture(hBase);
	g_pDrawPrim->DrawPrim(&m_BasePrim);

	if (m_hWeaponTex)
	{
		g_pDrawPrim->SetTexture(m_hWeaponTex);
		g_pDrawPrim->DrawPrim(&m_WeaponPrim);
		RenderShotCount();
	}
}

// Retail CSHELL.DLL 100abaa0. Retail divides the cost by the available energy, not the reverse.
// So the count is 1 only when the energy is exactly one shot, and 0 (not drawn) at other times.
int CHUDWeapon::GetShotCount() const
{
	static const char* s_szForced = getenv("LT_DEBUG_SHOTCOUNT");
	if (s_szForced)
		return atoi(s_szForced);

	IClientWeaponBase* pBase = g_pPlayerMgr->GetClientWeaponMgr()->GetCurrentClientWeapon();
	const CClientWeapon* pWeapon = dynamic_cast<const CClientWeapon*>(pBase);
	if (!pWeapon || !pWeapon->UsesEnergyPerShot())
		return 0;

	float fAvailable = (float)g_pTronPlayerStats->GetEnergy();
	float fCost = pWeapon->GetEnergyCost();
	if (fCost > fAvailable || fAvailable <= 0.0f)
		return 0;
	return (int)(fCost / fAvailable);
}

// Retail CSHELL.DLL 1003ee2f: font 0, height 20, white, at the bottom-left box corner plus AmmoCountOffset.
void CHUDWeapon::RenderShotCount()
{
	int nCount = GetShotCount();
	if (!m_pCountStr || nCount != m_nShotCount)
	{
		m_nShotCount = nCount;
		char szText[16] = " ";
		if (nCount > 0)
			snprintf(szText, sizeof(szText), "%d", nCount);

		if (m_pCountStr)
			m_pCountStr->SetText(szText);
		else
		{
			m_pCountStr = g_pLTClient->GetFontManager()->CreatePolyString(g_pInterfaceResMgr->GetFont(0), szText, 0.0f, 0.0f);
			if (!m_pCountStr)
			{
				g_pLTClient->CPrint("ERROR CHUDWeapon: cannot create the shot count string");
				return;
			}
			m_pCountStr->SetCharScreenHeight(kCountFontSize);
		}
	}
	if (m_nShotCount <= 0)
		return;

	float x = (float)((int)m_BasePrim.verts[3].x + m_CountOffset.x);
	float y = (float)((int)m_BasePrim.verts[3].y + m_CountOffset.y);
	m_pCountStr->SetColor(argbBlack);
	m_pCountStr->SetPosition(x + 1.0f, y + 1.0f);
	m_pCountStr->Render();
	m_pCountStr->SetColor(argbWhite);
	m_pCountStr->SetPosition(x, y);
	m_pCountStr->Render();
}

void CHUDWeapon::Update()
{
	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}

	uint8 nWeaponID = g_pTronPlayerStats->GetCurWeapon();
	if (m_nWeaponID == nWeaponID)
		return;

	m_nWeaponID = nWeaponID;
	m_hWeaponTex = LTNULL;
	const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(nWeaponID);
	if (pWeapon)
	{
		std::string icon = pWeapon->GetNormalIcon();
		m_hWeaponTex = g_pInterfaceResMgr->GetTexture(icon.c_str());
		if (!m_hWeaponTex)
			g_pLTClient->CPrint("ERROR CHUDWeapon: weapon %s has no icon '%s'", pWeapon->szName, icon.c_str());
	}
}

void CHUDWeapon::UpdateLayout()
{
	CTronLayoutMgr* pLayout = (CTronLayoutMgr*)g_pLayoutMgr;
	int nLayout = GetConsoleInt("HUDLayout", 0);

	m_hBaseTex = LoadLayoutTexture("ChooserTexHi");
	m_hCorruptTex = LoadLayoutTexture("ChooserCorruptTexHi");

	uint32 w = 0, h = 0;
	if (m_hBaseTex)
		g_pTexInterface->GetTextureDims(m_hBaseTex, w, h);
	g_pDrawPrim->SetUVWH(&m_BasePrim, 0.0f, 0.0f, 0.99f, 0.99f);

	char szTag[32];
	sprintf(szTag, "HUDLayout%d", nLayout);
	if (!g_pLayoutMgr->HasValue(szTag, "WeaponIndicatorAnimTime"))
		sprintf(szTag, "HUDLayout0");
	m_fAnimTime = g_pLayoutMgr->GetFloat(szTag, "WeaponIndicatorAnimTime", 0.25f);

	LTIntPt offset = pLayout->GetHUDPoint(nLayout, "WeaponIndicatorOffset");
	LTIntPt iconOffset = pLayout->GetHUDPoint(nLayout, "WeaponIndicatorIconOffset");

	float x = 640.0f * g_pInterfaceResMgr->GetXRatio() - (float)w - (float)offset.x;
	float y = (float)offset.y;
	g_pDrawPrim->SetXYWH(&m_BasePrim, x, y, (float)w, (float)h);
	g_pDrawPrim->SetXYWH(&m_WeaponPrim, x + (float)iconOffset.x, y + (float)iconOffset.y, kIconSize, kIconSize);

	// Retail reads AmmoCountOffset from HUDLayout0 only. Retail data has no such key, so the offset is (0, 0).
	m_CountOffset = LTIntPt(0, 0);
	if (g_pLayoutMgr->HasValue(kTexTag, "AmmoCountOffset"))
		m_CountOffset = g_pLayoutMgr->GetPoint(kTexTag, "AmmoCountOffset");
}
