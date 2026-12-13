// ----------------------------------------------------------------------- //
//
// MODULE  : HUDCrosshair.cpp
//
// PURPOSE : HUDItem to display crosshair
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#include "Stdafx.h"
#include "ClientRes.h"
#include "TronHUDMgr.h"
#include "HUDCrosshair.h"
#include "TRONPlayerStats.h"
#include "SurfaceFunctions.h"
#include "CharacterFX.h"
#include "BodyFX.h"
#include "TronGameClientShell.h"
#include "ClientWeaponBase.h"
#include "ClientWeaponMgr.h"
#include "TargetMgr.h"

#define CH_LEFT			(1 << 0)
#define CH_RIGHT		(1 << 1)
#define CH_TOP			(1 << 2)
#define CH_BOTTOM		(1 << 3)
#define CH_XLEFT		(1 << 4)
#define CH_XRIGHT		(1 << 5)
#define CH_XTOP			(1 << 6)
#define CH_XBOTTOM		(1 << 7)
#define CH_DOT			(1 << 8)
#define CH_FULLRIGHT	(1 << 9)
#define CH_FULLBOTTOM	(1 << 10)

namespace
{
	VarTrack g_vtScopeLRGap;
	VarTrack g_vtScopeUDGap;
	VarTrack g_vtScopeLRRadius;
	VarTrack g_vtScopeUDRadius;

	char * szReticleTex[] = {
		"Interface\\HUD\\reticle.dtx",
		"Interface\\HUD\\reticle_innocent.dtx",
		"Interface\\HUD\\reticle_activate.dtx",
	};
}



//******************************************************************************************
//** HUD crosshair
//******************************************************************************************
CHUDCrosshair::CHUDCrosshair()
{
	m_UpdateFlags = kHUDFrame;
	m_bEnabled = true;
	m_hObj = LTNULL;
	m_nString = 0;
	m_pStr = LTNULL;
	m_fScale = 0.0f;
	m_fScaleY = 0.0f;
	m_x = 0.0f;
	m_y = 0.0f;
	m_dbgx = 0.0f;
	m_dbgy = 0.0f;
}
	

