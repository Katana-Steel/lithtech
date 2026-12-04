// ----------------------------------------------------------------------- //
//
// MODULE  : HUDProfiler.h
//
// PURPOSE : HUDItem for the text of the retail Profiler subroutine
//           (CSHELL.DLL CHUDProfiler, vtable 0x101e3080)
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_PROFILER_H
#define __HUD_PROFILER_H

#include "HUDItem.h"
#include "ClientUtilities.h"
#include <string>
#include <vector>

class CHUDProfiler : public CHUDItem
{
public:
	CHUDProfiler();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();
	void		UpdateLayout();

private:
	void		SetText( const char *pszText );
	void		DestroyLines();
	void		PlaceLines( float fOffsetX, float fOffsetY );

	struct Line
	{
		CUIPolyString*	pString;
		TextColorRuns	ColorRuns;
	};
	std::vector<Line>	m_Lines;
	std::string		m_strText;
	uint8			m_nCharHeight;
	LTIntPt			m_Pos;
	float			m_fJitter;
	float			m_fNextFlicker;
};

#endif
