#include "StdAfx.h"
#include "CircuitButeMgr.h"

namespace
{
	CCircuitButeMgr* s_pInstance = NULL;

	// Retail reads the ids of a wave with the "Normal" value as default.
	const int kDefaultWaveValueId = 1;
}

bool CIRCUIT::IsCycleAllowed(const char* szCycle) const
{
	if (!szCycle) return false;
	for (uint32 i = 0; i < CyclesAllowed.size(); i++)
	{
		if (!stricmp(CyclesAllowed[i].c_str(), szCycle)) return true;
	}
	return false;
}

CCircuitButeMgr::CCircuitButeMgr()
{
}

CCircuitButeMgr::~CCircuitButeMgr()
{
	Term();
	if (s_pInstance == this)
	{
		s_pInstance = NULL;
	}
}

CCircuitButeMgr* CCircuitButeMgr::Instance()
{
	if (!s_pInstance)
	{
		s_pInstance = debug_new(CCircuitButeMgr);
		if (!s_pInstance->Init())
		{
			g_pLTBase->CPrint("CircuitButeMgr: cannot read %s. The light cycle game has no circuits.", CIRCUIT_BUTES_FILE);
		}
	}
	return s_pInstance;
}

void CCircuitButeMgr::Term()
{
	for (uint32 i = 0; i < m_Circuits.size(); i++) debug_delete(m_Circuits[i]);
	m_Circuits.clear();
	CGameButeMgr::Term();
}

const CIRCUIT* CCircuitButeMgr::GetCircuit(int nIndex) const
{
	if (nIndex < 0 || nIndex >= (int)m_Circuits.size()) return NULL;
	return m_Circuits[nIndex];
}

int CCircuitButeMgr::ReadInt(const char* szTag, const char* szKey, int nDefault)
{
	if (!m_buteMgr.Exist(szTag, szKey))
	{
		g_pLTBase->CPrint("CircuitButeMgr: [%s] has no %s. The value is %d.", szTag, szKey, nDefault);
		return nDefault;
	}
	return m_buteMgr.GetInt(szTag, szKey, nDefault);
}

void CCircuitButeMgr::ReadString(const char* szTag, const char* szKey, std::string& sOut)
{
	sOut.clear();
	if (!m_buteMgr.Exist(szTag, szKey))
	{
		g_pLTBase->CPrint("CircuitButeMgr: [%s] has no %s. The value is empty.", szTag, szKey);
		return;
	}
	char szValue[256];
	m_buteMgr.GetString(szTag, szKey, "", szValue, sizeof(szValue));
	sOut = szValue;
}

LTBOOL CCircuitButeMgr::Init(const char* szAttributeFile)
{
	Term();

	if (!szAttributeFile || !Parse(szAttributeFile))
	{
		return LTFALSE;
	}
	m_strAttributeFile = szAttributeFile;

	char szTag[32];
	char szKey[32];
	char szValue[256];
	for (int i = 0; ; i++)
	{
		sprintf(szTag, "Circuit%d", i);
		if (!m_buteMgr.Exist(szTag)) break;

		CIRCUIT* pCircuit = debug_new(CIRCUIT);
		pCircuit->nIndex = i;
		ReadString(szTag, "NameKey", pCircuit->sNameKey);
		ReadString(szTag, "Image", pCircuit->sImage);
		pCircuit->nCircuitNameId = ReadInt(szTag, "CircuitNameId", 0);
		pCircuit->nBriefingId = ReadInt(szTag, "BriefingId", 0);
		pCircuit->nStandardCycleRestrictionId = ReadInt(szTag, "StandardCycleRestrictionId", 0);
		pCircuit->nSuperCycleRestrictionId = ReadInt(szTag, "SuperCycleRestrictionId", 0);
		pCircuit->nCircuitCompleteId = ReadInt(szTag, "CircuitCompleteId", 0);
		ReadString(szTag, "CircuitCompleteSound", pCircuit->sCircuitCompleteSound);
		ReadString(szTag, "MapName", pCircuit->sMapName);
		pCircuit->nInitialLives = ReadInt(szTag, "InitialLives", 0);

		// The retail key is "InitiallyLock" (CSHELL.DLL), not "InitiallyLocked" as the file comment says.
		pCircuit->bInitiallyLocked = false;
		if (m_buteMgr.Exist(szTag, "InitiallyLock"))
		{
			pCircuit->bInitiallyLocked = m_buteMgr.GetBool(szTag, "InitiallyLock", false);
		}
		else
		{
			g_pLTBase->CPrint("CircuitButeMgr: [%s] has no InitiallyLock. The circuit is unlocked.", szTag);
		}

		for (int n = 0; ; n++)
		{
			sprintf(szKey, "Unlocks%d", n);
			if (!m_buteMgr.Exist(szTag, szKey)) break;
			m_buteMgr.GetString(szTag, szKey, "", szValue, sizeof(szValue));
			pCircuit->Unlocks.push_back(szValue);
		}
		for (int n = 0; ; n++)
		{
			sprintf(szKey, "CyclesAllowed%d", n);
			if (!m_buteMgr.Exist(szTag, szKey)) break;
			m_buteMgr.GetString(szTag, szKey, "", szValue, sizeof(szValue));
			pCircuit->CyclesAllowed.push_back(szValue);
		}

		int nWaves = ReadInt(szTag, "WaveCount", 1);
		for (int n = 0; n < nWaves; n++)
		{
			CIRCUIT_WAVE wave;
			sprintf(szKey, "SpeedScalarId%d", n);
			wave.nSpeedScalarId = (uint8)ReadInt(szTag, szKey, kDefaultWaveValueId);
			sprintf(szKey, "TrailLengthId%d", n);
			wave.nTrailLengthId = (uint8)ReadInt(szTag, szKey, kDefaultWaveValueId);
			pCircuit->Waves.push_back(wave);
		}

		m_Circuits.push_back(pCircuit);
	}

	return LTTRUE;
}