LTBOOL CHUDCrosshair::Init()
{

    m_fCrosshairGapMin = g_pLayoutMgr->GetCrosshairGapMin();
	if (m_fCrosshairGapMin <= 0.0f)
		m_fCrosshairGapMin = 5.0f;
    float fGapMax = g_pLayoutMgr->GetCrosshairGapMax();
	if (fGapMax <= 0.0f)
		fGapMax = 8.0f;
	m_fCrosshairGapRange = fGapMax - m_fCrosshairGapMin;

    m_fCrosshairBarMin = g_pLayoutMgr->GetCrosshairBarMin();
	if (m_fCrosshairBarMin <= 0.0f)
		m_fCrosshairBarMin = 5.0f;
	float fBarMax = g_pLayoutMgr->GetCrosshairBarMax();
	if (fBarMax <= 0.0f)
		fBarMax = 8.0f;
	m_fCrosshairBarRange = fBarMax - m_fCrosshairBarMin;

	g_pDrawPrim->SetUVWH(&m_Poly,0.0f,0.0f,1.0f,1.0f);
	g_pDrawPrim->SetRGBA(&m_Poly,argbWhite);


    g_vtScopeLRGap.Init(g_pLTClient, "ScopeLRGap", NULL, 32.0f);
    g_vtScopeUDGap.Init(g_pLTClient, "ScopeUPGap", NULL, 32.0f);
    g_vtScopeLRRadius.Init(g_pLTClient, "ScopeLRRadius", NULL, 0.377f);
    g_vtScopeUDRadius.Init(g_pLTClient, "ScopeUDRadius", NULL, 0.34f);

	// ABM TRON reticles
	for (int i = 0; i < NUM_RETICLES; i++)
	{
		m_hReticleTex[i] = g_pInterfaceResMgr->GetTexture(szReticleTex[i]);
		if (!m_hReticleTex[i])
			g_pLTClient->CPrint("ERROR CHUDCrosshair: cannot load %s. The reticle has no such state.", szReticleTex[i]);
	}
	g_pDrawPrim->SetRGBA(&m_ReticlePrim, argbWhite);
	g_pDrawPrim->SetUVWH(&m_ReticlePrim, 0.0f, 0.0f, 1.0f, 1.0f);

	for (int i = 0; i < 8; i++)
	{
		HTEXTURE* aTex[3] = { &m_hPSetEmptyTex[i], &m_hPSetNeedTex[i], &m_hPSetFullTex[i] };
		const char* aName[3] = { "empty", "need", "full" };
		for (int j = 0; j < 3; j++)
		{
			char szTex[64];
			sprintf(szTex, "Interface\\HUD\\reticle_psets_%s_%d.dtx", aName[j], i + 1);
			*aTex[j] = g_pInterfaceResMgr->GetTexture(szTex);
			if (!*aTex[j])
				g_pLTClient->CPrint("ERROR CHUDCrosshair: cannot load %s. The permission ring has no such segment.", szTex);
		}
	}

	uint8 nFont = g_pLayoutMgr->GetHUDFont();
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);

	m_StrPos = LTIntPt(320,220);
	m_nStrSz = 16;
	m_nStrJust = 2;
	m_StrColor = argbWhite;
	m_StrDisColor = 0x80808080;

	m_pStr = g_pFontManager->CreateFormattedPolyString(pFont,"",0.0f,0.0f);
	m_pStr->SetColor(m_StrColor);

	m_DbgPos = LTIntPt(360,200);
	m_nDbgSz = 12;
	m_nDbgWidth = 220;
	m_nDbgJust = 0;
	m_DbgColor = argbWhite;

	m_pDbgStr = g_pFontManager->CreateFormattedPolyString(pFont,"",0.0f,0.0f);
	m_pDbgStr->SetColor(m_DbgColor);
	m_pDbgStr->SetWrapWidth(m_nDbgWidth);

	m_InfoPos = LTIntPt(320, 260);
	m_nInfoSz = 12;
	m_nInfoWidth = 200;
	m_nInfoJust = 2;
	m_InfoColor = 0x8000FF00;
	m_InfoBadColor = 0x80FF0000;

	m_pInfoStr = g_pFontManager->CreateFormattedPolyString(pFont,"",0.0f,0.0f);
	m_pInfoStr->SetColor(m_InfoColor);
	m_pInfoStr->SetWrapWidth(m_nInfoWidth);

	UpdateLayout();	


	return LTTRUE;
}

void CHUDCrosshair::Term()
{
	if (m_pStr)
	{
		g_pFontManager->DestroyPolyString(m_pStr);
        m_pStr=LTNULL;
	}
	if (m_pDbgStr)
	{
		g_pFontManager->DestroyPolyString(m_pDbgStr);
        m_pDbgStr=LTNULL;
	}
	if (m_pInfoStr)
	{
		g_pFontManager->DestroyPolyString(m_pInfoStr);
        m_pInfoStr=LTNULL;
	}
}

void CHUDCrosshair::Render()
{
	
	SetRenderState();
	if (g_pInterfaceMgr->IsOverlayActive(OVM_SCOPE))
	{
		if (!g_pPlayerMgr->UsingCamera())
			RenderScope();
		return;
	}


	if (!m_bEnabled)
		return;


	// Retail CSHELL.DLL 10024620 draws the reticle with or without a weapon.
	LTIntPt pos(g_pInterfaceResMgr->GetScreenWidth() / 2, g_pInterfaceResMgr->GetScreenHeight() / 2);
	RenderArmed(LTFALSE, pos);
	RenderPSets();

	// Retail draws the three texts with no shadow, and the prompt always in ActivationTextColor.
	if( m_pStr )
	{
		m_pStr->SetPosition(m_x,m_y);
		m_pStr->SetColor(m_StrColor);
		ApplyTextColorRuns(m_pStr, m_PromptColorRuns);
		m_pStr->Render();
	}

	if( m_pDbgStr )
	{
		m_pDbgStr->SetColor(m_DbgColor);
		m_pDbgStr->SetPosition(m_dbgx,m_dbgy);
		m_pDbgStr->Render();
	}

	if (m_pInfoStr)
	{
		m_pInfoStr->SetColor(m_InfoColor);
		m_pInfoStr->SetPosition(m_infox,m_infoy);
		m_pInfoStr->Render();
	}
}


