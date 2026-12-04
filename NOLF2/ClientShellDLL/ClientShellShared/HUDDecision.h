// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDecision.h
//
// PURPOSE : Definition of CHUDDecision to display transmission messages
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_DECISION_H
#define __HUD_DECISION_H

#include "HUDItem.h"
#include "ClientServerShared.h"
#ifdef _TRONBUILD
#include "../TRON/HUDArchiveBin.h"
#endif

//******************************************************************************************
//** HUD Message Queue
//******************************************************************************************
class CHUDDecision : public CHUDItem
{
public:
	CHUDDecision();
	

    virtual LTBOOL      Init();
	virtual void		Term();

    virtual void        Render();
    virtual void        Update();

	virtual void        UpdateLayout();

	void	OnObjectRemove(HLOCALOBJ hObj);

	//hide or show based on messages from the server
	void	Show(ILTMessage_Read *pMsg);

	//close window and tell server
	void	Hide();

	void	ApplyPosition(float fScale, int nOffset);

	LTBOOL	IsVisible() {return m_bVisible;}

	void	Choose(uint8 nChoice);

#ifdef _TRONBUILD
	// Retail closes a window with Escape only if its DecisionObject is Escapable.
	bool	IsEscapable() const { return m_bArchiveBin || m_bEscapable; }
	// The test bot reads the window.
	bool	IsArchiveBin() const { return m_bArchiveBin; }
	const CHUDArchiveBin&	GetArchiveBin() const { return m_ArchiveBin; }
	uint32	GetChoiceID(int nChoice) const { return m_nChoiceID[nChoice]; }
#endif

	HOBJECT GetObject() { return m_hObject; }
	float	GetRadius() { return m_fRadius; }

protected:

    LTIntPt					m_BasePos;

	CUIFont*	m_pFont;				// The font for this control
	uint8		m_nFontSize;			// The scaled font size to use.
	uint8		m_nBaseFontSize;		// The font size before scaling
	uint32		m_nTextColor;
	float		m_fScale;
	LTBOOL		m_bVisible;
	uint16		m_nWidth;
	LTIntPt		m_Offset;

	HOBJECT		m_hObject;
	LTVector	m_vObjPos;
	float		m_fRadius;

	CLTGUIWindow	    m_Dlg;
	CLTGUIColumnCtrl*	m_pText[MAX_DECISION_CHOICES];

#ifdef _TRONBUILD
	// The retail archive bin window. It replaces the decision window while m_bArchiveBin is set.
	bool				m_bArchiveBin;
	CHUDArchiveBin		m_ArchiveBin;
	bool				m_bEscapable;
	bool				m_bHasChoice[MAX_DECISION_CHOICES];
	uint32				m_nChoiceID[MAX_DECISION_CHOICES];
#endif

};



#endif