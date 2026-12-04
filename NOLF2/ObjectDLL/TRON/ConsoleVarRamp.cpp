// ----------------------------------------------------------------------- //
//
// MODULE  : ConsoleVarRamp.cpp
//
// PURPOSE : The RAMPCONSOLEVAR and SINCONSOLEVAR player commands of retail
//           Tron (OBJECT.LTO 0x10067970 and 0x100676f0).
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ConsoleVarRamp.h"
#include "ParsedMsg.h"
#include "MsgIDs.h"

namespace
{

void SendRamp(HCLIENT hClient, uint8 nType, const char* pszVar, float f1, float f2, float f3, const bool* pbHasStart)
{
	if (!hClient)
	{
		g_pLTServer->CPrint("%s: no player client.", pszVar);
		return;
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_CONSOLEVAR_RAMP);
	cMsg.Writeuint8(nType);
	cMsg.WriteString(pszVar);
	if (pbHasStart)
		cMsg.Writeuint8(*pbHasStart ? 1 : 0);
	cMsg.Writefloat(f1);
	cMsg.Writefloat(f2);
	cMsg.Writefloat(f3);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// RAMPCONSOLEVAR <cvar> [start] <end> <period>
bool HandleRamp(HCLIENT hClient, const CParsedMsg &cMsg)
{
	uint32 nArgs = cMsg.GetArgCount();
	if (nArgs != 4 && nArgs != 5)
	{
		g_pLTServer->CPrint("RAMPCONSOLEVAR: %u arguments. The syntax is RAMPCONSOLEVAR <cvar> [start] <end> <period>.", nArgs);
		return true;
	}

	bool bHasStart = (nArgs == 5);
	uint32 iArg = 2;
	float fStart = bHasStart ? (float)atof(cMsg.GetArg(iArg++)) : 0.0f;
	float fEnd = (float)atof(cMsg.GetArg(iArg++));
	float fPeriod = (float)atof(cMsg.GetArg(iArg));
	SendRamp(hClient, kConsoleVarRamp_Ramp, cMsg.GetArg(1), fStart, fEnd, fPeriod, &bHasStart);
	return true;
}

// SINCONSOLEVAR <cvar> {off | stop | revert | restore | <min> <max> <period>}
bool HandleSin(HCLIENT hClient, const CParsedMsg &cMsg)
{
	uint32 nArgs = cMsg.GetArgCount();
	if (nArgs != 3 && nArgs != 5)
	{
		g_pLTServer->CPrint("SINCONSOLEVAR: %u arguments. The syntax is SINCONSOLEVAR <cvar> {off | <min> <max> <period>}.", nArgs);
		return true;
	}

	uint8 nType = kConsoleVarRamp_Sin;
	float fMin = 0.0f;
	float fMax = 0.0f;
	float fPeriod = 1.0f;
	if (nArgs == 3)
	{
		const char* pszMode = cMsg.GetArg(2);
		if (stricmp(pszMode, "off") == 0 || stricmp(pszMode, "stop") == 0)
			nType = kConsoleVarRamp_Stop;
		else if (stricmp(pszMode, "revert") == 0 || stricmp(pszMode, "restore") == 0)
			nType = kConsoleVarRamp_Revert;
		else
		{
			g_pLTServer->CPrint("SINCONSOLEVAR %s: unknown mode %s.", cMsg.GetArg(1).c_str(), pszMode);
			return true;
		}
	}
	else
	{
		fMin = (float)atof(cMsg.GetArg(2));
		fMax = (float)atof(cMsg.GetArg(3));
		fPeriod = (float)atof(cMsg.GetArg(4));
	}
	SendRamp(hClient, nType, cMsg.GetArg(1), fMin, fMax, fPeriod, LTNULL);
	return true;
}

}

bool HandleConsoleVarRampCommand(HCLIENT hClient, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Ramp("RAMPCONSOLEVAR");
	static CParsedMsg::CToken s_cTok_Sin("SINCONSOLEVAR");

	if (cMsg.GetArg(0) == s_cTok_Ramp)
		return HandleRamp(hClient, cMsg);
	if (cMsg.GetArg(0) == s_cTok_Sin)
		return HandleSin(hClient, cMsg);
	return false;
}
