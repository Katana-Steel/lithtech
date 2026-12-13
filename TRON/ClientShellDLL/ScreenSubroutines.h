// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenSubroutines.h
//
// PURPOSE : Screen for managing player's inventory of "subroutines"
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef _SCREEN_SUBROUTINES_H_
#define _SCREEN_SUBROUTINES_H_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "PopupText.h"
#include <string>
#include "BaseScreen.h"
#include "BaseScaleFX.h"
#include "ArcCtrl.h"
#include "ProceduralCtrl.h"
#include "OptimizerCtrl.h"
#include "RatingCtrl.h"
#include "SubroutineMgr.h"
#include "ClientUtilities.h"
#include "DuplicateSubDialog.h"

const int NUM_SECTORS = 24;
const int PRIMS_PER_SECTOR = 3;

const float SLICE_SIZE = MATH_PI * 2.0f / (float)NUM_SECTORS;
const float PRIM_SIZE = SLICE_SIZE / PRIMS_PER_SECTOR;

typedef enum
{
	CursorPickup = 0,
	CursorSubroutineDrop,
	CursorAdditiveDrop
} SubCursorMode;


class CScreenSubroutines : public CBaseScreen
{
public:
	CScreenSubroutines();
	virtual ~CScreenSubroutines();

	// Build the screen
    LTBOOL   Build();

	// This is called when the screen gets or loses focus
    virtual void    OnFocus(LTBOOL bFocus);
	virtual void	ScreenDimsChanged();

	LTBOOL		OnMouseMove(int x, int y);
	LTBOOL		OnLButtonDown(int x, int y);
	LTBOOL		OnRButtonDown(int x, int y);
	LTBOOL		OnLButtonDblClick(int x, int y);
	LTBOOL		HandleKeyDown(int key, int rep);
	LTBOOL		HandleKeyUp(int key);
	void		Escape();

	// Used by the SubroutineMgr
	void		ClearScreen();
	void		AddSubroutine(PlayerSubroutine * pSubroutine);
	void		AddProcedural(Procedural * pProcedural);

	void		Compile();

	// The test bot does what the player does with the mouse, by subroutine name: a right click on a
	// library subroutine installs it, a drop on the optimizer raises its build. False if it cannot.
	bool		InstallByName(const char* pszName);
	// Test bot: raise one rating by one point of the build points, as a click on its right arrow.
	bool		RaiseRating(int iRating);
	int			GetRatingValue(int iRating) const { return m_RatingCtrl[iRating].GetValue(); }
	int			GetBuildPoints() const { return m_PointsBar.GetPoints(); }
	bool		OptimizeByName(const char* pszName);
	// Test bot: drop the subroutine on the procedural that can work on it, as the mouse does.
	bool		HookProceduralByName(const char* pszProc, const char* pszSub);
	bool		HookProcedural(Procedural* pProc, PlayerSubroutine* pSub);
	// Test bot: a right click on a subroutine moves it between a library and system memory.
	bool		InstallSub(PlayerSubroutine* pSub);
	bool		UninstallSub(PlayerSubroutine* pSub);
	bool		OptimizeSub(PlayerSubroutine* pSub);
	const PlayerSubroutineArray&	GetScreenSubroutines() const { return m_SubArray; }
	const CDuplicateSubDialog&	GetDuplicateDialog() const { return m_DuplicateDlg; }
	bool		IsIntroDone() const { return m_bDoneIntro; }

	// Retail 1007da90: the screen shows this help once, at the end of its next intro.
	void		SetPendingHelp(uint32 nTextId, uint8 nPopupId, const char* pszImage);

protected:
	bool		ClosePendingHelp();
	CPopupText	m_HelpPopup;
	uint32		m_nPendingHelpId;
	uint8		m_nPendingHelpPopup;
	std::string	m_sPendingHelpImage;

	// The retail screen turns the screen glow off while it is open.
	int			m_nSavedScreenGlow;
	bool		m_bCloseKeyDown;
	bool		m_bOpenKeyHeld;