// Text positions and heights for the current screen size.
void CHUDCrosshair::ApplyTextScale()
{
	m_fScale = g_pInterfaceResMgr->GetXRatio();
	m_fScaleY = g_pInterfaceResMgr->GetYRatio();

	// Retail scales the positions by the width ratio. That is the same on a 4:3 screen.
	// On other screens, the port puts the 640x480 layout in the 4:3 area, as the mission text.
	float fPosScale = g_pInterfaceResMgr->GetYRatio();
	float fOffset = (float)g_pInterfaceResMgr->Get4x3Offset();
	float fSizeScale = GetHUDSizeScale();

	m_x = (float)m_StrPos.x * fPosScale + fOffset;
	m_y = (float)m_StrPos.y * fPosScale;

	uint8 nTextSize = (uint8)((float)m_nStrSz * fSizeScale);
	m_pStr->SetCharScreenHeight(nTextSize);

	m_dbgx = (float)m_DbgPos.x * fPosScale + fOffset;
	m_dbgy = (float)m_DbgPos.y * fPosScale;

	nTextSize = (uint8)((float)m_nDbgSz * fSizeScale);
	m_pDbgStr->SetCharScreenHeight(nTextSize);

	m_infox = (float)m_InfoPos.x * fPosScale + fOffset;
	m_infoy = (float)m_InfoPos.y * fPosScale;

	nTextSize = (uint8)((float)m_nInfoSz * fSizeScale);
	m_pInfoStr->SetCharScreenHeight(nTextSize);
}

// Retail InfoString prompts carry <color r g b> tags, for example "ID: Power Stream <color 255 0 0>(DANGER)".
void CHUDCrosshair::SetPromptText(const char* pszText)
{
	m_sPromptText = pszText ? pszText : "";
	m_pStr->SetText(StripTextColorTags(m_sPromptText.c_str(), m_PromptColorRuns).c_str());
}

void CHUDCrosshair::Update()
{
	if (!m_bEnabled)
		return;

	if (m_fScale != g_pInterfaceResMgr->GetXRatio() || m_fScaleY != g_pInterfaceResMgr->GetYRatio())
		ApplyTextScale();

	if (g_pPlayerMgr->GetCarryingObject() != CFX_CARRY_NONE)
	{
		m_nString = 0;
		if (g_pPlayerMgr->CanDropCarriedObject())
			SetPromptText(LoadTempString(IDS_TARGET_DROP));
		else
			SetPromptText("");
		return;
	}

	// Draw the appropriate cross-hair based on our current weapon,
	// and what is directly in front of us...

	if (g_pPlayerMgr->IsSearching())
	{
		SetPromptText(LoadTempString(IDS_TARGET_SEARCHING));
		return;
	}

	HOBJECT hObj = g_pPlayerMgr->GetTargetMgr()->GetTargetObject();
	uint16  nID = g_pPlayerMgr->GetTargetMgr()->GetTargetStringID();

	if (strcmp(g_pPlayerMgr->GetTargetMgr()->GetDebugString(),m_pDbgStr->GetText()))
		m_pDbgStr->SetText(g_pPlayerMgr->GetTargetMgr()->GetDebugString());

	// A prompt built from a server reply has no string id, so compare the text too.
	if (hObj == m_hObj && nID == m_nString && m_sPromptText == g_pPlayerMgr->GetTargetMgr()->GetTargetString())
		return;

	m_hObj = hObj;
	m_nString = nID;
	SetPromptText(g_pPlayerMgr->GetTargetMgr()->GetTargetString());

	if (g_pTronPlayerMgr->GetTronTargetMgr()->IsEnergyRequired())
	{
		int iEnergy = g_pTronPlayerMgr->GetTronTargetMgr()->GetEnergyRequired();
		m_pInfoStr->SetText(FormatTempString(IDS_REQUIRES_ENERGY,iEnergy));
		int iPlayerEnergy = g_pTronPlayerStats->GetEnergy();
		m_pInfoStr->SetColor((iPlayerEnergy > iEnergy) ? m_InfoColor : m_InfoBadColor);
	}
	else
	{
		m_pInfoStr->SetText("");
	}

	// Check for special case of camera-activate mode...

	bool bUsingCamera = false;
	AMMO const *pAmmo = g_pWeaponMgr->GetAmmo(g_pPlayerStats->GetCurrentAmmo());
	if (pAmmo && pAmmo->eInstDamageType == DT_GADGET_CAMERA)
	{
		bUsingCamera = true;
	}
	if (!bUsingCamera || !g_pPlayerMgr->IsZoomed())
	{
		g_pInterfaceMgr->RemoveOverlay(OVM_CAMERA);
		g_pInterfaceMgr->RemoveOverlay(OVM_CAMERA_TARGET);
		return;
	}


	if (hObj)
	{
		uint32 dwUserFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_User, dwUserFlags);

		if ( dwUserFlags & USRFLG_GADGET_CAMERA )
		{
			g_pInterfaceMgr->CreateOverlay(OVM_CAMERA_TARGET);
			g_pInterfaceMgr->RemoveOverlay(OVM_CAMERA);
			return;

		}
	}

	g_pInterfaceMgr->CreateOverlay(OVM_CAMERA);
	g_pInterfaceMgr->RemoveOverlay(OVM_CAMERA_TARGET);


}


