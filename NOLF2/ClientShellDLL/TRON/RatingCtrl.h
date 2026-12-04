//-------------------------------------------------------------------------
//
// MODULE  : RatingCtrl.h
//
// PURPOSE : The performance rating rows and the build points bar of the
//			 subroutines screen
//
//-------------------------------------------------------------------------

#ifndef __RATING_CTRL_H
#define __RATING_CTRL_H

#include "BaseScaleFX.h"
#include "Ratings.h"

class CUIPolyString;

// Retail CSHELL.DLL 1004fbe0: the bar of the points that the player can spend.
class CBuildPointsBar
{
public:
	CBuildPointsBar();
	~CBuildPointsBar() { Term(); }

	void			Create(CBaseScaleFX * pPiece, int nPoints, int nPointsPerLevel);
	void			Term();

	void			Update();
	void			OnMouseMove(int x, int y);

	bool			IsActive() const { return m_bActive; }
	bool			IsHot() const { return m_bHot; }
	// Retail 1004ffc0: the tooltip point, on the inner ring at the side away from the mouse.
	LTIntPt			GetToolTipPoint() const;
	int				GetPoints() const { return m_nPoints; }
	void			AddPoints(int nDelta);

private:
	void			ShowPiece(bool bShow);
	void			HoldAt(float fPercent);

	CBaseScaleFX *	m_pPiece;
	bool			m_bActive;		// the player had points at the screen open
	bool			m_bShown;
	bool			m_bHot;
	bool			m_bMouseLeft;
	int				m_nPoints;
	int				m_nPointsPerLevel;
	float			m_fTargetPercent;
	float			m_fPercent;
	float			m_fAlpha;
	float			m_fAlphaDir;
	float			m_fLastTime;
};

// Retail CSHELL.DLL 100502c0: one performance rating row on the hub.
class CRatingCtrl
{
public:
	CRatingCtrl();
	~CRatingCtrl() { Term(); }

	struct Pieces
	{
		CBaseScaleFX *	pBar;
		CBaseScaleFX *	pFixedBar;
		CBaseScaleFX *	pLeft;
		CBaseScaleFX *	pRight;
		CBaseScaleFX *	pSurge;
	};

	void			Create(PerformanceRating eRating, const Pieces & pieces, CBuildPointsBar * pPoints,
							const LTRect & rcLeft, const LTRect & rcRight);
	void			Term();

	void			Show(bool bShow);
	void			ShowText();

	void			Update(HOBJECT hHub);
	void			Render();

	void			OnMouseMove(int x, int y);
	void			OnClick(int x, int y);
	// Test bot: the cursor moves over the right arrow and clicks, as a player raises the rating by one.
	bool			ClickRight();

	bool			IsHot() const { return m_bInRect; }
	bool			IsLeftHot() const { return m_bOverLeft; }
	bool			IsRightHot() const { return m_bOverRight; }
	int				GetValue() const { return m_nValue; }
	// Retail 100506c0: the tooltip point is the row centre.
	LTIntPt			GetToolTipPoint() const;
	PerformanceRating GetRating() const { return m_eRating; }

	// Retail 10050700: the name and help of the rating, and the hint of the arrow.
	void			GetToolTip(char * pszText, uint32 nLen) const;

private:
	void			SetFillTarget();
	void			ShowPiece(CBaseScaleFX * pFX, bool & bShown, bool bShow);
	void			Press(CBaseScaleFX * pFX);

	PerformanceRating m_eRating;
	bool			m_bCreated;
	bool			m_bButtonsShown;
	bool			m_bTextShown;

	CBaseScaleFX *	m_pBar;
	CBaseScaleFX *	m_pFixedBar;
	CBaseScaleFX *	m_pLeft;
	CBaseScaleFX *	m_pRight;
	CBaseScaleFX *	m_pSurge;
	bool			m_bBarShown;
	bool			m_bFixedBarShown;
	bool			m_bLeftShown;
	bool			m_bRightShown;
	bool			m_bSurgeShown;
	CBuildPointsBar * m_pPoints;

	int				m_nMin;
	int				m_nMax;
	int				m_nValue;
	int				m_nOpenValue;	// a decrease stops at the value of the screen open
	float			m_fTargetPercent;
	float			m_fPercent;
	float			m_fLastTime;

	LTRect			m_rcLeft;		// screen pixels
	LTRect			m_rcRight;
	bool			m_bInRect;
	bool			m_bCanDecrease;
	bool			m_bCanIncrease;
	bool			m_bOverLeft;
	bool			m_bOverRight;

	CUIPolyString *	m_pText;
	float			m_fTextFade;
};

#endif // __RATING_CTRL_H
