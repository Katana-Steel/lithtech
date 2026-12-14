// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenPerformance.h
//
// PURPOSE : Interface screen for setting performance options
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#ifndef _SCREEN_PERFORMANCE_H_
#define _SCREEN_PERFORMANCE_H_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "BaseScreen.h"
#include "PerformanceMgr.h"
#include "RetailStrings.h"


class CScreenPerformance : public CBaseScreen
{
public:
	CScreenPerformance();
	virtual ~CScreenPerformance();

	// Build the screen
    LTBOOL   Build();

    void    OnFocus(LTBOOL bFocus);

	LTBOOL	OnLeft();
	LTBOOL	OnRight();
	LTBOOL	OnLButtonUp(int x, int y);
	LTBOOL	OnRButtonUp(int x, int y);

	virtual void Escape();
	void	GetHelpString(uint32 dwHelpId, uint16 nControlIndex, char *buffer, int bufLen);


	// Calls UpdateData on each control in the screen
    virtual void            UpdateData(LTBOOL bSaveAndValidate=LTTRUE);

protected:
    uint32  OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
	void	ShowSubList(CLTGUIListCtrl* pList);
	void	SetOverall(int nOverall);
	void	OnSettingChanged();

	
	CRetailHelp			m_RetailHelp;
	CLTGUICycleCtrl*	m_pPerformance;
	CLTGUICycleCtrl*	m_pTextureRes;
	CLTGUITextCtrl*		m_pDisplayItem;
	CLTGUITextCtrl*		m_pSFXItem;
	CLTGUIListCtrl*		m_pDisplay;
	CLTGUIListCtrl*		m_pSFX;
	CLTGUITextCtrl*		m_pDisplayLabel;
	CLTGUITextCtrl*		m_pSFXLabel;
	CLTGUIFrame*		m_pDisplayFrame;
	CLTGUIFrame*		m_pSFXFrame;

	sPerformCfg	m_sCfg;
	uint8	m_nOverall;


};

#endif // _SCREEN_PERFORMANCE_H_