// Retail CSHELL.DLL 10024a30: the reticle is 64 pixels at a 1024 pixel wide screen.
float CHUDCrosshair::GetReticleSize() const
{
	return 64.0f * GetHUDSizeScale() * 0.625f;
}

// Retail CSHELL.DLL 10024a30:
//   - a friend or a neutral program in the line of fire shows the innocent reticle;
//   - else an object that the player can activate shows the activate reticle, which turns
//     once each second and is drawn as a diamond in the square of the reticle;
//   - else the normal reticle shows. An enemy shows the normal reticle.
void CHUDCrosshair::RenderArmed(LTBOOL bMenu, LTIntPt pos)
{
	const float cx = (float)pos.x;
	const float cy = (float)pos.y;
	const float fSize = GetReticleSize();
	const float fHalf = fSize * 0.5f;
	g_pDrawPrim->SetXYWH(&m_ReticlePrim, cx - fHalf, cy - fHalf, fSize, fSize);

	eReticleType eType = RETICLE_NORMAL;
	if (!bMenu)
	{
		uint32 dwUserFlags = 0;
		if (m_hObj)
			g_pCommonLT->GetObjectFlags(m_hObj, OFT_User, dwUserFlags);
		if (g_pTronPlayerMgr->GetTronTargetMgr()->IsInnocentTarget())
			eType = RETICLE_INNOCENT;
		else if (dwUserFlags & USRFLG_CAN_ACTIVATE)
			eType = RETICLE_ACTIVATE;
	}

	static const bool s_bDebugTarget = getenv("LT_DEBUG_TARGET") != nullptr;
	static eReticleType s_eLastType = RETICLE_NORMAL;
	if (s_bDebugTarget && !bMenu && eType != s_eLastType)
	{
		s_eLastType = eType;
		g_pLTClient->CPrint("LTRETICLE %d obj=%p", (int)eType, (void*)m_hObj);
	}

	g_pDrawPrim->SetTexture(m_hReticleTex[eType]);
	if (eType != RETICLE_ACTIVATE)
	{
		g_pDrawPrim->DrawPrim(&m_ReticlePrim);
		return;
	}

	const float fTime = g_pLTClient->GetTime();
	const float fAngle = (fTime - (float)floor(fTime)) * MATH_CIRCLE;
	const float fCos = (float)cos(fAngle) * fHalf;
	const float fSin = (float)sin(fAngle) * fHalf;
	g_pDrawPrim->SetXY4(&m_ReticlePrim,
		cx + fCos, cy - fSin,
		cx + fSin, cy + fCos,
		cx - fCos, cy + fSin,
		cx - fSin, cy - fCos);
	g_pDrawPrim->DrawPrim(&m_ReticlePrim);
	g_pDrawPrim->SetXYWH(&m_ReticlePrim, cx - fHalf, cy - fHalf, fSize, fSize);
}

