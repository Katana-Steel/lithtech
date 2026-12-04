//-------------------------------------------------------------------------
//
// MODULE  : RatingCtrl.cpp
//
// PURPOSE : The performance rating rows and the build points bar of the
//			 subroutines screen
//
//-------------------------------------------------------------------------

#include "Stdafx.h"
#include "RatingCtrl.h"
#include "InterfaceMgr.h"
#include "ClientSoundMgr.h"
#include "RetailStrings.h"
#include "RatingMgr.h"

namespace
{
	const float kFillSpeed = 40.0f;			// percent per second, retail +0x1c and +0x30
	const float kPulseSpeed = 1.5f;			// retail 10212d14
	const float kPulseMin = 0.2f;			// retail 10212d18
	const float kTextFadeTime = 1.0f;
	const uint8 kTextSize = 16;				// retail 101e2b20
	const int kRatingNameId = 3850;
	const int kRatingHelpId = 3855;
	const int kDecreaseHintId = 3860;
	const int kIncreaseHintId = 3861;
	const char * const kHoverSound = "interface\\subroutines\\snd\\mouseover.wav";

	// Retail 1004ff30: the bar is a ring part around the hub centre (640 x 480 units).
	const float kBarCenterX = 320.0f;
	const float kBarCenterY = 240.0f;
	const float kBarTop = 182.0f;
	const float kBarBottom = 300.0f;
	const float kBarInnerRadius = 107.0f;
	const float kBarOuterRadius = 114.0f;

	float Now()
	{
		return g_pLTClient->GetTime();
	}

	bool PlayAnim(CBaseScaleFX * pFX, const char * szAnim, bool bLoop, bool bPlay)
	{
		HOBJECT hObj = pFX ? pFX->GetObject() : LTNULL;
		if (!hObj)
			return false;
		HMODELANIM hAnim = g_pLTClient->GetAnimIndex(hObj, const_cast<char *>(szAnim));
		if (hAnim == INVALID_MODEL_ANIM)
		{
			char szModel[128] = "";
			g_pModelLT->GetModelDBFilename(hObj, szModel, sizeof(szModel));
			g_pLTClient->CPrint("CRatingCtrl: the rating piece %s has no animation %s.", szModel, szAnim);
			return false;
		}
		g_pLTClient->SetModelAnimation(hObj, hAnim);
		g_pModelLT->SetLooping(hObj, MAIN_TRACKER, bLoop);
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, bPlay);
		return true;
	}

	// Retail 1004d9f0 sets the animation time in milliseconds to the percent, and stops it.
	void HoldAt(CBaseScaleFX * pFX, float fPercent)
	{
		HOBJECT hObj = pFX ? pFX->GetObject() : LTNULL;
		if (!hObj)
			return;
		int nPercent = (int)fPercent;
		nPercent = LTCLAMP(nPercent, 0, 100);
		g_pModelLT->SetCurAnimTime(hObj, MAIN_TRACKER, (uint32)nPercent);
		g_pModelLT->SetPlaying(hObj, MAIN_TRACKER, false);
	}

	bool IsAnimDone(CBaseScaleFX * pFX)
	{
		HOBJECT hObj = pFX ? pFX->GetObject() : LTNULL;
		uint32 nState = 0;
		return !hObj || (g_pModelLT->GetPlaybackState(hObj, MAIN_TRACKER, nState) == LT_OK && (nState & MS_PLAYDONE));
	}

	float StepTowards(float fValue, float fTarget, float fStep)
	{
		if (fValue < fTarget)
			return LTMIN(fValue + fStep, fTarget);
		return LTMAX(fValue - fStep, fTarget);
	}
}

// ----------------------------------------------------------------------- //
// CBuildPointsBar
// ----------------------------------------------------------------------- //

CBuildPointsBar::CBuildPointsBar()
{
	m_pPiece = LTNULL;
	m_bActive = false;
	m_bShown = false;
	m_bHot = false;
	m_bMouseLeft = false;
	m_nPoints = 0;
	m_nPointsPerLevel = 1;
	m_fTargetPercent = 0.0f;
	m_fPercent = 0.0f;
	m_fAlpha = 1.0f;
	m_fAlphaDir = -1.0f;
	m_fLastTime = 0.0f;
}

