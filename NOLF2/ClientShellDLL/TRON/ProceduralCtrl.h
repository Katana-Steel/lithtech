//-------------------------------------------------------------------------
//
// MODULE  : ProceduralCtrl.h
//
// PURPOSE : GUI element for interacting with the visual representation of
//			 procedurals
//
// CREATED : 4/3/02 - for TRON
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
//-------------------------------------------------------------------------

#ifndef __PROCEDURAL_CTRL_H
#define __PROCEDURAL_CTRL_H

#include "ScreenSpriteMgr.h"
#include "BaseScaleFX.h"
#include "TronLayoutMgr.h"
#include "SubroutineMgr.h"


class CArcSector;

// A procedural dock of the subroutines screen (retail CSHELL.DLL 1004f040).
// The dock is a base piece on the hub (proc_left_base, proc_right_base or proc_bottom_base).
// A hooked subroutine adds proc_working, proc_progress, its icon and, for some docks, its build ring.
class CProceduralCtrl
{
public:
	CProceduralCtrl();
	~CProceduralCtrl();

	bool			Init(Procedural * pProc);
	void			ApplyScreenLayout();
	void			Term();

	bool			Render();

	LTBOOL			OnMouseMove(int mx, int my, PlayerSubroutine * pCursorSub);
	bool			IsHot() {return m_bHot;}
	bool			HasObject() {return m_hObj != LTNULL;}

	// Accessors
	Procedural *	GetProc() {return m_pProc;}
	PlayerSubroutine * GetSub() {return m_pProc ? m_pProc->pSub : LTNULL;}

	void			RemoveSub();
	void			AddSub(PlayerSubroutine * pSub);

	// The base piece of the dock and the socket of the base that holds the other pieces.
	void			AssociateHObject(HOBJECT hObj, const char * szSocketName);

private:
	void			CreateSubPieces();
	void			DestroySubPieces();
	void			StartWorkSound();
	void			StopWorkSound();

	HOBJECT			m_hObj;
	char			m_szSocketName[32];

	Procedural *	m_pProc;			// which actual procedural do we represent?

	bool			m_bHot;				// flag for when a mouse cursor is over us
	bool			m_bOver;			// the mouse is in the dock rect, with or without a match
	LTIntPt			m_CenterPos;		// screen coordinates for center of procedural
	int				m_iRadius;			// size

	CArcSector *	m_pPieceMaker;		// builds the retail pieces and keeps the icon skin lists
	CBaseScaleFX *	m_pWorkingFX;
	CBaseScaleFX *	m_pProgressFX;
	CBaseScaleFX *	m_pSubroutineFX;	// icon of the subroutine
	CBaseScaleFX *	m_pSubBuildFX;		// ring of the build of the subroutine
	HLTSOUND		m_hWorkSound;
};


#endif // __PROCEDURAL_CTRL_H
