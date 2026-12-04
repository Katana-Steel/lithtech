// ----------------------------------------------------------------------- //
//
// MODULE  : HUDIONodeCam.cpp
//
// PURPOSE : HUDItem for the frame around the I/O node camera view
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TronInterfaceMgr.h"
#include "Screen4x3.h"
#include "CommonUtilities.h"

namespace
{
	const char* const kTag = "IONodeCam";

	float LayoutFloat(const char* pszAttribute, float fDefault)
	{
		return g_pLayoutMgr->HasValue(kTag, pszAttribute) ? g_pLayoutMgr->GetFloat(kTag, pszAttribute) : fDefault;
	}

	int LayoutInt(const char* pszAttribute, int nDefault)
	{
		return g_pLayoutMgr->HasValue(kTag, pszAttribute) ? g_pLayoutMgr->GetInt(kTag, pszAttribute) : nDefault;
	}

	HTEXTURE LayoutTexture(const char* pszAttribute)
	{
		char szName[256] = "";
		g_pLayoutMgr->GetString(kTag, pszAttribute, szName, sizeof(szName));
		HTEXTURE hTex = szName[0] ? g_pInterfaceResMgr->GetTexture(szName) : LTNULL;
		if (!hTex)
			g_pLTClient->CPrint("CHUDIONodeCam: cannot load %s '%s'. That part of the I/O node frame does not show.", pszAttribute, szName);
		return hTex;
	}

	// Quadrant order: top right, top left, bottom left, bottom right.
	// The texture is the top right quadrant, with the center at its bottom left corner.
	const bool s_abMirrorU[4] = { false, true, true, false };
	const bool s_abMirrorV[4] = { false, false, true, true };

	void SetQuadUV(LT_POLYFT4& poly, int nQuad, HTEXTURE hTex)
	{
		// Half a texel inside each border, as retail.
		float fU = 0.0f, fV = 0.0f;
		uint32 nWidth = 0, nHeight = 0;
		if (hTex && g_pTexInterface->GetTextureDims(hTex, nWidth, nHeight) == LT_OK && nWidth && nHeight)
		{
			fU = 0.5f / (float)nWidth;
			fV = 0.5f / (float)nHeight;
		}
		float fW = 1.0f - 2.0f * fU;
		float fH = 1.0f - 2.0f * fV;
		g_pDrawPrim->SetUVWH(&poly,
			s_abMirrorU[nQuad] ? 1.0f - fU : fU,
			s_abMirrorV[nQuad] ? 1.0f - fV : fV,
			s_abMirrorU[nQuad] ? -fW : fW,
			s_abMirrorV[nQuad] ? -fH : fH);
	}

	void SetQuadsXY(LT_POLYFT4* pQuads, float fCenterX, float fCenterY, float fRadius)
	{
		g_pDrawPrim->SetXYWH(&pQuads[0], fCenterX, fCenterY - fRadius, fRadius, fRadius);
		g_pDrawPrim->SetXYWH(&pQuads[1], fCenterX - fRadius, fCenterY - fRadius, fRadius, fRadius);
		g_pDrawPrim->SetXYWH(&pQuads[2], fCenterX - fRadius, fCenterY, fRadius, fRadius);
		g_pDrawPrim->SetXYWH(&pQuads[3], fCenterX, fCenterY, fRadius, fRadius);
	}

	void SetQuadsAlpha(LT_POLYFT4* pQuads, float fAlpha)
	{
		uint8 nAlpha = (uint8)(LTCLAMP(fAlpha, 0.0f, 1.0f) * 255.0f);
		for (int i = 0; i < 4; ++i)
			g_pDrawPrim->SetRGBA(&pQuads[i], SET_ARGB(nAlpha, 0xFF, 0xFF, 0xFF));
	}
}

CHUDIONodeCam::CHUDIONodeCam()
{
	m_UpdateFlags = kHUDFrame;
	// The view shows during a cinematic camera, so the frame must draw at every HUD level.
	m_eLevel = kHUDRenderNone;
	m_hRingTex = LTNULL;
	m_hStaticTex = LTNULL;
	m_fRingMidAlpha = 0.0f;
	m_fRingAlphaRange = 0.0f;
	m_fRingFrequency = 0.0f;
	m_fRingRadius = 0.0f;
	m_fCenterX = 0.0f;
	m_fCenterY = 0.0f;
	m_fMinInterval = 0.0f;
	m_fMaxInterval = 0.0f;
	m_fStaticMinRadius = 0.0f;
	m_fStaticMaxRadius = 0.0f;
	m_fStaticMinAlpha = 0.0f;
	m_fStaticMaxAlpha = 0.0f;
	m_nMinFlickers = 0;
	m_nMaxFlickers = 0;
	m_fFlickerTime = 0.0f;
	m_fLayoutXRatio = 0.0f;
	m_fLayoutYRatio = 0.0f;
	m_bWasOn = false;
	m_fLastTime = 0.0f;
	m_fNextBurst = 0.0f;
	m_fFlickerLeft = 0.0f;
	m_nFlickersLeft = 0;
}

LTBOOL CHUDIONodeCam::Init()
{
	for (int i = 0; i < kNumQuads; ++i)
	{
		for (int v = 0; v < 4; ++v)
		{
			m_Ring[i].verts[v].z = SCREEN_NEAR_Z;
			m_Static[i].verts[v].z = SCREEN_NEAR_Z;
		}
	}
	UpdateLayout();
	return LTTRUE;
}