// Retail 1004fc80 and 1007f990: the bar and the arrows work only if the player has points.
void CBuildPointsBar::Create(CBaseScaleFX * pPiece, int nPoints, int nPointsPerLevel)
{
	Term();
	m_pPiece = pPiece;
	m_nPointsPerLevel = LTMAX(1, nPointsPerLevel);
	m_bActive = nPoints > 0;
	m_nPoints = 0;
	AddPoints(nPoints);
	m_fPercent = 0.0f;
	if (m_pPiece && m_pPiece->GetObject())
		g_pModelLT->SetPlaying(m_pPiece->GetObject(), MAIN_TRACKER, false);
	HoldAt(m_fPercent);
	m_fLastTime = Now();
	m_fAlpha = 1.0f;
	m_fAlphaDir = -1.0f;
}

void CBuildPointsBar::Term()
{
	ShowPiece(false);
	m_pPiece = LTNULL;
	m_bActive = false;
	m_bHot = false;
}

void CBuildPointsBar::AddPoints(int nDelta)
{
	m_nPoints += nDelta;
	m_fTargetPercent = (float)(int)(100.0f / (float)m_nPointsPerLevel * (float)m_nPoints);
	if (m_fTargetPercent > 100.0f)
		m_fTargetPercent = 100.0f;
}

void CBuildPointsBar::ShowPiece(bool bShow)
{
	if (!m_pPiece || bShow == m_bShown)
		return;
	m_bShown = bShow;
	if (bShow)
		g_pInterfaceMgr->AddInterfaceSFX(m_pPiece, IFX_WORLD);
	else
		g_pInterfaceMgr->RemoveInterfaceSFX(m_pPiece);
}

void CBuildPointsBar::HoldAt(float fPercent)
{
	::HoldAt(m_pPiece, fPercent);
}

// Retail 10050090: the bar shows while the player has points to spend, and its alpha pulses.
void CBuildPointsBar::Update()
{
	float fNow = Now();
	float fDelta = fNow - m_fLastTime;
	m_fLastTime = fNow;

	ShowPiece(m_bActive);
	HOBJECT hObj = m_pPiece ? m_pPiece->GetObject() : LTNULL;
	if (m_bShown && hObj)
	{
		m_fAlpha += fDelta * kPulseSpeed * m_fAlphaDir;
		if (m_fAlpha <= kPulseMin || m_fAlpha >= 1.0f)
		{
			m_fAlpha = LTCLAMP(m_fAlpha, kPulseMin, 1.0f);
			m_fAlphaDir = -m_fAlphaDir;
		}
		float r, g, b, a;
		g_pLTClient->GetObjectColor(hObj, &r, &g, &b, &a);
		g_pLTClient->SetObjectColor(hObj, r, g, b, m_fAlpha);
	}

	if ((int)m_fPercent != (int)m_fTargetPercent)
	{
		m_fPercent = StepTowards(m_fPercent, m_fTargetPercent, fDelta * kFillSpeed);
		HoldAt(m_fPercent);
	}
}

void CBuildPointsBar::OnMouseMove(int x, int y)
{
	m_bHot = false;
	if (!m_bShown)
		return;
	float fScale = g_pInterfaceResMgr->GetYRatio();
	float fX = ((float)x - (float)g_pInterfaceResMgr->Get4x3Offset()) / fScale;
	float fY = (float)y / fScale;
	m_bMouseLeft = fX < kBarCenterX;
	if (fY < kBarTop || fY > kBarBottom)
		return;
	float dx = fX - kBarCenterX, dy = fY - kBarCenterY;
	float fDist2 = dx * dx + dy * dy;
	m_bHot = fDist2 >= kBarInnerRadius * kBarInnerRadius && fDist2 <= kBarOuterRadius * kBarOuterRadius;
}

