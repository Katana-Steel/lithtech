// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenServerInfo.h
//
// PURPOSE : Server Info tab of the retail join screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_SERVER_INFO_H__
#define __SCREEN_SERVER_INFO_H__

#include "BaseScreenJoin.h"

class CScreenServerInfo : public CBaseScreenJoin
{
public:
	CScreenServerInfo();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

private:
	enum Row
	{
		kRowName,
		kRowAddress,
		kRowPlayers,
		kRowMap,
		kRowGameType,
		kNumRows
	};

	void	ShowServer();

	CLTGUITextCtrl*		m_pNoServer;
	CLTGUIColumnCtrl*	m_pPlayersHeader;
	CLTGUIListCtrl*		m_pPlayers;
	CLTGUIColumnCtrl*	m_pRows[kNumRows];
};

#endif
