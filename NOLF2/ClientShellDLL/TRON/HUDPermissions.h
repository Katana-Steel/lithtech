// HUD item that shows the permission sets of the player (retail CHUDPermissions).

#ifndef __HUD_PERMISSIONS_H
#define __HUD_PERMISSIONS_H

#include "HUDItem.h"

class CHUDPermissions : public CHUDItem
{
public:
	CHUDPermissions();

    LTBOOL      Init();
	void		Term();

    void        Render();
    void        Update();

    void        UpdateLayout();

private:
	enum { kNumPSets = 8 };

	float		m_fScale;
	uint8		m_nPermissions;
	// The sets that the player got last. They flash until m_nFlashCount is 0.
	uint8		m_nFlashing;
	uint8		m_nFlashCount;
	float		m_fFlashTime;

	LT_POLYFT4	m_Base;
	LT_POLYFT4	m_Have[kNumPSets];
	HTEXTURE	m_hBaseTex;
	HTEXTURE	m_hHaveTex[kNumPSets];
};

#endif
