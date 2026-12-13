// ----------------------------------------------------------------------- //
//
// MODULE  : HUDArmor.cpp
//
// PURPOSE : HUDItem to display Jet's current armor
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TRONPlayerStats.h"
#include "TronInterfaceMgr.h"
#include "TronLayoutMgr.h"

// Retail 10022200: armor piece N draws the ArmorTex of the first defense record with ArmorPiece N,
// or its CorruptTex when the installed copy is corrupt. Each piece is an overlay on the same
// 64x128 canvas as ARMOR_BG.DTX.
namespace
{
	const char *szBaseTex = "interface\\hud\\armor_bg.dtx";
	const float kArmorWidth = 64.0f;
	const float kArmorHeight = 128.0f;

	HTEXTURE LoadArmorTexture(const char *szName)
	{
		HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(szName);
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDArmor: cannot load %s", szName);
		return hTex;
	}

	HTEXTURE LoadPieceTexture(int iPiece, const char *szName, const char *szKey)
	{
		if (!szName || !szName[0])
		{
			g_pLTClient->CPrint("CHUDArmor: armor piece %d has no %s. The piece is not drawn in that state.", iPiece, szKey);
			return LTNULL;
		}
		return LoadArmorTexture(szName);
	}
}

//******************************************************************************************
//**
//** HUD Armor display
//**
//******************************************************************************************

CHUDArmor::CHUDArmor()
{
	// Make this something new
	m_UpdateFlags = kHUDArmor;
	m_fTop = 480.0f;

	m_hBaseTex = LTNULL;
	for (int i = 0; i < 6; i++)
	{
		m_hArmorPieceTex[i] = LTNULL;
		m_hCorruptPieceTex[i] = LTNULL;
		m_bHavePiece[i] = false;
		m_bCorruptPiece[i] = false;
	}
	m_bPieceTexLoaded = false;
	m_fScale = 0.0f;
}


LTBOOL CHUDArmor::Init()
{
	UpdateLayout();

	// Load textures here
	g_pDrawPrim->SetRGBA(&m_Base,argbWhite);
	g_pDrawPrim->SetUVWH(&m_Base, 0.0f, 0.0f, 1.0f, 1.0f );
	m_hBaseTex = LoadArmorTexture(szBaseTex);

	for (int i = 0; i < 6; i++)
	{
		g_pDrawPrim->SetRGBA(&m_ArmorPiece[i],argbWhite);
		g_pDrawPrim->SetUVWH( &m_ArmorPiece[i], 0.0f, 0.0f, 1.0f, 1.0f );
	}
	LoadPieceTextures();
	return LTTRUE;
}

void CHUDArmor::LoadPieceTextures()
{
	if (m_bPieceTexLoaded || !g_pSubroutineMgr)
		return;
	m_bPieceTexLoaded = true;
	for (int i = 0; i < 6; i++)
	{
		const TronSubroutine *pRecord = g_pSubroutineMgr->GetArmorPieceRecord(i);
		if (!pRecord)
		{
			g_pLTClient->CPrint("CHUDArmor: no defense subroutine has armor piece %d.", i);
			continue;
		}
		m_hArmorPieceTex[i] = LoadPieceTexture(i, pRecord->szArmorTex, "ArmorTex");
		m_hCorruptPieceTex[i] = LoadPieceTexture(i, pRecord->szCorruptTex, "CorruptTex");
	}
}

void CHUDArmor::Term()
{
	// nothing to do here
}

void CHUDArmor::Render()
{
	if (!IsVisible())
		return;

	SetRenderState();

	if (!m_hBaseTex)
		return;

	g_pDrawPrim->SetTexture(m_hBaseTex);
	g_pDrawPrim->DrawPrim(&m_Base);

	// Render the correct pieces
	for (int i = 0; i < 6; i++)
	{
		if (!m_bHavePiece[i] || !m_hArmorPieceTex[i])
			continue;
		HTEXTURE hTex = m_bCorruptPiece[i] ? m_hCorruptPieceTex[i] : m_hArmorPieceTex[i];
		if (hTex)
		{
			g_pDrawPrim->SetTexture(hTex);
			g_pDrawPrim->DrawPrim(&m_ArmorPiece[i]);
		}
	}
}

void CHUDArmor::Update()
{
	LoadPieceTextures();
	for(int i = 0; i < 6; i++)
	{
		const PlayerSubroutine *pSub = g_pSubroutineMgr->FindInstalledArmorPiece(i);
		const bool bCorrupt = pSub && pSub->eState == SUBSTATE_CORRUPT;
		if (getenv("LT_DEBUG_UTILITY") && (m_bHavePiece[i] != (pSub != LTNULL) || m_bCorruptPiece[i] != bCorrupt))
			g_pLTClient->CPrint("LTARMORHUD piece %d have=%d corrupt=%d", i, (int)(pSub != LTNULL), (int)bCorrupt);
		m_bHavePiece[i] = pSub != LTNULL;
		m_bCorruptPiece[i] = bCorrupt;
	}

	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}
}

void CHUDArmor::UpdateLayout()
{
	int nCurrentLayout = GetConsoleInt("HUDLayout",0);

	// LAYOUT.TXT does not give the anchor of ArmorOffset. The bottom left corner is a guess
	// that matches the original source of this item.
	LTIntPt offset = ((CTronLayoutMgr *)g_pLayoutMgr)->GetHUDPoint(nCurrentLayout, "ArmorOffset");
	float x = (float)offset.x;
	float y = (480.0f * g_pInterfaceResMgr->GetYRatio()) - offset.y - kArmorHeight;

	g_pDrawPrim->SetXYWH( &m_Base, x, y, kArmorWidth, kArmorHeight);
	m_fTop = y;

	for (int i = 0; i < 6; i++)
	{
		g_pDrawPrim->SetXYWH( &m_ArmorPiece[i], x, y, kArmorWidth, kArmorHeight);
	}
}