    uint32		OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2);
    LTBOOL		Render(HSURFACE hDestSurf);
	bool		UpdateInterfaceSFX();

	void		SetCursorMode(SubCursorMode mode);
	void		UpdateSpriteVisibility();

	void		PickupSubroutine(PlayerSubroutine * pSub);
	void		PutSubroutineBack(bool bKeepIcon = true);
	void		CreateOptimizer();

	// mouse button handlers
	void		OnPickupClick(int x, int y);
	void		OnSubroutineClick(int x, int y);
	void		OnAdditiveClick(int x, int y);
	void		OnPickupRClick(int x, int y);
	void		OnSubroutineRClick(int x, int y);
	void		OnAdditiveRClick(int x, int y);

	void		UpdateLibraries();
	void		UpdateLibrary(CArcCtrl &libraryCtrl);
	bool		IsLibrary(CArcCtrl * pCtrl);
	bool		InstallInFreeMemory(PlayerSubroutine * pSub);
	void		UninstallToLibrary(PlayerSubroutine * pSub);
	void		OpenLibrary(CArcCtrl * pCtrl);
	void		CloseLibrary(CArcCtrl * pCtrl);

	void		RotateLibrary(SubFunction lib, bool bClockwise);
	CArcCtrl *	GetLibraryCtrl(SubFunction eLib);
	int *		GetLibraryOffset(SubFunction eLib);
	int			GetLibrarySize(SubFunction eLib);
	void		RefreshLibrary(SubFunction eLib, PlayerSubroutine * pHiddenIcon = LTNULL,
								PlayerSubroutine * pSkip = LTNULL);
	void		ScrollLibraryTo(SubFunction eLib, int nLibrarySlot);
	void		BuildHotArrowInfo();

	// The library rotation arrow under the mouse.
	SubFunction	m_eHotArrowLib;
	ArcEnd		m_eHotArrow;

	// Retail controls on the hub pieces
	CLTGUITextCtrl *	m_pSysNameCtrl;
	CLTGUITextCtrl *	m_pClearCtrl;
	CLTGUITextCtrl *	m_pToolTipTitleCtrl;
	CLTGUIToggle *		m_pToolTipToggle;
	LTBOOL				m_bAlwaysShowToolTip;
	bool				m_bToolTipKeyDown;
	void		ClearMemory();
	void		UpdateSysName();
	void		CreateProceduralDocks();
	void		CreateProceduralDock(int iSlot);
	bool		m_bPiecesBuilt;		// the hub exists, so a dock can attach to it
	void		PlaySubroutineSound(const char* pszPlain, const char* pszPrefix, PlayerSubroutine * pSub);

	// Retail build note count: the icon and "<got> / <all> Total" of the game
	CUIPolyString*	m_pBuildNoteStr;
	HTEXTURE		m_hBuildNoteIcon;
	LT_POLYFT4		m_BuildNoteIconPoly;
	void		CreateBuildNoteCount();
	void		DestroyBuildNoteCount();
	void		RenderBuildNoteCount();

	// Retail tooltip: a framed box next to the mouse
	uint32		m_nToolTipColor;
	uint32		m_nToolTipFrameColor;
	float		m_fToolTipWidth;
	uint8		m_nToolTipFontSize;
	int			m_nMouseX;
	int			m_nMouseY;
	LT_POLYG4	m_ToolTipFrame[5];
	TextColorRuns m_HotColorRuns;
	void		CreateHotStr(const char* szText);
	void		PlaceHotInfo();
	void		PlaceAtAnchor(float fBoxW, float fBoxH, float fScreenW, float fScreenH, float & x, float & y) const;
	bool		IsToolTipVisible();

	void		BuildHotSubInfo();
	void		BuildHotProcInfo();
	void		BuildHotOptimizerInfo();
	bool		HasOptimizer() const;
	bool		IsOptimizerHot() const;
	bool		CanDropInMemory(int iSegment, PlayerSubroutine *& pOccupied);
	void		PlayMemoryHoverSound();
	void		PlayToolTipToggleSound();
	void		ShowHotInfo();
	void		KillHotInfo();

	void		BuildMenuPieces();
	void		DestroyMenuPieces();

	void		UpdateMenuPieces();
	HOBJECT		CreateMenuPiece(INT_MENUPIECE * pSubModel, bool bVisible = true);
	void		ShowIntroControls(bool bShow);
	void		ShowPiece(HOBJECT hObj);
	void		CreateBrowser(const char* szPieceName, CArcCtrl &libraryCtrl);

	int			m_nCombatLibSize;
	int			m_nDefenseLibSize;
	int			m_nUtilityLibSize;

	int			m_nCombatLibIndex;
	int			m_nDefenseLibIndex;
	int			m_nUtilityLibIndex;

	int			m_nCombatSubs;
	int			m_nDefenseSubs;
	int			m_nUtilitySubs;

	bool		m_bDoneIntro;	// flag for when to play intro
	bool		m_bDoneOutro;	// flag for completion of outro

	SubCursorMode	m_eCursorMode;
	PlayerSubroutineArray m_SubArray;
	// Retail +0x445c, +0x4460 and +0x3cec: the first two copies of one subroutine that are not foreign, and their dialog.
	PlayerSubroutine *	m_pDuplicateOwned;
	PlayerSubroutine *	m_pDuplicateNew;
	CDuplicateSubDialog	m_DuplicateDlg;
	void		NoteDuplicate(PlayerSubroutine * pSub);
	void		OnDuplicateClick(int x, int y);
	ProceduralArray m_ProcArray;

	CArcCtrl	m_SystemMemoryCtrl;
	CArcCtrl	m_CombatCtrl;
	CArcCtrl	m_DefenseCtrl;
	CArcCtrl	m_UtilityCtrl;
	CArcCtrl	* m_pHotArc;

	CProceduralCtrl m_ProcCtrl[5];

	PlayerSubroutine * m_pHotSub;
	PlayerSubroutine * m_pCursorSub;
	bool				m_bToolTipToggleWasOn;
	int					m_nLastDropSegment;		// memory segment of the last hover sound, or -1
	bool				m_bOptimizerTipUsed;	// the optimizer tooltip shows the used text
	COptimizerCtrl		m_OptimizerCtrl;	// the optimizer that opened the screen, if any

	Procedural * m_pHotProc;

	CUIFormattedPolyString * m_pHotStr;

	typedef std::vector<CBaseScaleFX *> ModelPieceArray;
	ModelPieceArray m_ModelPieceArray;

	// Layout entry of each piece in m_ModelPieceArray, and whether its intro still plays.
	std::vector<INT_MENUPIECE *> m_ModelPieceInfo;
	std::vector<bool> m_ModelPieceInIntro;

	void		UpdatePieceAnimsAndParents();
	void		PlacePiecesOnSockets();
	HOBJECT		FindPieceObject(const char* szName);

	// Retail performance ratings in the hub centre (+0x2100 and +0x2214).
	CBuildPointsBar	m_PointsBar;
	CRatingCtrl		m_RatingCtrl[NUM_RATINGS];
	bool			m_bRatingsCreated;
	CRatingCtrl *	m_pHotRating;
	bool			m_bPointsBarHot;
	bool			m_bHotAnchor;	// the tooltip sits at m_HotAnchor, not at the mouse
	LTIntPt			m_HotAnchor;
	void		CreateRatings();
	void		DestroyRatings();
	bool		AreRatingsActive() const;
	void		UpdateRatings();
	bool		OnRatingsMouseMove(int x, int y);
	void		BuildHotRatingInfo();
	CBaseScaleFX *	CreateLoosePiece(const char* szName);
};

#endif // _SCREEN_SUBROUTINES_H_