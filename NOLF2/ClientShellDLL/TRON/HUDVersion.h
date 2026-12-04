// ----------------------------------------------------------------------- //
//
// MODULE  : HUDHiding.h
//
// PURPOSE : HUDItem to display Jet's version number
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_VERSION_H
#define __HUD_VERSION_H

#include "HUDItem.h"

//******************************************************************************************
//** HUD program version display
//******************************************************************************************
// Retail CSHELL.DLL vtable 101e3208. The layout is [VersionNumber]. A new major version
// (hundreds) or minor version flashes the text with the upgrade color.
class CHUDVersion : public CHUDItem
{
public:
	CHUDVersion();

    LTBOOL      Init();
	void		Term();

    void        Render();
    void        Update();

    void        UpdateLayout();

private:
	struct Flash
	{
		int			nLoops;
		float		fLoopLength;
		LTVector	vColor;
	};

	void		StartFlash(const Flash & flash);
	uint32		GetColor();

	LTIntPt		m_BasePos;
	uint32		m_nFont;
	uint32		m_nFontSize;
	LTVector	m_vBaseColor;
	Flash		m_Major;
	Flash		m_Minor;
	CUIPolyString * m_pString;
	uint16		m_iVersion;

	int			m_nFlashLoops;		// loops left of the running flash
	float		m_fFlashLoopLength;
	float		m_fFlashTimeLeft;	// time left in the current loop
	float		m_fLastTime;
	LTVector	m_vFlashColor;
};

#endif
