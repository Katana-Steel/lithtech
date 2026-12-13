//
// RatingMgr.cpp
//
// Written 11/10/01 by A. Megowan
//
// Class to encapsulate management of the Performance Ratings
#include "Stdafx.h"
#include "RatingMgr.h"

CRatingMgr* g_pRatingMgr = LTNULL;

namespace
{
	const char * const kRatingsTag = "Ratings";
}

ADDITIVE::ADDITIVE()
{
	szName[0]		= 0;
	nNameId			= 0;
	nDescriptionId	= 0;

	szSprite[0]		= 0;
	pSprite			= LTNULL;

	for (int i = 0; i < NUM_RATINGS; i++)
		Adjust[i] = 0;

	nSlot			= -1;
	nTempSlot		= -1;
}

CRatingMgr::CRatingMgr()
{
	// Retail 100513c0: the values before the file is read.
	m_nInitialValue = 0;
	m_nMinValue = 0;
	m_nMaxValue = 20;
	m_nInitialPoints = 0;
	m_nPointsPerLevel = 7;
	Reset();
}

CRatingMgr::~CRatingMgr()
{
	Term();
}

LTBOOL CRatingMgr::Init(const char* szAttributeFile)
{
	if (g_pRatingMgr) return LTFALSE;
	g_pRatingMgr = this;

	if (!szAttributeFile || !Parse(szAttributeFile) || !m_buteMgr.Exist(kRatingsTag))
	{
		g_pLTClient->CPrint("ERROR CRatingMgr: cannot read [%s] of %s. The ratings go from %d to %d, with %d points for each level.",
			kRatingsTag, szAttributeFile ? szAttributeFile : "(none)", m_nMinValue, m_nMaxValue, m_nPointsPerLevel);
		Reset();
		return LTTRUE;
	}

	m_nPointsPerLevel = m_buteMgr.GetInt(kRatingsTag, "PointsPerLevel", m_nPointsPerLevel);
	m_nInitialPoints = m_buteMgr.GetInt(kRatingsTag, "InitialPoints", m_nInitialPoints);
	m_nInitialValue = m_buteMgr.GetInt(kRatingsTag, "InitialValue", m_nInitialValue);
	m_nMinValue = m_buteMgr.GetInt(kRatingsTag, "MinValue", m_nMinValue);
	m_nMaxValue = m_buteMgr.GetInt(kRatingsTag, "MaxValue", m_nMaxValue);
	m_buteMgr.Term();

	Reset();
	return LTTRUE;
}

void CRatingMgr::Term()
{
	g_pRatingMgr = LTNULL;
}

void CRatingMgr::Reset()
{
	m_nPoints = m_nInitialPoints;
	for (int i = 0; i < NUM_RATINGS; i++)
	{
		m_nCurrent[i] = (uint8)m_nInitialValue;
		m_nMin[i] = (uint8)m_nMinValue;
		m_nMax[i] = (uint8)m_nMaxValue;
	}
}

void CRatingMgr::SetPerformanceRating(PerformanceRating p, int iVal)
{
	m_nCurrent[p] = (uint8)iVal;
}

// Retail 10051780 caps the value at 100.
uint8 CRatingMgr::GetRating(PerformanceRating p)
{
	return (m_nCurrent[p] > 100 ? 100 : m_nCurrent[p]);
}

void CRatingMgr::Save(ILTMessage_Write *pMsg)
{
	for (int i = 0; i < NUM_RATINGS; i++)
	{
		pMsg->Writeuint8(m_nCurrent[i]);
		pMsg->Writeuint8(m_nMax[i]);
	}
	pMsg->Writeuint32((uint32)m_nPoints);
}

void CRatingMgr::Load(ILTMessage_Read *pMsg)
{
	for (int i = 0; i < NUM_RATINGS; i++)
	{
		m_nCurrent[i] = pMsg->Readuint8();
		m_nMax[i] = pMsg->Readuint8();
	}
	m_nPoints = (int)pMsg->Readuint32();
}

void CRatingMgr::GivePlayerAdditive(char * pszName)
{
	g_pLTClient->CPrint("CRatingMgr: the server gave the additive '%s'. The retail game has no additives, so it has no effect.",
		pszName ? pszName : "");
}