// Retail: the ring around the reticle shows the permission sets of the target.
void CHUDCrosshair::RenderPSets()
{
	CTronTargetMgr* pTargetMgr = g_pTronPlayerMgr->GetTronTargetMgr();
	if (!pTargetMgr || !pTargetMgr->IsShowingPSets())
		return;

	uint8 nHave = 0, nRequired = 0;
	g_pTronPlayerStats->GetPermissions(nHave, nRequired);
	const uint8 nTarget = pTargetMgr->GetTargetPSets();

	const float cx = (float)(g_pInterfaceResMgr->GetScreenWidth() / 2);
	const float cy = (float)(g_pInterfaceResMgr->GetScreenHeight() / 2);
	const float fSize = GetReticleSize();
	LT_POLYFT4 poly = m_ReticlePrim;
	g_pDrawPrim->SetXYWH(&poly, cx - fSize * 0.5f, cy - fSize * 0.5f, fSize, fSize);
	for (int i = 0; i < 8; i++)
	{
		const uint8 nBit = (uint8)(1 << i);
		HTEXTURE hTex = m_hPSetEmptyTex[i];
		if (nTarget & nBit)
			hTex = (nHave & nBit) ? m_hPSetFullTex[i] : m_hPSetNeedTex[i];
		if (!hTex)
			continue;
		g_pDrawPrim->SetTexture(hTex);
		g_pDrawPrim->DrawPrim(&poly);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CHUDCrosshair::RenderScope()
//
//	PURPOSE:	Draw the scope crosshair
//
// ----------------------------------------------------------------------- //
void CHUDCrosshair::RenderScope()
{
	g_pDrawPrim->SetTexture(LTNULL);

	g_pDrawPrim->SetRGBA(&m_Poly,argbBlack);

	float cx = 320.0f * g_pInterfaceResMgr->GetXRatio();
	float cy = 240.0f * g_pInterfaceResMgr->GetYRatio();

	float hR = g_vtScopeLRRadius.GetFloat() * cx * 2.0f;
	float hGap = g_vtScopeLRGap.GetFloat() * GetHUDSizeScale();
	float vR = g_vtScopeUDRadius.GetFloat() * cx * 2.0f;
	float vGap = g_vtScopeUDGap.GetFloat() * GetHUDSizeScale();


	//left post
	float x = cx - hR;
	float y = cy - 2.0f;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,(hR-hGap),4.0f);
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//right post
	x = cx + hGap;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,(hR-hGap),4.0f);
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//horizontal hair
	x = cx - hGap;
	y = cy - 1.0f;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,(hGap * 2.0f),2.0f);
	g_pDrawPrim->DrawPrim(&m_Poly,1);



	//top post
	x = cx - 2.0f;
	y = cy - vR;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,4.0f,(vR-vGap));
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//bottom post
	y = cy + vGap;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,4.0f,(vR-vGap));
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//vertical hair
	x = cx - 1.0f;
	y = cy - vGap;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,2.0f,(vGap * 2.0f));
	g_pDrawPrim->DrawPrim(&m_Poly,1);


	uint32 gold = SET_ARGB(255,140,128,20);
	g_pDrawPrim->SetRGBA(&m_Poly,gold);

	//left highlight
	x = cx - hR;
	y = cy - 1.0f;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,(hR-hGap),2.0f);
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//right highlight
	x = cx + vGap;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,(hR-hGap),2.0f);
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//top highlight
	x = cx - 1.0f;
	y = cy - vR;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,2.0f,(vR-vGap));
	g_pDrawPrim->DrawPrim(&m_Poly,1);

	//bottom highlight
	y = cy + vGap;
	g_pDrawPrim->SetXYWH(&m_Poly,x,y,2.0f,(vR-vGap));
	g_pDrawPrim->DrawPrim(&m_Poly,1);


}


