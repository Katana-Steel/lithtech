// ----------------------------------------------------------------------- //
//
// MODULE  : HUDCamFX.cpp
//
// PURPOSE : HUDItem for the retail security camera overlay of the CAMFX
//           player command (CSHELL.DLL 0x1003a7f0, render 0x1003a8e0,
//           layout 0x1003abe0)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDCamFX.h"
#include "TronHUDMgr.h"
#include "TronPlayerMgr.h"
#include "InterfaceResMgr.h"
#include "ClientSoundMgr.h"
#include "CommonUtilities.h"
#include "GameClientShell.h"

namespace
{
	const char* const kOverlayTexture = "Interface\\hud\\SecurityCam_overlay.dtx";
	const char* const kHumSound = "snd\\amb\\tvmontAmb.wav";

	// Retail values, in the 640 x 480 interface space.
	const float kBandHeight = 100.0f;
	const float kBandSpeed = 30.0f;
	const float kMinFlickerTime = 0.01f;
	const float kMaxFlickerTime = 0.1f;
	const float kMinOverlayAlpha = 0.2f;
	const float kMaxOverlayAlpha = 0.5f;
	const uint32 kTintColor = 0x608080D0;
	const uint32 kBandColor = 0x30000000;
}

CHUDCamFX::CHUDCamFX()
{
	m_UpdateFlags = kHUDFrame;
	m_eLevel = kHUDRenderNone;
	m_hOverlayTex = LTNULL;
	m_hSound = LTNULL;
	m_fLayoutXRatio = 0.0f;
	m_fScreenWidth = 0.0f;
	m_fScreenHeight = 0.0f;
	m_fBandHeight = 0.0f;
	m_fBandSpeed = 0.0f;
	m_fBandTop = 0.0f;
	m_fBandBottom = 0.0f;
	m_fFlickerLeft = 0.0f;
	m_bWasOn = false;
}

LTBOOL CHUDCamFX::Init()
{
	m_hOverlayTex = g_pInterfaceResMgr->GetTexture(kOverlayTexture);
	if (!m_hOverlayTex)
		g_pLTClient->CPrint("CHUDCamFX: cannot load %s. The camera overlay shows without its texture.", kOverlayTexture);

	g_pDrawPrim->SetUVWH(&m_Overlay, 0.0f, 0.0f, 1.0f, 1.0f);
	g_pDrawPrim->SetRGBA(&m_Overlay, 0xFFFFFFFF);
	for (int v = 0; v < 4; ++v)
	{
		m_Overlay.verts[v].z = SCREEN_NEAR_Z;
		m_Tint.verts[v].z = SCREEN_NEAR_Z;
		m_Bands[0].verts[v].z = SCREEN_NEAR_Z;
		m_Bands[1].verts[v].z = SCREEN_NEAR_Z;
	}
	g_pDrawPrim->SetRGBA(&m_Tint, kTintColor);
	g_pDrawPrim->SetRGBA(&m_Bands[0], kBandColor);
	g_pDrawPrim->SetRGBA(&m_Bands[1], kBandColor);

	UpdateLayout();
	return LTTRUE;
}

void CHUDCamFX::Term()
{
	StopSound();
}

void CHUDCamFX::StopSound()
{
	if (m_hSound)
	{
		g_pLTClient->SoundMgr()->KillSound(m_hSound);
		m_hSound = LTNULL;
	}
}

void CHUDCamFX::UpdateLayout()
{
	float fXRatio = g_pInterfaceResMgr->GetXRatio();
	float fYRatio = g_pInterfaceResMgr->GetYRatio();
	m_fLayoutXRatio = fXRatio;

	m_fScreenWidth = 640.0f * fXRatio;
	m_fScreenHeight = 480.0f * fYRatio;
	m_fBandHeight = kBandHeight * fYRatio;
	m_fBandSpeed = kBandSpeed * fYRatio;

	g_pDrawPrim->SetXYWH(&m_Overlay, 0.0f, 0.0f, m_fScreenWidth, m_fScreenHeight);
	g_pDrawPrim->SetXYWH(&m_Tint, 0.0f, 0.0f, m_fScreenWidth, m_fScreenHeight);

	m_fBandTop = GetRandom(0.0f, m_fScreenHeight);
	m_fBandBottom = m_fBandTop + m_fBandHeight;
	if (m_fBandBottom > m_fScreenHeight)
		m_fBandBottom -= m_fScreenHeight;
}

void CHUDCamFX::Update()
{
	if (g_pInterfaceResMgr->GetXRatio() != m_fLayoutXRatio)
		UpdateLayout();
}

void CHUDCamFX::StartFlicker()
{
	m_fFlickerLeft = GetRandom(kMinFlickerTime, kMaxFlickerTime);
	uint8 nAlpha = (uint8)(GetRandom(kMinOverlayAlpha, kMaxOverlayAlpha) * 255.0f);
	g_pDrawPrim->SetALPHA(&m_Overlay, nAlpha);
}

void CHUDCamFX::Render()
{
	if (!g_pTronPlayerMgr || !g_pTronPlayerMgr->IsCamFXOn())
	{
		StopSound();
		m_bWasOn = false;
		return;
	}

	if (g_pInterfaceResMgr->GetXRatio() != m_fLayoutXRatio)
		UpdateLayout();

	if (!m_hSound)
	{
		m_hSound = g_pClientSoundMgr->PlaySoundLocal(kHumSound, SOUNDPRIORITY_PLAYER_HIGH,
			PLAYSOUND_LOOP | PLAYSOUND_GETHANDLE | PLAYSOUND_CLIENT, 100, 1.0f);
		if (!m_hSound)
			g_pLTClient->CPrint("CHUDCamFX: cannot play %s.", kHumSound);
	}

	float fFrameTime = g_pGameClientShell->GetFrameTime();
	m_fFlickerLeft -= fFrameTime;
	if (m_fFlickerLeft < 0.0f || !m_bWasOn)
		StartFlicker();
	m_bWasOn = true;

	float fMove = fFrameTime * m_fBandSpeed;
	m_fBandTop += fMove;
	if (m_fBandTop > m_fScreenHeight)
		m_fBandTop -= m_fScreenHeight;
	m_fBandBottom += fMove;
	if (m_fBandBottom > m_fScreenHeight)
		m_fBandBottom -= m_fScreenHeight;

	int nBands = 1;
	if (m_fBandTop > m_fBandBottom)
	{
		g_pDrawPrim->SetXYWH(&m_Bands[0], 0.0f, 0.0f, m_fScreenWidth, m_fBandBottom);
		g_pDrawPrim->SetXYWH(&m_Bands[1], 0.0f, m_fBandTop, m_fScreenWidth, m_fScreenHeight - m_fBandTop);
		nBands = 2;
	}
	else
		g_pDrawPrim->SetXYWH(&m_Bands[0], 0.0f, m_fBandTop, m_fScreenWidth, m_fBandBottom - m_fBandTop);

	SetRenderState();
	g_pDrawPrim->SetTexture(LTNULL);
	g_pDrawPrim->DrawPrim(&m_Tint, 1);
	g_pDrawPrim->DrawPrim(m_Bands, nBands);
	if (m_hOverlayTex)
	{
		g_pDrawPrim->SetTexture(m_hOverlayTex);
		g_pDrawPrim->DrawPrim(&m_Overlay, 1);
	}
}
