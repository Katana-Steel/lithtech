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

// Retail SUBROUTINES.TXT gives armor piece N the texture INTERFACE/HUD/ARMOR_N.DTX.
// Each piece is an overlay on the same 64x128 canvas as ARMOR_BG.DTX.
namespace
{
	const char *szBaseTex = "interface\\hud\\armor_bg.dtx";
	const char *szPieceTex[] =
	{
		"interface\\hud\\armor_0.dtx",
		"interface\\hud\\armor_1.dtx",
		"interface\\hud\\armor_2.dtx",
		"interface\\hud\\armor_3.dtx",
		"interface\\hud\\armor_4.dtx",
		"interface\\hud\\armor_5.dtx",
	};
	const float kArmorWidth = 64.0f;
	const float kArmorHeight = 128.0f;

	HTEXTURE LoadArmorTexture(const char *szName)
	{
		HTEXTURE hTex = g_pInterfaceResMgr->GetTexture(szName);
		if (!hTex)
			g_pLTClient->CPrint("ERROR CHUDArmor: cannot load %s", szName);
		return hTex;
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
	}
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

		m_hArmorPieceTex[i] = LoadArmorTexture(szPieceTex[i]);
	}
	return LTTRUE;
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
		// Do we have it?
		if (m_bHavePiece[i] && m_hArmorPieceTex[i])
		{
			// Render the piece
			g_pDrawPrim->SetTexture(m_hArmorPieceTex[i]);
			g_pDrawPrim->DrawPrim(&m_ArmorPiece[i]);
		}
	}
}

void CHUDArmor::Update()
{
	for(int i = 0; i < 6; i++)
	{
		m_bHavePiece[i] = g_pSubroutineMgr->HaveArmorPiece(i);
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
