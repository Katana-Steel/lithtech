// HUD item that shows the installed utility subroutines (retail CHUDSubChooser, CSHELL.DLL
// Init 1003b440, Render 1003ba20, layout 1003bb60, Update 1003bda0).

#ifndef __HUD_SUB_CHOOSER_H
#define __HUD_SUB_CHOOSER_H

#include "HUDItem.h"

struct TronSubroutine;

// A column at the right edge of the screen, under the working procedurals: the icon of each
// installed utility subroutine on a background, a red background if it is corrupt. The names
// show while the progress key is down.
class CHUDSubChooser : public CHUDItem
{
public:
	CHUDSubChooser();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();

	void		UpdateLayout();

private:
	enum { kMaxUtilities = 14 };

	struct Utility
	{
		const TronSubroutine *	pRecord;
		HTEXTURE		hIcon;
		CUIPolyString*	pName;
		bool			bInstalled;
		bool			bCorrupt;
		LT_POLYFT4		IconPoly;
		LT_POLYFT4		BackPoly;
		LT_POLYFT4		BadBackPoly;
	};

	void		Place();
	void		DestroyNames();

	Utility		m_Utilities[kMaxUtilities];
	int			m_nUtilities;
	int			m_nScreenWidth;
	int			m_nScreenHeight;

	HTEXTURE	m_hBack;
	HTEXTURE	m_hBadBack;
	uint8		m_nFontSize;
	int			m_nBoxWidth;
	int			m_nBoxHeight;
	int			m_nCursorHeight;
	int			m_nSpacing;
};

#endif
