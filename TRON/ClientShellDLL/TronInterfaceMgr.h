// ----------------------------------------------------------------------- //
//
// MODULE  : TronInterfaceMgr.h
//
// PURPOSE : Manage all interface related functionality
//
// CREATED : 11/5/01
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __TRONINTERFACE_MGR_H__
#define __TRONINTERFACE_MGR_H__

#include "InterfaceMgr.h"
#include "TronHUDMgr.h"
#include "TRONScreenMgr.h"
#include "TRONPlayerStats.h"
#include "SubroutineMgr.h"
#include "TronLayoutMgr.h"
#include "IOCamera.h"
#include "DuplicateSubDialog.h"

class CTronInterfaceMgr : public CInterfaceMgr
{
public:
	CTronInterfaceMgr();
	~CTronInterfaceMgr();

    LTBOOL  Init();
	void	Term();

	// Accessors
	CHUDMgr*		GetHUDMgr()			{return &m_HUD;}
	CScreenMgr*		GetScreenMgr()			{return &m_ScreenMgr;}
	CPlayerStats*	GetPlayerStats()	{ return &m_stats; }

    LTBOOL			OnCommandOn(int command);
	LTBOOL			OnKeyDown(int key, int rep);
	void			OnExitWorld();

	virtual void    OnEnterWorld(LTBOOL bRestoringGame=LTFALSE);

	virtual void	UpdatePlayingState();
	virtual void	UpdatePlayerStats(uint8 nThing, uint8 nType1, uint8 nType2, LTFLOAT fAmount);

	bool			IsDisplayingProgress() {return m_bDisplayProgress;}

	// The optimizer that opened the subroutines screen, or NULL.
	// The screen calls SetOptimizerUsed() when the player optimizes a subroutine.
	HOBJECT			GetOptimizer() const { return m_hOptimizer; }
	void			SetOptimizerUsed() { m_bOptimizerUsed = true; }

	CIOCamera*		GetIOCamera() { return &m_IOCamera; }

	bool			IsGameDialogOpen() const { return IsDuplicateDialogOpen(); }
	void			OnGameDialogMouse(int x, int y, bool bClick);
	void			DrawGameDialog() { m_DuplicateDlg.Render(); }
	const CDuplicateSubDialog&	GetDuplicateDialog() const { return m_DuplicateDlg; }
	bool			HasPendingSubroutines() const { return !m_aPendingSubs.empty(); }

protected:
	// Message function
	virtual LTBOOL OnMessage(uint8 messageID, ILTMessage_Read *pMsg);

	void		OnNoteObtained(const char* pszName, bool bHelpPing = true);
	void			ShowNextEmail();
	void			OpenOptimizer(HOBJECT hOptimizer);
	void			SendOptimizerReply();

	struct PendingSubroutine
	{
		std::string	sName;
		std::string	sState;
		std::string	sCondition;
	};
	void			OnSubroutineObtained(PendingSubroutine &sub);
	void			OpenDuplicateDialog(const PlayerSubroutine* pOwned, const PendingSubroutine &sub);
	bool			IsDuplicateDialogOpen() const;
	void			CloseDuplicateDialog();

private:
	CTronHUDMgr			m_HUD;					// Heads-Up Display
	CTronScreenMgr		m_ScreenMgr;
	CTronPlayerStats	m_stats;				// Player statistics (health, ammo, armor, etc.)
	CSubroutineMgr		m_SubroutineMgr;
	CTronLayoutMgr		m_TronLayoutMgr;		// same as g_pLayoutMgr
	bool				m_bDisplayProgress;		// flag for displaying objectives and procedurals

	// Retail opens each new email in the popup, the last one first, when no popup shows.
	std::vector<CTronNoteList::Note>	m_aPendingEmails;

	HOBJECT				m_hOptimizer;
	bool				m_bOptimizerUsed;

	CIOCamera			m_IOCamera;

	std::vector<PendingSubroutine>	m_aPendingSubs;
	CDuplicateSubDialog				m_DuplicateDlg;
	PendingSubroutine				m_DuplicateSub;
};
#endif // __TRONINTERFACE_MGR_H__