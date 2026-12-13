// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenPlayer.h
//
// PURPOSE : Interface screen for player setup
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef _SCREEN_PLAYER_H_
#define _SCREEN_PLAYER_H_

#include "BaseScreen.h"
#include <string>

class CScreenPlayer : public CBaseScreen
{
public:
	CScreenPlayer();
	virtual ~CScreenPlayer();

	// Build the screen
    LTBOOL   Build();

    void    OnFocus(LTBOOL bFocus);

	LTBOOL	OnUp();
	LTBOOL	OnDown();
	LTBOOL	OnLeft();
	LTBOOL	OnRight();
	LTBOOL	OnLButtonUp(int x, int y);
	LTBOOL	OnRButtonUp(int x, int y);
	LTBOOL	OnMouseMove(int x, int y);

	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);

protected:
    uint32  OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

	CLTGUIButton*	AddArrow(uint32 nCommand, bool bLeft, const char* szPosAttribute);
	void	HandleCallback(uintptr_t dwParam1, uint32 dwParam2);
	void	StepBandwidth(int nStep);
	void	UpdateBandwidth();
	void	StepModel(int nStep);
	void	StepColor(int nStep);
	void	UpdateGameType();
	void	UpdateChar();

	uint8				m_nGameType;
	CLTGUICycleCtrl*	m_pGameType;

	CLTGUIColumnCtrl*	m_pName;
	std::string			m_sPlayerName;

	uint8				m_nBandwidth;
	CLTGUICycleCtrl*	m_pBandwidthCycle;
	CLTGUIColumnCtrl*	m_pBandwidth;
	std::string			m_sBandwidth;

	CLTGUITextCtrl*		m_pModel;
	CLTGUITextCtrl*		m_pColor;
	CLTGUIButton*		m_pModelLeft;
	CLTGUIButton*		m_pModelRight;
	CLTGUIButton*		m_pColorLeft;
	CLTGUIButton*		m_pColorRight;
	int					m_nModel;
	int					m_nColor;

	int					m_nOldDynamicLight;
};

#endif // _SCREEN_PLAYER_H_
