// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenSubroutines.cpp
//
// PURPOSE : Screen for managing player's inventory of "subroutines"
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

// todo 3/13

// Add the "Progress" meter to any subroutine with a procedural
// Build a popup window class that we can add information to
// Rotate libraries
// remove combat, defense, utility specifics and replace with array[3]
// change the Escape() in Compile() to change back to gameplay state

#include "Stdafx.h"
#include "ScreenSubroutines.h"
#include "ScreenMgr.h"
#include "LayoutMgr.h"
#include "ScreenCommands.h"
#include "WinUtil.h"
#include "GameClientShell.h"
#include "ModelButeMgr.h"
#include "SubroutineMgr.h"
#include "TRONPlayerStats.h"
#include "TransitionFXMgr.h"
#include "RetailStrings.h"
#include "ProfileMgr.h"
#include "MissionMgr.h"
#include "TronMissionButeMgr.h"
#include "ClientSoundMgr.h"
#include "TronInterfaceMgr.h"
#include <algorithm>

extern CGameClientShell* g_pGameClientShell;

namespace
{

	const float MEMORY_INNER_RADIUS = 118;
	const float MEMORY_OUTER_RADIUS = 166;

	const float LIBRARY_INNER_RADIUS = 178;
	const float LIBRARY_OUTER_RADIUS = 226;
	const int	LIBRARY_SEGMENTS = 6;

	// Angle of the rotation arrow zone at each end of a library arc.
	const float LIBRARY_ARROW_DEGREES = 10.0f;

	// nTempSlot of a library subroutine is LibraryBase() plus its place in the library.
	int LibraryBase(SubFunction eLib)
	{
		return 100 * ((int)eLib + 1);
	}

	// Retail string ids of the library rotation tooltips.
	const int IDS_LIBRARY_ROTATE_CCW = 2555;
	const int IDS_LIBRARY_ROTATE_CW = 2556;

	// Retail string ids of the hub controls
	const int IDS_SHOW_TOOLTIPS = 3230;
	const int IDS_TOOLTIPS_ALWAYS = 3231;
	const int IDS_TOOLTIPS_WITH_TAB = 3232;
	const int IDS_CLEAR_MEMORY = 3250;
	const int IDS_SUB_WORKED_ON_BY = 3404;
	const int IDS_SUB_MUST_PORT = 3407;
	const int IDS_SUB_BUILD_ALPHA = 3412;
	const int IDS_SUB_BUILD_STATE = 3415;
	const int IDS_SUB_PERCENT_CORRUPT = 3416;
	const int IDS_SUB_UNKNOWN = 3417;
	const int IDS_SUB_STATE_FOREIGN = 3422;
	const int IDS_HELP_CLEAR_MEMORY = 3251;
	const int IDS_OPTIMIZER_UNUSED = 3252;
	const int IDS_OPTIMIZER_USED = 3287;
	const int IDS_DEFAULT_SYSTEM_NAME = 0;

	const uint32 CMD_CLEAR_MEMORY = CMD_CUSTOM + 1;

	// The mouse cursor covers about this many pixels to the right and down.
	const float TOOLTIP_CURSOR_OFFSET = 20.0f;
	const float TOOLTIP_MARGIN = 6.0f;

	uint32 LayoutColor(eScreenID eScreen, const char* szKey, uint32 nDefault)
	{
		if (!g_pLayoutMgr->HasCustomValue(eScreen, szKey))
		{
			g_pLTClient->CPrint("ScreenSubroutines: layout has no %s. A default color is used.", szKey);
			return nDefault;
		}
		LTVector v = g_pLayoutMgr->GetScreenCustomVector(eScreen, szKey);
		return SET_ARGB(0xFF, (uint8)v.x, (uint8)v.y, (uint8)v.z);
	}

    LTVector g_vPos, g_vU, g_vR, g_vF;

	typedef enum {
		LIB_STATE_NONE = 0,
		LIB_STATE_CLOSED,
		LIB_STATE_OPEN,
		LIB_STATE_OPENING,
		LIB_STATE_CLOSING
	} LibraryState;

	// Animation names of the retail hub and browser models.
	const char* const ANIM_SHOW		= "show";
	const char* const ANIM_SHOWN	= "shown";
	const char* const ANIM_HIDE		= "hide";
	const char* const ANIM_HIDDEN	= "hid";

	bool SetPieceAnim(HOBJECT hObj, const char* szAnim)
	{
		if (!hObj)
			return false;

		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, szAnim);
		if (hAnim == INVALID_MODEL_ANIM)
		{
			g_pLTClient->CPrint("ScreenSubroutines: a menu piece model has no animation '%s'.", szAnim);
			return false;
		}

		g_pLTClient->SetModelAnimation(hObj, hAnim);
		return true;
	}

	// The subroutine texts of our CRes are placeholders. The retail CRES.DLL has the real ones.
	void LoadSubroutineString(int nId, char* pBuf, uint32 nBufLen)
	{
		if (LoadRetailString(nId, pBuf, nBufLen))
			return;

		g_pLTClient->CPrint("ScreenSubroutines: retail string %d is missing. The CRes string is used.", nId);
		LoadString(nId, pBuf, nBufLen);
	}

	bool IsPieceAnimDone(HOBJECT hObj)
	{
		uint32 dwState = 0;
		ANIMTRACKERID nTracker;
		if (g_pLTClient->GetModelLT()->GetMainTracker(hObj, nTracker) != LT_OK)
			return true;
		g_pLTClient->GetModelLT()->GetPlaybackState(hObj, nTracker, dwState);
		return (dwState & MS_PLAYDONE) != 0;
	}
}



//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenSubroutines::CScreenSubroutines()
{
	m_pDuplicateOwned = LTNULL;
	m_pDuplicateNew = LTNULL;
	m_bRatingsCreated = false;
	m_pHotRating = LTNULL;
	m_bPointsBarHot = false;
	m_bHotAnchor = false;
	m_nPendingHelpId = 0;
	m_nPendingHelpPopup = 0;
	m_nSavedScreenGlow = 0;
	m_pBuildNoteStr = LTNULL;
	m_hBuildNoteIcon = LTNULL;
	m_bPiecesBuilt = false;
	m_bCloseKeyDown = false;
	m_bOpenKeyHeld = false;
	m_eHotArrow = ARC_END_NONE;
	m_eHotArrowLib = FUNCTION_COMBAT;
	m_pSysNameCtrl = LTNULL;
	m_pClearCtrl = LTNULL;
	m_pToolTipTitleCtrl = LTNULL;
	m_pToolTipToggle = LTNULL;
	m_bOptimizerTipUsed = false;
	m_bToolTipToggleWasOn = false;
	m_nLastDropSegment = -1;
	m_bAlwaysShowToolTip = LTTRUE;
	m_bToolTipKeyDown = false;
	m_pHotStr = LTNULL;
}

CScreenSubroutines::~CScreenSubroutines()
{
	m_HelpPopup.Term();
}

void CScreenSubroutines::SetPendingHelp(uint32 nTextId, uint8 nPopupId, const char* pszImage)
{
	m_nPendingHelpId = nTextId;
	m_nPendingHelpPopup = nPopupId;
	m_sPendingHelpImage = pszImage ? pszImage : "";
}

