// ----------------------------------------------------------------------- //
//
// MODULE  : CamFX.cpp
//
// PURPOSE : The CAMFX player command of retail Tron (OBJECT.LTO 0x10064e39).
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "CamFX.h"
#include "ParsedMsg.h"
#include "MsgIDs.h"

// CAMFX on | off. As retail, any word other than "on" turns the overlay off.
bool HandleCamFXCommand(HCLIENT hClient, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_CamFX("CAMFX");
	if (cMsg.GetArg(0) != s_cTok_CamFX)
		return false;

	if (!hClient)
	{
		g_pLTServer->CPrint("CAMFX: no player client.");
		return true;
	}

	bool bOn = (cMsg.GetArgCount() > 1 && stricmp(cMsg.GetArg(1), "on") == 0);
	CAutoMessage cOut;
	cOut.Writeuint8(MID_CAMFX);
	cOut.Writeuint8(bOn ? 1 : 0);
	g_pLTServer->SendToClient(cOut.Read(), hClient, MESSAGE_GUARANTEED);
	return true;
}
