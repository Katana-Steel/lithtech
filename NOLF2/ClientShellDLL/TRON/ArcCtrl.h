//-------------------------------------------------------------------------
//
// MODULE  : ArcCtrl.h
//
// PURPOSE : GUI element for interacting with a segmented arc of buttons
//
// CREATED : 12/31/01 - for TRON
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
//-------------------------------------------------------------------------

#ifndef __ARC_CTRL_H
#define __ARC_CTRL_H

#include "iltdrawprim.h"
#include "ScreenSpriteMgr.h"
#include "BaseScaleFX.h"
#include "TronLayoutMgr.h"
#include "SubroutineMgr.h"

typedef enum 
{
	SEG_TYPE_NONE = 0,

	SEG_LIBRARY_HIGHLIGHT,

	SEG_SYSTEM_HIGHLIGHT,
	SEG_SYSTEM_CONFLICT,
	SEG_SYSTEM_BADBLOCK,
	SEG_SYSTEM_ALPHA,
	SEG_SYSTEM_BETA,
	SEG_SYSTEM_GOLD,
	SEG_SYSTEM_ALPHA_HIGHLIGHT,
	SEG_SYSTEM_BETA_HIGHLIGHT,
	SEG_SYSTEM_GOLD_HIGHLIGHT,

	SEG_TYPE_LAST,
} SegmentType;

typedef enum
{
	ARC_END_NONE = 0,
	ARC_END_START,		// before the first segment, clockwise from the arc
	ARC_END_END,		// after the last segment, counter clockwise from the arc
} ArcEnd;

typedef enum
{
	ARC_TYPE_UNDEFINED = 0,
	ARC_TYPE_SYSTEM_MEMORY,
	ARC_TYPE_LIBRARY,
} ArcType;

class CArcSector
{
public:
	CArcSector();
	~CArcSector();

	void Build(int iNum, LTIntPt pt, float r1, float r2, float theta1, float theta2, ArcType eArcType);
	void Term();

	void SetSub(PlayerSubroutine * pSubPtr)	{m_pSubPtr = pSubPtr;}
	PlayerSubroutine * GetSubObject()		{return m_pSubPtr;}

	void GetRange(int &iFirst, int &iLast) {iFirst = m_iFirst; iLast = m_iLast;}

	void ShowSprites(bool bShow);
	void ShowIcon(bool bShow);

	void Render(HOBJECT hObj, char * szSocketName);

	void Occupy(int iFirst, int iLast, PlayerSubroutine * pSubPtr);
	void ClearFX();

	void Ignore(bool bIgnore) {m_bIgnore = bIgnore;}
	bool ShouldIgnore() {return m_bIgnore;}

	bool IsOccupied() {return m_bOccupied;}

	void AddHighlighting(SegmentType eSegType);
	void RemoveHighlighting();

	CBaseScaleFX * CreateModel(SegmentType eSegType);
	CBaseScaleFX * CreatePieceModel(const char * szPiece);
	CBaseScaleFX * CreateIconModel(const PlayerSubroutine * pSubPtr);
	CBaseScaleFX * CreateFX(const char * szModel, CButeListReader * pSkins, CButeListReader * pRenderStyles,
							uint8 nLayer, const LTVector & vModPos);
	
private:
	ArcType			m_eArcType;
	int				m_iSectorNumber;
	int				m_iAnimNumber;
	bool			m_bOccupied;			// used for the 'drop' cursor
	bool			m_bIgnore;			// used for the 'pickup' and 'procedural' cursor
	uint32			m_iColor;
	int				m_iFirst;
	int				m_iLast;
	bool			m_bShowSprites;
	bool			m_bShowIcon;

	// The retail pieces of a subroutine, on the socket of the subroutine.
	CBaseScaleFX *	m_pIconFX;
	CBaseScaleFX *	m_pRingFX;
	CBaseScaleFX *	m_pCorruptFX;
	bool			m_bIconHighlighted;

	// A model keeps a pointer to its skin list, so the icon lists live as long as the icon.
	CButeListReader *	m_pIconSkins;
	CButeListReader *	m_pIconRenderStyles;

	PlayerSubroutine * m_pSubPtr;

	// The scaleFX
	CBaseScaleFX *	m_pSubTypeFX;
	HMODELSOCKET	m_Socket;

	// Sockets of the retail hub and browser models: one for a single block,
	// one for the subroutine that starts on this block.
	char			m_szBlockSocket[16];
	char			m_szSubSocket[16];
	CBaseScaleFX *	m_pHotFX;
	bool			m_bHotOnSub;		// the highlight is on the socket of the subroutine

