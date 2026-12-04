// ----------------------------------------------------------------------- //
//
// MODULE  : HUDEnergyTransfer.cpp
//
// PURPOSE : HUDItem to display an energy transfer in progress
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TronInterfaceMgr.h"
#include "TronPlayerMgr.h"

namespace
{
	const float kDegToRad = MATH_PI / 180.0f;
	// Retail size in pixels: the meter does not scale with the screen.
	const float kMeterWidth = 64.0f;
	const float kStartDegrees = -90.0f;
	const float kSweepDegrees = 114.0f;
	const char* const kBackTexture = "interface\\hud\\transfer_meter_bg.dtx";
	const char* const kFrontTexture = "interface\\hud\\transfer_meter_fg.dtx";

	void InitSlice(LT_POLYFT3& poly)
	{
		for (int i = 0; i < 3; ++i)
			poly.verts[i].z = SCREEN_NEAR_Z;
		poly.rgba.r = poly.rgba.g = poly.rgba.b = poly.rgba.a = 0xFF;
	}
}

CHUDEnergyTransfer::CHUDEnergyTransfer()
{
	m_UpdateFlags = kHUDEnergyTrans;
	m_hBack = LTNULL;
	m_hFront = LTNULL;
	m_nSlices = 0;
	m_fCenterX = 0.0f;
	m_fCenterY = 0.0f;
	m_fLayoutWidth = 0.0f;
	m_bShow = false;
}

LTBOOL CHUDEnergyTransfer::Init()
{
	m_hBack = g_pInterfaceResMgr->GetTexture(kBackTexture);
	m_hFront = g_pInterfaceResMgr->GetTexture(kFrontTexture);
	if (!m_hBack || !m_hFront)
		g_pLTClient->CPrint("CHUDEnergyTransfer: cannot load %s or %s, the meter does not show.", kBackTexture, kFrontTexture);

	for (int i = 0; i < kMaxSlices; ++i)
		InitSlice(m_Slices[i]);
	g_pDrawPrim->SetRGBA(&m_Back, 0xFFFFFFFF);

	UpdateLayout();
	return LTTRUE;
}

void CHUDEnergyTransfer::Term()
{
}

// The edge point of the fan at an angle, on the border of the 64 pixel square right of the center.
void CHUDEnergyTransfer::SetEdgeVertex(LT_VERTFT& vert, float fDegrees) const
{
	float dx = ltcosf(fDegrees * kDegToRad);
	float dy = ltsinf(fDegrees * kDegToRad);
	float fMax = LTMAX((float)fabs(dx), (float)fabs(dy));
	dx /= fMax;
	dy /= fMax;
	vert.x = m_fCenterX + kMeterWidth * dx;
	vert.y = m_fCenterY - kMeterWidth * dy;
	vert.u = 1.0f / kMeterWidth + dx;
	vert.v = 0.5f - 0.5f * dy;
}

void CHUDEnergyTransfer::Render()
{
	m_bShow = g_pTronPlayerMgr->IsTransferringEnergy();
	if (!m_bShow || !m_hBack || !m_hFront)
		return;

	SetRenderState();
	g_pDrawPrim->SetTexture(m_hBack);
	g_pDrawPrim->DrawPrim(&m_Back);
	if (m_nSlices)
	{
		g_pDrawPrim->SetTexture(m_hFront);
		g_pDrawPrim->DrawPrim(m_Slices, m_nSlices);
	}
}

void CHUDEnergyTransfer::Update()
{
	if ((float)g_pInterfaceResMgr->GetScreenWidth() != m_fLayoutWidth)
		UpdateLayout();

	float fDone = g_pTronPlayerMgr->GetPercentEnergyTransferred();
	fDone = LTCLAMP(fDone, 0.0f, 1.0f);
	float fEnd = kStartDegrees + kSweepDegrees * fDone;

	// The fan is cut at -45 and 0 degrees, so each slice has its edge on one side of the square.
	static const float s_aCuts[kMaxSlices] = { -45.0f, 0.0f, 90.0f };
	m_nSlices = 0;
	float fFrom = kStartDegrees;
	for (int i = 0; i < kMaxSlices && fFrom < fEnd; ++i)
	{
		float fTo = LTMIN(s_aCuts[i], fEnd);
		LT_POLYFT3& poly = m_Slices[m_nSlices++];
		poly.verts[0].x = m_fCenterX;
		poly.verts[0].y = m_fCenterY;
		poly.verts[0].u = 1.0f / kMeterWidth;
		poly.verts[0].v = 0.5f;
		SetEdgeVertex(poly.verts[1], fFrom);
		SetEdgeVertex(poly.verts[2], fTo);
		fFrom = fTo;
	}
}

void CHUDEnergyTransfer::UpdateLayout()
{
	m_fLayoutWidth = (float)g_pInterfaceResMgr->GetScreenWidth();
	m_fCenterX = m_fLayoutWidth * 0.5f;
	m_fCenterY = (float)g_pInterfaceResMgr->GetScreenHeight() * 0.5f;

	g_pDrawPrim->SetXYWH(&m_Back, m_fCenterX, m_fCenterY - kMeterWidth, kMeterWidth, 2.0f * kMeterWidth);

	// Half a texel inside each border, as retail.
	uint32 nWidth = 0, nHeight = 0;
	float fU = 0.0f, fV = 0.0f;
	if (m_hBack && g_pTexInterface->GetTextureDims(m_hBack, nWidth, nHeight) == LT_OK && nWidth && nHeight)
	{
		fU = 0.5f / (float)nWidth;
		fV = 0.5f / (float)nHeight;
	}
	g_pDrawPrim->SetUVWH(&m_Back, fU, fV, 1.0f - 2.0f * fU, 1.0f - 2.0f * fV);
}