void CHUDIONodeCam::UpdateLayout()
{
	float fScale = Get4x3Scale();
	m_fLayoutXRatio = g_pInterfaceResMgr->GetXRatio();
	m_fLayoutYRatio = g_pInterfaceResMgr->GetYRatio();

	if (!m_hRingTex)
		m_hRingTex = LayoutTexture("Piece1Tex");
	if (!m_hStaticTex)
		m_hStaticTex = LayoutTexture("Piece2Tex");

	// The defaults are the retail ones. The retail layout writes "Piece2MaxFlicker",
	// so retail reads the default for Piece2MaxFlickers. This port does the same.
	float fMinAlpha = LayoutFloat("Piece1MinAlpha", 0.3f);
	float fMaxAlpha = LayoutFloat("Piece1MaxAlpha", 0.9f);
	m_fRingMidAlpha = (fMinAlpha + fMaxAlpha) * 0.5f;
	m_fRingAlphaRange = fMaxAlpha - m_fRingMidAlpha;
	float fPeriod = LayoutFloat("Piece1Period", 3.0f);
	m_fRingFrequency = fPeriod > 0.0f ? MATH_CIRCLE / fPeriod : 0.0f;
	m_fRingRadius = LayoutFloat("Piece1Radius", 256.0f) * fScale;

	LTIntPt ptCenter = g_pLayoutMgr->GetPoint(kTag, "Center");
	m_fCenterX = To4x3ScreenX((float)ptCenter.x);
	m_fCenterY = To4x3ScreenY((float)ptCenter.y);

	m_fMinInterval = LayoutFloat("Piece2MinInterval", 3.0f);
	m_fMaxInterval = LayoutFloat("Piece2MaxInterval", 3.0f);
	m_fStaticMinRadius = LayoutFloat("Piece2MinRadius", 80.0f) * fScale;
	m_fStaticMaxRadius = LayoutFloat("Piece2MaxRadius", 240.0f) * fScale;
	m_fStaticMinAlpha = LayoutFloat("Piece2MinAlpha", 0.2f);
	m_fStaticMaxAlpha = LayoutFloat("Piece2MaxAlpha", 0.6f);
	m_nMinFlickers = LayoutInt("Piece2MinFlickers", 2);
	m_nMaxFlickers = LayoutInt("Piece2MaxFlickers", 8);
	m_fFlickerTime = LayoutFloat("Piece2FlickerTime", 0.1f);

	SetQuadsXY(m_Ring, m_fCenterX, m_fCenterY, m_fRingRadius);
	for (int i = 0; i < kNumQuads; ++i)
	{
		SetQuadUV(m_Ring[i], i, m_hRingTex);
		SetQuadUV(m_Static[i], i, m_hStaticTex);
	}
}

void CHUDIONodeCam::Update()
{
	if (LayoutChanged())
		UpdateLayout();
}

void CHUDIONodeCam::StartFlicker()
{
	float fRadius = GetRandom(m_fStaticMinRadius, m_fStaticMaxRadius);
	SetQuadsAlpha(m_Static, GetRandom(m_fStaticMinAlpha, m_fStaticMaxAlpha));
	SetQuadsXY(m_Static, m_fCenterX, m_fCenterY, fRadius);
}

void CHUDIONodeCam::Render()
{
	CTronInterfaceMgr* pInterfaceMgr = static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr);
	if (!pInterfaceMgr->GetIOCamera()->IsOn())
	{
		m_bWasOn = false;
		return;
	}

	if (LayoutChanged())
		UpdateLayout();

	float fTime = g_pLTClient->GetTime();
	if (!m_bWasOn)
	{
		m_bWasOn = true;
		m_fLastTime = fTime;
		m_fNextBurst = GetRandom(m_fMinInterval, m_fMaxInterval);
		m_fFlickerLeft = 0.0f;
	}
	float fDelta = fTime - m_fLastTime;
	m_fLastTime = fTime;

	SetQuadsAlpha(m_Ring, (float)sin(fTime * m_fRingFrequency) * m_fRingAlphaRange + m_fRingMidAlpha);

	if (m_fNextBurst > 0.0f)
	{
		m_fNextBurst -= fDelta;
		if (m_fNextBurst <= 0.0f)
		{
			m_nFlickersLeft = GetRandom(m_nMinFlickers, m_nMaxFlickers);
			m_fFlickerLeft = m_fFlickerTime;
			StartFlicker();
		}
	}
	else if (m_fFlickerLeft > 0.0f)
	{
		m_fFlickerLeft -= fDelta;
		if (m_fFlickerLeft <= 0.0f)
		{
			if (--m_nFlickersLeft > 0)
			{
				StartFlicker();
				m_fFlickerLeft = m_fFlickerTime;
			}
			else
				m_fNextBurst = GetRandom(m_fMinInterval, m_fMaxInterval);
		}
	}

	SetRenderState();
	if (m_hRingTex)
	{
		g_pDrawPrim->SetTexture(m_hRingTex);
		g_pDrawPrim->DrawPrim(m_Ring, kNumQuads);
	}
	if (m_fFlickerLeft > 0.0f && m_hStaticTex)
	{
		g_pDrawPrim->SetTexture(m_hStaticTex);
		g_pDrawPrim->DrawPrim(m_Static, kNumQuads);
	}
}
