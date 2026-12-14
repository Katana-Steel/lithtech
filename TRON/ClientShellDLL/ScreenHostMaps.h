// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostMaps.h
//
// PURPOSE : Maps tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_HOST_MAPS_H__
#define __SCREEN_HOST_MAPS_H__

#include "BaseScreenHost.h"
#include <string>
#include <vector>

class CScreenHostMaps : public CBaseScreenHost
{
public:
	CScreenHostMaps();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	LoadTab();
	void	SaveTab();

private:
	CLTGUIListCtrl*	AddMapList(const char* sRect, int nTitle, uint16& nItemWidth);
	void	FillAvailable();
	void	FillSelected(int nSelect);
	bool	AddMap(uint32 nAvailIndex);
	void	UpdateButtons();
	const char*	GetSection() const;

	CLTGUITextCtrl*	m_pAdd;
	CLTGUITextCtrl*	m_pRemove;
	CLTGUITextCtrl*	m_pAddAll;
	CLTGUITextCtrl*	m_pRemoveAll;
	CLTGUIListCtrl*	m_pAvailList;
	CLTGUIListCtrl*	m_pSelectList;
	uint16			m_nAvailWidth;
	uint16			m_nSelectWidth;

	// Paths of the world files without extension, as the Map%02d keys keep them.
	std::vector<std::string>	m_AvailMaps;
	// Indexes in m_AvailMaps, in the order of the server rotation.
	std::vector<uint32>			m_SelectMaps;
};

#endif
