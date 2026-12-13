// ----------------------------------------------------------------------- //
//
// MODULE  : HUDCamFX.h
//
// PURPOSE : HUDItem for the retail security camera overlay of the CAMFX
//           player command
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_CAMFX_H
#define __HUD_CAMFX_H

#include "HUDItem.h"

// While CAMFX is on: a blue tint over the screen, a dark band that scrolls down,
// the SecurityCam_overlay texture with a random alpha flicker, and a looped hum.
class CHUDCamFX : public CHUDItem
{
public:
	CHUDCamFX();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();
	void		UpdateLayout();

private:
	void		StartFlicker();
	void		StopSound();

	HTEXTURE	m_hOverlayTex;
	LT_POLYFT4	m_Overlay;
	LT_POLYF4	m_Tint;
	LT_POLYF4	m_Bands[2];
	HLTSOUND	m_hSound;

	float		m_fLayoutXRatio;
	float		m_fScreenWidth;
	float		m_fScreenHeight;
	float		m_fBandHeight;
	float		m_fBandSpeed;
	float		m_fBandTop;
	float		m_fBandBottom;
	float		m_fFlickerLeft;
	bool		m_bWasOn;
};

#endif
