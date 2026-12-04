// The optimizer in the centre of the subroutines screen (retail CSHELL.DLL 1004e680).
// A subroutine dropped on it goes up one build. The optimizer can be used once.

#ifndef __OPTIMIZER_CTRL_H
#define __OPTIMIZER_CTRL_H

#include "SubroutineMgr.h"
#include "ClientFXMgr.h"

class CArcSector;
class CBaseScaleFX;

class COptimizerCtrl
{
public:
	COptimizerCtrl();
	~COptimizerCtrl();

	// The pieces are the menu pieces optimizer, dead_optimizer and optimizer_bg of the screen.
	void		Init(HOBJECT hLive, HOBJECT hDead, HOBJECT hBack);
	void		ApplyScreenLayout();
	void		Term();
	bool		IsActive() const { return m_bInit; }

	bool		CanAccept(PlayerSubroutine * pSub) const;
	void		OnMouseMove(int x, int y, PlayerSubroutine * pCursorSub);
	bool		IsHot() const { return m_bHover; }
	bool		IsUsed() const { return m_bUsed || m_bHasSub; }

	void		Optimize(PlayerSubroutine * pSub);
	void		Update();
	void		PlaceSubPiece();

private:
	void			DestroySubPiece();

	bool			m_bInit;
	bool			m_bHasSub;		// the optimize animation runs
	bool			m_bUsed;
	bool			m_bHover;
	bool			m_bExcited;		// the cursor holds a subroutine that it can take
	LTRect			m_HitRect;
	HOBJECT			m_hLive;
	HOBJECT			m_hDead;
	HOBJECT			m_hBack;
	CLIENTFX_LINK	m_FX;
	CArcSector *	m_pPieceMaker;	// builds the icon model of the dropped subroutine
	CBaseScaleFX *	m_pSubFX;		// the dropped subroutine on the socket TopSckt
};

#endif
