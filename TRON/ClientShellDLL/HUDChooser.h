// ----------------------------------------------------------------------- //
//
// MODULE  : HUDChooser.h
//
// PURPOSE : HUDItem to display weapon and ammo choices
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_CHOOSER_H
#define __HUD_CHOOSER_H

#include "HUDItem.h"

// Retail CSHELL.DLL CHUDWpnChooser (vtable 101e2c84): one row of boxes for each weapon class.
class CHUDWpnChooser : public CHUDItem
{
public:
	CHUDWpnChooser();
	~CHUDWpnChooser();

    LTBOOL      Init();

    void        Render();
    void        Update();

    void        UpdateLayout();

	enum Constants
	{
		kMaxClasses = 6,
		kMaxItemsPerClass = 16
	};

private:
	enum State
	{
		kIntro = 0,
		kShown,
		kOutro,
		kHidden,
	};

	void		UpdateState();
	void		GetWeaponStatus(uint8 nWeaponID, bool& bHave, bool& bCorrupt, bool& bHasEnergy) const;
	uint8		FindWeaponClass(uint8 nWeaponID) const;

	float		m_fTextSize;
	uint32		m_TextColor;
	LTIntPt		m_BoxSize;
	LTIntPt		m_Spacing;
	LTIntPt		m_IconOffset;
	LTIntPt		m_Margin;
	int			m_nTitleHeight;

	float		m_fScale;
	uint32		m_nScreenWidth;

	LTBOOL		m_bDraw;
	uint8		m_nClass;
	uint8		m_nSelected;
	uint8		m_nFlyingWeapon;

	State		m_eState;
	float		m_fStateTime;
	float		m_fLastTime;
	float		m_fFlyStartX;
	float		m_fFlyStartY;

	uint8		m_nCount[kMaxClasses];
	uint8		m_nWeaponID[kMaxClasses][kMaxItemsPerClass];
	HTEXTURE	m_hIcon[kMaxClasses][kMaxItemsPerClass];
	HTEXTURE	m_hIconUnselected[kMaxClasses][kMaxItemsPerClass];
	LT_POLYGT4	m_BoxPoly[kMaxClasses][kMaxItemsPerClass];
	LT_POLYGT4	m_IconPoly[kMaxClasses][kMaxItemsPerClass];
	LT_POLYGT4	m_TabPoly[kMaxClasses];

	HTEXTURE	m_hBoxTex;
	HTEXTURE	m_hBoxTexHi;
	HTEXTURE	m_hCorruptTex;
	HTEXTURE	m_hCorruptTexHi;
	HTEXTURE	m_hEmptyTex;
	HTEXTURE	m_hEmptyTexHi;
	HTEXTURE	m_hTabTex[kMaxClasses];
	HTEXTURE	m_hTabTexHi[kMaxClasses];

	CUIFormattedPolyString *m_pStr;
};


class CHUDAmmoChooser : public CHUDItem
{
public:
	CHUDAmmoChooser();
	~CHUDAmmoChooser();

    LTBOOL      Init();

    void        Render();
    void        Update();

    void        UpdateLayout();

	enum Constants 
	{ 
		kMaxAmmoTypes = 10,
	};
	

private:
	float		m_fIconHt;
	float		m_fTextHeight;
	uint32		m_TextColor;
	float		m_fTexScale;
	
	float		m_fScale;
	uint32		m_nScreenWidth;

	LTBOOL		m_bDraw;

	LT_POLYGT4	m_WeaponPoly;
	HTEXTURE	m_hWeaponIcon;

	LT_POLYGT4	m_AmmoPoly[kMaxAmmoTypes];
	HTEXTURE	m_hAmmoIcon[kMaxAmmoTypes];

	CUIFormattedPolyString *m_pWpnStr;
	CUIFormattedPolyString *m_pStr;
	
};

#endif