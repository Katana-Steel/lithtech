// ----------------------------------------------------------------------- //
//
// MODULE  : ConsoleVarRampMgr.cpp
//
// PURPOSE : The client part of the retail RAMPCONSOLEVAR and SINCONSOLEVAR
//           player commands (CSHELL.DLL 0x1009e240, 0x1009e3a0, 0x1009e510,
//           and the update at 0x1009e0a0).
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ConsoleVarRampMgr.h"
#include "MsgIDs.h"
#include "GameClientShell.h"
#include <math.h>

namespace
{
	const float kTwoPi = 6.2831855f;
}

bool CConsoleVarRampMgr::GetVar(const char *pszVar, float &fValue) const
{
	HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(pszVar);
	if (!hVar)
		return false;
	fValue = g_pLTClient->GetVarValueFloat(hVar);
	return true;
}

void CConsoleVarRampMgr::SetVar(const char *pszVar, float fValue)
{
	char szCmd[128];
	LTSNPrintF(szCmd, sizeof(szCmd), "%s %4.2f", pszVar, fValue);
	g_pLTClient->RunConsoleString(szCmd);
}

void CConsoleVarRampMgr::HandleMsg(ILTMessage_Read *pMsg)
{
	uint8 nType = pMsg->Readuint8();
	char szVar[64];
	pMsg->ReadString(szVar, sizeof(szVar));

	Ramp ramp;
	ramp.sVar = szVar;
	ramp.bDone = false;
	ramp.fTime = 0.0f;
	ramp.fStart = ramp.fEnd = ramp.fCenter = ramp.fAmplitude = ramp.fRevertValue = 0.0f;

	if (nType == kConsoleVarRamp_Ramp)
	{
		bool bHasStart = (pMsg->Readuint8() != 0);
		float fStart = pMsg->Readfloat();
		ramp.fEnd = pMsg->Readfloat();
		ramp.fPeriod = pMsg->Readfloat();
		ramp.bSin = false;

		float fValue = 0.0f;
		if (!GetVar(szVar, fValue))
		{
			g_pLTClient->CPrint("RAMPCONSOLEVAR: no console variable %s. Nothing changes.", szVar);
			Stop(szVar, false);
			return;
		}
		ramp.fStart = bHasStart ? fStart : fValue;
		Add(ramp);
		return;
	}

	float fMin = pMsg->Readfloat();
	float fMax = pMsg->Readfloat();
	float fPeriod = pMsg->Readfloat();

	if (nType == kConsoleVarRamp_Stop || nType == kConsoleVarRamp_Revert)
	{
		Stop(szVar, nType == kConsoleVarRamp_Revert);
		return;
	}
	if (nType != kConsoleVarRamp_Sin)
	{
		g_pLTClient->CPrint("MID_CONSOLEVAR_RAMP: unknown type %u for %s.", nType, szVar);
		return;
	}

	if (fPeriod <= 0.0f)
	{
		g_pLTClient->CPrint("SINCONSOLEVAR %s: period %.2f. Nothing changes.", szVar, fPeriod);
		return;
	}

	float fValue = 0.0f;
	if (!GetVar(szVar, fValue))
	{
		g_pLTClient->CPrint("SINCONSOLEVAR: no console variable %s. Nothing changes.", szVar);
		Stop(szVar, false);
		return;
	}
	ramp.bSin = true;
	ramp.fPeriod = fPeriod;
	// Retail computes the center as min + max / 2, not as the middle of min and max.
	// The levels are made for this curve, so keep it.
	ramp.fCenter = fMin + fMax * 0.5f;
	ramp.fAmplitude = (fMax - fMin) * 0.5f;
	ramp.fRevertValue = fValue;
	Add(ramp);
}

void CConsoleVarRampMgr::Add(const Ramp &ramp)
{
	Stop(ramp.sVar.c_str(), false);
	m_Ramps.push_back(ramp);
}

void CConsoleVarRampMgr::Stop(const char *pszVar, bool bRevert)
{
	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		if (stricmp(it->sVar.c_str(), pszVar) != 0)
			continue;
		if (bRevert)
			SetVar(pszVar, it->fRevertValue);
		m_Ramps.erase(it);
		return;
	}
}

void CConsoleVarRampMgr::Update()
{
	if (m_Ramps.empty() || g_pGameClientShell->IsGamePaused())
		return;

	float fFrameTime = g_pGameClientShell->GetFrameTime();
	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		Ramp &ramp = *it;
		ramp.fTime += fFrameTime;
		if (ramp.fTime >= ramp.fPeriod)
		{
			if (ramp.bSin)
				ramp.fTime = fmodf(ramp.fTime, ramp.fPeriod);
			else
				ramp.bDone = true;
		}

		float fValue;
		if (ramp.bSin)
			fValue = ramp.fCenter + ramp.fAmplitude * sinf(kTwoPi * ramp.fTime / ramp.fPeriod);
		else if (ramp.bDone)
			fValue = ramp.fEnd;
		else
			fValue = ramp.fStart + (ramp.fEnd - ramp.fStart) * (ramp.fTime / ramp.fPeriod);

		if (g_pLTClient->GetConsoleVar(ramp.sVar.c_str()))
			SetVar(ramp.sVar.c_str(), fValue);
	}

	for (std::vector<Ramp>::iterator it = m_Ramps.begin(); it != m_Ramps.end(); )
	{
		if (it->bDone)
			it = m_Ramps.erase(it);
		else
			++it;
	}
}

void CConsoleVarRampMgr::Save(ILTMessage_Write *pMsg, SaveDataState eSaveDataState)
{
	// As retail, only a saved game keeps the ramps. A level change drops them.
	bool bKeep = (eSaveDataState == eSaveDataSaveGameSlot || eSaveDataState == eSaveDataQuickSave ||
		eSaveDataState == eSaveDataAutoSave);
	if (!bKeep)
	{
		pMsg->Writeuint32(0);
		return;
	}

	pMsg->Writeuint32((uint32)m_Ramps.size());
	for (std::vector<Ramp>::const_iterator it = m_Ramps.begin(); it != m_Ramps.end(); ++it)
	{
		pMsg->WriteString(it->sVar.c_str());
		pMsg->Writebool(it->bSin);
		pMsg->Writefloat(it->fPeriod);
		pMsg->Writefloat(it->fTime);
		pMsg->Writefloat(it->fStart);
		pMsg->Writefloat(it->fEnd);
		pMsg->Writefloat(it->fCenter);
		pMsg->Writefloat(it->fAmplitude);
		pMsg->Writefloat(it->fRevertValue);
	}
}

void CConsoleVarRampMgr::Load(ILTMessage_Read *pMsg)
{
	m_Ramps.clear();
	uint32 nRamps = pMsg->Readuint32();
	for (uint32 i = 0; i < nRamps; ++i)
	{
		char szVar[64];
		pMsg->ReadString(szVar, sizeof(szVar));
		Ramp ramp;
		ramp.sVar = szVar;
		ramp.bDone = false;
		ramp.bSin = pMsg->Readbool();
		ramp.fPeriod = pMsg->Readfloat();
		ramp.fTime = pMsg->Readfloat();
		ramp.fStart = pMsg->Readfloat();
		ramp.fEnd = pMsg->Readfloat();
		ramp.fCenter = pMsg->Readfloat();
		ramp.fAmplitude = pMsg->Readfloat();
		ramp.fRevertValue = pMsg->Readfloat();
		m_Ramps.push_back(ramp);
	}
}
