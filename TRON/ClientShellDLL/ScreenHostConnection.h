// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenHostConnection.h
//
// PURPOSE : Connection tab of the retail host screens
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_HOST_CONNECTION_H__
#define __SCREEN_HOST_CONNECTION_H__

#include "BaseScreenHost.h"

class CScreenHostConnection : public CBaseScreenHost
{
public:
	CScreenHostConnection();

	LTBOOL	Build();
	void	HandleEdit(uint32 nCommand, const char* sText);

protected:
	uint32	OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	LoadTab();
	void	SaveTab();

private:
	void	ShowEdit(uint32 nCommand);
	void	UpdateBandwidthText();

	CLTGUIColumnCtrl*	m_pName;
	CLTGUIToggle*		m_pLANOnly;
	CLTGUIToggle*		m_pLocked;
	CLTGUIColumnCtrl*	m_pPassword;
	CLTGUIColumnCtrl*	m_pPort;
	CLTGUICycleCtrl*	m_pBandwidthCycle;
	CLTGUIColumnCtrl*	m_pBandwidth;

	LTBOOL	m_bLANOnly;
	LTBOOL	m_bLocked;
	uint8	m_nBandwidth;
};

#endif
