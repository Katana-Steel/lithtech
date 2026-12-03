//-------------------------------------------------------------------------
//
// MODULE  : ProceduralCtrl.cpp
//
// PURPOSE : GUI element for interacting with procedurals
//
// CREATED : 4/3/02 - for TRON
//
// (c) 2001-2002 Monolith Productions, Inc.  All Rights Reserved
//
//-------------------------------------------------------------------------

// write the renderFX function

#include "Stdafx.h"
#include "ProceduralCtrl.h"
#include "Screen4x3.h"
#include "ArcCtrl.h"
#include "InterfaceMgr.h"
#include "ClientSoundMgr.h"

namespace
{
	// Retail CSHELL.DLL 10212558: the ring piece of each build.
	const char * const kRingPiece[LAST_VERSION] = { "optring_alpha", "optring_beta", "optring_gold" };

	void ShowPiece(CBaseScaleFX * pFX, bool bShow)
	{
		if (!pFX)
			return;
		if (bShow)
			g_pInterfaceMgr->AddInterfaceSFX(pFX, IFX_MENU_ATTACH);
		else
			g_pInterfaceMgr->RemoveInterfaceSFX(pFX);
	}

	void DestroyPiece(CBaseScaleFX *& pFX)
	{
		if (!pFX)
			return;
		g_pInterfaceMgr->RemoveInterfaceSFX(pFX);
		pFX->Reset();
		pFX->Term();
		debug_delete(pFX);
		pFX = LTNULL;
	}

	bool PlayAnim(HOBJECT hObj, const char * szAnim, bool bLoop)
	{
		if (!hObj)
			return false;
		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, const_cast<char *>(szAnim));
		if (hAnim == INVALID_MODEL_ANIM)
		{
			g_pLTClient->CPrint("ProceduralCtrl: a dock piece has no animation %s.", szAnim);
			return false;
		}
		g_pLTClient->SetModelAnimation(hObj, hAnim);
		g_pModelLT->SetLooping(hObj, MAIN_TRACKER, bLoop);
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, true);
		return true;
	}

	// Retail holds the progress animation at the percent done (CSHELL.DLL 1004d9f0).
	void HoldAnimAt(HOBJECT hObj, float fFraction)
	{
		uint32 nLength = 0;
		if (!hObj || g_pModelLT->GetCurAnimLength(hObj, MAIN_TRACKER, nLength) != LT_OK)
			return;
		fFraction = LTCLAMP(fFraction, 0.0f, 1.0f);
		g_pModelLT->SetCurAnimTime(hObj, MAIN_TRACKER, (uint32)(fFraction * (float)nLength));
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, false);
	}

	void PlaceAtTransform(CBaseScaleFX * pFX, const LTransform & transform)
	{
		if (pFX && pFX->GetObject())
			g_pLTClient->SetObjectPosAndRotation(pFX->GetObject(), &transform.m_Pos, &transform.m_Rot);
	}
}

CProceduralCtrl::CProceduralCtrl()
{
	m_pProc			= LTNULL;
	m_hObj			= LTNULL;
	m_szSocketName[0] = 0;
	m_bHot			= false;
	m_bOver			= false;
	m_CenterPos.x	= 0;
	m_CenterPos.y	= 0;
	m_iRadius		= 0;
	m_pPieceMaker	= LTNULL;
	m_pWorkingFX	= LTNULL;
	m_pProgressFX	= LTNULL;
	m_pSubroutineFX	= LTNULL;
	m_pSubBuildFX	= LTNULL;
	m_hWorkSound	= LTNULL;
}

CProceduralCtrl::~CProceduralCtrl()
{
	Term();
}

void CProceduralCtrl::AssociateHObject(HOBJECT hObj, const char * szSocketName)
{
	m_hObj = hObj;
	m_szSocketName[0] = 0;
	if (szSocketName)
		SAFE_STRCPY(m_szSocketName, szSocketName);

	// The screen builds its pieces after the procedurals. Show a hooked subroutine now.
	if (m_hObj && m_pProc && m_pProc->pSub)
		CreateSubPieces();
}

// Retail shows a dock only for a procedural that the player has.
bool CProceduralCtrl::Init(Procedural * pProc)
{
	Term();
	if (!pProc || !pProc->bPlayerHasThis)
		return true;

	m_pProc = pProc;
	ApplyScreenLayout();
	return true;
}

void CProceduralCtrl::ApplyScreenLayout()
{
	if (!m_pProc)
		return;
	m_CenterPos.x = (int)To4x3ScreenX((float)m_pProc->CenterPos.x);
	m_CenterPos.y = (int)To4x3ScreenY((float)m_pProc->CenterPos.y);
	m_iRadius = (int)(m_pProc->iRadius * Get4x3Scale());
}

void CProceduralCtrl::Term()
{
	DestroySubPieces();
	if (m_pPieceMaker)
	{
		debug_delete(m_pPieceMaker);
		m_pPieceMaker = LTNULL;
	}
	m_pProc = LTNULL;
	m_hObj = LTNULL;
	m_szSocketName[0] = 0;
	m_bHot = false;
	m_bOver = false;
}

