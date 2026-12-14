// ----------------------------------------------------------------------- //
//
// MODULE  : HUDVersion.cpp
//
// PURPOSE : HUDItem to display Jet's version number
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TRONPlayerStats.h"
#include "TronInterfaceMgr.h"

//******************************************************************************************
//**
//** HUD version number display
//**
//******************************************************************************************


namespace
{
	const char * const kLayoutTag = "VersionNumber";
	const int IDS_JET_VERSION = 3820;

	uint32 ColorToARGB(const LTVector & v)
	{
		uint8 r = (uint8)LTCLAMP(v.x, 0.0f, 255.0f);
		uint8 g = (uint8)LTCLAMP(v.y, 0.0f, 255.0f);
		uint8 b = (uint8)LTCLAMP(v.z, 0.0f, 255.0f);
		return SET_ARGB(0xFF, r, g, b);
	}
}

CHUDVersion::CHUDVersion()
{
	m_UpdateFlags = kHUDVersion;
	m_pString = LTNULL;
	m_BasePos = LTIntPt(10, 5);
	m_nFont = 0;
	m_nFontSize = 16;
	m_vBaseColor = LTVector(90.0f, 175.0f, 255.0f);
	m_Major.nLoops = m_Minor.nLoops = 10;
	m_Major.fLoopLength = 1.0f;
	m_Minor.fLoopLength = 0.7f;
	m_Major.vColor = m_Minor.vColor = LTVector(255.0f, 255.0f, 255.0f);
	m_iVersion = 0;
	m_nFlashLoops = 0;
	m_fFlashLoopLength = 1.0f;
	m_fFlashTimeLeft = 0.0f;
	m_fLastTime = 0.0f;
	m_vFlashColor = m_vBaseColor;
}

// Retail 1003e450 reads the layout here, not in UpdateLayout.
LTBOOL CHUDVersion::Init()
{
	if (!g_pLayoutMgr->Exist(kLayoutTag))
	{
		g_pLTClient->CPrint("CHUDVersion: the layout has no [%s]. The retail values are used.", kLayoutTag);
		return LTTRUE;
	}
	m_BasePos = g_pLayoutMgr->GetPoint(kLayoutTag, "Position");
	m_nFont = (uint32)g_pLayoutMgr->GetInt(kLayoutTag, "Font", 0);
	m_nFontSize = (uint32)g_pLayoutMgr->GetInt(kLayoutTag, "FontSize", 16);
	m_vBaseColor = g_pLayoutMgr->GetVector(kLayoutTag, "BaseColor");
	m_Major.nLoops = g_pLayoutMgr->GetInt(kLayoutTag, "MajorUpgradeLoops", 10);
	m_Major.fLoopLength = g_pLayoutMgr->GetFloat(kLayoutTag, "MajorUpgradeLoopLength", 1.0f);
	m_Major.vColor = g_pLayoutMgr->GetVector(kLayoutTag, "MajorUpgradeColor");
	m_Minor.nLoops = g_pLayoutMgr->GetInt(kLayoutTag, "MinorUpgradeLoops", 10);
	m_Minor.fLoopLength = g_pLayoutMgr->GetFloat(kLayoutTag, "MinorUpgradeLoopLength", 0.7f);
	m_Minor.vColor = g_pLayoutMgr->GetVector(kLayoutTag, "MinorUpgradeColor");
	return LTTRUE;
}

void CHUDVersion::Term()
{
	if (m_pString)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pString);
		m_pString = LTNULL;
	}
}

void CHUDVersion::StartFlash(const Flash & flash)
{
	m_nFlashLoops = flash.nLoops;
	m_fFlashLoopLength = LTMAX(flash.fLoopLength, 0.01f);
	m_fFlashTimeLeft = m_fFlashLoopLength;
	m_vFlashColor = flash.vColor;
	m_fLastTime = g_pLTClient->GetTime();
}

// Retail 1003e5e0: in each loop the color goes from the base color to the flash color and back.
uint32 CHUDVersion::GetColor()
{
	if (m_nFlashLoops <= 0)
		return ColorToARGB(m_vBaseColor);

	float fTime = g_pLTClient->GetTime();
	m_fFlashTimeLeft -= fTime - m_fLastTime;
	m_fLastTime = fTime;
	if (m_fFlashTimeLeft < 0.0f)
	{
		m_fFlashTimeLeft += m_fFlashLoopLength;
		m_nFlashLoops--;
	}
	if (m_nFlashLoops <= 0)
		return ColorToARGB(m_vBaseColor);

	float f = (m_fFlashLoopLength - m_fFlashTimeLeft) / m_fFlashLoopLength;
	f = (f > 0.5f) ? 2.0f - 2.0f * f : 2.0f * f;
	return ColorToARGB(m_vBaseColor + (m_vFlashColor - m_vBaseColor) * f);
}

void CHUDVersion::Render()
{
	if (!IsVisible())
		return;

	if (!m_pString)
		return;
	m_pString->SetColor(GetColor());
	m_pString->Render();
}

void CHUDVersion::Update()
{
	uint16 newVersion = 0;
	g_pTronPlayerStats->GetJetVersion(newVersion);

	if (newVersion / 100 != m_iVersion / 100)
		StartFlash(m_Major);
	else if (newVersion != m_iVersion)
		StartFlash(m_Minor);
	m_iVersion = newVersion;

	int major = newVersion / 100;
	int minor = (newVersion % 100) / 10;
	int patch = newVersion % 10;

	if (!m_pString)
	{
		m_pString = g_pLTClient->GetFontManager()->CreatePolyString(g_pInterfaceResMgr->GetFont(m_nFont), "", 0.0f, 0.0f);
		if (!m_pString)
		{
			g_pLTClient->CPrint("CHUDVersion: cannot create the version string.");
			return;
		}
	}

	float fScale = g_pInterfaceResMgr->GetXRatio();
	m_pString->SetCharScreenHeight((uint8)((float)m_nFontSize * GetHUDSizeScale()));
	m_pString->SetPosition((float)m_BasePos.x * fScale, (float)m_BasePos.y * g_pInterfaceResMgr->GetYRatio());

	char szVersion[64];
	FormatString(IDS_JET_VERSION, szVersion, sizeof(szVersion), major, minor, patch);
	if (!szVersion[0])
	{
		g_pLTClient->CPrint("CHUDVersion: string %d is missing.", IDS_JET_VERSION);
		LTSNPrintF(szVersion, sizeof(szVersion), "Jet v%d.%d.%d", major, minor, patch);
	}
	m_pString->SetText(szVersion);
}

// Retail 1003e9e0 reads only the HUDLayout console variable here.
void CHUDVersion::UpdateLayout()
{
}