	// Visual appearance parameters
	LTIntPt			m_Position;
	float			m_fInnerRadius;
	float			m_fOuterRadius;
	float			m_fTheta1;
	float			m_fTheta2;
};

class CArcCtrl
{
public:
	CArcCtrl();
	virtual ~CArcCtrl();

	LTBOOL		Render();
	void		PlaceSectors();

	LTBOOL		Init();
	LTBOOL		Init(LTIntPt pos, float fInner, float fOuter, int nNumSegments);
	// Puts the arc again at the 640x480 values of Init() for the current screen size.
	void		ApplyScreenLayout();
	void		SetArcType(ArcType eType) {m_eArcType = eType;}

	void		Term();

	// Parameters for controlling appearance and input
	void		SetArc(float fArcStart, float fArcEnd);	// default is full circle
	void		SetRadii(float fInnerRadius, float fOuterRadius, float fThreshold = 10.0f);
	void		SetPosition(LTIntPt pos);
	void		SetNumSegments(int num);
	void		SetNumHighlightSegments(int num);		// essentially, cursor size
	void		ShowInactive(LTBOOL bShowInactive);
	void		ShowOutlines(LTBOOL bShowOutlines);

	// Color-code overrides
	void		SetHighlightColor(uint32 color);
	void		SetEmptyColor(uint32 color);
	void		SetOutlineColor(uint32 color);
	void		SetConflictColor(uint32 color);

	int			GetActiveSegment() { return m_CurrentSegment; }

	PlayerSubroutine * GetHotSub();
	PlayerSubroutine * GetSegmentObject(int iSeg);

	void		AssociateHObject(HOBJECT hObj, char * szSocketName);
	HOBJECT		GetHObject() {return m_hObj;}

	void		SetLibraryState(int i) {m_iLibraryState = i;}
	int			GetLibraryState() {return m_iLibraryState;}

	void		ShowSprites(bool bShow);
	void		ShowIcon(int iSeg, bool bShow);

	// Menu interaction with the elements
	void		ShiftClockwise(PlayerSubroutine * pNewSub);
	void		ShiftCounterClockwise(PlayerSubroutine * pNewSub);

	void		OccupySegment(int segment, PlayerSubroutine * pSub);

	void		ClearSegment(int segment);

	void		IgnoreSegment(int segment, bool bIgnore);

	// User input
	LTBOOL		OnMouseMove(int mx, int my);
	void		Update(); // it's a mouse move without a mouse move

	void		RemoveHighlighting();
	void		AddHighlighting();

	LTBOOL		IsOnMe(int mx, int my);
	ArcEnd		HitArcEnd(int mx, int my, float fWidthDegrees);
	bool		IsHot() {return m_bIsHot;}

	void		Build();					// given the current parameters, rebuild the control

protected:
	ArcType		m_eArcType;

	int			m_iLibraryState;

	void		ComputeOptimalTesselation();

	float		VectorToAngle(float x, float y);

	int			m_iTesselation;

	// most recent mouse cursor coordinates
	int			m_mouseX;
	int			m_mouseY;

	int			m_CurrentSegment;
	float		m_fSegmentTheta;
	float		m_fMouseAngle;
	LTBOOL		m_bShowInactive;
	LTBOOL		m_bShowOutlines;

	uint32		m_HighlightColor;
	uint32		m_EmptyColor;
	uint32		m_OutlineColor;
	uint32		m_ConflictColor;

	LTIntPt		m_BasePosition;
	float		m_fBaseInnerRadius;
	float		m_fBaseOuterRadius;
	LTIntPt		m_Position;
	float		m_fArcStart;
	float		m_fArcEnd;
	float		m_fInnerRadius;
	float		m_fOuterRadius;
	float		m_fThreshold;
	int			m_nNumSegments;
	int			m_nNumHighlightSegments;	// 1-3, 0 = ignore, -1 = pickup

	LTBOOL		m_bHasChangedAppearance;
	bool		m_bIsHot;

	// For a rotation
	float		m_fAnimTime;			// remaining time for an animated rotation
	float		m_fTotalAnimTime;

	BSCREATESTRUCT m_bcs;				// used for the creation/recreation of all the models used

	HOBJECT		m_hObj;					// attached model
	char		m_szSocketName[32];		// socket to use

	// various arrays
	int			m_nSegmentPrims;
	LT_POLYF4	*m_pSegmentPrims;
	int			m_nOutlinePrims;
	LT_POLYF4	*m_pOutlinePrims;
	int			m_nSeparatorPrims;
	LT_POLYF4	*m_pSeparatorPrims;

	CArcSector	*m_SectorArray;
};

#endif // __ARC_CTRL_H