void CProceduralCtrl::CreateSubPieces()
{
	DestroySubPieces();
	if (!m_pProc || !m_pProc->pSub || !m_hObj)
		return;

	PlayerSubroutine * pSub = m_pProc->pSub;
	if (!m_pPieceMaker)
		m_pPieceMaker = debug_new(CArcSector);

	PlayAnim(m_hObj, "loop", true);

	m_pWorkingFX = m_pPieceMaker->CreatePieceModel("proc_working");
	if (m_pWorkingFX)
	{
		PlayAnim(m_pWorkingFX->GetObject(), "still", true);
		ShowPiece(m_pWorkingFX, true);
	}

	m_pProgressFX = m_pPieceMaker->CreatePieceModel("proc_progress");
	if (m_pProgressFX)
	{
		PlayAnim(m_pProgressFX->GetObject(), "progress", false);
		HoldAnimAt(m_pProgressFX->GetObject(), pSub->fPercentDone);
		ShowPiece(m_pProgressFX, true);
	}

	// A bad block shows no icon. The port procedural shows foreign_sub, and the disinfect
	// procedural adds the ring of the build (retail Effect 1 and 2).
	if (pSub->pTronSubroutine && pSub->pTronSubroutine->eFunction != FUNCTION_BADBLOCK)
	{
		if (m_pProc->eAffectState == SUBSTATE_FOREIGN)
			m_pSubroutineFX = m_pPieceMaker->CreatePieceModel("foreign_sub");
		else
			m_pSubroutineFX = m_pPieceMaker->CreateIconModel(pSub);
		if (m_pSubroutineFX)
		{
			PlayAnim(m_pSubroutineFX->GetObject(), "loop", true);
			ShowPiece(m_pSubroutineFX, true);
		}

		if (m_pProc->eAffectState == SUBSTATE_CORRUPT && pSub->eVersion < LAST_VERSION)
		{
			m_pSubBuildFX = m_pPieceMaker->CreatePieceModel(kRingPiece[pSub->eVersion]);
			if (m_pSubBuildFX)
			{
				PlayAnim(m_pSubBuildFX->GetObject(), "loop", true);
				ShowPiece(m_pSubBuildFX, true);
			}
		}
	}

	StartWorkSound();
}

void CProceduralCtrl::DestroySubPieces()
{
	StopWorkSound();
	DestroyPiece(m_pWorkingFX);
	DestroyPiece(m_pProgressFX);
	DestroyPiece(m_pSubroutineFX);
	DestroyPiece(m_pSubBuildFX);
	// This frees the icon skin lists.
	if (m_pPieceMaker)
		m_pPieceMaker->ClearFX();
}

void CProceduralCtrl::StartWorkSound()
{
	StopWorkSound();
	if (m_pProc && m_pProc->szWorkSound[0])
		m_hWorkSound = g_pClientSoundMgr->PlaySoundLocal(m_pProc->szWorkSound);
}

void CProceduralCtrl::StopWorkSound()
{
	if (m_hWorkSound)
		g_pLTClient->SoundMgr()->KillSound(m_hWorkSound);
	m_hWorkSound = LTNULL;
}

bool CProceduralCtrl::Render()
{
	if (!m_pProc || !m_hObj || !m_szSocketName[0])
		return true;

	if (m_pProc->pSub && m_pProgressFX)
		HoldAnimAt(m_pProgressFX->GetObject(), m_pProc->pSub->fPercentDone);

	HMODELSOCKET hSocket;
	LTransform transform;
	if (g_pModelLT->GetSocket(m_hObj, m_szSocketName, hSocket) != LT_OK ||
		g_pModelLT->GetSocketTransform(m_hObj, hSocket, transform, LTTRUE) != LT_OK)
		return true;

	// Retail puts the icon and the ring on a proc_bottom socket, which proc_base.ltb
	// does not have. They go on the socket of the dock with the other pieces.
	PlaceAtTransform(m_pWorkingFX, transform);
	PlaceAtTransform(m_pProgressFX, transform);
	PlaceAtTransform(m_pSubroutineFX, transform);
	PlaceAtTransform(m_pSubBuildFX, transform);
	return true;
}

LTBOOL CProceduralCtrl::OnMouseMove(int mx, int my, PlayerSubroutine * pCursorSub)
{
	if (!m_pProc)
		return LTTRUE;

	bool bWasHot = m_bHot;
	bool bWasOver = m_bOver;
	m_bOver = mx >= m_CenterPos.x - m_iRadius && mx <= m_CenterPos.x + m_iRadius &&
		my >= m_CenterPos.y - m_iRadius && my <= m_CenterPos.y + m_iRadius;
	bool bAccepts = !pCursorSub || pCursorSub->eState == m_pProc->eAffectState;
	m_bHot = m_bOver && bAccepts;

	// Retail CSHELL.DLL 1004f549: a carried subroutine that enters the dock plays a yes or no sound.
	if (pCursorSub && m_bOver && !bWasOver)
		g_pClientSoundMgr->PlaySoundLocal(bAccepts ? "mouseover_procedural_yes" : "mouseover_procedural_no");

	// The base model has a highlight loop.
	if (m_bHot != bWasHot && m_hObj)
		PlayAnim(m_hObj, m_bHot ? "hl_loop" : "loop", true);
	return LTTRUE;
}

void CProceduralCtrl::RemoveSub()
{
	if (!m_pProc || !m_pProc->pSub)
		return;
	DestroySubPieces();
	m_pProc->pSub = LTNULL;
}

void CProceduralCtrl::AddSub(PlayerSubroutine * pSub)
{
	if (!m_pProc || !pSub)
		return;
	m_pProc->pSub = pSub;
	CreateSubPieces();
}