void CHUDCrosshair::UpdateLayout()
{
	int nCurrentLayout = GetConsoleInt("HUDLayout",0);

	LTIntPt pos = g_pLayoutMgr->GetActivationTextPos(nCurrentLayout);
	if (pos.x > 0)
		m_StrPos = pos;

	uint8 nTmp = g_pLayoutMgr->GetActivationTextSize(nCurrentLayout);
	if (nTmp > 0)
		m_nStrSz = nTmp;

	m_nStrJust = g_pLayoutMgr->GetActivationTextJustify(nCurrentLayout);

	uint32 color = g_pLayoutMgr->GetActivationTextColor(nCurrentLayout);
	if (color > 0)
		m_StrColor = color;

	color =	g_pLayoutMgr->GetActivationTextDisabledColor(nCurrentLayout);
	if (color > 0)
		m_StrDisColor = color;

	pos = g_pLayoutMgr->GetDebugTextPos(nCurrentLayout);
	if (pos.x > 0)
		m_DbgPos = pos;

	nTmp = g_pLayoutMgr->GetDebugTextSize(nCurrentLayout);
	if (nTmp > 0)
		m_nDbgSz = nTmp;

	uint16 nWid = g_pLayoutMgr->GetDebugTextWidth(nCurrentLayout);
	if (nWid > 0)
		m_nDbgWidth = nWid;

	m_nDbgJust = g_pLayoutMgr->GetDebugTextJustify(nCurrentLayout);

	color = g_pLayoutMgr->GetDebugTextColor(nCurrentLayout);
	if (color > 0)
		m_DbgColor = color;

	pos = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextPos(nCurrentLayout);
	if (pos.x > 0)
		m_InfoPos = pos;

	nTmp = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextSize(nCurrentLayout);
	if (nTmp > 0)
		m_nInfoSz = nTmp;

	nWid = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextWidth(nCurrentLayout);
	if (nWid > 0)
		m_nInfoWidth = nWid;

	m_nInfoJust = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextJustify(nCurrentLayout);

	color = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextColor(nCurrentLayout);
	if (color > 0)
		m_InfoColor = color;

	color = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetInfoTextBadColor(nCurrentLayout);
	if (color > 0)
		m_InfoBadColor = color;

	ApplyTextScale();

	m_pStr->SetPosition(m_x,m_y);

	// Retail CSHELL.DLL: justify 1 aligns right and 2 centres (LAYOUT.TXT uses 2).
	switch (m_nStrJust)
	{
	case 0:
		m_pStr->SetAlignmentH(CUI_HALIGN_LEFT);
		break;
	case 1:
		m_pStr->SetAlignmentH(CUI_HALIGN_RIGHT);
		break;
	case 2:
		m_pStr->SetAlignmentH(CUI_HALIGN_CENTER);
		break;
	}

	m_pDbgStr->SetPosition(m_dbgx,m_dbgy);

	switch (m_nDbgJust)
	{
	case 0:
		m_pDbgStr->SetAlignmentH(CUI_HALIGN_LEFT);
		break;
	case 1:
		m_pDbgStr->SetAlignmentH(CUI_HALIGN_RIGHT);
		break;
	case 2:
		m_pDbgStr->SetAlignmentH(CUI_HALIGN_CENTER);
		break;
	}

	m_pInfoStr->SetPosition(m_infox,m_infoy);

	switch (m_nInfoJust)
	{
	case 0:
		m_pInfoStr->SetAlignmentH(CUI_HALIGN_LEFT);
		break;
	case 1:
		m_pInfoStr->SetAlignmentH(CUI_HALIGN_RIGHT);
		break;
	case 2:
		m_pInfoStr->SetAlignmentH(CUI_HALIGN_CENTER);
		break;
	}
}

