// ----------------------------------------------------------------------- //
//
// MODULE  : HUDIONodeCam.h
//
// PURPOSE : HUDItem for the frame around the I/O node camera view
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_IONODECAM_H
#define __HUD_IONODECAM_H

#include "HUDItem.h"

// The retail [IONodeCam] layout: a quarter ring texture, mirrored to four quadrants around
// the center, that pulses in alpha. A static texture flickers over it at random intervals.
class CHUDIONodeCam : public CHUDItem
{
public:
	CHUDIONodeCam();

	LTBOOL		Init();

	void		Render();
	void		Update();
	void		UpdateLayout();
	bool		LayoutChanged() const
	{
		return g_pInterfaceResMgr->GetXRatio() != m_fLayoutXRatio || g_pInterfaceResMgr->GetYRatio() != m_fLayoutYRatio;
	}

private:
	enum { kNumQuads = 4 };

	void		StartFlicker();

	HTEXTURE	m_hRingTex;
	HTEXTURE	m_hStaticTex;
	LT_POLYFT4	m_Ring[kNumQuads];
	LT_POLYFT4	m_Static[kNumQuads];

	float		m_fRingMidAlpha;
	float		m_fRingAlphaRange;
	float		m_fRingFrequency;
	float		m_fRingRadius;
	float		m_fCenterX;
	float		m_fCenterY;

	float		m_fMinInterval;
	float		m_fMaxInterval;
	float		m_fStaticMinRadius;
	float		m_fStaticMaxRadius;
	float		m_fStaticMinAlpha;
	float		m_fStaticMaxAlpha;
	int			m_nMinFlickers;
	int			m_nMaxFlickers;
	float		m_fFlickerTime;

	float		m_fLayoutXRatio;
	float		m_fLayoutYRatio;
	bool		m_bWasOn;
	float		m_fLastTime;
	float		m_fNextBurst;
	float		m_fFlickerLeft;
	int			m_nFlickersLeft;
};

#endif
