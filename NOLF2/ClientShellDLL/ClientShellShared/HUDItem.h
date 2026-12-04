// ----------------------------------------------------------------------- //
//
// MODULE  : HUDItem.h
//
// PURPOSE : Definition of CHUDItem base class
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_ITEM_H
#define __HUD_ITEM_H

#include "ltbasedefs.h"


enum eHUDRenderLevel
{
	kHUDRenderNone = 0,		// always render
	kHUDRenderText,			// render when text is allowed (i.e. cinematics, etc.)
	kHUDRenderDead,			// render when text is allowed (i.e. cinematics, etc.)
	kHUDRenderFull			// render only when full HUD is rendered
};


//******************************************************************************************
//** Base HUD item
//******************************************************************************************
class CHUDItem
{
public:
	CHUDItem() {m_UpdateFlags = 0; m_eLevel = kHUDRenderFull;
#ifdef _TRONBUILD
		m_bVisible = true;
#endif
	}
	virtual ~CHUDItem() {Term();}
	

    virtual LTBOOL      Init() {return LTTRUE;}
	virtual void		Term() {}

    virtual void        Render() = 0;
    virtual void        Update() = 0;

    virtual void        UpdateLayout() {}

	virtual uint32		GetUpdateFlags() { return m_UpdateFlags; }

	virtual	eHUDRenderLevel	GetRenderLevel() { return m_eLevel; }

	virtual void		SetRenderState();

#ifdef _TRONBUILD
	// Retail CHUDItem +0xc (vtable +0x2c). The light cycle HUD switch (100a7db0) hides items.
	void				Show(bool bShow) { m_bVisible = bShow; }
	bool				IsVisible() const { return m_bVisible; }
#endif

protected:
	uint32				m_UpdateFlags;
	eHUDRenderLevel		m_eLevel;
#ifdef _TRONBUILD
	bool				m_bVisible;
#endif

};


#endif