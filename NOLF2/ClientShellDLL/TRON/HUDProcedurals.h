// HUD item that shows the working procedurals (retail CHUDProcedurals, CSHELL.DLL vtable 101e304c).

#ifndef __HUD_PROCEDURALS_H
#define __HUD_PROCEDURALS_H

#include "HUDItem.h"

// A column at the right edge of the screen: one icon and one progress bar for each
// procedural at work. The text of a procedural shows while the progress key is down.
class CHUDProcedurals : public CHUDItem
{
public:
	CHUDProcedurals();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();

	void		UpdateLayout();

	// Retail +0x40: the y of the place under the last working procedural, in screen pixels.
	int			GetNextY() const { return m_nNextY; }

private:
	enum { kMaxProcedurals = 3 };

	struct Slot
	{
		bool			bActive;
		bool			bLogged;	// a missing icon or text of this slot is in the console once
		HTEXTURE		hIcon;
		CUIPolyString*	pText;
		LT_POLYFT4		IconPoly;
		LT_POLYFT4		FramePoly;
		LT_POLYFT4		EmptyPoly;
		LT_POLYFT4		FullPoly;
	};

	Slot		m_Slots[kMaxProcedurals];
	int			m_nActive;
	float		m_fScale;

	HTEXTURE	m_hFrame;
	HTEXTURE	m_hEmptyBar;
	HTEXTURE	m_hFullBar;

	uint8		m_nFont;
	uint8		m_nFontSize;
	uint32		m_nColor;
	int			m_nSpacing;
	int			m_nTopBound;
	int			m_nNextY;
	int			m_nIconWidth;
	int			m_nIconHeight;
	int			m_nIconOffset;
	int			m_nBarXOffset;
	int			m_nBarYOffset;
	int			m_nBarWidth;
	int			m_nBarHeight;
	int			m_nTextXOffset;
	int			m_nTextYOffset;
};

#endif
