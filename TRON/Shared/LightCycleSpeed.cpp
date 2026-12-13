#include "StdAfx.h"
#include "LightCycleSpeed.h"
#include "LightCycleShared.h"

namespace
{
	float Approach(float fValue, float fTarget, float fUpRate, float fDownRate, float fFrameTime)
	{
		if (fValue < fTarget) return LTMIN(fTarget, fValue + fUpRate * fFrameTime);
		if (fValue > fTarget) return LTMAX(fTarget, fValue - fDownRate * fFrameTime);
		return fValue;
	}
}

LightCycleZone GetLightCycleZone(ILTCSBase* pBase, const LTVector& vPoint)
{
	HOBJECT aContainers[8];
	uint32 nContainers = pBase->GetPointContainers(&vPoint, aContainers, 8);
	nContainers = LTMIN(nContainers, (uint32)8);
	for (uint32 i = 0; i < nContainers; i++)
	{
		uint16 nCode = 0;
		if (!pBase->GetContainerCode(aContainers[i], &nCode)) continue;
		if (nCode == (uint16)CC_LIGHTCYCLE_SPEEDZONE) return kLightCycleZone_Speed;
		if (nCode == (uint16)CC_LIGHTCYCLE_SLOWZONE) return kLightCycleZone_Slow;
	}
	return kLightCycleZone_None;
}

CLightCycleSpeed::CLightCycleSpeed()
{
	memset(&m_Values, 0, sizeof(m_Values));
	m_fManualAdd = m_fWallAdd = m_fBrakeSub = m_fZoneAdd = m_fTurboAdd = m_fTurboLeft = m_fCurseLeft = m_fSpeed = m_fTurnSub = 0.0f;
	m_eZone = kLightCycleZone_None;
}

void CLightCycleSpeed::Init(const LIGHTCYCLE_SPEEDS& speeds)
{
	m_Values = speeds;
	m_fManualAdd = m_fWallAdd = m_fBrakeSub = m_fZoneAdd = m_fTurboAdd = m_fTurboLeft = m_fCurseLeft = m_fTurnSub = 0.0f;
	m_eZone = kLightCycleZone_None;
	m_fSpeed = m_Values.fBaseSpeed;
}

float CLightCycleSpeed::WallRate(int nGap, float fMaxWallDist)
{
	const int nMax = (int)fMaxWallDist;
	if (nGap < 0 || nGap >= nMax) return 0.0f;
	if (nMax <= 1) return 1.0f;
	return 1.0f - (float)(nGap - 1) / (float)(nMax - 1);
}

float CLightCycleSpeed::Update(float fFrameTime, bool bAccel, bool bBrake, float fWallRate, LightCycleZone eZone)
{
	m_fManualAdd = Approach(m_fManualAdd, bAccel ? m_Values.fMaxManualSpeedAdd : 0.0f,
		m_Values.fNormalAccelRate, m_Values.fNormalDecelRate, fFrameTime);
	m_fBrakeSub = Approach(m_fBrakeSub, bBrake ? (m_Values.fBaseSpeed - m_Values.fMinSpeed) : 0.0f,
		m_Values.fBrakeDecelRate, m_Values.fNormalAccelRate, fFrameTime);
	m_fWallAdd = Approach(m_fWallAdd, fWallRate > 0.0f ? m_Values.fMaxExternalSpeedAdd : 0.0f,
		fWallRate * m_Values.fMaxWallAccelRate, m_Values.fNormalDecelRate, fFrameTime);

	float fNormal = LTMAX(m_Values.fMinSpeed, m_Values.fBaseSpeed + m_fManualAdd + m_fWallAdd - m_fBrakeSub);

	// LightCycles.txt: a zone overrides the turbo curse, the turbo curse overrides the turbo.
	const LIGHTCYCLE_GLOBALS& curseGlobals = CLightCycleButeMgr::Instance()->GetGlobals();
	if (m_fCurseLeft > 0.0f)
	{
		m_fCurseLeft -= fFrameTime;
		if (m_fTurboLeft > 0.0f) m_fTurboLeft -= fFrameTime;
		m_fTurboAdd = Approach(m_fTurboAdd, LTMAX(0.0f, curseGlobals.fMaxTurboCurseSpeed - fNormal), curseGlobals.fTurboCurseAccelRate,
			curseGlobals.fTurboCurseAccelRate, fFrameTime);
	}
	else if (m_fTurboLeft > 0.0f)
	{
		m_fTurboLeft -= fFrameTime;
		m_fTurboAdd = Approach(m_fTurboAdd, LTMAX(0.0f, m_Values.fMaxTurboSpeed - fNormal), m_Values.fTurboAccelRate, m_Values.fTurboAccelRate, fFrameTime);
	}
	else
	{
		m_fTurboAdd = Approach(m_fTurboAdd, 0.0f, m_Values.fNormalAccelRate, m_Values.fNormalDecelRate, fFrameTime);
	}
	fNormal += m_fTurboAdd;

	// Retail has one speed: after a turn it climbs back at the rate of the speed update (OBJECT.LTO 0x100bc9c1..0x100bcc51).
	float fRecoverRate = (bAccel ? m_Values.fTurboAccelRate : 0.0f) + fWallRate * m_Values.fMaxWallAccelRate;
	if (m_fTurboLeft > 0.0f) fRecoverRate = m_Values.fTurboAccelRate;
	if (fRecoverRate <= 0.0f) fRecoverRate = m_Values.fNormalAccelRate;
	m_fTurnSub = LTMAX(0.0f, m_fTurnSub - fRecoverRate * fFrameTime);
	fNormal = LTMAX(LTMIN(fNormal, m_Values.fMinSpeed), fNormal - m_fTurnSub);

	// The zone adds the difference to the zone speed. Out of the zone, the normal rates bring the cycle back.
	m_eZone = eZone;
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();
	if (eZone == kLightCycleZone_Speed)
	{
		m_fZoneAdd = Approach(m_fZoneAdd, globals.fMaxSpeedZoneSpeed - fNormal, globals.fSpeedZoneAccelRate, globals.fSpeedZoneAccelRate, fFrameTime);
	}
	else if (eZone == kLightCycleZone_Slow)
	{
		m_fZoneAdd = Approach(m_fZoneAdd, globals.fMinSlowZoneSpeed - fNormal, globals.fSlowZoneDecelRate, globals.fSlowZoneDecelRate, fFrameTime);
	}
	else
	{
		m_fZoneAdd = Approach(m_fZoneAdd, 0.0f, m_Values.fNormalAccelRate, m_Values.fNormalDecelRate, fFrameTime);
	}

	m_fSpeed = LTMAX(0.0f, fNormal + m_fZoneAdd);
	return m_fSpeed;
}

void CLightCycleSpeed::OnTurn()
{
	if (m_fCurseLeft > 0.0f || m_eZone != kLightCycleZone_None) return;
	float fAboveMin = m_fSpeed - m_Values.fMinSpeed;
	if (fAboveMin > 0.0f) m_fTurnSub += fAboveMin * m_Values.fTurnSpeedLossPercent;
}
