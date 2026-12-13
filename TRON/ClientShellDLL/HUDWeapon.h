// HUD item that shows the current weapon at the top right (retail CHUDWeapon).

#ifndef __HUD_WEAPON_H
#define __HUD_WEAPON_H

#include "HUDItem.h"

class CHUDWeapon : public CHUDItem
{
public:
	CHUDWeapon();

    LTBOOL      Init();
	void		Term();

    void        Render();
    void        Update();

    void        UpdateLayout();

	// Top left corner of the weapon icon. The weapon chooser starts its intro there.
	bool		GetIconPos(float& x, float& y) const;

private:
	enum State
	{
		kFadingIn = 0,
		kShown,
		kFadingOut,
		kHidden,
	};

	void		UpdateState();
	bool		IsWeaponCorrupt() const;
	int			GetShotCount() const;
	void		RenderShotCount();

	float		m_fScale;
	uint8		m_nWeaponID;

	State		m_eState;
	float		m_fStateTime;
	float		m_fAnimTime;

	LT_POLYFT4	m_BasePrim;
	LT_POLYFT4	m_WeaponPrim;

	HTEXTURE	m_hBaseTex;
	HTEXTURE	m_hCorruptTex;
	HTEXTURE	m_hWeaponTex;

	CUIPolyString*	m_pCountStr;
	int			m_nShotCount;
	LTIntPt		m_CountOffset;
};

extern CHUDWeapon* g_pHUDWeapon;

#endif
