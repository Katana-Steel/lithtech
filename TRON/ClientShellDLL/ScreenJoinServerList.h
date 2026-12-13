// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenJoinServerList.h
//
// PURPOSE : Server List tab of the retail join screens (Internet and LAN)
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_JOIN_SERVER_LIST_H__
#define __SCREEN_JOIN_SERVER_LIST_H__

#include "BaseScreenJoin.h"

class CScreenJoinServerList : public CBaseScreenJoin
{
public:
	enum Column
	{
		kColLock,
		kColDedicated,
		kColName,
		kColPing,
		kColPlayers,
		kColType,
		kColMap,
		kNumColumns
	};

	CScreenJoinServerList();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

	// The message box callbacks call these.
	void	OnEditAddress(const char* sAddress);
	void	OnEditPort(const char* sPort);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

private:
	void	FindServers();
	void	FillList();
	bool	PassesFilters(const JoinServer& server) const;
	void	SetStatus(int nStr);

	int				m_nColumnX[kNumColumns];
	int				m_nSortColumn;
	bool			m_bSortUp;
	uint8			m_nPingFilter;
	uint8			m_nPlayerFilter;
	uint8			m_nTypeFilter;
	std::string		m_sAddress;

	CLTGUIListCtrl*		m_pServerList;
	CLTGUITextCtrl*		m_pStatus;
	CLTGUIColumnCtrl*	m_pJoinIP;
	CLTGUIColumnCtrl*	m_pPort;
	// Index in s_Servers of each row of the list.
	std::vector<int>	m_RowServers;
};

#endif