LTIntPt CBuildPointsBar::GetToolTipPoint() const
{
	float fScale = g_pInterfaceResMgr->GetYRatio();
	float fX = m_bMouseLeft ? kBarCenterX + kBarInnerRadius : kBarCenterX - kBarInnerRadius;
	return LTIntPt((int)(fX * fScale) + g_pInterfaceResMgr->Get4x3Offset(), (int)(kBarCenterY * fScale));
}

// ----------------------------------------------------------------------- //
// CRatingCtrl
// ----------------------------------------------------------------------- //

CRatingCtrl::CRatingCtrl()
{
	m_eRating = Rating_Health;
	m_bCreated = false;
	m_pBar = m_pFixedBar = m_pLeft = m_pRight = m_pSurge = LTNULL;
	m_bBarShown = m_bFixedBarShown = m_bLeftShown = m_bRightShown = m_bSurgeShown = false;
	m_bButtonsShown = false;
	m_bTextShown = false;
	m_pPoints = LTNULL;
	m_nMin = 0;
	m_nMax = 20;
	m_nValue = 0;
	m_nOpenValue = 0;
	m_fTargetPercent = 0.0f;
	m_fPercent = 0.0f;
	m_fLastTime = 0.0f;
	m_bInRect = m_bCanDecrease = m_bCanIncrease = m_bOverLeft = m_bOverRight = false;
	m_pText = LTNULL;
	m_fTextFade = 0.0f;
}

void CRatingCtrl::ShowPiece(CBaseScaleFX * pFX, bool & bShown, bool bShow)
{
	if (!pFX || bShow == bShown)
		return;
	bShown = bShow;
	if (bShow)
		g_pInterfaceMgr->AddInterfaceSFX(pFX, IFX_WORLD);
	else
		g_pInterfaceMgr->RemoveInterfaceSFX(pFX);
}

// Retail 100509f0.
void CRatingCtrl::Create(PerformanceRating eRating, const Pieces & pieces, CBuildPointsBar * pPoints,
						 const LTRect & rcLeft, const LTRect & rcRight)
{
	Term();
	m_eRating = eRating;
	m_pBar = pieces.pBar;
	m_pFixedBar = pieces.pFixedBar;
	m_pLeft = pieces.pLeft;
	m_pRight = pieces.pRight;
	m_pSurge = pieces.pSurge;
	m_pPoints = pPoints;
	m_rcLeft = rcLeft;
	m_rcRight = rcRight;

	m_nMin = g_pRatingMgr->GetMinRating(eRating);
	m_nMax = g_pRatingMgr->GetMaxRating(eRating);
	m_nValue = g_pRatingMgr->GetRating(eRating);
	m_nOpenValue = m_nValue;

	ShowPiece(m_pFixedBar, m_bFixedBarShown, true);
	ShowPiece(m_pBar, m_bBarShown, true);
	ShowPiece(m_pSurge, m_bSurgeShown, m_nValue == m_nMax);
	m_bButtonsShown = false;

	SetFillTarget();
	m_fPercent = 0.0f;
	// Retail 10050bc1: the _bar model fills by the rating, the _fixedbar model stays at time 0.
	PlayAnim(m_pBar, "fill", false, false);
	PlayAnim(m_pFixedBar, "loop", false, false);
	HoldAt(m_pFixedBar, 0.0f);
	HoldAt(m_pBar, m_fPercent);
	m_fLastTime = Now();

	char szName[64] = "";
	if (!LoadRetailString(kRatingNameId + (int)eRating, szName, sizeof(szName)))
		g_pLTClient->CPrint("CRatingCtrl: no retail string %d for the name of rating %d.", kRatingNameId + (int)eRating, (int)eRating);
	float fScale = g_pInterfaceResMgr->GetYRatio();
	m_pText = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(0), szName, 0.0f, 0.0f);
	if (m_pText)
	{
		m_pText->SetCharScreenHeight((uint8)(kTextSize * fScale));
		// Retail 10050d0e: right of the left arrow, near its bottom.
		m_pText->SetPosition((float)m_rcLeft.right + 2.0f, (float)m_rcLeft.bottom - (float)eRating - 4.0f);
	}
	m_bTextShown = false;
	m_bInRect = m_bCanDecrease = m_bCanIncrease = m_bOverLeft = m_bOverRight = false;
	m_bCreated = true;
}

