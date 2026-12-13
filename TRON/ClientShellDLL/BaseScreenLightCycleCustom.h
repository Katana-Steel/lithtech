// ----------------------------------------------------------------------- //
//
// MODULE  : BaseScreenLightCycleCustom.h
//
// PURPOSE : Custom Play and Custom Settings tabs of the light cycle screens:
//           the custom configuration and the custom game start
//
// ----------------------------------------------------------------------- //

#ifndef __BASE_SCREEN_LIGHT_CYCLE_CUSTOM_H__
#define __BASE_SCREEN_LIGHT_CYCLE_CUSTOM_H__

#include "BaseScreenLightCycle.h"
#include <string>
#include <vector>

class CLTGUICycleCtrl;

class CBaseScreenLightCycleCustom : public CBaseScreenLightCycle
{
public:
	CBaseScreenLightCycleCustom(Tab eTab);

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

	// The answers of the name edit box and of the delete question.
	void	OnConfigName(const char* szName);
	void	OnDeleteConfig();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	OnLaunch();

	// The tab screens copy the configuration to their controls, and back.
	virtual void	LoadTab() = 0;
	virtual void	SaveTab() = 0;

	// Create New, Rename and Delete. The Custom Settings tab shows them at its CommandPos.
	void	AddConfigCommands(LTIntPt pos);

private:
	void	FillConfigs();
	void	SelectConfig(const std::string& sName);
	void	ShowNameEdit(bool bRename);

	CLTGUICycleCtrl*			m_pConfig;
	uint8						m_nConfig;
	std::vector<std::string>	m_ConfigNames;
	CLTGUITextCtrl*				m_pRename;
	CLTGUITextCtrl*				m_pDelete;
	bool						m_bRename;
};

#endif
