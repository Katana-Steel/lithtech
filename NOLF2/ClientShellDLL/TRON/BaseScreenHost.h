// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenHost.h
//
// PURPOSE : Frame of the retail host screens: server configurations, tabs and Launch
//
// ----------------------------------------------------------------------- //

#ifndef __BASE_SCREEN_HOST_H__
#define __BASE_SCREEN_HOST_H__

#include "BaseScreen.h"
#include <string>
#include <vector>

class CLTGUIFrame;
class CLTGUIButton;
class CLTGUIListCtrl;

class CBaseScreenHost : public CBaseScreen
{
public:
	enum Tab
	{
		kTabConnection,
		kTabGame,
		kTabMaps,
		kNumTabs
	};

	CBaseScreenHost(Tab eTab);
	virtual ~CBaseScreenHost();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);
	void	Escape();
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);

	// The message box callbacks call these.
	void	OnConfigName(const char* sName);
	void	OnDeleteConfig();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);

	// The tab screens copy the configuration to their controls, and back.
	virtual void	LoadTab() = 0;
	virtual void	SaveTab() = 0;

	// Puts the next control of the tab at the CommandPos of the tab layout.
	LTIntPt	GetTabCommandPos() const;
	int		GetColumnWidth() const { return m_nColumnWidth; }

	// Text of a retail CRES string. The help text of the control is retail too.
	std::string	RetailText(int nId, bool bHelpId = false);
	void	UseRetailHelp(uint32 nHelpId);
	void	UpdateInfoTexts();

private:
	void	FillConfigList();
	void	SelectConfig(const char* sName);
	// Without a configuration, the controls of the tab are disabled.
	void	EnableTabControls();
	void	ShowNameEdit(bool bRename);

	Tab				m_eTab;
	int				m_nColumnWidth;
	uint16			m_nFirstTabControl;
	bool			m_bRename;

	CLTGUITextCtrl*	m_pConfigText;
	CLTGUITextCtrl*	m_pGameTypeText;
	CLTGUITextCtrl*	m_pTabs[kNumTabs];
	CLTGUIFrame*	m_pTabFrame;
	CLTGUIFrame*	m_pBodyFrame;
	CLTGUIButton*	m_pLaunch;
	CLTGUIFrame*	m_pListFrame;
	CLTGUIListCtrl*	m_pConfigList;
	CLTGUITextCtrl*	m_pRename;
	CLTGUITextCtrl*	m_pDelete;

	std::vector<std::string>	m_ConfigNames;
	std::vector<uint32>	m_RetailHelp;
};

#endif