void CRatingCtrl::Term()
{
	ShowPiece(m_pBar, m_bBarShown, false);
	ShowPiece(m_pFixedBar, m_bFixedBarShown, false);
	ShowPiece(m_pLeft, m_bLeftShown, false);
	ShowPiece(m_pRight, m_bRightShown, false);
	ShowPiece(m_pSurge, m_bSurgeShown, false);
	m_pBar = m_pFixedBar = m_pLeft = m_pRight = m_pSurge = LTNULL;
	if (m_pText)
		g_pFontManager->DestroyPolyString(m_pText);
	m_pText = LTNULL;
	m_bTextShown = false;
	m_bCreated = false;
	m_bInRect = false;
}

// Retail 10050670.
void CRatingCtrl::Show(bool bShow)
{
	m_bTextShown = bShow;
	ShowPiece(m_pBar, m_bBarShown, bShow);
	ShowPiece(m_pFixedBar, m_bFixedBarShown, bShow);
	ShowPiece(m_pLeft, m_bLeftShown, bShow);
	ShowPiece(m_pRight, m_bRightShown, bShow);
	ShowPiece(m_pSurge, m_bSurgeShown, bShow);
}

// Retail 10050650: the name fades in over one second.
void CRatingCtrl::ShowText()
{
	m_bTextShown = true;
	m_fTextFade = kTextFadeTime;
}

void CRatingCtrl::SetFillTarget()
{
	int nRange = m_nMax - m_nMin;
	m_fTargetPercent = nRange > 0 ? (float)(int)(100.0f / (float)nRange * (float)m_nValue) : 100.0f;
}

void CRatingCtrl::Press(CBaseScaleFX * pFX)
{
	PlayAnim(pFX, "press", false, true);
}

// Retail 10051020.
void CRatingCtrl::Update(HOBJECT hHub)
{
	if (!m_bCreated)
		return;
	float fNow = Now();
	float fDelta = fNow - m_fLastTime;
	m_fLastTime = fNow;
	if (m_fTextFade > 0.0f)
		m_fTextFade -= fDelta;

	if (m_pPoints && m_pPoints->IsActive() && !m_bButtonsShown)
	{
		ShowPiece(m_pLeft, m_bLeftShown, true);
		ShowPiece(m_pRight, m_bRightShown, true);
		m_bButtonsShown = true;
	}

	// Retail 1004d9d0: a button plays "press" once, then "loop".
	CBaseScaleFX * aButtons[] = { m_pLeft, m_pRight };
	for (CBaseScaleFX * pButton : aButtons)
	{
		HOBJECT hObj = pButton ? pButton->GetObject() : LTNULL;
		if (!hObj)
			continue;
		HMODELANIM hPress = g_pLTClient->GetAnimIndex(hObj, const_cast<char *>("press"));
		if (hPress != INVALID_MODEL_ANIM && g_pLTClient->GetModelAnimation(hObj) == hPress && IsAnimDone(pButton))
			PlayAnim(pButton, "loop", true, true);
	}

	if ((int)m_fPercent != (int)m_fTargetPercent)
		m_fPercent = StepTowards(m_fPercent, m_fTargetPercent, fDelta * kFillSpeed);
	HoldAt(m_pBar, m_fPercent);

	// Retail 10050b30 puts the surge piece on the hub socket skt_ratbar_<n>.
	HOBJECT hSurge = m_pSurge ? m_pSurge->GetObject() : LTNULL;
	if (hHub && hSurge)
	{
		char szSocket[32];
		sprintf(szSocket, "skt_ratbar_%d", (int)m_eRating + 1);
		HMODELSOCKET hSocket;
		LTransform transform;
		if (g_pModelLT->GetSocket(hHub, szSocket, hSocket) == LT_OK &&
			g_pModelLT->GetSocketTransform(hHub, hSocket, transform, LTTRUE) == LT_OK)
			g_pLTClient->SetObjectPosAndRotation(hSurge, &transform.m_Pos, &transform.m_Rot);
	}
}

