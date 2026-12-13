// ----------------------------------------------------------------------- //
//
// MODULE  : HUDEnergyTransfer.h
//
// PURPOSE : HUDItem to display an energy transfer in progress
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_ENERGYTRANSFER_H
#define __HUD_ENERGYTRANSFER_H

#include "HUDItem.h"

// The retail meter to the right of the crosshair: a background and a foreground
// that fills as a fan from straight down to 24 degrees above the horizontal.
class CHUDEnergyTransfer : public CHUDItem
{
public:
	CHUDEnergyTransfer();

    LTBOOL      Init();
	void		Term();

    void        Render();
    void        Update();

    void        UpdateLayout();

private:
	enum { kMaxSlices = 3 };

	void		SetEdgeVertex(LT_VERTFT& vert, float fDegrees) const;

	HTEXTURE	m_hBack;
	HTEXTURE	m_hFront;
	LT_POLYFT4	m_Back;
	LT_POLYFT3	m_Slices[kMaxSlices];
	int			m_nSlices;

	float		m_fCenterX;
	float		m_fCenterY;
	float		m_fLayoutWidth;
	bool		m_bShow;
};

#endif
