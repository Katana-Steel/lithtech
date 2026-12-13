#include "Stdafx.h"
#include "OptimizerCtrl.h"
#include "Screen4x3.h"
#include "InterfaceMgr.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "ClientSoundMgr.h"
#include "ArcCtrl.h"

namespace
{
	void PlayAnim(HOBJECT hObj, const char * szAnim, bool bLoop)
	{
		if (!hObj)
			return;
		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, const_cast<char *>(szAnim));
		if (hAnim == INVALID_MODEL_ANIM)
		{
			g_pLTClient->CPrint("COptimizerCtrl: the optimizer piece has no animation %s.", szAnim);
			return;
		}
		g_pLTClient->SetModelAnimation(hObj, hAnim);
		g_pModelLT->SetLooping(hObj, MAIN_TRACKER, bLoop);
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, true);
	}

	void ShowObject(HOBJECT hObj, bool bShow)
	{
		if (hObj)
			g_pCommonLT->SetObjectFlags(hObj, OFT_Flags, bShow ? FLAG_VISIBLE : 0, FLAG_VISIBLE);
	}

	bool IsAnimDone(HOBJECT hObj)
	{
		uint32 dwState = 0;
		if (!hObj || g_pModelLT->GetPlaybackState(hObj, MAIN_TRACKER, dwState) != LT_OK)
			return true;
		return (dwState & MS_PLAYDONE) != 0;
	}
}

COptimizerCtrl::COptimizerCtrl()
{
	m_bInit = m_bHasSub = m_bUsed = m_bHover = m_bExcited = false;
	m_hLive = m_hDead = m_hBack = LTNULL;
	m_pPieceMaker = LTNULL;
	m_pSubFX = LTNULL;
}

COptimizerCtrl::~COptimizerCtrl()
{
	Term();
}

void COptimizerCtrl::DestroySubPiece()
{
	if (m_pSubFX)
	{
		g_pInterfaceMgr->RemoveInterfaceSFX(m_pSubFX);
		m_pSubFX->Reset();
		m_pSubFX->Term();
		debug_delete(m_pSubFX);
		m_pSubFX = LTNULL;
	}
	if (m_pPieceMaker)
	{
		debug_delete(m_pPieceMaker);
		m_pPieceMaker = LTNULL;
	}
}

void COptimizerCtrl::PlaceSubPiece()
{
	if (!m_pSubFX || !m_pSubFX->GetObject() || !m_hLive)
		return;
	HMODELSOCKET hSocket;
	LTransform transform;
	if (g_pModelLT->GetSocket(m_hLive, "TopSckt", hSocket) != LT_OK ||
		g_pModelLT->GetSocketTransform(m_hLive, hSocket, transform, LTTRUE) != LT_OK)
		return;
	g_pLTClient->SetObjectPosAndRotation(m_pSubFX->GetObject(), &transform.m_Pos, &transform.m_Rot);
}

void COptimizerCtrl::Init(HOBJECT hLive, HOBJECT hDead, HOBJECT hBack)
{
	Term();
	if (!hLive || !hDead)
	{
		g_pLTClient->CPrint("COptimizerCtrl: the menu pieces optimizer and dead_optimizer are missing.");
		return;
	}

	m_bInit = true;
	m_hLive = hLive;
	m_hDead = hDead;
	m_hBack = hBack;
	PlayAnim(m_hLive, "liveloopmenu", true);
	PlayAnim(m_hDead, "deadloop", true);
	ShowObject(m_hDead, false);
	PlayAnim(m_hBack, "loop", true);

	ApplyScreenLayout();
}

void COptimizerCtrl::ApplyScreenLayout()
{
	LTRect rect = g_pLayoutMgr->GetScreenCustomRect(SCREEN_ID_SUBROUTINES, "OptimizerHitRect");
	m_HitRect.left = (int)To4x3ScreenX((float)rect.left);
	m_HitRect.top = (int)To4x3ScreenY((float)rect.top);
	m_HitRect.right = (int)To4x3ScreenX((float)rect.right);
	m_HitRect.bottom = (int)To4x3ScreenY((float)rect.bottom);
}

void COptimizerCtrl::Term()
{
	if (m_FX.IsValid())
		g_pInterfaceMgr->RemoveInterfaceFX(&m_FX);
	DestroySubPiece();
	m_bInit = m_bHasSub = m_bUsed = m_bHover = m_bExcited = false;
	m_hLive = m_hDead = m_hBack = LTNULL;
}

// Retail takes a subroutine that is not Gold, and that is okay or corrupt.
bool COptimizerCtrl::CanAccept(PlayerSubroutine * pSub) const
{
	if (!m_bInit || m_bHasSub || m_bUsed || !pSub)
		return false;
	if (pSub->eVersion >= VERSION_GOLD)
		return false;
	return pSub->eState == SUBSTATE_OKAY || pSub->eState == SUBSTATE_CORRUPT;
}

void COptimizerCtrl::OnMouseMove(int x, int y, PlayerSubroutine * pCursorSub)
{
	if (!m_bInit || m_bHasSub)
		return;

	bool bHover = x >= m_HitRect.left && x <= m_HitRect.right && y >= m_HitRect.top && y <= m_HitRect.bottom;
	bool bExcited = CanAccept(pCursorSub);
	if ((bHover == m_bHover && bExcited == m_bExcited) || m_bUsed)
	{
		m_bHover = bHover;
		return;
	}

	if (!bExcited)
		PlayAnim(m_hLive, "liveloopmenu", true);
	else if (bHover)
		PlayAnim(m_hLive, "excitedloop", true);
	else
		PlayAnim(m_hLive, "excitedloop_menu", true);

	m_bHover = bHover;
	m_bExcited = bExcited;
}

void COptimizerCtrl::Optimize(PlayerSubroutine * pSub)
{
	if (!CanAccept(pSub))
		return;

	pSub->eVersion = (SubVersion)(pSub->eVersion + 1);
	PlayAnim(m_hLive, "optimize", false);
	g_pClientSoundMgr->PlaySoundLocal("optimize");

	INT_FX * pFX = g_pLayoutMgr->GetFX("SUBS_optimize");
	if (pFX)
		g_pInterfaceMgr->AddInterfaceFX(&m_FX, pFX->szFXName, pFX->vPos, false);
	else
		g_pLTClient->CPrint("COptimizerCtrl: no layout FX SUBS_optimize.");

	// Retail shows the subroutine on the socket TopSckt of the optimizer while it works.
	m_pPieceMaker = debug_new(CArcSector);
	m_pSubFX = m_pPieceMaker->CreateIconModel(pSub);
	if (m_pSubFX)
	{
		PlayAnim(m_pSubFX->GetObject(), "loop", true);
		g_pInterfaceMgr->AddInterfaceSFX(m_pSubFX, IFX_MENU_ATTACH);
		PlaceSubPiece();
	}
	else
		g_pLTClient->CPrint("COptimizerCtrl: cannot create the model of the dropped subroutine.");

	m_bHasSub = true;
}

// After the optimize animation the optimizer is dead.
void COptimizerCtrl::Update()
{
	if (!m_bInit || m_bUsed || !m_bHasSub)
		return;
	PlaceSubPiece();
	if (!IsAnimDone(m_hLive))
		return;

	if (m_FX.IsValid())
		g_pInterfaceMgr->RemoveInterfaceFX(&m_FX);
	DestroySubPiece();
	m_bUsed = true;
	m_bHasSub = false;
	ShowObject(m_hLive, false);
	ShowObject(m_hDead, true);
}
