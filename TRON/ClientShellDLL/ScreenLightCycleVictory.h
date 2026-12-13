// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleVictory.h
//
// PURPOSE : Screen after a won light cycle circuit
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_LIGHT_CYCLE_VICTORY_H__
#define __SCREEN_LIGHT_CYCLE_VICTORY_H__

#include "BaseScreen.h"

class CLTGUILargeText;

class CScreenLightCycleVictory : public CBaseScreen
{
public:
	CScreenLightCycleVictory();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);
	void	Escape();
	LTBOOL	HandleKeyDown(int key, int rep);
	LTBOOL	OnLButtonDown(int x, int y);
	LTBOOL	Render(HSURFACE hDestSurf);

private:
	CLTGUITextCtrl*	m_pText;
	CLTGUITextCtrl*	m_pHelp;
	float			m_fStartTime;
	float			m_fEndTime;
};

#endif
