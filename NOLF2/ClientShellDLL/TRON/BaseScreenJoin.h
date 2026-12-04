// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenJoin.h
//
// PURPOSE : Frame of the retail join screens: tabs, Join button and the found servers
//
// ----------------------------------------------------------------------- //

#ifndef __BASE_SCREEN_JOIN_H__
#define __BASE_SCREEN_JOIN_H__

#include "BaseScreen.h"
#include <string>
#include <vector>

class CLTGUIFrame;
class CLTGUIButton;

struct JoinServer
{
	std::string	sName;
	std::string	sHost;
	uint32		nPort;
	uint32		nPlayers;
	uint32		nMaxPlayers;
	uint32		nPing;
	bool		bPassword;
	uint8		nGameType;

	std::string	GetAddress() const;
};

class CBaseScreenJoin : public CBaseScreen
{
public:
	enum Tab
	{
		kTabServerList,
		kTabServerInfo,
		kNumTabs
	};

	CBaseScreenJoin(Tab eTab);
	virtual ~CBaseScreenJoin();

	LTBOOL	Build();
	void	Escape();
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);

	// The message box callbacks call these.
	void	JoinAddress(const std::string& sAddress);

	// Multiplayer menu: Join Internet game or Join LAN game.
	static void	SetInternet(bool bInternet) { s_bInternet = bInternet; }

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

	std::string	RetailText(int nId, bool bHelpId = false);
	void	UseRetailHelp(uint32 nHelpId);
	CLTGUIButton*	CreateRefreshButton(uint32 nCommand, uint32 nHelpId, LTIntPt pos);
	void	UpdateJoinButton();

	// Fills s_Servers with the LAN servers that answer on nPort. Returns false if the query fails.
	static bool	QueryLANServers(uint16 nPort);
	static const JoinServer*	GetSelectedServer();

	static std::vector<JoinServer>	s_Servers;
	static int	s_nSelected;
	// The address of the selected server. A new query keeps the selection with it.
	static std::string	s_sSelectedAddress;
	static void	SelectServer(int nServer);
	static bool	s_bInternet;
	static uint16	s_nScanPort;

private:
	void	JoinSelected();

	Tab				m_eTab;
	CLTGUITextCtrl*	m_pTabs[kNumTabs];
	CLTGUIFrame*	m_pTabFrame;
	CLTGUIFrame*	m_pBodyFrame;
	CLTGUIButton*	m_pJoin;
	std::vector<uint32>	m_RetailHelp;
};

#endif
