// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenLightCycle.h
//
// PURPOSE : Frame of the retail light cycle screens: title, player, tabs and Launch
//
// ----------------------------------------------------------------------- //

#ifndef __BASE_SCREEN_LIGHT_CYCLE_H__
#define __BASE_SCREEN_LIGHT_CYCLE_H__

#include "BaseScreen.h"
#include "RetailStrings.h"
#include <string>

class CLTGUIFrame;
class CLTGUIButton;

class CBaseScreenLightCycle : public CBaseScreen
{
public:
	// The retail tabs, in the order of CSHELL.DLL 0x100086c8.
	enum Tab
	{
		kTabCircuit,
		kTabPlayerConfig,
		kTabCustomMaps,
		kTabCustomGame,
		kNumTabs
	};

	CBaseScreenLightCycle(Tab eTab);
	virtual ~CBaseScreenLightCycle();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);
	void	Escape();
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);

	// Text of a retail CRES string without its color tags. With bHelp, the string is a retail help text.
	std::string	RetailText(int nId, bool bHelp = false);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

	// The tab screens start the game.
	virtual void	OnLaunch() = 0;
	void	EnableLaunch(bool bEnable);
	void	UpdateCycleName();

	CRetailHelp		m_RetailHelp;

private:
	Tab				m_eTab;
	CLTGUITextCtrl*	m_pPlayerName;
	CLTGUITextCtrl*	m_pCycleName;
	CLTGUITextCtrl*	m_pTabs[kNumTabs];
	CLTGUIFrame*	m_pTabFrame;
	CLTGUIFrame*	m_pBodyFrame;
	CLTGUIButton*	m_pLaunch;
};

#endif
