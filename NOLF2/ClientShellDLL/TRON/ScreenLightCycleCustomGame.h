// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCustomGame.h
//
// PURPOSE : Custom Settings tab of the light cycle screens: speed, trail, opponents and powerups
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_LIGHT_CYCLE_CUSTOM_GAME_H__
#define __SCREEN_LIGHT_CYCLE_CUSTOM_GAME_H__

#include "BaseScreenLightCycleCustom.h"
#include "LightCycleShared.h"

class CLTGUICycleCtrl;
class CLTGUIToggle;

class CScreenLightCycleCustomGame : public CBaseScreenLightCycleCustom
{
public:
	CScreenLightCycleCustomGame();

	LTBOOL	Build();

protected:
	void	LoadTab();
	void	SaveTab();

private:
	uint8	m_nGameSpeed;
	uint8	m_nTrailLength;
	uint8	m_nMaxOpponents;	// the cycle index: opponents - 1
	uint8	m_nOpponentSkill;	// the cycle index: skill - 1
	uint8	m_nOpponentType;
	LTBOOL	m_bPowerups[kLCPowerup_Random];
	CLTGUIToggle*	m_pPowerups[kLCPowerup_Random];
};

#endif
