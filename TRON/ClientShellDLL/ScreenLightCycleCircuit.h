// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenLightCycleCircuit.h
//
// PURPOSE : Circuit Play tab of the light cycle screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_LIGHT_CYCLE_CIRCUIT_H__
#define __SCREEN_LIGHT_CYCLE_CIRCUIT_H__

#include "BaseScreenLightCycle.h"
#include <vector>

class CLTGUIListCtrl;
class CLTGUIFrame;

class CScreenLightCycleCircuit : public CBaseScreenLightCycle
{
public:
	CScreenLightCycleCircuit();

	LTBOOL	Build();
	void	OnFocus(LTBOOL bFocus);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	OnLaunch();

private:
	void	FillList();
	void	ShowCircuit(int nCircuit);

	CLTGUIListCtrl*		m_pList;
	CLTGUITextCtrl*		m_pRegular;
	CLTGUITextCtrl*		m_pSuper;
	CLTGUITextCtrl*		m_pLives;
	CLTGUITextCtrl*		m_pWaves;
	CLTGUIFrame*		m_pImage;
	LTIntPt				m_ImageSize;
	std::vector<int>	m_ListCircuits;
};

#endif
