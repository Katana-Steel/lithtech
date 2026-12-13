// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCyclePlayerConfig.h
//
// PURPOSE : Light Cycles tab of the light cycle screens: the cycle of the player
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_LIGHT_CYCLE_PLAYER_CONFIG_H__
#define __SCREEN_LIGHT_CYCLE_PLAYER_CONFIG_H__

#include "BaseScreenLightCycle.h"

class CLTGUICycleCtrl;
class CLTGUIFrame;

class CScreenLightCyclePlayerConfig : public CBaseScreenLightCycle
{
public:
	CScreenLightCyclePlayerConfig();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	// Launch starts the selected circuit, as on the Circuit Play tab.
	void	OnLaunch();

private:
	enum { kNumStats = 6 };

	void	ApplySelection();
	void	UpdateStats();

	CLTGUICycleCtrl*	m_pType;
	CLTGUICycleCtrl*	m_pShade;
	uint8				m_nType;
	uint8				m_nShade;
	CLTGUITextCtrl*		m_pStats[kNumStats];
	CLTGUIFrame*		m_pIcon;
};

#endif
