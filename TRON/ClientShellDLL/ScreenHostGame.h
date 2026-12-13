// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostGame.h
//
// PURPOSE : Game tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_HOST_GAME_H__
#define __SCREEN_HOST_GAME_H__

#include "BaseScreenHost.h"

class CScreenHostGame : public CBaseScreenHost
{
public:
	enum
	{
		kGroupDiscArena,
		kGroupDiscTournament,
		kNumGroups,
		kMaxOptions = 13
	};

	CScreenHostGame();

	LTBOOL	Build();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	LoadTab();
	void	SaveTab();

private:
	void	ShowGroup();

	CLTGUICycleCtrl*	m_pGameType;
	uint8				m_nGameType;
	CLTGUICtrl*			m_pControls[kNumGroups][kMaxOptions];
	int					m_nValues[kNumGroups][kMaxOptions];
	LTBOOL				m_bValues[kNumGroups][kMaxOptions];
};

#endif
