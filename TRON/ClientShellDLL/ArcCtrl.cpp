//-------------------------------------------------------------------------
//
// MODULE  : ArcCtrl.cpp
//
// PURPOSE : GUI element for interacting with a segmented arc of buttons
//
// CREATED : 12/31/01 - for TRON
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
//-------------------------------------------------------------------------

#include "Stdafx.h"
#include "ArcCtrl.h"
#include "Screen4x3.h"
#include "InterfaceResMgr.h"
#include "InterfaceMgr.h"

#define DEBUG_DELETEA(x) if (x)	{debug_deletea(x);x = LTNULL;}

namespace
{
	const float EPSILON = 0.001f;
	const float RAD_TO_DEG = 180.0f / MATH_PI;
	const float DEG_TO_RAD = MATH_PI / 180.f;

    LTRotation g_rRot;
    LTVector g_vPos, g_vU, g_vR, g_vF;

// NOTE that this list must have 1-to-1 correspondence with the enumerations above
	const char * segNames[] = {
		"none",
		"lib_hi",
		"sys_hi",
		"sys_conflict",
		"sys_badblock",
		"sys_alpha",
		"sys_beta",
		"sys_gold",
		"sys_alpha_hl",
		"sys_beta_hl",
		"sys_gold_hl",
	};

	// Retail menu pieces of a subroutine, by build (CSHELL.DLL 1020af68 and 1020af74).
	const char * szRingPiece[LAST_VERSION]		= { "optring_alpha", "optring_beta", "optring_gold" };
	const char * szCorruptPiece[LAST_VERSION]	= { "corruption_alpha", "corruption_beta", "corruption_gold" };

	// Retail builds the icon piece of a subroutine in code (CSHELL.DLL 1009fc70), not from the layout.
	const char * const kIconRenderStyle	= "RS\\Alpha_fullbright.ltb";
	const char * const kBaseCodeModel	= "Interface\\subroutines\\Models\\sys_basecode.ltb";
	const char * const kBaseCodeSkin	= "Interface\\subroutines\\Skins\\sys_basecode.dtx";
	// Retail uses layer 300, above all the layout pieces (10 to 90). Our layers are 8 bits.
	const uint8 kIconLayer = 255;

	void ShowPiece(CBaseScaleFX* pFX, bool bShow)
	{
		if (!pFX)
			return;
		if (bShow)
			g_pInterfaceMgr->AddInterfaceSFX(pFX, IFX_MENU_ATTACH);
		else
			g_pInterfaceMgr->RemoveInterfaceSFX(pFX);
	}

	void DestroyPiece(CBaseScaleFX*& pFX)
	{
		if (!pFX)
			return;
		g_pInterfaceMgr->RemoveInterfaceSFX(pFX);
		pFX->Reset();
		pFX->Term();
		debug_delete(pFX);
		pFX = LTNULL;
	}

