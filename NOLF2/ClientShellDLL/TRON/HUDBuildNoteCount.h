// HUD item that shows the build notes of the level: the icon and "<got>/<all>".

#ifndef __HUD_BUILD_NOTE_COUNT_H
#define __HUD_BUILD_NOTE_COUNT_H

#include "HUDItem.h"

class CHUDBuildNoteCount : public CHUDItem
{
public:
	CHUDBuildNoteCount();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();

	void		UpdateLayout();
	const char*	GetText() const { return m_sText.c_str(); }

private:
	void		Place();

	HTEXTURE		m_hIcon;
	float			m_fIconW;
	float			m_fIconH;
	LTIntPt			m_AnchorPos;
	uint8			m_nTextSize;
	float			m_fSpacer;
	uint32			m_nColor;
	CUIPolyString*	m_pString;
	std::string		m_sText;
	LT_POLYFT4		m_IconPoly;
};

#endif
