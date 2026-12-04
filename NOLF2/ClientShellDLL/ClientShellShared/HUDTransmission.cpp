// ----------------------------------------------------------------------- //
//
// MODULE  : HUDTransmission.cpp
//
// PURPOSE : Implementation of CHUDTransmission to display messages
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //
#include "StdAfx.h"
#include "HUDMgr.h"
#include "HUDTransmission.h"
#include "InterfaceMgr.h"

CHUDTransmission::CHUDTransmission()
{
	m_UpdateFlags = kHUDFrame;
	m_eLevel = kHUDRenderText;
}
	

LTBOOL CHUDTransmission::Init()
{
	UpdateLayout();

	MsgCreate fmt = m_MsgFormat;
	fmt.sString = " ";
	fmt.fDuration = 0.0f;
	m_Msg.Create(fmt);

	return LTTRUE;

}
void CHUDTransmission::Term()
{
	m_Msg.Destroy();
}

void CHUDTransmission::Render()
{
	if (!m_Msg.IsVisible()) return;
	m_Msg.Render();
}

void CHUDTransmission::Update()
{
	if (!m_Msg.IsVisible()) return;
	m_Msg.Update();

}

void CHUDTransmission::Show(int nMessageID)
{
	Show(LoadTempString(nMessageID));
}

void CHUDTransmission::Show(const char *pszString)
{
	MsgCreate fmt = m_MsgFormat;
	fmt.sString = pszString;
	m_Msg.Create(fmt);
	m_Msg.Show(LTTRUE);


	LTIntPt pos = m_BasePos;
	pos.y -= m_Msg.GetBaseHeight()/2;

	m_Msg.SetBasePos(pos);
}

void CHUDTransmission::UpdateLayout()
{
	const char *pTag = "Transmission";
#ifdef _TRONBUILD
	// Retail Tron reads the "DiscMP" keys in the game types 5 and 6 (the disc games of
	// the multiplayer patch). The port has no such game type yet.
	const int nGameType = (int)g_pGameClientShell->GetGameType();
	const bool bDiscMP = (nGameType == 5 || nGameType == 6);
	char szKey[32];
	auto LayoutKey = [&](const char *pszName) -> const char*
	{
		if (!bDiscMP)
			return pszName;
		LTSNPrintF(szKey, sizeof(szKey), "DiscMP%s", pszName);
		return szKey;
	};
#else
	auto LayoutKey = [](const char *pszName) { return pszName; };
#endif
	m_BasePos = g_pLayoutMgr->GetPoint(pTag,LayoutKey("BasePos"));

	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(pTag,LayoutKey("Font"));

	m_MsgFormat.pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_MsgFormat.nFontSize = (uint8)g_pLayoutMgr->GetInt(pTag,LayoutKey("FontSize"));

	LTVector vCol = g_pLayoutMgr->GetVector(pTag,LayoutKey("TextColor"));
	uint8 nR = (uint8)vCol.x;
	uint8 nG = (uint8)vCol.y;
	uint8 nB = (uint8)vCol.z;
	m_MsgFormat.nTextColor =  SET_ARGB(0xFF,nR,nG,nB);
	m_MsgFormat.fDuration = g_pLayoutMgr->GetFloat(pTag,LayoutKey("Time"));
	m_MsgFormat.fFadeDur  = g_pLayoutMgr->GetFloat(pTag,LayoutKey("FadeTime"));
	m_MsgFormat.nWidth  = (uint16) g_pLayoutMgr->GetInt(pTag,LayoutKey("Width"));
	m_MsgFormat.eJustify = kMsgCenter;

}
