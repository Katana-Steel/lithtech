// HUD item that shows the build notes of the level (retail CHUDBuildNoteCount).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TRONPlayerStats.h"
#include "TronMissionButeMgr.h"
#include "MissionMgr.h"
#include "RetailStrings.h"

namespace
{
	const char* const kTag = "BuildNoteCount";
	// Retail CRES 3223: "%1!d!/%2!d!".
	const int kCountStringId = 3223;
}

CHUDBuildNoteCount::CHUDBuildNoteCount()
{
	m_UpdateFlags = kHUDBuildNoteCount;
	m_hIcon = LTNULL;
	m_fIconW = 0.0f;
	m_fIconH = 0.0f;
	m_AnchorPos = LTIntPt(0, 0);
	m_nTextSize = 16;
	m_fSpacer = 10.0f;
	m_nColor = argbWhite;
	m_pString = LTNULL;
}

LTBOOL CHUDBuildNoteCount::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDBuildNoteCount::Term()
{
	if (m_pString)
	{
		g_pFontManager->DestroyPolyString(m_pString);
		m_pString = LTNULL;
	}
}

void CHUDBuildNoteCount::Render()
{
	if (!IsVisible())
		return;

	if (!m_pString)
		return;

	SetRenderState();
	if (m_hIcon)
	{
		g_pDrawPrim->SetTexture(m_hIcon);
		g_pDrawPrim->DrawPrim(&m_IconPoly);
	}
	m_pString->Render();
}

void CHUDBuildNoteCount::Update()
{
	if (!m_pString || !g_pMissionMgr)
		return;

	int nMission = g_pMissionMgr->GetCurrentMission();
	int nLevel = g_pMissionMgr->GetCurrentLevel();

	int nAll = 0;
	TRONMISSION* pMission = (TRONMISSION*)g_pTronMissionButeMgr->GetMission(nMission);
	if (pMission && nLevel >= 0 && nLevel < MMGR_MAX_MISSION_LEVELS)
		nAll = pMission->aBuildNotes[nLevel];

	uint32 nGot = g_pTronPlayerStats->GetNoteList()->CountType(CTronNoteList::kTypeBuildNote, (uint8)nMission, (uint8)nLevel);

	char szText[64];
	if (!FormatRetailString(kCountStringId, szText, sizeof(szText), (int)nGot, nAll))
	{
		g_pLTClient->CPrint("CHUDBuildNoteCount: no retail string %d. The count shows without it.", kCountStringId);
		sprintf(szText, "%u/%d", nGot, nAll);
	}
	m_pString->SetText(szText);
	m_sText = szText;
	Place();
}

void CHUDBuildNoteCount::UpdateLayout()
{
	float fScale = g_pInterfaceResMgr->GetYRatio();

	m_AnchorPos = g_pLayoutMgr->GetPoint(kTag, "AnchorPos");
	m_nTextSize = (uint8)g_pLayoutMgr->GetInt(kTag, "TextSize");
	m_fSpacer = g_pLayoutMgr->HasValue(kTag, "IconTextSpacer") ? g_pLayoutMgr->GetFloat(kTag, "IconTextSpacer") : 10.0f;
	LTVector vColor = g_pLayoutMgr->GetVector(kTag, "BaseColor");
	m_nColor = SET_ARGB(0xFF, (uint8)vColor.x, (uint8)vColor.y, (uint8)vColor.z);

	char szIcon[128] = "";
	g_pLayoutMgr->GetString(kTag, "IconTexture", szIcon, sizeof(szIcon));
	m_hIcon = szIcon[0] ? g_pInterfaceResMgr->GetTexture(szIcon) : LTNULL;
	uint32 w = 0, h = 0;
	if (!m_hIcon || g_pTexInterface->GetTextureDims(m_hIcon, w, h) != LT_OK)
	{
		g_pLTClient->CPrint("CHUDBuildNoteCount: cannot load the icon %s. The count shows without it.", szIcon);
		m_hIcon = LTNULL;
		w = h = 0;
	}
	m_fIconW = (float)w * fScale;
	m_fIconH = (float)h * fScale;

	if (!m_pString)
		m_pString = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(0), " ", 0.0f, 0.0f);
	if (m_pString)
	{
		m_pString->SetCharScreenHeight((uint8)(m_nTextSize * fScale));
		m_pString->SetColor(m_nColor);
	}
	Place();
}

// Retail centres the icon and the text on the taller of the two.
void CHUDBuildNoteCount::Place()
{
	if (!m_pString)
		return;

	float fScale = g_pInterfaceResMgr->GetYRatio();
	float x = (float)m_AnchorPos.x * fScale;
	float y = (float)m_AnchorPos.y * fScale;

	float fTextW = 0.0f, fTextH = 0.0f;
	m_pString->GetDims(&fTextW, &fTextH);
	float fHeight = LTMAX(m_fIconH, fTextH);

	g_pDrawPrim->SetRGBA(&m_IconPoly, argbWhite);
	g_pDrawPrim->SetXYWH(&m_IconPoly, x, y + (fHeight - m_fIconH) * 0.5f, m_fIconW, m_fIconH);
	g_pDrawPrim->SetUVWH(&m_IconPoly, 0.0f, 0.0f, 1.0f, 1.0f);

	m_pString->SetPosition(x + m_fIconW + m_fSpacer * fScale, y + (fHeight - fTextH) * 0.5f);
}
