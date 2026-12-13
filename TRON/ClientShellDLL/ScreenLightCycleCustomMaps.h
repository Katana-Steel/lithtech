// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCustomMaps.h
//
// PURPOSE : Custom Play tab of the light cycle screens: the play list of the custom configuration
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_LIGHT_CYCLE_CUSTOM_MAPS_H__
#define __SCREEN_LIGHT_CYCLE_CUSTOM_MAPS_H__

#include "BaseScreenLightCycleCustom.h"
#include <string>
#include <vector>

class CLTGUIListCtrl;

class CScreenLightCycleCustomMaps : public CBaseScreenLightCycleCustom
{
public:
	CScreenLightCycleCustomMaps();

	LTBOOL	Build();

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	LoadTab();
	void	SaveTab();

private:
	CLTGUIListCtrl*	AddMapList(const char* szRect, uint16& nItemWidth);
	void	FillAvailable();
	void	FillSelected(int nSelect);
	bool	AddMap(uint32 nAvailIndex);
	void	UpdateButtons();

	CLTGUITextCtrl*	m_pRemove;
	CLTGUITextCtrl*	m_pRemoveAll;
	CLTGUIListCtrl*	m_pAvailList;
	CLTGUIListCtrl*	m_pSelectList;
	uint16			m_nAvailWidth;
	uint16			m_nSelectWidth;

	// The unlocked worlds, and the play list as indexes into them.
	std::vector<std::string>	m_AvailMaps;
	std::vector<uint32>			m_SelectMaps;
};

#endif