	bool PlayAnim(HOBJECT hObj, const char* szAnim, bool bLoop)
	{
		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, const_cast<char*>(szAnim));
		if (hAnim == INVALID_MODEL_ANIM)
			return false;
		g_pLTClient->SetModelAnimation(hObj, hAnim);
		g_pModelLT->SetLooping(hObj, MAIN_TRACKER, bLoop);
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, true);
		return true;
	}

	// Retail shows how corrupt a subroutine is with the frame of its corruption
	// animation: 0 at the start, 1 at the end (CSHELL.DLL 1004d9f0).
	void HoldAnimAt(HOBJECT hObj, float fFraction)
	{
		uint32 nLength = 0;
		if (g_pModelLT->GetCurAnimLength(hObj, MAIN_TRACKER, nLength) != LT_OK)
			return;
		fFraction = LTCLAMP(fFraction, 0.0f, 1.0f);
		g_pModelLT->SetCurAnimTime(hObj, MAIN_TRACKER, (uint32)(fFraction * (float)nLength));
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, false);
	}

	void LogMissingAnim(const char* szPiece, const char* szAnim)
	{
		g_pLTClient->CPrint("ArcCtrl: the piece %s has no animation %s.", szPiece, szAnim);
	}

	// The retail hub has 48 sockets, one for each half block of system memory.
	// A subroutine of iSize blocks goes on the socket at its middle. The retail
	// code numbers the blocks the other way round from ours: our block s is at
	// socket (36 + 2 * s) % 48 + 1.
	void SystemSocketName(char* szSocket, int iFirst, int iSize)
	{
		sprintf(szSocket, "skt_sys_%d", (36 + 2 * iFirst + (iSize - 1)) % 48 + 1);
	}

	// The retail segment models have one "loop" animation. Older models have one
	// animation for each block position.
	bool PlayLoopAnim(HOBJECT hObj)
	{
		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, "loop");
		if (hAnim == INVALID_MODEL_ANIM)
			return false;
		g_pLTClient->SetModelAnimation(hObj, hAnim);
		return true;
	}

	void PlaceAtSocket(HOBJECT hParent, const char* szSocket, CBaseScaleFX* pFX)
	{
		if (!pFX || !pFX->GetObject())
			return;

		HMODELSOCKET hSocket;
		LTransform transform;
		if (g_pModelLT->GetSocket(hParent, szSocket, hSocket) != LT_OK)
		{
			static bool s_bLogged = false;
			if (!s_bLogged)
			{
				g_pLTClient->CPrint("ArcCtrl: the parent model has no socket %s. Its pieces stay where they are.", szSocket);
				s_bLogged = true;
			}
			return;
		}
		if (g_pModelLT->GetSocketTransform(hParent, hSocket, transform, LTTRUE) != LT_OK)
			return;

		g_pLTClient->SetObjectPosAndRotation(pFX->GetObject(), &transform.m_Pos, &transform.m_Rot);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	BuildPoly <global function>
//
//	PURPOSE:	Given a position, two angles and two radii, build a polygon.
//				The first radius is the inner one.
//
// ----------------------------------------------------------------------- //
void BuildPoly(LT_POLYF4 *pPoly, LTIntPt pos, float r1, float r2, float theta1, float theta2)
{
	if (!pPoly)
		return;

	float fCos1 = ltcosf(theta1);
	float fCos2 = ltcosf(theta2);
	float fSin1 = ltsinf(theta1);
	float fSin2 = ltsinf(theta2);

	pPoly->verts[0].x = pos.x + r1 * fCos1;
	pPoly->verts[0].y = pos.y - r1 * fSin1;
	pPoly->verts[0].z = SCREEN_NEAR_Z;

	pPoly->verts[1].x = pos.x + r1 * fCos2;
	pPoly->verts[1].y = pos.y - r1 * fSin2;
	pPoly->verts[1].z = SCREEN_NEAR_Z;

	pPoly->verts[2].x = pos.x + r2 * fCos2;
	pPoly->verts[2].y = pos.y - r2 * fSin2;
	pPoly->verts[2].z = SCREEN_NEAR_Z;

	pPoly->verts[3].x = pos.x + r2 * fCos1;
	pPoly->verts[3].y = pos.y - r2 * fSin1;
	pPoly->verts[3].z = SCREEN_NEAR_Z;
}

//////////////////////////////////////////////////////////////////////
// CArcSector Construction/Destruction
//////////////////////////////////////////////////////////////////////
CArcSector::CArcSector()
{
	m_eArcType			= ARC_TYPE_UNDEFINED;
	m_iSectorNumber		= -1;
	m_bOccupied			= false;
	m_bIgnore			= false;
	m_iColor			= 0x80606060;
	m_iFirst			= -1;
	m_iLast				= -1;

	m_pIconFX			= LTNULL;
	m_pRingFX			= LTNULL;
	m_pCorruptFX		= LTNULL;
	m_bIconHighlighted	= false;
	m_pIconSkins		= LTNULL;
	m_pIconRenderStyles	= LTNULL;

	m_pSubPtr			= LTNULL;
	m_pSubTypeFX		= LTNULL;
	m_Socket			= INVALID_MODEL_SOCKET;
	m_pHotFX			= LTNULL;
	m_bHotOnSub			= false;
	m_iAnimNumber		= 0;

	// Visual appearance
	m_Position.x		= 0;
	m_Position.y		= 0;
	m_fInnerRadius		= 0.0f;
	m_fOuterRadius		= 0.0f;
	m_fTheta1			= 0.0f;
	m_fTheta2			= 0.0f;

	m_bShowSprites		= false;
	m_bShowIcon			= true;

	m_szBlockSocket[0]	= 0;
	m_szSubSocket[0]	= 0;
}

CArcSector::~CArcSector()
{
	Term();
}

void CArcSector::Build(int iNum, LTIntPt pt, float r1, float r2, float fTheta1, float fTheta2, ArcType eType)
{
	// Safety call.
	ClearFX();

	m_iSectorNumber = iNum;
	m_Position.x = pt.x;
	m_Position.y = pt.y;
	m_fInnerRadius = r1;
	m_fOuterRadius = r2;
	m_fTheta1 = fTheta1;
	m_fTheta2 = fTheta2; 

	m_eArcType = eType;

	// Compute the anim number based on theta
	int iTheta = (int)((fTheta1+fTheta2) * 0.5f * RAD_TO_DEG);
	int iSector = iTheta / 15;
	
	m_iAnimNumber = ((29 - iSector) % 24) + 1;

	if (m_eArcType == ARC_TYPE_SYSTEM_MEMORY)
		SystemSocketName(m_szBlockSocket, iNum, 1);
	else if (m_eArcType == ARC_TYPE_LIBRARY)
		snprintf(m_szBlockSocket, sizeof(m_szBlockSocket), "skt_lib_%d", 6 - iNum);
	else
		m_szBlockSocket[0] = 0;
}

void CArcSector::Term()
{
	ClearFX(); // remove all FX from this sector
}

// A library shows its subroutines only while it is open. Memory always shows them.
void CArcSector::ShowSprites(bool bShow)
{
	m_bShowSprites = bShow;
	ShowPiece(m_pIconFX, m_bShowSprites && m_bShowIcon);
	ShowPiece(m_pRingFX, m_bShowSprites);
	ShowPiece(m_pCorruptFX, m_bShowSprites);
}

// The screen hides the icon of the subroutine on the cursor.
void CArcSector::ShowIcon(bool bShow)
{
	m_bShowIcon = bShow;
	ShowPiece(m_pIconFX, m_bShowSprites && m_bShowIcon);
}

void CArcSector::Render(HOBJECT hObj, char * szSocket)
{
	if (!hObj)
		return;

	if (m_pIconFX && m_bIconHighlighted && m_pIconFX->GetObject())
	{
		HOBJECT hIcon = m_pIconFX->GetObject();
		if (g_pLTClient->GetModelPlaybackState(hIcon) & MS_PLAYDONE)
		{
			PlayAnim(hIcon, "hl_loop", true);
		}
	}

	if (m_szBlockSocket[0])
	{
		const char * szSubSocket = m_szSubSocket[0] ? m_szSubSocket : m_szBlockSocket;
		PlaceAtSocket(hObj, szSubSocket, m_pSubTypeFX);
		PlaceAtSocket(hObj, szSubSocket, m_pIconFX);
		PlaceAtSocket(hObj, szSubSocket, m_pRingFX);
		PlaceAtSocket(hObj, szSubSocket, m_pCorruptFX);
		PlaceAtSocket(hObj, m_bHotOnSub ? szSubSocket : m_szBlockSocket, m_pHotFX);
		return;
	}

	// No socket provided? Then no transform.
	if (!szSocket || !szSocket[0])
		return;

	LTransform transform;
	g_pModelLT->GetSocket(hObj, szSocket, m_Socket);
	if (g_pModelLT->GetSocketTransform(hObj, m_Socket, transform, LTTRUE) != LT_OK)
		return;

	CBaseScaleFX * aFX[] = { m_pSubTypeFX, m_pHotFX, m_pIconFX, m_pRingFX, m_pCorruptFX };
	for (CBaseScaleFX * pFX : aFX)
	{
		if (pFX && pFX->GetObject())
			g_pLTClient->SetObjectPosAndRotation(pFX->GetObject(), &transform.m_Pos, &transform.m_Rot);
	}
}

// Retail CSHELL.DLL 10001400. A subroutine shows as these pieces, all on the
// socket of the subroutine:
//   - its icon model (IconModel and IconSkin), or foreign_sub, or the base code model;
//   - a ring with the colour of its build (optring_*), except bad blocks and base code;
//   - in memory, the segment model of its build (sys_*), or sys_badblock;
//   - if it is corrupt, a corruption model held at the frame of its corruption.
void CArcSector::Occupy(int iFirst, int iLast, PlayerSubroutine * pSubPtr)
{
	ClearFX();

	m_bOccupied = true;
	m_pSubPtr = pSubPtr;
	m_iFirst = iFirst;
	m_iLast = iLast;

	// Only add the rest of the stuff to one of the possibly three sectors
	if (m_iSectorNumber != iFirst)
		return;

	const TronSubroutine * pTronSub = pSubPtr->pTronSubroutine;
	int iVersion = LTCLAMP((int)pSubPtr->eVersion, (int)VERSION_ALPHA, (int)VERSION_GOLD);
	bool bBaseCode = (pTronSub->eFunction == FUNCTION_BASECODE);

	int iSize = 1;
	SegmentType eSegType = SEG_TYPE_NONE;
	if (m_eArcType == ARC_TYPE_SYSTEM_MEMORY)
	{
		if (pTronSub->eFunction == FUNCTION_BADBLOCK)
		{
			eSegType = SEG_SYSTEM_BADBLOCK;
		}
		else if (!bBaseCode)
		{
			iSize = 3 - iVersion;
			eSegType = (SegmentType)((int)SEG_SYSTEM_ALPHA + iVersion);
		}
		SystemSocketName(m_szSubSocket, iFirst, iSize);
	}

	if (pSubPtr->eState == SUBSTATE_FOREIGN)
		m_pIconFX = CreatePieceModel("foreign_sub");
	else
		m_pIconFX = CreateIconModel(pSubPtr);
	if (m_pIconFX && m_pIconFX->GetObject() && !PlayAnim(m_pIconFX->GetObject(), "loop", true))
		LogMissingAnim(pTronSub->szName, "loop");

	if (pSubPtr->eState != SUBSTATE_UNUSABLE)
	{
		m_pRingFX = CreatePieceModel(szRingPiece[iVersion]);
		if (m_pRingFX && m_pRingFX->GetObject())
			PlayAnim(m_pRingFX->GetObject(), "loop", true);
	}

	if (pSubPtr->eState == SUBSTATE_CORRUPT)
	{
		const char * szPiece = (m_eArcType == ARC_TYPE_LIBRARY) ? "corruption_lib" : szCorruptPiece[iVersion];
		// Retail picks the animation from the spread direction (PlayerSubroutine +0x24).
		const char * szAnim = "loop";
		if (m_eArcType != ARC_TYPE_LIBRARY)
		{
			if (pSubPtr->nSpreadDir == 2)
				szAnim = "left_right";
			else if (pSubPtr->nSpreadDir == 3)
				szAnim = "right_left";
			else
				szAnim = "center_out";
		}
		m_pCorruptFX = CreatePieceModel(szPiece);
		if (m_pCorruptFX && m_pCorruptFX->GetObject())
		{
			HOBJECT hCorrupt = m_pCorruptFX->GetObject();
			if (PlayAnim(hCorrupt, szAnim, m_eArcType == ARC_TYPE_LIBRARY))
				HoldAnimAt(hCorrupt, g_pSubroutineMgr->GetCorruptionFactor(pSubPtr));
			else
				LogMissingAnim(szPiece, szAnim);
		}
	}

	if (eSegType != SEG_TYPE_NONE)
	{
		m_pSubTypeFX = CreateModel(eSegType);
		if (m_pSubTypeFX && m_pSubTypeFX->GetObject() && !PlayLoopAnim(m_pSubTypeFX->GetObject()))
		{
			int iAdjustedAnimNumber = m_iAnimNumber - (iSize - 1);
			if (iAdjustedAnimNumber < 1) iAdjustedAnimNumber += 24;
			g_pLTClient->SetModelAnimation(m_pSubTypeFX->GetObject(), iAdjustedAnimNumber);
		}
	}

	ShowSprites(m_eArcType == ARC_TYPE_SYSTEM_MEMORY || m_bShowSprites);
}

void CArcSector::ClearFX()
{
	DestroyPiece(m_pIconFX);
	if (m_pIconSkins)
	{
		debug_delete(m_pIconSkins);
		m_pIconSkins = LTNULL;
	}
	if (m_pIconRenderStyles)
	{
		debug_delete(m_pIconRenderStyles);
		m_pIconRenderStyles = LTNULL;
	}
	DestroyPiece(m_pRingFX);
	DestroyPiece(m_pCorruptFX);
	DestroyPiece(m_pSubTypeFX);
	RemoveHighlighting();
	m_bIconHighlighted = false;

	m_bOccupied = false;
	m_pSubPtr = LTNULL;
	m_iFirst = -1;
	m_iLast = -1;
	m_szSubSocket[0] = 0;
}

// Retail CSHELL.DLL 10001850. On an installed subroutine, memory shows the
// highlight model of its build, and the icon plays hl_on then hl_loop.
void CArcSector::AddHighlighting(SegmentType eSegType)
{
	RemoveHighlighting();

	bool bOnSub = m_bOccupied && m_pSubPtr && m_pSubPtr->pTronSubroutine;
	if (bOnSub && m_iSectorNumber != m_iFirst)
		return;

	m_bHotOnSub = false;
	if (eSegType == SEG_SYSTEM_HIGHLIGHT && bOnSub)
	{
		SubFunction eFunction = m_pSubPtr->pTronSubroutine->eFunction;
		if (eFunction != FUNCTION_BADBLOCK && eFunction != FUNCTION_BASECODE)
		{
			int iVersion = LTCLAMP((int)m_pSubPtr->eVersion, (int)VERSION_ALPHA, (int)VERSION_GOLD);
			eSegType = (SegmentType)((int)SEG_SYSTEM_ALPHA_HIGHLIGHT + iVersion);
			m_bHotOnSub = true;
		}
	}

	m_pHotFX = CreateModel(eSegType);
	if (m_pHotFX)
	{
		HOBJECT hObj = m_pHotFX->GetObject();
		if (hObj && !PlayAnim(hObj, "hl", true) && !PlayLoopAnim(hObj))
		{
			g_pLTClient->SetModelAnimation(hObj, m_iAnimNumber);
		}
	}

	if (bOnSub && m_pIconFX && m_pIconFX->GetObject())
	{
		m_bIconHighlighted = PlayAnim(m_pIconFX->GetObject(), "hl_on", false);
	}
}

void CArcSector::RemoveHighlighting()
{
	DestroyPiece(m_pHotFX);
	m_bHotOnSub = false;

	if (m_bIconHighlighted && m_pIconFX && m_pIconFX->GetObject())
	{
		PlayAnim(m_pIconFX->GetObject(), "loop", true);
	}
	m_bIconHighlighted = false;
}

CBaseScaleFX * CArcSector::CreateModel(SegmentType eSegType)
{
	if (eSegType <= SEG_TYPE_NONE || eSegType >= SEG_TYPE_LAST)
		return LTNULL;
	return CreatePieceModel(segNames[eSegType]);
}

CBaseScaleFX * CArcSector::CreatePieceModel(const char * szPiece)
{
	INT_MENUPIECE * pInfo = ((CTronLayoutMgr *)(g_pLayoutMgr))->GetMenuPiece(const_cast<char *>(szPiece));
	if (!pInfo)
	{
		g_pLTClient->CPrint("ArcCtrl: the layout has no menu piece %s.", szPiece);
		return LTNULL;
	}

	// A system memory model is an attachment, so its layout position is not used.
	LTVector vModPos(0.0f, 0.0f, 0.0f);
	if (m_eArcType != ARC_TYPE_SYSTEM_MEMORY)
		vModPos = pInfo->vPos;

	return CreateFX(pInfo->szModel, &pInfo->blrSkins, &pInfo->blrRenderStyles, pInfo->nLayer, vModPos);
}

CBaseScaleFX * CArcSector::CreateIconModel(const PlayerSubroutine * pSubPtr)
{
	const TronSubroutine * pTronSub = pSubPtr->pTronSubroutine;
	const char * szModel = pTronSub->szIconModel;
	const char * szSkin = pTronSub->szIconSkin;
	if (pTronSub->eFunction == FUNCTION_BASECODE)
	{
		szModel = kBaseCodeModel;
		szSkin = kBaseCodeSkin;
	}
	if (!szModel[0])
	{
		g_pLTClient->CPrint("ArcCtrl: the subroutine %s has no IconModel. It shows no icon.", pTronSub->szName);
		return LTNULL;
	}

	if (!m_pIconSkins)
	{
		m_pIconSkins = debug_new(CButeListReader);
		m_pIconSkins->SetItem(0, szSkin, SUBROUTINE_MAX_FILE_PATH);
	}
	if (!m_pIconRenderStyles)
	{
		m_pIconRenderStyles = debug_new(CButeListReader);
		m_pIconRenderStyles->SetItem(0, kIconRenderStyle, SUBROUTINE_MAX_FILE_PATH);
	}
	return CreateFX(szModel, m_pIconSkins, m_pIconRenderStyles, kIconLayer, LTVector(0.0f, 0.0f, 0.0f));
}

CBaseScaleFX * CArcSector::CreateFX(const char * szModel, CButeListReader * pSkins, CButeListReader * pRenderStyles,
								   uint8 nLayer, const LTVector & vModPos)
{
	HOBJECT hCamera = g_pInterfaceMgr->GetInterfaceCamera();
	if (!hCamera) return LTNULL;

	LTVector vPos, vU, vR, vF;
	g_pLTClient->GetObjectPos(hCamera, &vPos);

	LTRotation rRot;
	g_pLTClient->GetObjectRotation(hCamera, &rRot);
	vU = rRot.Up();
	vR = rRot.Right();
	vF = rRot.Forward();

	rRot.Rotate(vU, MATH_PI);
	vPos += vF * vModPos.z + vR * vModPos.x + vU * vModPos.y;

	char szModelName[128];
	SAFE_STRCPY(szModelName, szModel);

	BSCREATESTRUCT bcs;
	LTVector vScale(1.0f,1.0f,1.0f);
	bcs.vPos = vPos;
	bcs.rRot = rRot;
	bcs.vInitialScale = vScale;
	bcs.vFinalScale = vScale;
	VEC_SET(bcs.vInitialColor, 1.0f, 1.0f, 1.0f);
	VEC_SET(bcs.vFinalColor, 1.0f, 1.0f, 1.0f);
	bcs.bUseUserColors = LTTRUE;

	bcs.pFilename = szModelName;
	bcs.pSkinReader = pSkins;
	bcs.pRenderStyleReader = pRenderStyles;
	bcs.dwFlags = FLAG_VISIBLE | FLAG_FOGDISABLE;

	bcs.nType = OT_MODEL;
	bcs.fInitialAlpha = 0.99f;
	bcs.fFinalAlpha = 0.99f;
	bcs.fLifeTime = 1000000.0f;
	bcs.bLoop = LTFALSE;			// all models start out as non-looping

	bcs.fMinRotateVel = 1.0f;
	bcs.fMaxRotateVel = 1.0f;

	CBaseScaleFX * pPiece = debug_new(CBaseScaleFX);
	if (pPiece->Init(&bcs))
	{
		pPiece->CreateObject(g_pLTClient);
		pPiece->SetMenuLayer(nLayer);
		if (pPiece->GetObject())
		{
			g_pInterfaceMgr->AddInterfaceSFX(pPiece, IFX_WORLD);
			return pPiece;
		}
	}
	g_pLTClient->CPrint("ArcCtrl: cannot create the model %s.", szModel);
	debug_delete(pPiece);
	return LTNULL;
}


//////////////////////////////////////////////////////////////////////
// CArcCtrl Construction/Destruction
//////////////////////////////////////////////////////////////////////

CArcCtrl::CArcCtrl()
{
	m_pOutlinePrims		= LTNULL;
	m_pSeparatorPrims	= LTNULL;
	m_SectorArray		= LTNULL;
}

CArcCtrl::~CArcCtrl()
{
	Term();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::Render
//
//	PURPOSE:	Draw the arc control on the screen
//
// ----------------------------------------------------------------------- //

LTBOOL CArcCtrl::Render()
{
	if (m_bHasChangedAppearance)
		Build();

	g_pDrawPrim->SetTransformType(DRAWPRIM_TRANSFORM_SCREEN);
	g_pDrawPrim->SetZBufferMode(DRAWPRIM_NOZ); 
	g_pDrawPrim->SetClipMode(DRAWPRIM_NOCLIP);
	g_pDrawPrim->SetFillMode(DRAWPRIM_FILL);
	g_pDrawPrim->SetColorOp(DRAWPRIM_NOCOLOROP);
	g_pDrawPrim->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);

	PlaceSectors();

	// Reduce animation time if needed
	if (m_fAnimTime > 0.0f)
	{
	}

	// Let the ScreenSpriteMgr handle its own drawing.

	if (m_bShowOutlines)
	{
		if (m_nSeparatorPrims)
			g_pDrawPrim->DrawPrim(m_pSeparatorPrims, m_nSeparatorPrims);
		if (m_nOutlinePrims)
			g_pDrawPrim->DrawPrim(m_pOutlinePrims, m_nOutlinePrims);
	}
	return LTTRUE;
}

// Put the pieces of each sector on the sockets of the associated model.
void CArcCtrl::PlaceSectors()
{
	if (m_bHasChangedAppearance)
		Build();

	for (int i = 0; i < m_nNumSegments; i++)
	{
		m_SectorArray[i].Render(m_hObj, m_szSocketName);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::Init()
//
//	PURPOSE:	These two functions set all initial values for a default controller
//
// ----------------------------------------------------------------------- //

LTBOOL CArcCtrl::Init()
{
	// Get the screen center for m_Position
	m_Position.x = (int)((float)g_pInterfaceResMgr->GetScreenWidth() * 0.5f);
	m_Position.y = (int)((float)g_pInterfaceResMgr->GetScreenHeight() * 0.5f);

	m_fArcStart				= 0.0f;
	m_fArcEnd				= 0.0f;

	m_fInnerRadius			= 100.0f;
	m_fOuterRadius			= 200.0f;
	m_BasePosition.x		= 320;
	m_BasePosition.y		= 240;
	m_fBaseInnerRadius		= m_fInnerRadius;
	m_fBaseOuterRadius		= m_fOuterRadius;
	m_fThreshold			= 0.0f;

	m_nNumSegments			= 24;
	m_fSegmentTheta			= 2.0f * MATH_PI / (float)m_nNumSegments;
	m_nNumHighlightSegments	= 0;	// start in "ignore cursor" mode

	m_HighlightColor		= 0xFFC0C0FF;
	m_EmptyColor			= 0x80606060;
	m_OutlineColor			= 0xFF8080FF;
	m_ConflictColor			= 0xFFFF0000;

	m_bShowInactive			= LTTRUE;		// default to displaying the entire control
	m_bShowOutlines			= LTTRUE;		// default to outlining it in a thick line
	m_CurrentSegment		= -1;			// no active segment
	m_fMouseAngle			= -1.0f;
	m_iTesselation			= 1;			// Arbitrary value.  Break a segment
	m_fAnimTime				= 0.0f;			// countdown timer for animation
	m_fTotalAnimTime		= 0.0f;			// Total time for animation

	m_SectorArray			= LTNULL;

	// Drawprim arrays
	m_nOutlinePrims			= 0;
	m_pOutlinePrims			= LTNULL;

	m_nSeparatorPrims		= 0;
	m_pSeparatorPrims		= LTNULL;

	m_bHasChangedAppearance = LTTRUE;

	m_bIsHot				= false;
	m_mouseX				= 0;
	m_mouseY				= 0;

	m_hObj					= LTNULL;
	m_szSocketName[0]		= 0;

	m_eArcType				= ARC_TYPE_UNDEFINED;
	m_iLibraryState			= 0;
	return LTTRUE;
}

LTBOOL CArcCtrl::Init(LTIntPt pos, float fInner, float fOuter, int nNumSegments)
{
	LTBOOL bResult = Init();

	m_BasePosition = pos;
	m_fBaseInnerRadius = fInner;
	m_fBaseOuterRadius = fOuter;
	ApplyScreenLayout();
	m_nNumSegments = nNumSegments;

	return bResult;
}

// Build() makes the sectors again and loses their pieces. Only the outlines need it.
void CArcCtrl::ApplyScreenLayout()
{
	float sx = Get4x3Scale();

	m_Position.x = (int)To4x3ScreenX((float)m_BasePosition.x);
	m_Position.y = (int)To4x3ScreenY((float)m_BasePosition.y);
	m_fInnerRadius = m_fBaseInnerRadius * sx;
	m_fOuterRadius = m_fBaseOuterRadius * sx;

	if (m_bShowOutlines)
		m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::Term()
//
//	PURPOSE:	Clean up any garbage (dynamic memory, screen sprites)
//
// ----------------------------------------------------------------------- //


void CArcCtrl::Term()
{
	DEBUG_DELETEA(m_pOutlinePrims);
	DEBUG_DELETEA(m_pSeparatorPrims);
	DEBUG_DELETEA(m_SectorArray);
}

/////////////////////////////////////////////////////////////////////////////
// Parameters for controlling appearance and input
/////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetArc()
//
//	PURPOSE:	Allows the Arc's sweep to be something other than a circle
//				Note that the sweep should be defined counter-clockwise
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetArc(float fArcStart, float fArcEnd)
{
	m_fArcStart		= fArcStart * DEG_TO_RAD;
	m_fArcEnd		= fArcEnd * DEG_TO_RAD;

	// Crop angles to the the 0-2pi boundaries

	while (m_fArcStart > 2.0f * MATH_PI)
		m_fArcStart -= 2.0f * MATH_PI;
	while (m_fArcStart < 0.0f)
		m_fArcStart += 2.0f * MATH_PI;


	while (m_fArcEnd > 2.0f * MATH_PI)
		m_fArcEnd -= 2.0f * MATH_PI;
	while (m_fArcEnd < 0.0f)
		m_fArcEnd += 2.0f * MATH_PI;

	m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetRadii
//
//	PURPOSE:	Define the dimensions of the circle to be used.  Note that
//				the Build() function will scale these values appropriately
//				and that the MouseMove() function will scale input as well
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetRadii(float fInnerRadius, float fOuterRadius, float fThreshold)
{
	m_fInnerRadius = fInnerRadius;
	m_fOuterRadius = fOuterRadius;
	m_fThreshold = fThreshold;

	m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetPosition()
//
//	PURPOSE:	Position the center of the arc or circle.  Note that the
//				Build() function will rescale this from coordinates on a
//				640x480 screen to whatever the current resolution is
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetPosition(LTIntPt pos)
{
	m_Position = pos;
	m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetNumSegments
//
//	PURPOSE:	Determine how many unique segments the arc should be
//				divided into.
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetNumSegments(int num)
{
	m_nNumSegments = num;
	m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetNumHighlightSegments
//
//	PURPOSE:	Determine how many segments the cursor would take up if
//				Dragging and dropping.  If set to zero, then there is
//				no highlighting.  If set to -1, then we're in pickup mode
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetNumHighlightSegments(int num)
{
	if (IsOnMe(m_mouseX, m_mouseY))
	{
		RemoveHighlighting();
		m_nNumHighlightSegments = num;
		AddHighlighting();
	}
	else
	{
		m_nNumHighlightSegments = num;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::ShowInactive
//
//	PURPOSE:	Sets flag for displaying drawprims versus using scaleFX
//
// ----------------------------------------------------------------------- //

void CArcCtrl::ShowInactive(LTBOOL bShowInactive)
{
	m_bShowInactive = bShowInactive;
	m_bHasChangedAppearance = LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::ShowOutlines
//
//	PURPOSE:	Sets flag for displaying outlines for sectors
//
// ----------------------------------------------------------------------- //

void CArcCtrl::ShowOutlines(LTBOOL bShowOutlines)
{
	m_bShowOutlines = bShowOutlines;
	m_bHasChangedAppearance = LTTRUE;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::SetHighlightColor
//				CArcCtrl::SetEmptyColor
//				CArcCtrl::SetOutlineColor
//				CArcCtrl::SetConflictColor
//
//	PURPOSE:	Allow user overrides for the various colors
//
// ----------------------------------------------------------------------- //

void CArcCtrl::SetHighlightColor(uint32 color)
{
	m_HighlightColor		= color;
	m_bHasChangedAppearance = LTTRUE;
}

void CArcCtrl::SetEmptyColor(uint32 color)
{
	m_EmptyColor			= color;
	m_bHasChangedAppearance = LTTRUE;
}

void CArcCtrl::SetOutlineColor(uint32 color)
{
	m_OutlineColor			= color;
	m_bHasChangedAppearance = LTTRUE;
}

void CArcCtrl::SetConflictColor(uint32 color)
{
	m_ConflictColor			= color;
	m_bHasChangedAppearance = LTTRUE;
}

PlayerSubroutine * CArcCtrl::GetSegmentObject(int iSeg)
{
	if (iSeg >= 0 && iSeg < m_nNumSegments)
		return m_SectorArray[iSeg].GetSubObject();
	return LTNULL;
}

void CArcCtrl::AssociateHObject(HOBJECT hObj, char * szSocketName)
{
	m_hObj = hObj;
	m_szSocketName[0] = 0;

	// sanity chex
	if (!szSocketName) return;
	if (!szSocketName[0]) return;

	if (strlen(szSocketName) < 32)
	{
		SAFE_STRCPY(m_szSocketName, szSocketName);
	}
}

PlayerSubroutine * CArcCtrl::GetHotSub()
{
	ASSERT(m_CurrentSegment < m_nNumSegments);

	if (m_CurrentSegment != -1 && m_CurrentSegment < m_nNumSegments)
		return m_SectorArray[m_CurrentSegment].GetSubObject();
	return LTNULL;
}

void CArcCtrl::ShowSprites(bool bShow)
{
	if (m_SectorArray)
	{
		for (int i = 0; i < m_nNumSegments; i++)
		{
			m_SectorArray[i].ShowSprites(bShow);
		}
	}
}

void CArcCtrl::ShowIcon(int iSeg, bool bShow)
{
	if (m_SectorArray)
	{
		m_SectorArray[iSeg].ShowIcon(bShow);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::ShiftClockwise
//				CArcCtrl::ShiftCounterClockwise
//
//	PURPOSE:	Spawn an animation of all the pieces on the arc moving
//
// ----------------------------------------------------------------------- //

// Menu interaction with the elements
void CArcCtrl::ShiftClockwise(PlayerSubroutine * pNewSub)
{
}

void CArcCtrl::ShiftCounterClockwise(PlayerSubroutine *pNewSub)
{
}

void CArcCtrl::OccupySegment(int segment, PlayerSubroutine * pSub)
{
	if (m_bHasChangedAppearance)
		Build();

	if (segment == -1 || segment >= m_nNumSegments)
		return;

	RemoveHighlighting();

	int iFirst = segment;
	ASSERT(iFirst < 24);
	int iLast = segment + m_nNumHighlightSegments;
 	if (iLast >= m_nNumSegments)
		iLast -= m_nNumSegments;

	// Add the highlighting to the new ones
	int i;
	for (i = 0; i < m_nNumHighlightSegments; i++)
	{
		int drawsegment = segment + i;
		if (drawsegment >= m_nNumSegments)
			drawsegment -= m_nNumSegments;

		m_SectorArray[drawsegment].Occupy(iFirst,
										  iLast,
										  pSub);
	}
	if (pSub->bWorking)
	{
		m_SectorArray[segment].ShowIcon(false);
	}
	AddHighlighting();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::ClearSegment
//
//	PURPOSE:	Set the color of a segment to the empty color, destroy
//				any attached sprite
//
// ----------------------------------------------------------------------- //

void CArcCtrl::ClearSegment(int segment)
{
	if (m_bHasChangedAppearance)
		Build();

	if (segment == -1 || segment >= m_nNumSegments)
		return;

	RemoveHighlighting();

	int iFirst, iLast;
	m_SectorArray[segment].GetRange(iFirst, iLast);
	ASSERT(iFirst < 24);

	if (iFirst == -1 || iLast == -1)
		return;

	if (iLast < iFirst) iLast += m_nNumSegments;
	int iSize = iLast - iFirst;

	// Add the highlighting to the new ones
	int i;
	for (i = 0; i < iSize; i++)
	{
		int drawsegment = segment + i;
		if (drawsegment >= m_nNumSegments)
			drawsegment -= m_nNumSegments;

		m_SectorArray[drawsegment].ClearFX();
	}
	AddHighlighting();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::IgnoreSegment
//
//	PURPOSE:	Flag whether a segment should be ignored by the cursor
//				when in "pickup"/"procedural" mode.
//
// ----------------------------------------------------------------------- //
void CArcCtrl::IgnoreSegment(int segment, bool bIgnore)
{
	if (segment < 0 || segment > m_nNumSegments)
		return;

	m_SectorArray[segment].Ignore(bIgnore);
}

void CArcCtrl::Update()
{
	if (m_bHasChangedAppearance)
		Build();

	RemoveHighlighting();
	AddHighlighting();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::OnMouseMove
//
//	PURPOSE:	Take the latest mouse coordinates and see if any changes
//				need to be made to the interface
//
// ----------------------------------------------------------------------- //
LTBOOL CArcCtrl::OnMouseMove(int mx, int my)
{
	m_mouseX = mx;
	m_mouseY = my;

	if (m_bHasChangedAppearance)
		Build();

	m_fMouseAngle = -1.0f;

	if (m_fTotalAnimTime > 0.0f)
		return LTTRUE;

	int OldSegment = m_CurrentSegment;
	int iNewSegment = -1;

	if (IsOnMe(mx, my))
	{
		// calculate which sector the mouse is on
		// based on the angle and the cursor size
		float fAngleOffset;
		if (m_nNumHighlightSegments == -1)
		{
			fAngleOffset = 0.0f;
		}
		else
		{
			fAngleOffset = m_fSegmentTheta * (0.5f * (m_nNumHighlightSegments-1));
		}
		float fSectorAngle = m_fMouseAngle - fAngleOffset - m_fArcStart;
		if (fSectorAngle <= 0.0f)
			fSectorAngle += 2.0f * MATH_PI;

		iNewSegment = (int)(fSectorAngle / m_fSegmentTheta) % 24;
		ASSERT(iNewSegment < 24);

		// if we're in pickup mode, tweak "old" and "current" to align with any
		// highlighted sector(s).  Also, if in pickup/procedural mode, check for ignore case
		int iFirst, iLast;
		m_SectorArray[iNewSegment].GetRange(iFirst, iLast);
		if (m_nNumHighlightSegments == -1)
		{
			if (m_SectorArray[iNewSegment].ShouldIgnore())
				iNewSegment = -1;
			else if (iFirst != -1)
			{
				iNewSegment = iFirst;
				ASSERT(iNewSegment < 24);
			}
		}
	}

	if (iNewSegment == m_CurrentSegment)
		return LTTRUE;

	// Aha! Must do a sector operation
	// remove highlighting from the old current segment(s), if applicable
	RemoveHighlighting();
	m_CurrentSegment = iNewSegment;
	ASSERT(m_CurrentSegment < m_nNumSegments);
	AddHighlighting();

	return LTTRUE;
}

void CArcCtrl::RemoveHighlighting()
{
	if (m_CurrentSegment == -1)
		return;

	int iNumDraw = m_nNumHighlightSegments;

	// the highlighting corresponds to exactly one occupied/unoccupied segment of 1-3 blocks.
	if (iNumDraw == -1)
	{
		int iFirst, iLast;
		m_SectorArray[m_CurrentSegment].GetRange(iFirst, iLast);
		if (iFirst != -1)
		{
			iNumDraw = iLast - iFirst;
			if (iNumDraw < 0)
				iNumDraw += m_nNumSegments;
		}
		else
		{
			iNumDraw = 1;
		}
	}

	for (int i = 0; i < iNumDraw; i++)
	{
		int drawsegment = m_CurrentSegment + i;
		if (drawsegment >= m_nNumSegments)
			drawsegment -= m_nNumSegments;

		m_SectorArray[drawsegment].RemoveHighlighting();
	}
}

void CArcCtrl::AddHighlighting()
{
	if (m_CurrentSegment == -1)
		return;

	int iNumDraw = m_nNumHighlightSegments;

	// the highlighting corresponds to exactly one occupied/unoccupied segment of 1-3 blocks.
	if (iNumDraw == -1)
	{
		int iFirst, iLast;
		m_SectorArray[m_CurrentSegment].GetRange(iFirst, iLast);
		if (iFirst != -1)
		{
			iNumDraw = iLast - iFirst;
			if (iNumDraw < 0)
				iNumDraw += m_nNumSegments;
		}
		else
		{
			iNumDraw = 1;
		}
	}

	for (int i = 0; i < iNumDraw; i++)
	{
		int drawsegment = m_CurrentSegment + i;
		if (drawsegment >= m_nNumSegments)
			drawsegment -= m_nNumSegments;

		if (m_eArcType == ARC_TYPE_LIBRARY)
		{
			m_SectorArray[drawsegment].AddHighlighting(SEG_LIBRARY_HIGHLIGHT);
		}
		else
		{
			if (m_nNumHighlightSegments == -1)
			{
				m_SectorArray[drawsegment].AddHighlighting(SEG_SYSTEM_HIGHLIGHT);
			}
			else
			{
				if (m_SectorArray[drawsegment].IsOccupied())
				{
					m_SectorArray[drawsegment].AddHighlighting(SEG_SYSTEM_CONFLICT);
				}
				else
				{
					m_SectorArray[drawsegment].AddHighlighting(SEG_SYSTEM_HIGHLIGHT);
				}
			}
		}
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::IsOnMe
//
//	PURPOSE:	Quick test to see if the mouse is somewhere on the ArcCtrl
//
// ----------------------------------------------------------------------- //
LTBOOL CArcCtrl::IsOnMe(int mx, int my)
{
	m_bIsHot = false;

	if (m_fTotalAnimTime > 0.0f)
		return LTFALSE;

	if (m_nNumHighlightSegments == 0)
		return LTFALSE;

	float fInner = m_fInnerRadius - m_fThreshold;
	float fOuter = m_fOuterRadius + m_fThreshold;

	// 1. Fast cull against rectangle
	if (mx > m_Position.x + fOuter || mx < m_Position.x - fOuter)
		return LTFALSE;

	if (my > m_Position.y + fOuter || my < m_Position.y - fOuter)
		return LTFALSE;

	// 2.  Fast cull against radii
	int dx = mx - m_Position.x;
	int dy = my - m_Position.y;

	float fDistSquared = (float)((dx * dx) + (dy * dy));

	if (fDistSquared > fOuter * fOuter)
		return LTFALSE;

	if (fDistSquared < fInner * fInner)
		return LTFALSE;

	m_fMouseAngle = VectorToAngle((float)dx, (float)-dy);

	// 3.  Optional cull against arc
	if (m_fArcStart == m_fArcEnd)
	{
		m_bIsHot = true;
		return LTTRUE;
	}

	if (m_fArcEnd - m_fArcStart >= 2.0f * MATH_PI)
	{
		m_bIsHot = true;
		return LTTRUE;
	}

	if (m_fArcStart < m_fArcEnd)
	{
		if (m_fMouseAngle  < m_fArcStart || m_fMouseAngle > m_fArcEnd)
			return LTFALSE;
		else
		{
			m_bIsHot = true;
			return LTTRUE;
		}
	}
	else // check against an arc that spans the 360 degree end
	{
		if (m_fMouseAngle > m_fArcStart && m_fMouseAngle < 2.0f * MATH_PI)
		{
			m_bIsHot = true;
			return LTTRUE;
		}
		if (m_fMouseAngle < m_fArcEnd && m_fMouseAngle > 0.0f)
		{
			m_bIsHot = true;
			return LTTRUE;
		}
	}
	return LTFALSE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::ComputeOptimalTesselation
//
//	PURPOSE:	Given the current parameters, set the most efficient
//				tesselation value for the rendering
//
// ----------------------------------------------------------------------- //

void CArcCtrl::ComputeOptimalTesselation()
{
	// Sanity check
	if (m_nNumSegments < 1)
		m_nNumSegments = 1;

	// tolerance is how close, in pixels, the approximation should be to a
	// true arc.
	float fTolerance = 1.0f;

	// Maximum tesselation is 24 segments
	const int iMaxTesselation = 24;

	// Start by testing with a tesselation of 1
	m_iTesselation = 1;

	// Here's my beautiful and elegant algorithm.

	// We want to determine how many straight line segments is the bare minimum
	// required in order to approximate the desired curve.  In this case, the
	// curve is an arc with a radius of 'm_fOuterRadius' and a sweep of 'fTheta'
	// radians.

	// The way we do this is to see where the line segment is farthest from the
	// true curve and minimize that distance.  The point where the line segment
	// is farthest is its midpoint.  So (stay with me here) if the line segment
	// is from zero degrees to fThetaPrime, where fThetaPrims = fTheta / iTess,
	// then we could take the midpoint of that line and compare its distance
	// from the origin to the radius.

	// Now here's the really clever bit.  If we took that line segment and
	// ROTATED it clockwise by HALF of fThetaPrime, then the line segment
	// would be perfectly vertical, and the midpoint would lie on the X axis,
	// making the comparison test trivial by eliminating magnitude tests.
	// To compute the x coordinate of the line segment is embarrassingly simple:
	// x = radius * cos(fThetaPrime / 2) !!!!!!

	// So to get the optimal value, we just increase iTess and compute x until
	// x is a tolerable distance from the true radius, or we hit our maximum
	// tesselation.  I rock.

	while (m_iTesselation < iMaxTesselation)
	{
		float fThetaPrime = m_fSegmentTheta / (float)m_iTesselation;
		float fLineX = m_fOuterRadius * ltcosf(fThetaPrime * 0.5);
		float fDelta = m_fOuterRadius - fLineX;

		// Exit when we have the tolerance we want!
		if (LTABS(fDelta) < fTolerance)
			return;

		m_iTesselation++;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::Build()
//
//	PURPOSE:	Reconstruct the drawprims and other computed variables.
//
// ----------------------------------------------------------------------- //
void CArcCtrl::Build()
{
	bool bCircle = false;

	if (m_fArcStart == m_fArcEnd)
	{
		bCircle = true;
	}
	else if (m_fArcEnd - m_fArcStart >= 2.0f * MATH_PI)
	{
		bCircle = true;
	}

	Term();

	m_SectorArray = debug_newa(CArcSector, m_nNumSegments);

	float fSweep = m_fArcEnd - m_fArcStart;
	if (fSweep <= 0.0f)
		fSweep += 2.0f * MATH_PI;

	m_fSegmentTheta = fSweep / (float)m_nNumSegments;

	ComputeOptimalTesselation();

	float fMiniSweep = m_fSegmentTheta / m_iTesselation;	// could theoretically be the same as fSegment


	// Segments
	// number of segment prims is m_iTesselation * m_nNumberSegments;
	m_nSegmentPrims = m_iTesselation * m_nNumSegments;

	// Separators
	// if circle, number of separator prims is m_nNumberSegments;
	// if arc, number of separator prims is m_nNumberSegments -1;
	m_nSeparatorPrims = m_nNumSegments - (bCircle ? 0 : 1);
	m_pSeparatorPrims = debug_newa(LT_POLYF4, m_nSeparatorPrims);

	// Outlines
	// number of outline prims is number of segment prims
	// if inner radius > 1, then number of outline prims is DOUBLE number of segment prims
	// if arc, number of outline prims += 2;
	m_nOutlinePrims = m_nSegmentPrims;
	if (m_fInnerRadius > 1.0f)
		m_nOutlinePrims += m_nSegmentPrims;
	if (!bCircle)
		m_nOutlinePrims += 2;
	m_pOutlinePrims = debug_newa(LT_POLYF4, m_nOutlinePrims);


	for (int i = 0; i < m_nNumSegments; i++)
	{
		float fTheta1 = m_fArcStart + (float)i * m_fSegmentTheta;
		float fTheta2 = fTheta1 + m_fSegmentTheta;

		m_SectorArray[i].Build(i,					// sector number
							  m_Position,			// center of arc
							  m_fInnerRadius,		// inner arc
							  m_fOuterRadius,		// outer arc
							  fTheta1,				// beginning of sweep
							  fTheta2,				// end of sweep
							  m_eArcType);
//							  m_iTesselation);		// number of polies to use
		
		// Check to draw separators
		if (m_bShowOutlines)
		{
			LT_POLYF4 * pSepPoly = LTNULL;
			if (bCircle)
			{
				pSepPoly = &m_pSeparatorPrims[i];
			}
			else if (i > 0)
			{
				pSepPoly = &m_pSeparatorPrims[i-1];
			}
			if (pSepPoly)
			{
				BuildPoly(pSepPoly, m_Position, m_fInnerRadius, m_fOuterRadius, fTheta1, fTheta1 + DEG_TO_RAD * 0.5f);
				g_pDrawPrim->SetRGBA(pSepPoly, m_OutlineColor);
			}

		}

		for (int j = 0; j < m_iTesselation; j++)
		{
			float fThetaA = fTheta1 + (float)j * fMiniSweep;
			float fThetaB = fThetaA + fMiniSweep;
			
			// Check for outlines here.
			if (m_bShowOutlines)
			{
				LT_POLYF4 * pPoly = &m_pOutlinePrims[i * m_iTesselation + j];
				BuildPoly(pPoly, m_Position, m_fOuterRadius, m_fOuterRadius + 2.0f, fThetaA, fThetaB);
				g_pDrawPrim->SetRGBA(pPoly, m_OutlineColor);

				if (m_fInnerRadius > 1.0f)
				{
					pPoly = &m_pOutlinePrims[i * m_iTesselation + j + m_nSegmentPrims];
					BuildPoly(pPoly, m_Position, m_fInnerRadius - 2.0f, m_fInnerRadius, fThetaA, fThetaB);
					g_pDrawPrim->SetRGBA(pPoly, m_OutlineColor);
				}
			}
		}
	}

	// If it's an arc, cap it.
	if (m_bShowOutlines && !bCircle)
	{
		BuildPoly(&m_pOutlinePrims[m_nOutlinePrims-2], m_Position, m_fInnerRadius-2.0f, m_fOuterRadius+2.0f, m_fArcStart, m_fArcStart - DEG_TO_RAD*0.5f);
		BuildPoly(&m_pOutlinePrims[m_nOutlinePrims-1], m_Position, m_fInnerRadius-2.0f, m_fOuterRadius+2.0f, m_fArcEnd, m_fArcEnd + DEG_TO_RAD*0.5f);
		g_pDrawPrim->SetRGBA(&m_pOutlinePrims[m_nOutlinePrims-2], m_OutlineColor);
		g_pDrawPrim->SetRGBA(&m_pOutlinePrims[m_nOutlinePrims-1], m_OutlineColor);
	}

	HOBJECT hCamera = g_pInterfaceMgr->GetInterfaceCamera();
	if (!hCamera) return;

    g_pLTClient->GetObjectPos(hCamera, &g_vPos);
    g_pLTClient->GetObjectRotation(hCamera, &g_rRot);
	g_vU = g_rRot.Up();
	g_vR = g_rRot.Right();
	g_vF = g_rRot.Forward();

	m_bHasChangedAppearance = LTFALSE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::VectorToAngle
//
//	PURPOSE:	Take a vector from origin (in cartesian space, not screen space)
//				Return the corresponding angle in radians
//
// ----------------------------------------------------------------------- //

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CArcCtrl::HitArcEnd
//
//	PURPOSE:	Tell if the mouse is in the ring band just outside one end of
//				a partial arc. The library rotation arrows are there.
//
// ----------------------------------------------------------------------- //

ArcEnd CArcCtrl::HitArcEnd(int mx, int my, float fWidthDegrees)
{
	if (m_fArcStart == m_fArcEnd || m_fArcEnd - m_fArcStart >= 2.0f * MATH_PI)
		return ARC_END_NONE;

	float fInner = m_fInnerRadius - m_fThreshold;
	float fOuter = m_fOuterRadius + m_fThreshold;
	int dx = mx - m_Position.x;
	int dy = my - m_Position.y;
	float fDistSquared = (float)((dx * dx) + (dy * dy));
	if (fDistSquared > fOuter * fOuter || fDistSquared < fInner * fInner)
		return ARC_END_NONE;

	float fAngle = VectorToAngle((float)dx, (float)-dy);
	float fWidth = fWidthDegrees * DEG_TO_RAD;

	float fBeforeStart = m_fArcStart - fAngle;
	if (fBeforeStart < 0.0f)
		fBeforeStart += 2.0f * MATH_PI;
	if (fBeforeStart > 0.0f && fBeforeStart <= fWidth)
		return ARC_END_START;

	float fAfterEnd = fAngle - m_fArcEnd;
	if (fAfterEnd < 0.0f)
		fAfterEnd += 2.0f * MATH_PI;
	if (fAfterEnd > 0.0f && fAfterEnd <= fWidth)
		return ARC_END_END;

	return ARC_END_NONE;
}

float CArcCtrl::VectorToAngle( float x, float y )
{
	// easy case, vector is too small
	if ( ( EPSILON > LTABS( x ) ) &&
	     ( EPSILON > LTABS( y ) ) )
	{
		return 0.0f;
	}

	// are we on the y-axis?
	if (LTABS(x) < EPSILON)
	{
		return (y > 0.0f ? MATH_HALFPI :  1.5f * MATH_PI);
	}
	// are we on the x-axis?
	if (LTABS(y) < EPSILON)
	{
		return (x > 0.0f ? 0 : MATH_PI);
	}

	float result;
	if ( ( 0.0f <= x ) && ( 0.0f <= y ) )
	{
		// quadrant 1
		result = ltatanf( static_cast< double >( y / x ) );
	}
	else if ( ( 0.0f >= x ) && ( 0.0f <= y ) )
	{
		// quadrant 2
		result = ( MATH_PI - ltatanf( static_cast< double >( - y / x ) ) );
	}
	else if ( ( 0.0f >= x ) && ( 0.0f >= y ) )
	{
		// quadrant 3
		result = ( MATH_PI - ltatanf( static_cast< double >( - y / x ) ) );
	}
	else if ( ( 0.0f <= x ) && ( 0.0f >= y ) )
	{
		// quadrant 4
		result = ( 2 * MATH_PI + ltatanf( static_cast< double >( y / x ) ) );
	}
	else
	{
		// shouldn't be able to get here
		ASSERT( 0 );
		result = 0.0f;
	}
	return result;
}