void CRatingCtrl::Render()
{
	if (!m_bCreated || !m_bTextShown || !m_pText)
		return;
	uint8 nAlpha = 0xFF;
	if (m_fTextFade > 0.0f)
		nAlpha = (uint8)((1.0f - m_fTextFade / kTextFadeTime) * 255.0f);
	m_pText->SetColor(((uint32)nAlpha << 24) | 0x00FFFFFF);
	m_pText->Render();
}

// Retail 10050d60.
LTIntPt CRatingCtrl::GetToolTipPoint() const
{
	return LTIntPt((m_rcLeft.left + m_rcRight.right) / 2, (m_rcLeft.top + m_rcRight.bottom) / 2);
}

void CRatingCtrl::OnMouseMove(int x, int y)
{
	bool bWasOverLeft = m_bOverLeft;
	bool bWasOverRight = m_bOverRight;
	m_bInRect = m_bCanDecrease = m_bCanIncrease = m_bOverLeft = m_bOverRight = false;
	if (!m_bCreated)
		return;
	if (y < m_rcLeft.top || y > m_rcRight.bottom || x < m_rcLeft.left || x > m_rcRight.right)
		return;
	m_bInRect = true;
	if (!m_pPoints || !m_pPoints->IsActive())
		return;

	if (x <= m_rcLeft.right)
	{
		if (!bWasOverLeft)
			g_pClientSoundMgr->PlayInterfaceSound(kHoverSound);
		m_bOverLeft = true;
		m_bCanDecrease = m_nValue > m_nOpenValue;
		return;
	}
	if (m_pPoints->GetPoints() > 0 && x >= m_rcRight.left && x <= m_rcRight.right)
	{
		if (!bWasOverRight)
			g_pClientSoundMgr->PlayInterfaceSound(kHoverSound);
		m_bOverRight = true;
		m_bCanIncrease = m_nValue < m_nMax;
	}
}

// Retail 10050e60.
void CRatingCtrl::OnClick(int x, int y)
{
	if (!m_bInRect || !m_pPoints)
		return;
	if (m_bCanDecrease)
	{
		if (m_nValue == m_nMax)
			ShowPiece(m_pSurge, m_bSurgeShown, false);
		m_nValue--;
		m_pPoints->AddPoints(1);
		Press(m_pLeft);
		SetFillTarget();
		OnMouseMove(x, y);
		g_pClientSoundMgr->PlaySoundLocal("perf_decrease");
	}
	else if (m_bCanIncrease)
	{
		m_nValue++;
		if (m_nValue == m_nMax)
		{
			ShowPiece(m_pSurge, m_bSurgeShown, true);
			g_pClientSoundMgr->PlaySoundLocal("perf_surge");
		}
		else
			g_pClientSoundMgr->PlaySoundLocal("perf_increase");
		m_pPoints->AddPoints(-1);
		Press(m_pRight);
		SetFillTarget();
		OnMouseMove(x, y);
	}
}

void CRatingCtrl::GetToolTip(char * pszText, uint32 nLen) const
{
	pszText[0] = 0;
	LoadRetailString(kRatingHelpId + (int)m_eRating, pszText, nLen);
	int nHintId = m_bCanDecrease ? kDecreaseHintId : (m_bCanIncrease ? kIncreaseHintId : 0);
	if (!nHintId)
		return;
	char szHint[256] = "";
	LoadRetailString(nHintId, szHint, sizeof(szHint));
	strncat(pszText, szHint, nLen - strlen(pszText) - 1);
}

bool CRatingCtrl::ClickRight()
{
	int nOld = m_nValue;
	int x = (m_rcRight.left + m_rcRight.right) / 2;
	int y = (m_rcRight.top + m_rcRight.bottom) / 2;
	OnMouseMove(x, y);
	OnClick(x, y);
	return m_nValue > nOld;
}