bool CScreenSubroutines::ClosePendingHelp()
{
	if (!m_HelpPopup.IsVisible())
		return false;
	m_HelpPopup.Close();
	g_pLTClient->ClearInput();
	return true;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::Build()
//
//	PURPOSE:	Build any data structures one time
//
// ----------------------------------------------------------------------- //

LTBOOL CScreenSubroutines::Build()
{
	m_HelpPopup.Init(false);

	// The retail screen has no title and no Compile button, and the retail string
	// table has no text for them. This screen compiles when it closes.

	// Make sure to call the base class
	if (!CBaseScreen::Build()) return LTFALSE;

	UseBack(LTTRUE);

	LTIntPt center;
	center.x = 320;
	center.y = 240;

	m_SystemMemoryCtrl.Init(center, MEMORY_INNER_RADIUS, MEMORY_OUTER_RADIUS, 24);
	m_SystemMemoryCtrl.ShowOutlines(LTFALSE);
	m_SystemMemoryCtrl.SetArcType(ARC_TYPE_SYSTEM_MEMORY);

	m_CombatCtrl.Init(center, LIBRARY_INNER_RADIUS, LIBRARY_OUTER_RADIUS, 6);
	m_CombatCtrl.SetArcType(ARC_TYPE_LIBRARY);
	m_CombatCtrl.SetArc(45.0f, 135.0f);
	m_CombatCtrl.SetNumHighlightSegments(1);
	m_CombatCtrl.ShowOutlines(LTFALSE);

	m_DefenseCtrl.Init(center, LIBRARY_INNER_RADIUS, LIBRARY_OUTER_RADIUS, 6);
	m_DefenseCtrl.SetArcType(ARC_TYPE_LIBRARY);
	m_DefenseCtrl.SetArc(165.0f, 255.0f);
	m_DefenseCtrl.SetNumHighlightSegments(1);
	m_DefenseCtrl.ShowOutlines(LTFALSE);

	m_UtilityCtrl.Init(center, LIBRARY_INNER_RADIUS, LIBRARY_OUTER_RADIUS, 6);
	m_UtilityCtrl.SetArcType(ARC_TYPE_LIBRARY);
	m_UtilityCtrl.SetArc(285.0f, 15.0f);
	m_UtilityCtrl.SetNumHighlightSegments(1);
	m_UtilityCtrl.ShowOutlines(LTFALSE);

	m_nCombatSubs		= 0;
	m_nDefenseSubs		= 0;
	m_nUtilitySubs		= 0;

	m_nCombatLibSize	= 0;
	m_nDefenseLibSize	= 0;
	m_nUtilityLibSize	= 0;

	eScreenID eScreen = (eScreenID)m_nScreenID;
	char szText[256];

	// The bar on the servername piece shows the system name.
	m_pSysNameCtrl = AddTextItem("", 0, 0, g_pLayoutMgr->GetScreenCustomPoint(eScreen, "SysNamePos"), LTTRUE);
	m_pSysNameCtrl->Enable(LTFALSE);

	LoadSubroutineString(IDS_CLEAR_MEMORY, szText, sizeof(szText));
	m_pClearCtrl = AddTextItem(szText, CMD_CLEAR_MEMORY, 0,
		g_pLayoutMgr->GetScreenCustomPoint(eScreen, "ClearPos"));
	m_pClearCtrl->SetHelpID(IDS_HELP_CLEAR_MEMORY);

	LoadSubroutineString(IDS_SHOW_TOOLTIPS, szText, sizeof(szText));
	m_pToolTipTitleCtrl = AddTextItem(szText, 0, 0,
		g_pLayoutMgr->GetScreenCustomPoint(eScreen, "ToolTipTitlePos"), LTTRUE);
	m_pToolTipTitleCtrl->Enable(LTFALSE);

	m_bAlwaysShowToolTip = LTTRUE;
	m_bToolTipKeyDown = false;
	m_pToolTipToggle = AddToggle("", 0, 0, &m_bAlwaysShowToolTip,
		g_pLayoutMgr->GetScreenCustomPoint(eScreen, "ToolTipTogglePos"));
	LoadSubroutineString(IDS_TOOLTIPS_ALWAYS, szText, sizeof(szText));
	m_pToolTipToggle->SetOnString(szText);
	LoadSubroutineString(IDS_TOOLTIPS_WITH_TAB, szText, sizeof(szText));
	m_pToolTipToggle->SetOffString(szText);

	m_nToolTipColor = LayoutColor(eScreen, "ToolTipColor", SET_ARGB(0xFF, 135, 191, 255));
	uint32 nFrame = LayoutColor(eScreen, "ToolTipFrameColor", SET_ARGB(0xFF, 0, 0, 100));
	float fAlpha = g_pLayoutMgr->HasCustomValue(eScreen, "ToolTipAlpha") ?
		g_pLayoutMgr->GetScreenCustomFloat(eScreen, "ToolTipAlpha") : 0.85f;
	m_nToolTipFrameColor = (nFrame & 0x00FFFFFF) | ((uint32)(LTCLAMP(fAlpha, 0.0f, 1.0f) * 255.0f) << 24);
	m_fToolTipWidth = g_pLayoutMgr->HasCustomValue(eScreen, "ToolTipWidth") ?
		g_pLayoutMgr->GetScreenCustomFloat(eScreen, "ToolTipWidth") : 200.0f;
	m_nToolTipFontSize = g_pLayoutMgr->HasCustomValue(eScreen, "ToolTipFontSize") ?
		(uint8)g_pLayoutMgr->GetScreenCustomInt(eScreen, "ToolTipFontSize") : 14;
	m_nMouseX = 0;
	m_nMouseY = 0;

	return LTTRUE;
}

void CScreenSubroutines::ScreenDimsChanged()
{
	CBaseScreen::ScreenDimsChanged();

	m_SystemMemoryCtrl.ApplyScreenLayout();
	m_CombatCtrl.ApplyScreenLayout();
	m_DefenseCtrl.ApplyScreenLayout();
	m_UtilityCtrl.ApplyScreenLayout();
	for (int i = 0; i < (int)ARRAY_LEN(m_ProcCtrl); i++)
		m_ProcCtrl[i].ApplyScreenLayout();
	m_OptimizerCtrl.ApplyScreenLayout();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnFocus
//
//	PURPOSE:	Handle setup/cleanup as player enters and exits screen
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::OnFocus(LTBOOL bFocus)
{
	if (!bFocus && m_HelpPopup.IsVisible())
		m_HelpPopup.Close();
	if (bFocus)
	{
		m_bDoneIntro = false;
		m_bCloseKeyDown = false;
		m_bOpenKeyHeld = g_pLTClient->IsCommandOn(COMMAND_ID_SUBROUTINE_MENU) != LTFALSE;

		// Set the cursor mode to "pickup"
		m_eCursorMode = CursorPickup;
		m_SystemMemoryCtrl.SetNumHighlightSegments(-1);
		m_pHotSub	= LTNULL;
		m_pHotProc	= LTNULL;
		m_pHotStr	= LTNULL;
		m_pHotArc	= LTNULL;
		m_pCursorSub = LTNULL;
		m_eHotArrow = ARC_END_NONE;
		m_eHotArrowLib = FUNCTION_COMBAT;
		m_bToolTipKeyDown = false;
		m_bAlwaysShowToolTip = g_pProfileMgr->GetCurrentProfile()->m_bAlwaysShowToolTip;
		UpdateData(LTFALSE);
		m_bToolTipToggleWasOn = m_pToolTipToggle && m_pToolTipToggle->IsOn();
		m_nLastDropSegment = -1;
		UpdateSysName();
		CreateBuildNoteCount();
		ShowIntroControls(false);
		BuildMenuPieces();

		m_nSavedScreenGlow = GetConsoleInt("ScreenGlowEnable", 0);
		WriteConsoleInt("ScreenGlowEnable", 0);
		m_pScreenMgr->GetTransitionFXMgr()->ClearScreenHistory();
		m_pScreenMgr->GetTransitionFXMgr()->SetLooping(false);

		g_pCursorMgr->UseSprite("Interface\\cursor.dtx");
		g_pCursorMgr->UseGlowSprite("Interface\\cursor_glow.dtx");
		g_pCursorMgr->SetCenter(32,32);
	}
	else
	{
		// Only Escape compiles. Any other close cancels: the next open puts each
		// subroutine back in its compiled slot, as retail does.
		WriteConsoleInt("ScreenGlowEnable", m_nSavedScreenGlow);

		UpdateData(LTTRUE);
		CUserProfile * pProfile = g_pProfileMgr->GetCurrentProfile();
		if (pProfile->m_bAlwaysShowToolTip != m_bAlwaysShowToolTip)
		{
			pProfile->m_bAlwaysShowToolTip = m_bAlwaysShowToolTip;
			pProfile->Save();
		}
		KillHotInfo();

		DestroyMenuPieces();
		DestroyBuildNoteCount();
		m_pScreenMgr->GetTransitionFXMgr()->SetLooping(true);

		// Force arcs to wipe all their contents
		ClearScreen();
		char szNoFX[1] = "";
		g_pInterfaceMgr->SetMouseFX(szNoFX);
		g_pCursorMgr->UseSprite((CScreenSprite *)LTNULL);
		g_pCursorMgr->SetCenter(16,16);
	}

	CBaseScreen::OnFocus(bFocus);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::DestroyMenuPieces
//
//	PURPOSE:	Iterate through the array of models, and clean them up
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::DestroyMenuPieces()
{
	m_bPiecesBuilt = false;
	DestroyRatings();
	m_OptimizerCtrl.Term();
	for (int i = 0; i < 5; i++)
		m_ProcCtrl[i].Term();

	// iterate through m_ModelPieceArray and remove them, reset them and term them
	ModelPieceArray::iterator iter = m_ModelPieceArray.begin();
	while (iter != m_ModelPieceArray.end())
	{
		g_pInterfaceMgr->RemoveInterfaceSFX(*iter);
		(*iter)->Reset();
		(*iter)->Term();
		debug_delete(*iter);
		iter++;
	}
	m_ModelPieceArray.clear();
	m_ModelPieceInfo.clear();
	m_ModelPieceInIntro.clear();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::BuildMenuPieces
//
//	PURPOSE:	Request all of the BaseScaleFX used for this interface and
//				create them.
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::BuildMenuPieces()
{
	// Iterate through ScreenSubroutine and request all the pieces
	int iPieceNum = 0;

	char szAttName[30];
	char szPieceName[128] = "";

	// First step: spawn a series of clientfx for any procedurals that the player has
	ProceduralArray::iterator iter = m_ProcArray.begin();
	while (iter != m_ProcArray.end())
	{
		Procedural * pProc = *iter;
		if (pProc->szIntroFX[0])
		{
			// attempt to launch this introFX.  It's a fire-and-forget
			CLIENTFX_LINK IntroFX;
			INT_FX* pFX = g_pLayoutMgr->GetFX(pProc->szIntroFX);
			if (pFX)
			{
				g_pInterfaceMgr->AddInterfaceFX(&IntroFX, pFX->szFXName,pFX->vPos,false);
			}
		}
		++iter;
	}

	bool bFound = false;
	do
	{
		szPieceName[0] = 0;
		bFound = false;

		sprintf(szAttName,"Piece%d",iPieceNum);
		if (g_pLayoutMgr->HasCustomValue((eScreenID)m_nScreenID,szAttName))
		{
			bFound = true;
			g_pLayoutMgr->GetScreenCustomString((eScreenID)m_nScreenID,szAttName,szPieceName,128);

			INT_MENUPIECE * pPiece = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetMenuPiece(szPieceName);
			if (pPiece)
				CreateMenuPiece(pPiece);

		}
		iPieceNum++;
	} while (bFound);

	// The retail screen lists no browser in its pieces. Its code creates them by name.
	CreateBrowser("browser_top", m_CombatCtrl);
	CreateBrowser("browser_left", m_DefenseCtrl);
	CreateBrowser("browser_right", m_UtilityCtrl);

	m_bPiecesBuilt = true;
	CreateProceduralDocks();
	CreateOptimizer();
	CreateRatings();
}

// Retail creates the optimizer pieces by name when an optimizer opened the screen.
void CScreenSubroutines::CreateOptimizer()
{
	if (!((CTronInterfaceMgr*)g_pInterfaceMgr)->GetOptimizer())
		return;
	CTronLayoutMgr* pLayout = (CTronLayoutMgr*)g_pLayoutMgr;
	char szLive[] = "optimizer", szDead[] = "dead_optimizer", szBack[] = "optimizer_bg";
	HOBJECT hBack = CreateMenuPiece(pLayout->GetMenuPiece(szBack));
	HOBJECT hLive = CreateMenuPiece(pLayout->GetMenuPiece(szLive));
	HOBJECT hDead = CreateMenuPiece(pLayout->GetMenuPiece(szDead));
	m_OptimizerCtrl.Init(hLive, hDead, hBack);
}

// The screen can get its procedurals before or after it builds the hub.
void CScreenSubroutines::CreateProceduralDocks()
{
	for (int i = 0; i < 3; i++)
		CreateProceduralDock(i);
}

// Retail CSHELL.DLL 1004f040: the Slot of a procedural picks its base piece, on the
// hub socket skt_add_<n>, and the socket of the base that holds the other pieces.
void CScreenSubroutines::CreateProceduralDock(int iSlot)
{
	static const char * const s_aBasePiece[] = { "proc_left_base", "proc_right_base", "proc_bottom_base" };
	static const char * const s_aBaseSocket[] = { "skt_left", "skt_right", "skt_bottom" };

	if (!m_bPiecesBuilt || iSlot < 0 || iSlot > 2 || !m_ProcCtrl[iSlot].GetProc() || m_ProcCtrl[iSlot].HasObject())
		return;

	INT_MENUPIECE * pPiece = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetMenuPiece(const_cast<char *>(s_aBasePiece[iSlot]));
	HOBJECT hObj = pPiece ? CreateMenuPiece(pPiece) : LTNULL;
	if (!hObj)
	{
		g_pLTClient->CPrint("CScreenSubroutines: cannot create the procedural dock %s.", s_aBasePiece[iSlot]);
		return;
	}
	m_ProcCtrl[iSlot].AssociateHObject(hObj, s_aBaseSocket[iSlot]);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::CreateBrowser
//
//	PURPOSE:	Create the model of one library browser and attach the library to it
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::CreateBrowser(const char* szPieceName, CArcCtrl &libraryCtrl)
{
	INT_MENUPIECE * pPiece = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetMenuPiece((char*)szPieceName);
	if (!pPiece)
	{
		g_pLTClient->CPrint("ScreenSubroutines: layout has no menu piece %s.", szPieceName);
		return;
	}

	HOBJECT hObj = CreateMenuPiece(pPiece, false);
	if (!hObj)
	{
		g_pLTClient->CPrint("ScreenSubroutines: cannot create menu piece %s.", szPieceName);
		return;
	}

	libraryCtrl.AssociateHObject(hObj, LTNULL);
	SetPieceAnim(hObj, ANIM_HIDDEN);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::Escape
//
//	PURPOSE:	Escape, F1 and Back apply the new configuration, then close
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::Escape()
{
	if (ClosePendingHelp())
		return;
	g_pClientSoundMgr->PlaySoundLocal("compile");
	Compile();
	CBaseScreen::Escape();
}

// The engine stops command input while a screen is open, so F1 comes here as a key.
// The screen closes on the key up: if it closed on the key down, the F1 binding
// would see the held key when command input starts again, and open the screen again.
// The key repeat of the F1 press that opens the screen must not close it.
LTBOOL CScreenSubroutines::HandleKeyDown(int key, int rep)
{
	if (ClosePendingHelp())
		return LTTRUE;
	if (key == SDLK_TAB)
	{
		m_bToolTipKeyDown = true;
		return LTTRUE;
	}
	if (key == SDLK_F1)
	{
		if (!m_bOpenKeyHeld)
			m_bCloseKeyDown = true;
		return LTTRUE;
	}
	return CBaseScreen::HandleKeyDown(key, rep);
}

LTBOOL CScreenSubroutines::HandleKeyUp(int key)
{
	if (key == SDLK_TAB)
	{
		m_bToolTipKeyDown = false;
		return LTTRUE;
	}
	if (key == SDLK_F1)
	{
		if (m_bCloseKeyDown)
		{
			m_bCloseKeyDown = false;
			Escape();
		}
		m_bOpenKeyHeld = false;
		return LTTRUE;
	}
	return CBaseScreen::HandleKeyUp(key);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnCommand
//
//	PURPOSE:	Handle incoming commands from controls
//
// ----------------------------------------------------------------------- //

uint32 CScreenSubroutines::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	if (dwCommand == CMD_CLEAR_MEMORY)
	{
		ClearMemory();
		return 1;
	}
	return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
};


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::UpdateMenuPieces
//
//	PURPOSE:	End the intro at the end of the "show" animation of the hub
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::UpdateMenuPieces()
{
	if (m_bDoneIntro)
		return;

	CTransitionFXMgr * pMgr = m_pScreenMgr->GetTransitionFXMgr();
	if (pMgr->HasTransitionFX() && pMgr->IsTransitionComplete())
		pMgr->EndTransition();

	// Retail ends the intro when the "show" animation of the hub is done.
	HOBJECT hHub = FindPieceObject("sub_hub");
	if (hHub && !IsPieceAnimDone(hHub))
		return;

	m_bDoneIntro = true;
	ShowIntroControls(true);
	// Retail 1007ea54: the rating names show at the end of the intro.
	if (AreRatingsActive())
	{
		for (int i = 0; i < NUM_RATINGS; i++)
			m_RatingCtrl[i].ShowText();
	}
	// Retail 1007ea86: the duplicate dialog opens at the end of the intro.
	if (m_pDuplicateOwned && m_pDuplicateNew)
		m_DuplicateDlg.Open(m_pDuplicateOwned, m_pDuplicateNew->eVersion, m_pDuplicateNew->eState == SUBSTATE_CORRUPT);
	if (m_nPendingHelpId)
	{
		m_HelpPopup.Show(m_nPendingHelpId, m_nPendingHelpPopup, m_sPendingHelpImage.c_str());
		m_nPendingHelpId = 0;
	}
	if (hHub)
		SetPieceAnim(hHub, ANIM_SHOWN);

	// Retail shows the browsers only now. Before, the hub does not cover them yet.
	ShowPiece(m_CombatCtrl.GetHObject());
	ShowPiece(m_DefenseCtrl.GetHObject());
	ShowPiece(m_UtilityCtrl.GetHObject());

	m_SystemMemoryCtrl.ShowSprites(true);
	m_SystemMemoryCtrl.SetLibraryState(LIB_STATE_CLOSED);

	m_CombatCtrl.SetLibraryState(LIB_STATE_CLOSED);

	m_DefenseCtrl.SetLibraryState(LIB_STATE_CLOSED);

	m_UtilityCtrl.SetLibraryState(LIB_STATE_CLOSED);
}

void CScreenSubroutines::ShowPiece(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_ModelPieceArray.size(); ++i)
	{
		if (hObj && m_ModelPieceArray[i]->GetObject() == hObj)
		{
			g_pInterfaceMgr->AddInterfaceSFX(m_ModelPieceArray[i], IFX_WORLD);
			return;
		}
	}
}

// Retail shows these controls at the end of the intro.
void CScreenSubroutines::ShowIntroControls(bool bShow)
{
	CLTGUICtrl * aCtrls[] = { m_pSysNameCtrl, m_pClearCtrl, m_pToolTipTitleCtrl, m_pToolTipToggle };
	for (CLTGUICtrl * pCtrl : aCtrls)
	{
		if (pCtrl)
			pCtrl->Show(bShow ? LTTRUE : LTFALSE);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::Render
//
//	PURPOSE:	Render any ClientFX, GUI controls, and the arc controls
//
// ----------------------------------------------------------------------- //

LTBOOL CScreenSubroutines::Render(HSURFACE hDestSurf)
{
	UpdatePieceAnimsAndParents();

	m_SystemMemoryCtrl.Render();
	m_OptimizerCtrl.Update();
	UpdateRatings();
	PlayToolTipToggleSound();
	if (IsOptimizerHot() && m_OptimizerCtrl.IsUsed() != m_bOptimizerTipUsed)
	{
		KillHotInfo();
		BuildHotOptimizerInfo();
	}

	// render procedural controls
	for (int i = 0; i < 5; i++)
	{
		m_ProcCtrl[i].Render();
	}

	if (!m_bDoneIntro)	
		UpdateMenuPieces(); // See if any models need to be made visible
	else
		UpdateLibraries(); // set any animations on the three browsers

	LTBOOL lResult = CBaseScreen::Render(hDestSurf);

	if (!m_bDoneIntro)
		return lResult;

	m_CombatCtrl.Render();
	m_DefenseCtrl.Render();
	m_UtilityCtrl.Render();
	RenderBuildNoteCount();
	if (m_bRatingsCreated)
	{
		for (int i = 0; i < NUM_RATINGS; i++)
			m_RatingCtrl[i].Render();
	}

	ShowHotInfo();

	if (m_HelpPopup.IsVisible())
	{
		m_HelpPopup.Update();
		m_HelpPopup.Draw();
	}
	m_DuplicateDlg.Render();

    return lResult;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnMouseMove
//
//	PURPOSE:	Pass on any mouse updates to the relevant controls
//
// ----------------------------------------------------------------------- //

LTBOOL CScreenSubroutines::OnMouseMove(int x, int y)
{
	m_nMouseX = x;
	m_nMouseY = y;

	// Retail 1007f149: the open duplicate dialog takes the mouse.
	if (m_DuplicateDlg.IsOpen())
	{
		m_DuplicateDlg.OnMouseMove(x, y);
		return LTTRUE;
	}

	// Retail 1007f050: nothing is hot during the intro.
	if (!m_bDoneIntro)
	{
		m_pHotArc = LTNULL;
		m_pHotSub = LTNULL;
		m_pHotProc = LTNULL;
		m_eHotArrow = ARC_END_NONE;
		return LTTRUE;
	}
	bool bOldOptimizerHot = IsOptimizerHot();
	m_OptimizerCtrl.OnMouseMove(x, y, m_pCursorSub);
	bool bOptimizerHot = IsOptimizerHot();
	bool bOptimizerChanged = bOptimizerHot != bOldOptimizerHot;
	PlayerSubroutine * pOldSub	= m_pHotSub;
	CArcCtrl * pOldArc			= m_pHotArc;
	Procedural * pOldProc		= m_pHotProc;
	int iActiveSegment = 0;

	m_pHotArc = LTNULL;
	m_pHotSub = LTNULL;
	m_pHotProc = LTNULL;

	for (int i = 0; i < 5; i++)
	{
		m_ProcCtrl[i].OnMouseMove(x,y, m_pCursorSub);
		if (!m_pHotProc)
		{
			if (m_ProcCtrl[i].IsHot())
			{
				m_pHotProc = m_ProcCtrl[i].GetProc();
			}
		}
	}
	// 1.  Send the mouse move to the system memory and any open libraries
	//     Note which arc the mouse is over

	m_SystemMemoryCtrl.OnMouseMove(x,y);
	if (m_SystemMemoryCtrl.IsHot())
	{
		m_pHotArc = &m_SystemMemoryCtrl;
	}
	PlayMemoryHoverSound();

	// Optional update to CombatCtrl
	if (m_CombatCtrl.GetLibraryState() == LIB_STATE_OPEN || m_eCursorMode == CursorPickup)
	{
		m_CombatCtrl.OnMouseMove(x,y);
		if (m_CombatCtrl.IsHot())
		{
			m_pHotArc = &m_CombatCtrl;
		}
	}

	// Optional update to DefenseCtrl
	if (m_DefenseCtrl.GetLibraryState() == LIB_STATE_OPEN || m_eCursorMode == CursorPickup)
	{
		m_DefenseCtrl.OnMouseMove(x,y);
		if (m_DefenseCtrl.IsHot())
		{
			m_pHotArc = &m_DefenseCtrl;
		}
	}

	// Optional update to UtilityCtrl
	if (m_UtilityCtrl.GetLibraryState() == LIB_STATE_OPEN || m_eCursorMode == CursorPickup)
	{
		m_UtilityCtrl.OnMouseMove(x,y);
		if (m_UtilityCtrl.IsHot())
		{
			m_pHotArc = &m_UtilityCtrl;
		}
	}

	// 2. If the mouse cursor is over an arc, then also note which subroutine
	//	  (if any) that the cursor is over.
	if (m_pHotArc)
	{
		iActiveSegment = m_pHotArc->GetActiveSegment();
		m_pHotSub = m_pHotArc->GetHotSub();
	}

	// The rotation arrows sit at the ends of an open library. The library stays open
	// while the mouse is on one of its arrows.
	ArcEnd eOldArrow = m_eHotArrow;
	SubFunction eOldArrowLib = m_eHotArrowLib;
	m_eHotArrow = ARC_END_NONE;
	if (!m_pHotArc)
	{
		for (int iLib = FUNCTION_COMBAT; iLib <= FUNCTION_UTILITY; iLib++)
		{
			CArcCtrl * pLib = GetLibraryCtrl((SubFunction)iLib);
			if (pLib->GetLibraryState() != LIB_STATE_OPEN)
				continue;

			ArcEnd eEnd = pLib->HitArcEnd(x, y, LIBRARY_ARROW_DEGREES);
			if (eEnd != ARC_END_NONE)
			{
				m_eHotArrow = eEnd;
				m_eHotArrowLib = (SubFunction)iLib;
				m_pHotArc = pLib;
				break;
			}
		}
	}
	bool bArrowChanged = (m_eHotArrow != eOldArrow) ||
		(m_eHotArrow != ARC_END_NONE && m_eHotArrowLib != eOldArrowLib);

	// 3. Update the browser libraries.  If one was open and needs to be closed
	//    then close it.  If a new one needs to be opened, then open it.

	if (pOldArc != m_pHotArc)
	{
		// There has been a change in "hotness".  See if a library needs to be closed
		if (pOldArc && pOldArc != &m_SystemMemoryCtrl)
		{
			// it's one of the three browsers.  If we're in "pickup mode" then close
			// the browser.  If we're carrying a subroutine, then the only browser open
			// is the one that needs to stay open anyhow.
			if (m_eCursorMode == CursorPickup)
			{
				// Close the library.  Determine which one it is.
				CloseLibrary(pOldArc);
			}
		}

		if (m_pHotArc && m_pHotArc != &m_SystemMemoryCtrl)
		{
			if (m_eCursorMode == CursorPickup)
			{
				OpenLibrary(m_pHotArc);
			}
		}
	}

	bool bRatingChanged = OnRatingsMouseMove(x, y);
	if (m_pHotSub != pOldSub || m_pHotProc != pOldProc || bArrowChanged || bOptimizerChanged || bRatingChanged)
	{
		KillHotInfo();

		// The heat has changed.
		if (bOptimizerHot)
		{
			BuildHotOptimizerInfo();
		}
		else if (m_eHotArrow != ARC_END_NONE)
		{
			BuildHotArrowInfo();
		}
		else if (m_pHotSub && !m_pCursorSub)
		{
			if (m_pHotSub != pOldSub)
				PlaySubroutineSound("mouseover", "mouseover", m_pHotSub);
			// rebuild the "hot" window
			BuildHotSubInfo();
		}
		else if (m_pHotProc && !pOldProc)
		{
			BuildHotProcInfo();
		}
		else if (m_pHotRating || m_bPointsBarHot)
		{
			BuildHotRatingInfo();
		}
	}
	PlaceHotInfo();
	return CBaseScreen::OnMouseMove(x, y);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::ClearScreen
//
//	PURPOSE:	Clear up dynamic allocations, hide sprites, wipe the control
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::ClearScreen()
{
	m_nCombatSubs = 0;
	m_nDefenseSubs = 0;
	m_nUtilitySubs = 0;

	m_nCombatLibSize = 0;
	m_nDefenseLibSize = 0;
	m_nUtilityLibSize = 0;

	m_nCombatLibIndex = 0;
	m_nDefenseLibIndex = 0;
	m_nUtilityLibIndex = 0;

	// clear the arcctrls (call their build() functions)
	m_SystemMemoryCtrl.Build();
	m_CombatCtrl.Build();
	m_DefenseCtrl.Build();
	m_UtilityCtrl.Build();

	m_DuplicateDlg.Close();
	m_pDuplicateOwned = LTNULL;
	m_pDuplicateNew = LTNULL;
	m_SubArray.clear();
	m_ProcArray.clear();
	for (int i = 0; i < 5; i++)
		m_ProcCtrl[i].Term();
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::AddSubroutine
//
//	PURPOSE:	SubroutineMgr callback function.  Called for each subroutine
//				that needs to be added to system memory or a library when
//				g_pSubroutineMgr->PopulateSubroutineScreen() is called.
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::AddSubroutine(PlayerSubroutine * pSubroutine)
{
	NoteDuplicate(pSubroutine);
	m_SubArray.push_back(pSubroutine);
	pSubroutine->nTempSlot = pSubroutine->nSlot;

	// note if a procedural is working on the subroutine.  Procedurals will have
	// already arrived at this stage, so if we find a procedural that is working
	// on this subroutine, hide the icon.

	TronSubroutine * pTsub = pSubroutine->pTronSubroutine;

	if (pSubroutine->eState == SUBSTATE_DELETED) // this subroutine has been "shredded".  Do not add it to the interface
	{
		pSubroutine->nTempSlot = 400;
		return;
	}
	// If it's in a library, determine where it should go
	else if (pSubroutine->nTempSlot < 0 || pSubroutine->nTempSlot >= 100)
	{
		if (pTsub->eFunction == FUNCTION_COMBAT)
		{
			pSubroutine->nTempSlot = 100 + m_nCombatSubs;
			// add to screen if visible
			if (m_nCombatSubs < 6)
			{
				m_CombatCtrl.OccupySegment(m_nCombatSubs, pSubroutine);
			}
			m_nCombatSubs++;
			m_nCombatLibSize++;
		}
		else if (pTsub->eFunction == FUNCTION_DEFENSE)
		{
			pSubroutine->nTempSlot = 200 + m_nDefenseSubs;
			// add to screen if visible
			if (m_nDefenseSubs < 6)
			{
				m_DefenseCtrl.OccupySegment(m_nDefenseSubs, pSubroutine);
			}
			m_nDefenseSubs++;
			m_nDefenseLibSize++;
		}
		else if (pTsub->eFunction == FUNCTION_UTILITY)
		{
			pSubroutine->nTempSlot = 300 + m_nUtilitySubs;
			// add to screen if visible
			if (m_nUtilitySubs < 6)
			{
				m_UtilityCtrl.OccupySegment(m_nUtilitySubs, pSubroutine);
			}
			m_nUtilitySubs++;
			m_nUtilityLibSize++;
		}
	}
	else
	{
		// it's in system memory.  Place it, and add a blank spot to the library
		if (pTsub->eFunction == FUNCTION_COMBAT)
		{
			m_nCombatLibSize++;
		}
		else if (pTsub->eFunction == FUNCTION_DEFENSE)
		{
			m_nDefenseLibSize++;
		}
		else if (pTsub->eFunction == FUNCTION_UTILITY)
		{
			m_nUtilityLibSize++;
		}
		m_SystemMemoryCtrl.SetNumHighlightSegments(3 - (int)(pSubroutine->eVersion));
		m_SystemMemoryCtrl.OccupySegment(pSubroutine->nTempSlot, pSubroutine);
		m_SystemMemoryCtrl.SetNumHighlightSegments(-1);
	}
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::AddProcedural
//
//	PURPOSE:	SubroutineMgr callback function.  Called for each procedural
//				that needs to be added to the subroutine screen when
//				g_pSubroutineMgr->PopulateSubroutineScreen() is called.
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::AddProcedural(Procedural * pProcedural)
{
	// This will be an array of 5 items
	m_ProcArray.push_back(pProcedural);

	int iSlot = pProcedural->iProcSlot;

	ASSERT(iSlot >= 0 && iSlot <= 4);

	// Hook the control to its procedural
	// NOTE that we want to hook the procedural to the control only if the player has it.
	// If the player does not, then we initialize with LTNULL, which attaches the empty model/skin
	m_ProcCtrl[iSlot].Init(pProcedural);
	CreateProceduralDock(iSlot);

}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::Compile
//
//	PURPOSE:	Takes all current information about the system memory and
//				sends it back to the SubroutineMgr.
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::Compile()
{
	// iterate through and tell g_pSubroutineMgr about what subroutine is
	// where.
	g_pSubroutineMgr->ClearPlayerSubroutines();
	PlayerSubroutineArray::iterator iter = m_SubArray.begin();
	while (iter != m_SubArray.end())
	{
		PlayerSubroutine *pSub = *iter;
		pSub->nSlot = pSub->nTempSlot;
		if (pSub->nSlot == 400) // this is a shredded sub??
		{
			if (pSub->eState == SUBSTATE_OKAY) // was it shredded on this session?
			{
				pSub->eState = SUBSTATE_DELETED;
				// TODO send a message to screen that this subroutine was shredded
			}
		}
		g_pSubroutineMgr->AddPlayerSubroutine(pSub);
		iter++;
	}

	// Retail 1007fc49: the screen gives the points and the ratings back before the compile.
	if (m_bRatingsCreated && g_pRatingMgr)
	{
		g_pRatingMgr->SetPoints(m_PointsBar.GetPoints());
		for (int i = 0; i < NUM_RATINGS; i++)
			g_pRatingMgr->SetPerformanceRating(m_RatingCtrl[i].GetRating(), m_RatingCtrl[i].GetValue());
		if (getenv("LT_DEBUG_RATINGS"))
			g_pLTClient->CPrint("LTRATINGS compile %d %d %d %d %d points %d", m_RatingCtrl[0].GetValue(), m_RatingCtrl[1].GetValue(),
				m_RatingCtrl[2].GetValue(), m_RatingCtrl[3].GetValue(), m_RatingCtrl[4].GetValue(), m_PointsBar.GetPoints());
	}
	g_pSubroutineMgr->Compile();
}

void CScreenSubroutines::PickupSubroutine(PlayerSubroutine * pSub)
{
	// Sanity Chex
	if (!pSub)
		return;

	if (!pSub->pTronSubroutine)
		return;

	if (pSub->pTronSubroutine->eFunction == FUNCTION_BASECODE)
		return;

	m_pCursorSub = pSub;
	PlaySubroutineSound("pickup_subroutine", "pickup", pSub);
	SetCursorMode(CursorSubroutineDrop);

	// Pickup from sysmem?
	if (pSub->nTempSlot >= 0 && pSub->nTempSlot < 100)
	{
		// Special case for Bad Blocks.  Just hide the icon on the subroutine
		// instead of clearing memory.
		if (pSub->pTronSubroutine->eFunction == FUNCTION_BADBLOCK)
		{
			m_SystemMemoryCtrl.ShowIcon(pSub->nTempSlot, false);
		}
		else
		{
			m_SystemMemoryCtrl.ClearSegment(m_pHotSub->nTempSlot);
		}

		// Pickup triggers opening and closing of libraries.
		CloseLibrary(&m_CombatCtrl);
		CloseLibrary(&m_DefenseCtrl);
		CloseLibrary(&m_UtilityCtrl);
		
		switch (m_pHotSub->pTronSubroutine->eFunction)
		{
		case FUNCTION_COMBAT:
			OpenLibrary(&m_CombatCtrl);
			break;

		case FUNCTION_DEFENSE:
			OpenLibrary(&m_DefenseCtrl);
			break;

		case FUNCTION_UTILITY:
			OpenLibrary(&m_UtilityCtrl);
			break;

		default:
			break;
		}
	}

	// Pickup was from a library.  No change to open/close states
	else if (pSub->nTempSlot >= 100 && pSub->nTempSlot < 400)
	{
		RefreshLibrary(pSub->pTronSubroutine->eFunction, LTNULL, pSub);
	}

	// Set the drop cursor size, and change state
	m_SystemMemoryCtrl.SetNumHighlightSegments(3 - int(m_pHotSub->eVersion));
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnPickupClick
//									OnAdditiveClick
//									OnSubroutineClick
//									OnPickupRClick
//									OnAdditiveRClick
//									OnSubroutineRClick
//
//	PURPOSE:	Handlers for clicking left and right mouse buttons in each
//				of the three cursor states
//
// ----------------------------------------------------------------------- //

// left-click in pickup mode
void CScreenSubroutines::OnPickupClick(int x, int y)
{
	// Clicked on a subroutine in a browser or system memory
	if (m_pHotSub)
	{
		if (m_pHotSub->pTronSubroutine->eFunction != FUNCTION_BASECODE)
		{
			PickupSubroutine(m_pHotSub);

			if (m_pHotArc)
				m_pHotArc->OnMouseMove(x, y);

			// The spot that the mouse was over is now empty, so update hot text to reflect this change
			KillHotInfo();
			m_pHotSub = LTNULL;

			return;
		}
	}

	// Clicked on a procedural
	else if (m_pHotProc)
	{
		// Procedural was working on a subroutine?
		if (m_pHotProc->pSub)
		{
			// pick up sub
			// disconnect from proc
			// update hot text
		}
	}

	// TODO clicked on an additive
	// TODO clicked on an arrow for a performance rating
	else
	{
		//  anywhere else, drop to base class
		CBaseScreen::OnLButtonDown(x,y);
	}
}

// left click in additive dragging mode
void CScreenSubroutines::OnAdditiveClick(int x, int y)
{
}

// left click in subroutine dragging mode
void CScreenSubroutines::OnSubroutineClick(int x, int y)
{
	// Dropping on the optimizer: the subroutine goes up one build and back to its slot.
	if (m_OptimizerCtrl.IsActive() && m_OptimizerCtrl.IsHot())
	{
		if (!m_OptimizerCtrl.CanAccept(m_pCursorSub))
			return;
		g_pClientSoundMgr->PlaySoundLocal("dropinto");
		m_OptimizerCtrl.Optimize(m_pCursorSub);
		((CTronInterfaceMgr*)g_pInterfaceMgr)->SetOptimizerUsed();
		PutSubroutineBack(true);
		SetCursorMode(CursorPickup);
		return;
	}

	// Dropping on a procedural?
	if (m_pHotProc)
	{
		// Dismiss if this procedural won't work on the current cursor/subroutine
		if (!g_pSubroutineMgr->CanProcHookSub(m_pHotProc, m_pCursorSub))
		{
			g_pClientSoundMgr->PlaySoundLocal("cantdrop");
			return;
		}

		for (int i = 0; i < 5; i++)
		{
			if (m_ProcCtrl[i].GetProc() == m_pHotProc)
			{
				m_ProcCtrl[i].AddSub(m_pCursorSub);
			}
		}

		g_pSubroutineMgr->HookProcToSub(m_pHotProc, m_pCursorSub);
		g_pClientSoundMgr->PlaySoundLocal("dropintoprocedural");

		// drop the subroutine back where it came from, unless it was a bad block.
		// If it was a bad block, then we technically never picked it up.
		if (m_pCursorSub->eState != SUBSTATE_UNUSABLE)
		{
			PutSubroutineBack(false);
		}

		SetCursorMode(CursorPickup);
		
		// close the library associated with this subroutine
		CloseLibrary(&m_CombatCtrl);
		CloseLibrary(&m_DefenseCtrl);
		CloseLibrary(&m_UtilityCtrl);

		return;
	}

	if (m_SystemMemoryCtrl.IsOnMe(x,y))
	{
		// Easy exit case first.  If the player is holding a bad block, then the only
		// place that they can drop it is back on itself.
		if (m_pCursorSub->eState == SUBSTATE_UNUSABLE)
		{
			if (m_SystemMemoryCtrl.GetActiveSegment() == m_pCursorSub->nTempSlot)
			{
				PutSubroutineBack();
				SetCursorMode(CursorPickup);
			}
			else
				g_pClientSoundMgr->PlaySoundLocal("cantdrop");
			return;
		}

		PlayerSubroutine * pOccupied = LTNULL;
		if (!CanDropInMemory(m_SystemMemoryCtrl.GetActiveSegment(), pOccupied))
		{
			g_pClientSoundMgr->PlaySoundLocal("cantdrop");
			return;
		}

		// Note where the new sub should drop.  Do this here because clearing a segment
		// will also set ActiveSegment to -1
		m_pCursorSub->nTempSlot = m_SystemMemoryCtrl.GetActiveSegment();

		// if there was a single occupancy, remove it from system memory
		if (pOccupied)
		{
			m_SystemMemoryCtrl.ClearSegment(pOccupied->nTempSlot);
		}

		m_SystemMemoryCtrl.OccupySegment(m_pCursorSub->nTempSlot, m_pCursorSub);
		g_pClientSoundMgr->PlaySoundLocal("dropinto");
		SetCursorMode(CursorPickup);
		CloseLibrary(&m_CombatCtrl);
		CloseLibrary(&m_DefenseCtrl);
		CloseLibrary(&m_UtilityCtrl);

		// Was a swap? Set cursor back to "sub drop" mode
		if (pOccupied)
		{
			m_pCursorSub = pOccupied;
			m_pCursorSub->nTempSlot = -1;
			SetCursorMode(CursorSubroutineDrop);
			m_SystemMemoryCtrl.SetNumHighlightSegments(3 - m_pCursorSub->eVersion);

			if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_COMBAT)
				OpenLibrary(&m_CombatCtrl);
			else if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_DEFENSE)
				OpenLibrary(&m_DefenseCtrl);
			else if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_UTILITY)
				OpenLibrary(&m_UtilityCtrl);
		}
		return;
	}

	//  on the optimizer
	//    ????????????????????
	// PutSubroutineBack()?
	//    Drop the subroutine back where it was, with the optimizer pointing to it...

	if (m_CombatCtrl.IsOnMe(x,y) && m_CombatCtrl.GetLibraryState() == LIB_STATE_OPEN)
	{
		int iSlot = m_CombatCtrl.GetActiveSegment();
		PlayerSubroutine * pSub = m_CombatCtrl.GetHotSub();

		// If over another subroutine, swap it
		if (pSub)
		{
			m_CombatCtrl.ClearSegment(iSlot);
		}
		// drop the subroutine in this slot
		m_pCursorSub->nTempSlot = 100 + m_nCombatLibIndex + iSlot;

		m_CombatCtrl.OccupySegment(iSlot, m_pCursorSub);
		g_pClientSoundMgr->PlaySoundLocal("dropintolibrary");
		SetCursorMode(CursorPickup);
		if (pSub)
		{
			m_pCursorSub = pSub;
			pSub->nTempSlot = -1;
			SetCursorMode(CursorSubroutineDrop);
			m_SystemMemoryCtrl.SetNumHighlightSegments(3 - pSub->eVersion);
		}
		return;
	}

	if (m_DefenseCtrl.IsOnMe(x,y) && m_DefenseCtrl.GetLibraryState() == LIB_STATE_OPEN)
	{
		int iSlot = m_DefenseCtrl.GetActiveSegment();
		PlayerSubroutine * pSub = m_DefenseCtrl.GetHotSub();

		// If over another subroutine, swap it
		if (pSub)
		{
			m_DefenseCtrl.ClearSegment(iSlot);
		}
		// drop the subroutine in this slot
		m_pCursorSub->nTempSlot = 200 + m_nDefenseLibIndex + iSlot;

		m_DefenseCtrl.OccupySegment(iSlot, m_pCursorSub);
		g_pClientSoundMgr->PlaySoundLocal("dropintolibrary");
		SetCursorMode(CursorPickup);
		if (pSub)
		{
			m_pCursorSub = pSub;
			pSub->nTempSlot = -1;
			SetCursorMode(CursorSubroutineDrop);
			m_SystemMemoryCtrl.SetNumHighlightSegments(3 - pSub->eVersion);
		}
		return;
	}

	if (m_UtilityCtrl.IsOnMe(x,y) && m_UtilityCtrl.GetLibraryState() == LIB_STATE_OPEN)
	{
		int iSlot = m_UtilityCtrl.GetActiveSegment();
		PlayerSubroutine * pSub = m_UtilityCtrl.GetHotSub();

		// If over another subroutine, swap it
		if (pSub)
		{
			m_UtilityCtrl.ClearSegment(iSlot);
		}
		// drop the subroutine in this slot
		m_pCursorSub->nTempSlot = 300 + m_nUtilityLibIndex + iSlot;

		m_UtilityCtrl.OccupySegment(iSlot, m_pCursorSub);
		g_pClientSoundMgr->PlaySoundLocal("dropintolibrary");
		SetCursorMode(CursorPickup);
		if (pSub)
		{
			m_pCursorSub = pSub;
			pSub->nTempSlot = -1;
			SetCursorMode(CursorSubroutineDrop);
			m_SystemMemoryCtrl.SetNumHighlightSegments(3 - pSub->eVersion);
		}
		return;
	}
	//  anywhere else
	//    cancel
}

// right click in pickup mode
void CScreenSubroutines::OnPickupRClick(int x, int y)
{
	// over an active procedural, cancel procedural
	if (m_pHotProc)
	{
		PlayerSubroutine * pSub = m_pHotProc->pSub;

		if (pSub)
		{
			for (int i = 0; i < 5; i++)
			{
				if (m_ProcCtrl[i].GetProc() == m_pHotProc)
				{
					m_ProcCtrl[i].RemoveSub();
				}
			}
			g_pSubroutineMgr->HookProcToSub(m_pHotProc, LTNULL);
			m_pCursorSub = pSub;
			PutSubroutineBack();
		}
		return;
	}

	// over a subroutine, if a procedural is working on it, disconnect the procedural	
	if (m_pHotSub)
	{
		Procedural * pProc = g_pSubroutineMgr->WhoHookedToSub(m_pHotSub);
		if (pProc)
		{
			g_pSubroutineMgr->HookProcToSub(pProc, LTNULL);
			return;
		}

		// A right click moves a subroutine between a library and system memory.
		// Byte's help text 12112 tells the player to do this.
		PlayerSubroutine * pSub = m_pHotSub;
		bool bMoved = false;
		if (pSub->nTempSlot >= 100 && pSub->nTempSlot < 400)
		{
			bMoved = InstallInFreeMemory(pSub);
		}
		else if (pSub->nTempSlot >= 0 && pSub->nTempSlot < 100 &&
				 pSub->pTronSubroutine->eFunction != FUNCTION_BADBLOCK &&
				 pSub->pTronSubroutine->eFunction != FUNCTION_BASECODE)
		{
			UninstallToLibrary(pSub);
			bMoved = true;
		}

		if (bMoved)
		{
			KillHotInfo();
			m_pHotSub = LTNULL;
			if (m_pHotArc)
			{
				m_pHotArc->OnMouseMove(-1, -1);
				m_pHotArc->OnMouseMove(x, y);
			}
		}
	}
	//  anywhere else
	//    cancel
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::InstallInFreeMemory
//
//	PURPOSE:	Move a library subroutine to the first free run of system
//				memory that is long enough for its build
//
// ----------------------------------------------------------------------- //

bool CScreenSubroutines::InstallInFreeMemory(PlayerSubroutine * pSub)
{
	const int nSegments = 24;
	int nSize = 3 - (int)pSub->eVersion;

	for (int nStart = 0; nStart < nSegments; ++nStart)
	{
		bool bFree = true;
		for (int i = 0; i < nSize && bFree; ++i)
		{
			if (m_SystemMemoryCtrl.GetSegmentObject((nStart + i) % nSegments))
				bFree = false;
		}
		if (!bFree)
			continue;

		pSub->nTempSlot = nStart;
		RefreshLibrary(pSub->pTronSubroutine->eFunction);
		m_SystemMemoryCtrl.SetNumHighlightSegments(nSize);
		m_SystemMemoryCtrl.OccupySegment(nStart, pSub);
		m_SystemMemoryCtrl.SetNumHighlightSegments(-1);
		return true;
	}

	g_pLTClient->CPrint("ScreenSubroutines: system memory has no free run of %d blocks for %s.",
		nSize, pSub->pTronSubroutine->szName);
	return false;
}

void CScreenSubroutines::UninstallToLibrary(PlayerSubroutine * pSub)
{
	m_SystemMemoryCtrl.ClearSegment(pSub->nTempSlot);
	pSub->nTempSlot = -1;

	PlayerSubroutine * pOldCursorSub = m_pCursorSub;
	m_pCursorSub = pSub;
	PutSubroutineBack();
	m_pCursorSub = pOldCursorSub;
}

// right click in additive dragging mode
void CScreenSubroutines::OnAdditiveRClick(int x, int y)
{
}

// right click in subroutine dragging mode
void CScreenSubroutines::OnSubroutineRClick(int x, int y)
{
	if (m_pHotArc)
	{
		m_pHotArc->OnMouseMove(-1,-1);
	}
	PutSubroutineBack();
	CloseLibrary(&m_CombatCtrl);
	CloseLibrary(&m_DefenseCtrl);
	CloseLibrary(&m_UtilityCtrl);
	SetCursorMode(CursorPickup);
	if (m_pHotArc)
	{
		m_pHotArc->OnMouseMove(x, y);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnLButtonDown
//
//	PURPOSE:	Handle presses of left mouse button
//
// ----------------------------------------------------------------------- //

LTBOOL CScreenSubroutines::OnLButtonDown(int x, int y)
{
	if (!m_bDoneIntro || ClosePendingHelp())
		return LTTRUE;
	if (m_DuplicateDlg.IsOpen())
	{
		OnDuplicateClick(x, y);
		return LTTRUE;
	}

	// Retail 10080bf0: a click on a rating row goes to the row first.
	if (m_pHotRating)
	{
		m_pHotRating->OnClick(x, y);
		KillHotInfo();
		BuildHotRatingInfo();
		PlaceHotInfo();
		return LTTRUE;
	}

	// Precedence goes to the library rotation buttons
	if (m_eHotArrow != ARC_END_NONE)
	{
		RotateLibrary(m_eHotArrowLib, m_eHotArrow == ARC_END_START);
		return LTTRUE;
	}

	switch (m_eCursorMode)
	{
	case CursorPickup:
		{
			OnPickupClick(x,y);
			return LTTRUE;
		}
		break;

	case CursorAdditiveDrop:
		{
			OnAdditiveClick(x,y);
			return LTTRUE;
		}

	case CursorSubroutineDrop:
		{
			OnSubroutineClick(x,y);
			return LTTRUE;
		}
		break;
	}

	// Should never reach this line
	ASSERT(0);
	return CBaseScreen::OnLButtonDown(x,y);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::OnRButtonDown
//
//	PURPOSE:	Handle presses of right mouse button
//
// ----------------------------------------------------------------------- //

LTBOOL CScreenSubroutines::OnRButtonDown(int x, int y)
{
	if (!m_bDoneIntro || ClosePendingHelp() || m_DuplicateDlg.IsOpen())
		return LTTRUE;

	switch (m_eCursorMode)
	{
	case CursorPickup:
		{
			OnPickupRClick(x,y);
			return LTTRUE;
		}
		break;

	case CursorAdditiveDrop:
		{
			OnAdditiveRClick(x,y);
			return LTTRUE;
		}
		break;

	case CursorSubroutineDrop:
		{
			OnSubroutineRClick(x,y);
			return LTTRUE;
		}
		break;
	}

	// Impossible case
	ASSERT(0);
	return CBaseScreen::OnRButtonDown(x,y);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::PutSubroutineBack
//
//	PURPOSE:	Find the appropriate place to put the subroutine attached
//				to the cursor
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::PutSubroutineBack(bool bKeepIcon)
{
	int i;

	if (!m_pCursorSub)
		return;

	if (m_pCursorSub->eState == SUBSTATE_UNUSABLE)
	{
		m_SystemMemoryCtrl.ShowIcon(m_pCursorSub->nTempSlot,true);
		return;
	}

	// first check the nSlot.  If it's 0-100, then our job is easy
	if (m_pCursorSub->nTempSlot >= 0 && m_pCursorSub->nTempSlot < 24)
	{
		m_SystemMemoryCtrl.OccupySegment(m_pCursorSub->nTempSlot, m_pCursorSub);
		if (bKeepIcon == false)
		{
			m_SystemMemoryCtrl.ShowIcon(m_pCursorSub->nTempSlot, false);
		}
		return;
	}

	// if not, then note the type
	bool bFilled[100];
	for (i = 0; i < 100; i++)
		bFilled[i] = false;

	int iOffset = 1000;
	if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_COMBAT)
		iOffset = 100;
	else if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_DEFENSE)
		iOffset = 200;
	else if (m_pCursorSub->pTronSubroutine->eFunction == FUNCTION_UTILITY)
		iOffset = 300;

	// iterate through all the subroutines of that type and mark their spots
	// as filled.
	PlayerSubroutineArray::iterator iter = m_SubArray.begin();
	while (iter != m_SubArray.end())
	{
		if (m_pCursorSub != *iter)
		{
			if (m_pCursorSub->pTronSubroutine->eFunction == (*iter)->pTronSubroutine->eFunction)
			{
				int nSlot = (*iter)->nTempSlot - iOffset;
				if (nSlot >= 0 && nSlot < 100)
					bFilled[nSlot] = true;
			}
		}
		iter++;
	}


	i = 0;
	// then go through the list bFilled until we find an open spot.
	// add the subroutine to the library in that spot.
	while (i < 100)
	{
		if (!bFilled[i])
		{
			m_pCursorSub->nTempSlot = i+iOffset;
			SubFunction eLib = m_pCursorSub->pTronSubroutine->eFunction;
			ScrollLibraryTo(eLib, i);
			RefreshLibrary(eLib, bKeepIcon ? LTNULL : m_pCursorSub);
			return;
		}
		i++;
	}
	m_pCursorSub->nTempSlot = -1;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::SetCursorMode
//
//	PURPOSE:	Handle state-change for the cursor
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::SetCursorMode(SubCursorMode mode)
{
	int i;

	// if old and new mode match, exit.
	if (m_eCursorMode == mode)
		return;

	// Do cleanup on the old mode
	switch (m_eCursorMode)
	{
	case CursorPickup:
		{
		// nothing to do here
		}
		break;

	case CursorAdditiveDrop:
		{
		}
		break;

	case CursorSubroutineDrop:
		{
			// restore the cursor and the mouse FX of the screen
			g_pCursorMgr->UseSprite("Interface\\cursor.dtx");
			g_pCursorMgr->UseGlowSprite("Interface\\cursor_glow.dtx");
			g_pCursorMgr->SetCenter(32,32);
			char szMouseFX[128] = "";
			g_pLayoutMgr->GetScreenMouseFX((eScreenID)m_nScreenID, szMouseFX, sizeof(szMouseFX));
			g_pInterfaceMgr->SetMouseFX(szMouseFX);

			// reactivate all procedurals
			// open all the libraries
			m_SystemMemoryCtrl.SetNumHighlightSegments(-1);

			// clear all "inactive" from libraries
			for (i = 0; i < 6; i++)
			{
				m_CombatCtrl.IgnoreSegment(i,false);
				m_DefenseCtrl.IgnoreSegment(i, false);
				m_UtilityCtrl.IgnoreSegment(i, false);
			}
		}
		break;

	default:
		{
		ASSERT(0);
		}
		break;
	}

	// Set up the new mode

	switch (mode)
	{
	case CursorPickup:
		{
			m_pCursorSub = LTNULL;
			// TODO set cursor to the default sprite
		}
		break;

	case CursorAdditiveDrop:
		{
		}
		break;

	case CursorSubroutineDrop:
		{
			// Retail CSHELL.DLL 10080ea0: the carried subroutine is its CursorFX on the
			// cursor, and the cursor sprite goes away.
			char szCursorFX[SUBROUTINE_MAX_NAME];
			if (m_pCursorSub->eState == SUBSTATE_FOREIGN)
			{
				SAFE_STRCPY(szCursorFX, "SUBICON_foreign");
			}
			else
			{
				SAFE_STRCPY(szCursorFX, m_pCursorSub->pTronSubroutine->szCursorFX);
			}
			if (!szCursorFX[0])
				g_pLTClient->CPrint("ScreenSubroutines: the subroutine %s has no CursorFX.", m_pCursorSub->pTronSubroutine->szName);
			g_pCursorMgr->UseSprite((CScreenSprite *)LTNULL);
			g_pInterfaceMgr->SetMouseFX(szCursorFX, true);
		}
		break;

	default:
		{
		ASSERT(0);
		}
		break;
	}
	m_eCursorMode = mode;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::RotateLibrary
//
//	PURPOSE:	Handle rotation of one of the three libraries
//
// ----------------------------------------------------------------------- //

void CScreenSubroutines::RotateLibrary(SubFunction lib, bool bClockwise)
{
	int * pOffset = GetLibraryOffset(lib);
	if (!pOffset)
	{
		g_pLTClient->CPrint("ScreenSubroutines: no library for function %d.", (int)lib);
		return;
	}

	// The first library slot is at the clockwise end of the arc.
	int nMaxOffset = LTMAX(0, GetLibrarySize(lib) - LIBRARY_SEGMENTS);
	int nOffset = *pOffset + (bClockwise ? 1 : -1);
	nOffset = LTCLAMP(nOffset, 0, nMaxOffset);
	if (nOffset == *pOffset)
		return;

	*pOffset = nOffset;
	RefreshLibrary(lib, LTNULL, (m_eCursorMode == CursorSubroutineDrop) ? m_pCursorSub : LTNULL);
}

CArcCtrl * CScreenSubroutines::GetLibraryCtrl(SubFunction eLib)
{
	switch (eLib)
	{
	case FUNCTION_COMBAT:	return &m_CombatCtrl;
	case FUNCTION_DEFENSE:	return &m_DefenseCtrl;
	case FUNCTION_UTILITY:	return &m_UtilityCtrl;
	default:				return LTNULL;
	}
}

int * CScreenSubroutines::GetLibraryOffset(SubFunction eLib)
{
	switch (eLib)
	{
	case FUNCTION_COMBAT:	return &m_nCombatLibIndex;
	case FUNCTION_DEFENSE:	return &m_nDefenseLibIndex;
	case FUNCTION_UTILITY:	return &m_nUtilityLibIndex;
	default:				return LTNULL;
	}
}

// The number of library slots: one for each subroutine of the function,
// also the installed ones, which keep an empty slot.
int CScreenSubroutines::GetLibrarySize(SubFunction eLib)
{
	int nBase = LibraryBase(eLib);
	int nSize = 0;
	PlayerSubroutineArray::iterator iter = m_SubArray.begin();
	for (; iter != m_SubArray.end(); ++iter)
	{
		PlayerSubroutine * pSub = *iter;
		if (pSub->pTronSubroutine->eFunction != eLib || pSub->nTempSlot == 400)
			continue;
		nSize++;
		if (pSub->nTempSlot >= nBase && pSub->nTempSlot < nBase + 100)
			nSize = LTMAX(nSize, pSub->nTempSlot - nBase + 1);
	}
	return nSize;
}

// Show the library subroutines that are in the visible part of the library.
// pHiddenIcon shows without its icon. pSkip does not show.
void CScreenSubroutines::RefreshLibrary(SubFunction eLib, PlayerSubroutine * pHiddenIcon,
										PlayerSubroutine * pSkip)
{
	CArcCtrl * pCtrl = GetLibraryCtrl(eLib);
	int * pOffset = GetLibraryOffset(eLib);
	if (!pCtrl || !pOffset)
		return;

	for (int i = 0; i < LIBRARY_SEGMENTS; i++)
		pCtrl->ClearSegment(i);

	int nBase = LibraryBase(eLib);
	PlayerSubroutineArray::iterator iter = m_SubArray.begin();
	for (; iter != m_SubArray.end(); ++iter)
	{
		PlayerSubroutine * pSub = *iter;
		if (pSub->pTronSubroutine->eFunction != eLib)
			continue;
		if (pSub->nTempSlot < nBase || pSub->nTempSlot >= nBase + 100)
			continue;
		if (pSub == pSkip)
			continue;

		int nSegment = pSub->nTempSlot - nBase - *pOffset;
		if (nSegment < 0 || nSegment >= LIBRARY_SEGMENTS)
			continue;

		pCtrl->OccupySegment(nSegment, pSub);
		if (pSub == pHiddenIcon)
			pCtrl->ShowIcon(nSegment, false);
	}
}

void CScreenSubroutines::ScrollLibraryTo(SubFunction eLib, int nLibrarySlot)
{
	int * pOffset = GetLibraryOffset(eLib);
	if (!pOffset)
		return;

	if (nLibrarySlot < *pOffset)
		*pOffset = nLibrarySlot;
	else if (nLibrarySlot >= *pOffset + LIBRARY_SEGMENTS)
		*pOffset = nLibrarySlot - LIBRARY_SEGMENTS + 1;
}

void CScreenSubroutines::UpdateLibraries()
{
	UpdateLibrary(m_CombatCtrl);
	UpdateLibrary(m_DefenseCtrl);
	UpdateLibrary(m_UtilityCtrl);
}

void CScreenSubroutines::UpdateLibrary(CArcCtrl &libraryCtrl)
{
	LibraryState eState = (LibraryState)libraryCtrl.GetLibraryState();
	if (eState != LIB_STATE_OPENING && eState != LIB_STATE_CLOSING)
		return;

	HOBJECT hObj = libraryCtrl.GetHObject();
	if (hObj && !IsPieceAnimDone(hObj))
		return;

	if (eState == LIB_STATE_OPENING)
	{
		libraryCtrl.SetLibraryState(LIB_STATE_OPEN);
		libraryCtrl.ShowSprites(true);
		SetPieceAnim(hObj, ANIM_SHOWN);
	}
	else
	{
		libraryCtrl.SetLibraryState(LIB_STATE_CLOSED);
		SetPieceAnim(hObj, ANIM_HIDDEN);
	}
}

bool CScreenSubroutines::IsLibrary(CArcCtrl * pCtrl)
{
	return (pCtrl == &m_CombatCtrl || pCtrl == &m_DefenseCtrl || pCtrl == &m_UtilityCtrl);
}

void CScreenSubroutines::OpenLibrary(CArcCtrl * pCtrl)
{
	if (!pCtrl || !IsLibrary(pCtrl))
		return;

	LibraryState eState = (LibraryState)pCtrl->GetLibraryState();
	if (eState == LIB_STATE_OPENING || eState == LIB_STATE_OPEN)
		return;

	// Without the browser model, the library opens at once.
	if (!SetPieceAnim(pCtrl->GetHObject(), ANIM_SHOW))
	{
		pCtrl->SetLibraryState(LIB_STATE_OPEN);
		pCtrl->ShowSprites(true);
		return;
	}
	pCtrl->SetLibraryState(LIB_STATE_OPENING);
	g_pClientSoundMgr->PlayInterfaceSound("interface\\subroutines\\snd\\slideout.wav");
}


void CScreenSubroutines::CloseLibrary(CArcCtrl * pCtrl)
{
	if (!pCtrl || !IsLibrary(pCtrl))
		return;

	if (m_pHotArc == pCtrl)
		return;

	pCtrl->ShowSprites(false);

	LibraryState eState = (LibraryState)pCtrl->GetLibraryState();
	if (eState == LIB_STATE_CLOSING || eState == LIB_STATE_CLOSED)
		return;

	HOBJECT hObj = pCtrl->GetHObject();
	if (eState == LIB_STATE_OPEN && SetPieceAnim(hObj, ANIM_HIDE))
	{
		pCtrl->SetLibraryState(LIB_STATE_CLOSING);
		return;
	}

	SetPieceAnim(hObj, ANIM_HIDDEN);
	pCtrl->SetLibraryState(LIB_STATE_CLOSED);
}


void CScreenSubroutines::BuildHotSubInfo()
{
	if (!m_pHotSub || !m_pHotSub->pTronSubroutine)
		return;

	const TronSubroutine * pSub = m_pHotSub->pTronSubroutine;
	const bool bForeign = (m_pHotSub->eState == SUBSTATE_FOREIGN);
	const int nVersion = LTCLAMP((int)m_pHotSub->eVersion, (int)VERSION_ALPHA, (int)VERSION_GOLD);

	Procedural * pProc = LTNULL;
	for (int i = 0; i < 5; i++)
	{
		if (m_ProcCtrl[i].GetProc() && m_ProcCtrl[i].GetProc()->pSub == m_pHotSub)
			pProc = m_ProcCtrl[i].GetProc();
	}

	char szText[512];
	std::string sTip = "<color 165 233 255>";
	LoadSubroutineString(bForeign ? IDS_SUB_UNKNOWN : pSub->nNameId, szText, sizeof(szText));
	sTip += szText;
	sTip += "\n";

	if (m_pHotSub->eState != SUBSTATE_UNUSABLE)
	{
		if (bForeign)
		{
			LoadSubroutineString(IDS_SUB_STATE_FOREIGN, szText, sizeof(szText));
			sTip += "<color 255 0 0>";
			sTip += szText;
			sTip += "\n";
		}
		else
		{
			if (m_pHotSub->eState == SUBSTATE_CORRUPT)
			{
				int nPercent = (int)(g_pSubroutineMgr->GetCorruptionFactor(m_pHotSub) * 100.0f);
				FormatRetailString(IDS_SUB_PERCENT_CORRUPT, szText, sizeof(szText), nPercent, 0);
				sTip += "<color 191 255 0>";
				sTip += szText;
				sTip += "\n";
			}
			LoadSubroutineString(IDS_SUB_BUILD_STATE, szText, sizeof(szText));
			sTip += szText;
			LoadSubroutineString(IDS_SUB_BUILD_ALPHA + nVersion, szText, sizeof(szText));
			sTip += szText;
			// Retail adds the string 3435 here when the build drains energy. CRES has no
			// string 3435, so retail adds nothing.
			sTip += "\n";
		}
	}

	if (pProc)
	{
		char szProcName[128];
		LoadSubroutineString(pProc->nNameId, szProcName, sizeof(szProcName));
		if (!FormatRetailText(IDS_SUB_WORKED_ON_BY, szText, sizeof(szText), szProcName))
			g_pLTClient->CPrint("ScreenSubroutines: retail string %d is missing.", IDS_SUB_WORKED_ON_BY);
		sTip += szText;
		// Retail adds the string 3431 with the progress here. CRES has no string 3431.
		sTip += "\n";
	}
	else
	{
		sTip += "<color 255 255 255>";
		if (bForeign)
		{
			LoadSubroutineString(IDS_SUB_MUST_PORT, szText, sizeof(szText));
			sTip += szText;
		}
		else
		{
			LoadSubroutineString(pSub->nDescriptionId, szText, sizeof(szText));
			sTip += szText;
			// The text of this build and of the better builds.
			for (int nBuild = nVersion; nBuild <= VERSION_GOLD; nBuild++)
			{
				if (!pSub->nBuildDescriptionId[nBuild])
					continue;
				LoadSubroutineString(pSub->nBuildDescriptionId[nBuild], szText, sizeof(szText));
				sTip += "\n";
				sTip += szText;
			}
		}
	}

	CreateHotStr(sTip.c_str());
}

void CScreenSubroutines::BuildHotArrowInfo()
{
	char szText[256];
	LoadSubroutineString(m_eHotArrow == ARC_END_START ? IDS_LIBRARY_ROTATE_CW : IDS_LIBRARY_ROTATE_CCW,
		szText, sizeof(szText));

	CreateHotStr(szText);
}

void CScreenSubroutines::BuildHotProcInfo()
{
	if (!m_pHotProc)
		return;

	char buf[1024];

	Procedural * pProc = m_pHotProc;

	char szName[128];
	char szDescription[512];
	LoadSubroutineString(pProc->nNameId, szName, sizeof(szName));
	LoadSubroutineString(pProc->nDescriptionId, szDescription, sizeof(szDescription));

	if (pProc->pSub)
	{
		char szSubName[128];
		LoadSubroutineString(pProc->pSub->pTronSubroutine->nNameId, szSubName, sizeof(szSubName));
		snprintf(buf, sizeof(buf), "%s\n\n%s\n\nWorking on %s (%d%%)",
				szName, szDescription, szSubName,
				(int)(pProc->pSub->fPercentDone * 100.0f));
	}
	else
	{
		snprintf(buf, sizeof(buf), "%s\n\n%s", szName, szDescription);
	}

	CreateHotStr(buf);
}

// Retail CSHELL.DLL 1007f744: one string before the use, one after.
void CScreenSubroutines::BuildHotOptimizerInfo()
{
	m_bOptimizerTipUsed = m_OptimizerCtrl.IsUsed();
	char buf[1024];
	LoadSubroutineString(m_bOptimizerTipUsed ? IDS_OPTIMIZER_USED : IDS_OPTIMIZER_UNUSED, buf, sizeof(buf));
	CreateHotStr(buf);
}

bool CScreenSubroutines::HasOptimizer() const
{
	return m_OptimizerCtrl.IsActive();
}

// The carried subroutine covers 3 - build segments from iSegment. It can swap with one
// subroutine, but not with a bad block. pOccupied gets the subroutine to swap.
bool CScreenSubroutines::CanDropInMemory(int iSegment, PlayerSubroutine *& pOccupied)
{
	pOccupied = LTNULL;
	if (!m_pCursorSub || iSegment < 0)
		return false;
	if (m_pCursorSub->eState == SUBSTATE_UNUSABLE)
		return iSegment == m_pCursorSub->nTempSlot;
	// Retail 100815d0: a foreign subroutine must be ported before it goes in memory.
	if (m_pCursorSub->eState == SUBSTATE_FOREIGN)
		return false;

	int numSegs = 3 - int(m_pCursorSub->eVersion);
	for (int i = 0; i < numSegs; i++)
	{
		int curSeg = (iSegment + i) % 24;
		PlayerSubroutine * pObj = (PlayerSubroutine *)m_SystemMemoryCtrl.GetSegmentObject(curSeg);
		if (!pObj)
			continue;
		if (pObj->eState == SUBSTATE_UNUSABLE)
			return false;
		if (pObj != pOccupied)
		{
			if (pOccupied)
				return false;
			pOccupied = pObj;
		}
	}
	return true;
}

// Retail CSHELL.DLL 1007f387: a carried subroutine on a new memory segment plays a yes or no sound.
void CScreenSubroutines::PlayMemoryHoverSound()
{
	if (!m_pCursorSub || m_eCursorMode == CursorPickup || !m_SystemMemoryCtrl.IsHot())
	{
		m_nLastDropSegment = -1;
		return;
	}
	int iSegment = m_SystemMemoryCtrl.GetActiveSegment();
	if (iSegment == m_nLastDropSegment)
		return;
	m_nLastDropSegment = iSegment;
	PlayerSubroutine * pOccupied = LTNULL;
	g_pClientSoundMgr->PlaySoundLocal(CanDropInMemory(iSegment, pOccupied) ?
		"mouseover_activememory_yes" : "mouseover_activememory_no");
}

// Retail CSHELL.DLL 1007e88c plays toggletooltips on the command of the toggle.
// The port toggle sends no command, so the screen looks for a change of its state.
void CScreenSubroutines::PlayToolTipToggleSound()
{
	if (!m_pToolTipToggle)
		return;
	bool bOn = m_pToolTipToggle->IsOn() != LTFALSE;
	if (bOn == m_bToolTipToggleWasOn)
		return;
	m_bToolTipToggleWasOn = bOn;
	g_pClientSoundMgr->PlaySoundLocal("toggletooltips");
}

bool CScreenSubroutines::IsOptimizerHot() const
{
	return m_OptimizerCtrl.IsActive() && m_OptimizerCtrl.IsHot();
}

bool CScreenSubroutines::IsToolTipVisible()
{
	if (!m_pHotStr)
		return false;
	if (m_pToolTipToggle && m_pToolTipToggle->IsOn())
		return true;
	return m_bToolTipKeyDown;
}

void CScreenSubroutines::ShowHotInfo()
{
	if (!IsToolTipVisible())
		return;

	g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
	g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ);
	g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
	g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
	g_pDrawPrim->SetColorOp(DRAWPRIM_NOCOLOROP);
	g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
	g_pDrawPrim->SetTexture(LTNULL);
	g_pDrawPrim->DrawPrim(m_ToolTipFrame, 5);

	m_pHotStr->SetColor(m_nToolTipColor);
	ApplyTextColorRuns(m_pHotStr, m_HotColorRuns);
	m_pHotStr->Render();
}

void CScreenSubroutines::CreateHotStr(const char* szText)
{
	std::string sPlain = StripTextColorTags(szText, m_HotColorRuns);
	float fScale = g_pInterfaceResMgr->GetYRatio();

	m_pHotStr = g_pLTClient->GetFontManager()->CreateFormattedPolyString(
		g_pInterfaceResMgr->GetFont(1), sPlain.c_str());
	m_pHotStr->SetCharScreenHeight((uint8)((float)m_nToolTipFontSize * fScale));
	m_pHotStr->SetAlignmentH(CUI_HALIGN_LEFT);
	m_pHotStr->SetWrapWidth((uint16)(m_fToolTipWidth * fScale));
	m_pHotStr->SetColor(m_nToolTipColor);
	m_bHotAnchor = false;
	PlaceHotInfo();
}

// Put the tooltip on the side of the mouse that is toward the screen center.
// The subroutine icons are screen sprites, which draw over the tooltip; the hub
// center has none.
void CScreenSubroutines::PlaceHotInfo()
{
	if (!m_pHotStr)
		return;

	float fScale = g_pInterfaceResMgr->GetYRatio();
	float fMargin = TOOLTIP_MARGIN * fScale;
	float fWidth, fHeight;
	m_pHotStr->GetDims(&fWidth, &fHeight);
	float fBoxW = fWidth + 2.0f * fMargin;
	float fBoxH = fHeight + 2.0f * fMargin;

	float fScreenW = (float)g_pInterfaceResMgr->GetScreenWidth();
	float fScreenH = (float)g_pInterfaceResMgr->GetScreenHeight();
	float x, y;
	if (m_bHotAnchor)
		PlaceAtAnchor(fBoxW, fBoxH, fScreenW, fScreenH, x, y);
	else
	{
		float fOffset = TOOLTIP_CURSOR_OFFSET * fScale;
		x = ((float)m_nMouseX > fScreenW * 0.5f) ? (float)m_nMouseX - fBoxW - fOffset * 0.5f
												 : (float)m_nMouseX + fOffset;
		y = ((float)m_nMouseY > fScreenH * 0.5f) ? (float)m_nMouseY - fBoxH - fOffset * 0.5f
												 : (float)m_nMouseY + fOffset;
	}
	x = LTCLAMP(x, 0.0f, LTMAX(0.0f, fScreenW - fBoxW));
	y = LTCLAMP(y, 0.0f, LTMAX(0.0f, fScreenH - fBoxH));

	m_pHotStr->SetPosition(x + fMargin, y + fMargin);

	float fLine = LTMAX(1.0f, fScale);
	g_pDrawPrim->SetXYWH(&m_ToolTipFrame[0], x, y, fBoxW, fBoxH);
	g_pDrawPrim->SetXYWH(&m_ToolTipFrame[1], x, y, fBoxW, fLine);
	g_pDrawPrim->SetXYWH(&m_ToolTipFrame[2], x, y + fBoxH - fLine, fBoxW, fLine);
	g_pDrawPrim->SetXYWH(&m_ToolTipFrame[3], x, y, fLine, fBoxH);
	g_pDrawPrim->SetXYWH(&m_ToolTipFrame[4], x + fBoxW - fLine, y, fLine, fBoxH);
	g_pDrawPrim->SetRGBA(&m_ToolTipFrame[0], m_nToolTipFrameColor);
	for (int i = 1; i < 5; i++)
		g_pDrawPrim->SetRGBA(&m_ToolTipFrame[i], m_nToolTipColor);
}

// Retail 1014d550: centred above the anchor, else below it, else beside it.
// The margin and the offset are screen pixels.
void CScreenSubroutines::PlaceAtAnchor(float fBoxW, float fBoxH, float fScreenW, float fScreenH,
	float & x, float & y) const
{
	const float kMargin = 10.0f;
	const float kOffset = 16.0f;
	float ax = (float)m_HotAnchor.x, ay = (float)m_HotAnchor.y;

	x = LTCLAMP(ax - fBoxW * 0.5f, kMargin, LTMAX(kMargin, fScreenW - kMargin - fBoxW));
	y = ay - kOffset - fBoxH;
	if (y >= kMargin)
		return;
	y = ay + kOffset;
	if (y + fBoxH <= fScreenH - kMargin)
		return;

	float fSideOffset = (float)((int)fScreenW / (int)fScreenH) * kOffset;
	y = ay - fBoxH * 0.5f;
	x = ax - fSideOffset - fBoxW;
	if (x < kMargin)
		x = ax + fSideOffset;
	if (y < kMargin || y + fBoxH > fScreenH - kMargin)
		y = (fScreenH - fBoxH) * 0.5f;
}

// Retail Clear: every installed subroutine goes back to its library.
// Base code and bad blocks stay.
void CScreenSubroutines::ClearMemory()
{
	if (m_eCursorMode != CursorPickup)
		return;

	g_pClientSoundMgr->PlaySoundLocal("clearmem");
	KillHotInfo();
	m_pHotSub = LTNULL;

	PlayerSubroutineArray::iterator iter = m_SubArray.begin();
	for (; iter != m_SubArray.end(); ++iter)
	{
		PlayerSubroutine * pSub = *iter;
		if (pSub->nTempSlot < 0 || pSub->nTempSlot >= 100)
			continue;
		SubFunction eFunction = pSub->pTronSubroutine->eFunction;
		if (eFunction != FUNCTION_COMBAT && eFunction != FUNCTION_DEFENSE && eFunction != FUNCTION_UTILITY)
			continue;
		UninstallToLibrary(pSub);
	}
}

void CScreenSubroutines::UpdateSysName()
{
	if (!m_pSysNameCtrl)
		return;

	int nNameId = IDS_DEFAULT_SYSTEM_NAME;
	TRONMISSION* pMission = (TRONMISSION*)g_pMissionButeMgr->GetMission(g_pMissionMgr->GetCurrentMission());
	if (pMission)
		nNameId = pMission->nSystemNameId;

	char szName[128] = "";
	if (nNameId)
		LoadSubroutineString(nNameId, szName, sizeof(szName));
	else
		strcpy(szName, "TRON Level");
	m_pSysNameCtrl->SetString(szName);
}

void CScreenSubroutines::KillHotInfo()
{
	if (m_pHotStr)
	{
		g_pLTClient->GetFontManager()->DestroyPolyString(m_pHotStr);
		m_pHotStr = LTNULL;
	}
}


HOBJECT CScreenSubroutines::CreateMenuPiece(INT_MENUPIECE * pSubModel, bool bVisible)
{
	if (!pSubModel)
		return LTNULL;

	// Get some vars
	HOBJECT hCamera = g_pInterfaceMgr->GetInterfaceCamera();
	if (!hCamera) return LTNULL;

    g_pLTClient->GetObjectPos(hCamera, &g_vPos);

	LTRotation rRot;
    g_pLTClient->GetObjectRotation(hCamera, &rRot);
	g_vU = rRot.Up();
	g_vR = rRot.Right();
	g_vF = rRot.Forward();

	BSCREATESTRUCT bcs;
	LTVector vPos, vTemp, vScale(1.0f,1.0f,1.0f);

	char modName[128];

	SAFE_STRCPY(modName, pSubModel->szModel);

	VEC_COPY(vPos,g_vPos);
	VEC_SET(vScale,1.0f,1.0f,1.0f);

	LTVector vModPos = pSubModel->vPos;

	LTFLOAT fRot = 0.0f;
	fRot  = MATH_PI + DEG2RAD(fRot);
	rRot.Rotate(g_vU, fRot);

	VEC_MULSCALAR(vTemp, g_vF, vModPos.z);
	VEC_ADD(vPos, vPos, vTemp);

	VEC_MULSCALAR(vTemp, g_vR, vModPos.x);
	VEC_ADD(vPos, vPos, vTemp);

	VEC_MULSCALAR(vTemp, g_vU, vModPos.y);
	VEC_ADD(vPos, vPos, vTemp);

	VEC_COPY(bcs.vPos, vPos);
	bcs.rRot = rRot;
	VEC_COPY(bcs.vInitialScale, vScale);
	VEC_COPY(bcs.vFinalScale, vScale);
	VEC_SET(bcs.vInitialColor, 1.0f, 1.0f, 1.0f);
	VEC_SET(bcs.vFinalColor, 1.0f, 1.0f, 1.0f);
	bcs.bUseUserColors = LTTRUE;

	bcs.pFilename = modName;
	bcs.pSkinReader = &(pSubModel->blrSkins);
	bcs.pRenderStyleReader = &(pSubModel->blrRenderStyles);
	bcs.dwFlags = FLAG_VISIBLE | FLAG_FOGDISABLE;// | FLAG_NOLIGHT;

	bcs.nType = OT_MODEL;
	bcs.fInitialAlpha = 0.99f;
	bcs.fFinalAlpha = 0.99f;
	bcs.fLifeTime = 1000000.0f;
	bcs.bLoop = LTFALSE;			// all models start out as non-looping

	bcs.fMinRotateVel = 1.0f;
	bcs.fMaxRotateVel = 1.0f;

	CBaseScaleFX * pPiece = debug_new(CBaseScaleFX);
	ASSERT(pPiece != LTNULL);

	if (pPiece->Init(&bcs))
	{
		pPiece->CreateObject(g_pLTClient);
		pPiece->SetMenuLayer(pSubModel->nLayer);
		HOBJECT hObj = pPiece->GetObject();
		if (hObj)
		{
			bool bInIntro = pSubModel->szIntroAnim[0] && SetPieceAnim(hObj, pSubModel->szIntroAnim);
			if (!bInIntro)
			{
				if (pSubModel->szLoopAnim[0])
				{
					g_pLTClient->SetModelAnimation(hObj, g_pLTClient->GetAnimIndex(hObj, pSubModel->szLoopAnim));
				}
				else
				{
					g_pLTClient->SetModelAnimation(hObj, g_pLTClient->GetAnimIndex(hObj, "loop"));
				}
			}
			m_ModelPieceArray.push_back(pPiece);
			m_ModelPieceInfo.push_back(pSubModel);
			m_ModelPieceInIntro.push_back(bInIntro);
			if (bVisible)
				g_pInterfaceMgr->AddInterfaceSFX(pPiece, IFX_WORLD);

			// The retail layout has no Function key: the retail code finds the hub by its name.
			if (!stricmp(pSubModel->szName, "sub_hub") || !stricmp(pSubModel->szFunction, "hub"))
			{
				m_SystemMemoryCtrl.AssociateHObject(hObj, "skt_hub");
			}
			// Note the extra functionality of this piece, if any, and assign it to a library
			else if (pSubModel->szFunction[0])
			{
				if (!stricmp(pSubModel->szFunction, "browser_top"))
				{
					m_CombatCtrl.AssociateHObject(hObj, LTNULL);
				}
				else if (!stricmp(pSubModel->szFunction, "browser_left"))
				{
					m_DefenseCtrl.AssociateHObject(hObj, LTNULL);
				}
				else if (!stricmp(pSubModel->szFunction, "browser_right"))
				{
					m_UtilityCtrl.AssociateHObject(hObj, LTNULL);
				}
				else if (!stricmp(pSubModel->szFunction, "proc_dock"))
				{
					for (int i = 0; i < 5; i++)
					{
						char buf[20];
						sprintf(buf,"skt_%d",i);
						m_ProcCtrl[i].AssociateHObject(hObj, buf);
						g_pInterfaceMgr->AddInterfaceSFX(pPiece, IFX_WORLD);
						g_pLTClient->SetModelAnimation(hObj, g_pLTClient->GetAnimIndex(hObj, "intro"));
					}
				}
			}
			return hObj;
		}
	}
	// Fail case.  Should only be reached if no object was created
	debug_delete(pPiece);
	return LTNULL;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CScreenSubroutines::UpdatePieceAnimsAndParents
//
//	PURPOSE:	Start the loop animation of a piece after its intro, and keep
//				each piece on the socket of its parent piece
//
// ----------------------------------------------------------------------- //

// The interface manager draws the 3D pieces before it calls Render. Put the pieces on
// their sockets here, before the draw. If not, they show where the sockets were one frame before.
bool CScreenSubroutines::UpdateInterfaceSFX()
{
	bool bResult = CBaseScreen::UpdateInterfaceSFX();
	PlacePiecesOnSockets();
	return bResult;
}

void CScreenSubroutines::PlacePiecesOnSockets()
{
	UpdatePieceAnimsAndParents();
	m_SystemMemoryCtrl.PlaceSectors();
	m_CombatCtrl.PlaceSectors();
	m_DefenseCtrl.PlaceSectors();
	m_UtilityCtrl.PlaceSectors();
	for (int i = 0; i < 5; i++)
	{
		m_ProcCtrl[i].Render();
	}
	m_OptimizerCtrl.PlaceSubPiece();
}

void CScreenSubroutines::UpdatePieceAnimsAndParents()
{
	for (uint32 i = 0; i < m_ModelPieceArray.size(); ++i)
	{
		HOBJECT hObj = m_ModelPieceArray[i]->GetObject();
		INT_MENUPIECE * pInfo = m_ModelPieceInfo[i];
		if (!hObj || !pInfo)
			continue;

		if (m_ModelPieceInIntro[i] && IsPieceAnimDone(hObj))
		{
			m_ModelPieceInIntro[i] = false;
			if (pInfo->szLoopAnim[0])
				SetPieceAnim(hObj, pInfo->szLoopAnim);
		}

		if (!pInfo->szParentPiece[0] || !pInfo->szParentSocket[0])
			continue;

		HOBJECT hParent = FindPieceObject(pInfo->szParentPiece);
		if (!hParent || hParent == hObj)
			continue;

		HMODELSOCKET hSocket;
		LTransform transform;
		if (g_pModelLT->GetSocket(hParent, pInfo->szParentSocket, hSocket) != LT_OK ||
			g_pModelLT->GetSocketTransform(hParent, hSocket, transform, LTTRUE) != LT_OK)
		{
			static bool s_bLogged = false;
			if (!s_bLogged)
			{
				g_pLTClient->CPrint("ScreenSubroutines: piece %s has no socket %s for %s. It stays where it is.",
					pInfo->szParentPiece, pInfo->szParentSocket, pInfo->szName);
				s_bLogged = true;
			}
			continue;
		}
		g_pLTClient->SetObjectPosAndRotation(hObj, &transform.m_Pos, &transform.m_Rot);
	}
}

HOBJECT CScreenSubroutines::FindPieceObject(const char* szName)
{
	for (uint32 i = 0; i < m_ModelPieceArray.size(); ++i)
	{
		if (m_ModelPieceInfo[i] && !stricmp(m_ModelPieceInfo[i]->szName, szName))
			return m_ModelPieceArray[i]->GetObject();
	}
	return LTNULL;
}

// Retail counts every build note of the player against the BuildNotes<level> of all missions.
void CScreenSubroutines::CreateBuildNoteCount()
{
	DestroyBuildNoteCount();

	eScreenID eScreen = (eScreenID)m_nScreenID;
	int nAll = 0;
	for (int nMission = 0; nMission < g_pTronMissionButeMgr->GetNumMissions(); ++nMission)
	{
		TRONMISSION* pMission = (TRONMISSION*)g_pTronMissionButeMgr->GetMission(nMission);
		for (int nLevel = 0; pMission && nLevel < pMission->nNumLevels && nLevel < MMGR_MAX_MISSION_LEVELS; ++nLevel)
			nAll += pMission->aBuildNotes[nLevel];
	}
	uint32 nGot = g_pTronPlayerStats->GetNoteList()->CountType(CTronNoteList::kTypeBuildNote);

	int nStringId = g_pLayoutMgr->GetScreenCustomInt(eScreen, "BuildNoteCountStringId");
	char szText[128];
	if (!FormatRetailString(nStringId, szText, sizeof(szText), (int)nGot, nAll))
	{
		g_pLTClient->CPrint("CScreenSubroutines: no retail string %d. The build note count shows without it.", nStringId);
		sprintf(szText, "%u / %d", nGot, nAll);
	}

	float fScale = g_pInterfaceResMgr->GetYRatio();
	m_pBuildNoteStr = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(0), szText, 0.0f, 0.0f);
	if (!m_pBuildNoteStr)
		return;
	m_pBuildNoteStr->SetCharScreenHeight((uint8)(g_pLayoutMgr->GetScreenCustomInt(eScreen, "BuildNoteCountSize") * fScale));
	m_pBuildNoteStr->SetColor(LayoutColor(eScreen, "BuildNoteCountColor", argbWhite));

	char szIcon[128] = "";
	g_pLayoutMgr->GetScreenCustomString(eScreen, "BuildNoteIconTexture", szIcon, sizeof(szIcon));
	m_hBuildNoteIcon = szIcon[0] ? g_pInterfaceResMgr->GetTexture(szIcon) : LTNULL;
	uint32 nIconW = 0, nIconH = 0;
	if (!m_hBuildNoteIcon || g_pTexInterface->GetTextureDims(m_hBuildNoteIcon, nIconW, nIconH) != LT_OK)
	{
		g_pLTClient->CPrint("CScreenSubroutines: cannot load the build note icon %s. The count shows without it.", szIcon);
		m_hBuildNoteIcon = LTNULL;
		nIconW = nIconH = 0;
	}
	float fIconScalar = g_pLayoutMgr->GetScreenCustomFloat(eScreen, "BuildNoteIconScalar");
	float fIconW = (float)nIconW * fIconScalar * fScale;
	float fIconH = (float)nIconH * fIconScalar * fScale;
	float fSpacer = (float)g_pLayoutMgr->GetScreenCustomInt(eScreen, "BuildNoteIconSpacer") * fScale;

	// Retail centres the icon, the spacer and the text on the layout point.
	float fTextW = 0.0f, fTextH = 0.0f;
	m_pBuildNoteStr->GetDims(&fTextW, &fTextH);
	float fHeight = LTMAX(fIconH, fTextH);
	LTIntPt pos = g_pLayoutMgr->GetScreenCustomPoint(eScreen, "BuildNoteCountPos");
	float x = (float)g_pInterfaceResMgr->Get4x3Offset() + (float)pos.x * fScale - (fIconW + fSpacer + fTextW) * 0.5f;
	float y = (float)pos.y * fScale;

	g_pDrawPrim->SetRGBA(&m_BuildNoteIconPoly, argbWhite);
	g_pDrawPrim->SetXYWH(&m_BuildNoteIconPoly, x, y + (fHeight - fIconH) * 0.5f, fIconW, fIconH);
	g_pDrawPrim->SetUVWH(&m_BuildNoteIconPoly, 0.0f, 0.0f, 1.0f, 1.0f);
	m_pBuildNoteStr->SetPosition(x + fIconW + fSpacer, y + (fHeight - fTextH) * 0.5f);
}

void CScreenSubroutines::DestroyBuildNoteCount()
{
	if (m_pBuildNoteStr)
		g_pFontManager->DestroyPolyString(m_pBuildNoteStr);
	m_pBuildNoteStr = LTNULL;
	m_hBuildNoteIcon = LTNULL;
}

void CScreenSubroutines::RenderBuildNoteCount()
{
	// Retail hides the count while the optimizer takes the hub centre.
	if (!m_pBuildNoteStr || HasOptimizer())
		return;
	if (m_hBuildNoteIcon)
	{
		g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
		g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ);
		g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
		g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
		g_pDrawPrim->SetColorOp(DRAWPRIM_MODULATE);
		g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
		g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
		g_pDrawPrim->SetTexture(m_hBuildNoteIcon);
		g_pDrawPrim->DrawPrim(&m_BuildNoteIconPoly);
	}
	m_pBuildNoteStr->Render();
}

// Retail picks the sound record by the state of the subroutine: <prefix>_corrupt,
// <prefix>_foreign, <prefix>_badblock, none for base code, else the plain record.
void CScreenSubroutines::PlaySubroutineSound(const char* pszPlain, const char* pszPrefix, PlayerSubroutine * pSub)
{
	if (!pSub || !pSub->pTronSubroutine)
		return;

	char szRecord[64];
	if (pSub->eState == SUBSTATE_CORRUPT)
		LTSNPrintF(szRecord, sizeof(szRecord), "%s_corrupt", pszPrefix);
	else if (pSub->eState == SUBSTATE_FOREIGN)
		LTSNPrintF(szRecord, sizeof(szRecord), "%s_foreign", pszPrefix);
	else if (pSub->pTronSubroutine->eFunction == FUNCTION_BADBLOCK)
		LTSNPrintF(szRecord, sizeof(szRecord), "%s_badblock", pszPrefix);
	else if (pSub->pTronSubroutine->eFunction == FUNCTION_BASECODE)
		return;
	else
		LTStrCpy(szRecord, pszPlain, sizeof(szRecord));
	g_pClientSoundMgr->PlaySoundLocal(szRecord);
}

// Retail creates the bar and the rating rows by name (1004fcb5, 10050a3d) with the rating values
// of the player (100517a0).
CBaseScaleFX * CScreenSubroutines::CreateLoosePiece(const char* szName)
{
	INT_MENUPIECE * pPiece = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetMenuPiece(const_cast<char *>(szName));
	if (!pPiece || !CreateMenuPiece(pPiece, false))
	{
		g_pLTClient->CPrint("CScreenSubroutines: cannot create the menu piece %s.", szName);
		return LTNULL;
	}
	return m_ModelPieceArray.back();
}

void CScreenSubroutines::CreateRatings()
{
	DestroyRatings();
	if (!g_pRatingMgr)
	{
		g_pLTClient->CPrint("ERROR CScreenSubroutines: no rating manager. The screen shows no performance ratings.");
		return;
	}

	m_PointsBar.Create(CreateLoosePiece("buildpoints_bar"), g_pRatingMgr->GetPoints(), g_pRatingMgr->GetPointsPerLevel());

	eScreenID eScreen = (eScreenID)m_nScreenID;
	float fScale = g_pInterfaceResMgr->GetYRatio();
	int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	for (int i = 0; i < NUM_RATINGS; i++)
	{
		char szKey[32], szName[32];
		LTRect rc[2];
		for (int nSide = 0; nSide < 2; nSide++)
		{
			sprintf(szKey, nSide ? "ArrowRightRect%d" : "ArrowLeftRect%d", i);
			LTRect rcLayout = g_pLayoutMgr->GetScreenCustomRect(eScreen, szKey);
			rc[nSide].left = nOffset + (int)((float)rcLayout.left * fScale);
			rc[nSide].right = nOffset + (int)((float)rcLayout.right * fScale);
			rc[nSide].top = (int)((float)rcLayout.top * fScale);
			rc[nSide].bottom = (int)((float)rcLayout.bottom * fScale);
		}

		CRatingCtrl::Pieces pieces;
		sprintf(szName, "rating%d_fixedbar", i + 1);
		pieces.pFixedBar = CreateLoosePiece(szName);
		sprintf(szName, "rating%d_bar", i + 1);
		pieces.pBar = CreateLoosePiece(szName);
		sprintf(szName, "rating%d_button_left", i + 1);
		pieces.pLeft = CreateLoosePiece(szName);
		sprintf(szName, "rating%d_button_right", i + 1);
		pieces.pRight = CreateLoosePiece(szName);
		pieces.pSurge = CreateLoosePiece("ratings_bar_surge");

		m_RatingCtrl[i].Create((PerformanceRating)i, pieces, &m_PointsBar, rc[0], rc[1]);
		// Retail 1007f977: an optimizer takes the hub centre.
		if (HasOptimizer())
			m_RatingCtrl[i].Show(false);
	}
	m_bRatingsCreated = true;
	if (getenv("LT_DEBUG_RATINGS"))
		g_pLTClient->CPrint("LTRATINGS open %d %d %d %d %d points %d", g_pRatingMgr->GetRating(Rating_Health),
			g_pRatingMgr->GetRating(Rating_Energy), g_pRatingMgr->GetRating(Rating_WeaponEfficiency),
			g_pRatingMgr->GetRating(Rating_TransferRate), g_pRatingMgr->GetRating(Rating_Processor), g_pRatingMgr->GetPoints());
}

void CScreenSubroutines::DestroyRatings()
{
	for (int i = 0; i < NUM_RATINGS; i++)
		m_RatingCtrl[i].Term();
	m_PointsBar.Term();
	m_bRatingsCreated = false;
	m_pHotRating = LTNULL;
	m_bPointsBarHot = false;
}

// Retail 1007ea54 and 1007edfb: no rating work in multiplayer or with an optimizer.
bool CScreenSubroutines::AreRatingsActive() const
{
	return m_bRatingsCreated && !HasOptimizer() && !IsMultiplayerGame();
}

void CScreenSubroutines::UpdateRatings()
{
	if (!AreRatingsActive())
		return;
	m_PointsBar.Update();
	HOBJECT hHub = FindPieceObject("sub_hub");
	for (int i = 0; i < NUM_RATINGS; i++)
		m_RatingCtrl[i].Update(hHub);
}

// Retail 1007f1fb. Returns true if the tooltip must change.
bool CScreenSubroutines::OnRatingsMouseMove(int x, int y)
{
	CRatingCtrl * pOldHot = m_pHotRating;
	bool bOldLeft = pOldHot && pOldHot->IsLeftHot();
	bool bOldRight = pOldHot && pOldHot->IsRightHot();
	bool bOldBar = m_bPointsBarHot;
	m_pHotRating = LTNULL;
	m_bPointsBarHot = false;
	if (!AreRatingsActive())
		return pOldHot || bOldBar;

	for (int i = 0; i < NUM_RATINGS; i++)
	{
		m_RatingCtrl[i].OnMouseMove(x, y);
		if (m_RatingCtrl[i].IsHot())
			m_pHotRating = &m_RatingCtrl[i];
	}
	m_PointsBar.OnMouseMove(x, y);
	m_bPointsBarHot = m_PointsBar.IsHot();

	return m_pHotRating != pOldHot || m_bPointsBarHot != bOldBar ||
		(m_pHotRating && (m_pHotRating->IsLeftHot() != bOldLeft || m_pHotRating->IsRightHot() != bOldRight));
}

// Retail 10050700 (a rating row) and 1004fdb0 (the bar, string 3862).
void CScreenSubroutines::BuildHotRatingInfo()
{
	char szText[1024] = "";
	LTIntPt anchor;
	if (m_pHotRating)
	{
		m_pHotRating->GetToolTip(szText, sizeof(szText));
		anchor = m_pHotRating->GetToolTipPoint();
	}
	else if (m_bPointsBarHot)
	{
		LoadSubroutineString(3862, szText, sizeof(szText));
		anchor = m_PointsBar.GetToolTipPoint();
	}
	if (szText[0])
	{
		CreateHotStr(szText);
		m_bHotAnchor = true;
		m_HotAnchor = anchor;
		PlaceHotInfo();
	}
}

// Retail 1007fde0: a fast second click on a rating row counts as a click.
LTBOOL CScreenSubroutines::OnLButtonDblClick(int x, int y)
{
	if (m_bDoneIntro && m_pHotRating)
		return OnLButtonDown(x, y);
	return CBaseScreen::OnLButtonDblClick(x, y);
}

bool CScreenSubroutines::RaiseRating(int iRating)
{
	if (!m_bRatingsCreated || iRating < 0 || iRating >= NUM_RATINGS)
		return false;
	return m_RatingCtrl[iRating].ClickRight();
}

bool CScreenSubroutines::InstallByName(const char* pszName)
{
	for (PlayerSubroutineArray::iterator iter = m_SubArray.begin(); iter != m_SubArray.end(); ++iter)
	{
		PlayerSubroutine* pSub = *iter;
		if (pSub->nTempSlot >= 100 && pSub->nTempSlot < 400 && pSub->eState != SUBSTATE_FOREIGN && stricmp(pSub->pTronSubroutine->szName, pszName) == 0)
		{
			return InstallSub(pSub);
		}
	}
	return false;
}

bool CScreenSubroutines::InstallSub(PlayerSubroutine* pSub)
{
	if (!pSub || pSub->nTempSlot < 100 || pSub->nTempSlot >= 400 || pSub->eState == SUBSTATE_FOREIGN || pSub->eState == SUBSTATE_DELETED)
		return false;
	return InstallInFreeMemory(pSub);
}

bool CScreenSubroutines::UninstallSub(PlayerSubroutine* pSub)
{
	// The right click on a subroutine that a procedural works on stops the procedural, so it does not move.
	if (!pSub || pSub->nTempSlot < 0 || pSub->nTempSlot >= 100 || g_pSubroutineMgr->WhoHookedToSub(pSub) ||
		pSub->pTronSubroutine->eFunction == FUNCTION_BADBLOCK || pSub->pTronSubroutine->eFunction == FUNCTION_BASECODE)
		return false;
	UninstallToLibrary(pSub);
	return true;
}

bool CScreenSubroutines::OptimizeByName(const char* pszName)
{
	for (PlayerSubroutineArray::iterator iter = m_SubArray.begin(); iter != m_SubArray.end(); ++iter)
	{
		PlayerSubroutine* pSub = *iter;
		if (pSub->nTempSlot >= 0 && pSub->nTempSlot < 400 && stricmp(pSub->pTronSubroutine->szName, pszName) == 0)
			return OptimizeSub(pSub);
	}
	return false;
}

bool CScreenSubroutines::OptimizeSub(PlayerSubroutine* pSub)
{
	if (!m_OptimizerCtrl.IsActive() || !pSub || pSub->nTempSlot < 0 || pSub->nTempSlot >= 400 || !m_OptimizerCtrl.CanAccept(pSub))
		return false;
	// The same steps as a drag from the slot and a drop on the optimizer. The pickup reads the hovered
	// subroutine, as the mouse is over it.
	m_pHotSub = pSub;
	PickupSubroutine(pSub);
	m_pHotSub = LTNULL;
	g_pClientSoundMgr->PlaySoundLocal("dropinto");
	m_OptimizerCtrl.Optimize(m_pCursorSub);
	((CTronInterfaceMgr*)g_pInterfaceMgr)->SetOptimizerUsed();
	PutSubroutineBack(true);
	SetCursorMode(CursorPickup);
	return true;
}

// Retail 1007fa10: each open of the screen notes the first two copies of one subroutine that are not foreign.
// A corrupt copy counts. A bad block and the base code do not count. The port also leaves out a deleted copy.
void CScreenSubroutines::NoteDuplicate(PlayerSubroutine * pSub)
{
	if (m_pDuplicateOwned || !pSub->pTronSubroutine)
		return;
	const SubFunction eFunction = pSub->pTronSubroutine->eFunction;
	if (eFunction == FUNCTION_BADBLOCK || eFunction == FUNCTION_BASECODE)
		return;
	if (pSub->eState == SUBSTATE_FOREIGN || pSub->eState == SUBSTATE_DELETED)
		return;
	for (PlayerSubroutine * pOld : m_SubArray)
	{
		if (pOld->pTronSubroutine != pSub->pTronSubroutine || pOld->eState == SUBSTATE_FOREIGN || pOld->eState == SUBSTATE_DELETED)
			continue;
		m_pDuplicateOwned = pOld;
		m_pDuplicateNew = pSub;
		g_pLTClient->CPrint("ScreenSubroutines: the player has two copies of %s (build %d slot %d, build %d slot %d).",
			pSub->pTronSubroutine->szName, pOld->eVersion, pOld->nSlot, pSub->eVersion, pSub->nSlot);
		return;
	}
}

// Retail 100809d0: the player keeps one copy. The other copy leaves the screen and the inventory.
void CScreenSubroutines::OnDuplicateClick(int x, int y)
{
	const CDuplicateSubDialog::Choice eChoice = m_DuplicateDlg.OnClick(x, y);
	if (eChoice == CDuplicateSubDialog::kNoChoice)
		return;

	PlayerSubroutine * pKeep = eChoice == CDuplicateSubDialog::kKeepNew ? m_pDuplicateNew : m_pDuplicateOwned;
	PlayerSubroutine * pDrop = eChoice == CDuplicateSubDialog::kKeepNew ? m_pDuplicateOwned : m_pDuplicateNew;
	m_DuplicateDlg.Close();
	m_pDuplicateOwned = LTNULL;
	m_pDuplicateNew = LTNULL;
	if (!pKeep || !pDrop)
		return;

	g_pLTClient->CPrint("ScreenSubroutines: the player keeps %s build %d slot %d and drops build %d slot %d.",
		pKeep->pTronSubroutine->szName, pKeep->eVersion, pKeep->nTempSlot, pDrop->eVersion, pDrop->nTempSlot);

	for (int i = 0; i < 5; i++)
	{
		if (m_ProcCtrl[i].GetSub() == pDrop)
			m_ProcCtrl[i].RemoveSub();
	}
	m_pHotSub = LTNULL;
	KillHotInfo();

	const int nSlot = pDrop->nTempSlot;
	m_SubArray.erase(std::find(m_SubArray.begin(), m_SubArray.end(), pDrop));
	if (nSlot >= 0 && nSlot < 100)
		m_SystemMemoryCtrl.ClearSegment(nSlot);
	else if (nSlot >= 100 && nSlot < 400)
		RefreshLibrary(pDrop->pTronSubroutine->eFunction);
	g_pSubroutineMgr->RemoveSubroutine(pDrop);
}

bool CScreenSubroutines::HookProceduralByName(const char* pszProc, const char* pszSub)
{
	Procedural * pProc = g_pSubroutineMgr->GetProcedural(pszProc);
	if (!pProc || !m_bDoneIntro || m_DuplicateDlg.IsOpen())
		return false;
	for (PlayerSubroutine * pSub : m_SubArray)
	{
		if (stricmp(pSub->pTronSubroutine->szName, pszSub) == 0 && g_pSubroutineMgr->CanProcHookSub(pProc, pSub))
			return HookProcedural(pProc, pSub);
	}
	return false;
}

bool CScreenSubroutines::HookProcedural(Procedural* pProc, PlayerSubroutine* pSub)
{
	if (!pProc || !pSub || !pProc->bPlayerHasThis || !m_bDoneIntro || m_DuplicateDlg.IsOpen() || !g_pSubroutineMgr->CanProcHookSub(pProc, pSub))
		return false;
	// The same steps as a drag of the subroutine and a drop on the procedural.
	m_pHotSub = pSub;
	PickupSubroutine(pSub);
	m_pHotSub = LTNULL;
	if (m_pCursorSub != pSub)
	{
		g_pLTClient->CPrint("HookProcedural: the screen cannot pick up %s.", pSub->pTronSubroutine->szName);
		return false;
	}
	m_pHotProc = pProc;
	OnSubroutineClick(0, 0);
	m_pHotProc = LTNULL;
	return pProc->pSub == pSub;
}
