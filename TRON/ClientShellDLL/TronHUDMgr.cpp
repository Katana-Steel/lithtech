// ----------------------------------------------------------------------- //
//
// MODULE  : TronHUDMgr.cpp
//
// PURPOSE : Implementation of CTronHUDMgr class
//
// CREATED : 11/5/01
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"

#include "TRONPlayerStats.h"
#include "SurfaceFunctions.h"
#include "CharacterFX.h"
#include "LightCycleClientMgr.h"

extern CGameClientShell* g_pGameClientShell;

void CHUDItem::SetRenderState()
{
	g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
	g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ); 
	g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
	g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
	g_pDrawPrim->SetColorOp(DRAWPRIM_MODULATE);
	g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
}

CHUDCrosshair*		g_pCrosshair = LTNULL;

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronHUDMgr::CTronHUDMgr()
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronHUDMgr::CTronHUDMgr()
{
	m_bLightCycleMode = false;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronHUDMgr::~CTronHUDMgr()
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CTronHUDMgr::~CTronHUDMgr()
{
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronHUDMgr::Init()
//
//	PURPOSE:	Initialize
//
// ----------------------------------------------------------------------- //

LTBOOL CTronHUDMgr::Init()
{
	//crosshair should be first so that it is rendered first (potential overlap)
	m_itemArray.push_back(&m_CamFX);
	m_itemArray.push_back(&m_IONodeCam);
	m_itemArray.push_back(&m_Crosshair);
	m_itemArray.push_back(&m_DamageDir);

	m_itemArray.push_back(&m_Weapons);
	m_itemArray.push_back(&m_Version);
	m_itemArray.push_back(&m_BuildNoteCount);

	// Tron-specific items
	m_itemArray.push_back(&m_Permissions);
	m_itemArray.push_back(&m_Profiler);
	m_itemArray.push_back(&m_HealthEnergy);

	m_itemArray.push_back(&m_Armor);
	m_itemArray.push_back(&m_EnergyTrans);
	m_itemArray.push_back(&m_Progress);

	m_itemArray.push_back(&m_Weapon);
	m_itemArray.push_back(&m_WpnChooser);
	m_itemArray.push_back(&m_AmmoChooser);
	m_itemArray.push_back(&m_LightCycle);
	m_itemArray.push_back(&m_Pings);
	m_itemArray.push_back(&m_Procedurals);
	m_itemArray.push_back(&m_SubChooser);
	m_itemArray.push_back(&m_AnnouncementMsgs);

	g_pCrosshair = &m_Crosshair;
	g_pAnnouncementMsgs = &m_AnnouncementMsgs;

    return CHUDMgr::Init();
}


void CTronHUDMgr::Render()
{
	UpdateLightCycleMode();
	CHUDMgr::Render();
}

void CTronHUDMgr::UpdateLightCycleMode()
{
	bool bRiding = CLightCycleClientMgr::Instance().IsLocalRiding();
	if (bRiding != m_bLightCycleMode)
	{
		SetLightCycleMode(bRiding);
	}
}

// Retail 100a7db0 (CTronPlayerMgr): the light cycle items take the place of the foot HUD.
void CTronHUDMgr::SetLightCycleMode(bool bOn)
{
	m_bLightCycleMode = bOn;
	bool bFootHUD = !bOn;

	m_Crosshair.Enable(bFootHUD);
	m_Version.Show(bFootHUD);
	m_SubChooser.Show(bFootHUD);
	m_Weapon.Show(bFootHUD);
	m_HealthEnergy.Show(bFootHUD);
	m_Armor.Show(bFootHUD);
	m_BuildNoteCount.Show(bFootHUD);
	m_Permissions.Show(bFootHUD);

	if (!IsMultiplayerGame() && g_pChatMsgs)
	{
		g_pChatMsgs->SetMultiLayout(bOn);
	}
}
