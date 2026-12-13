// ----------------------------------------------------------------------- //
//
// MODULE  : HUDAnnouncementMsgQueue.cpp
//
// PURPOSE : HUD queue for the level announcements
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDAnnouncementMsgQueue.h"
#include "InterfaceMgr.h"

CHUDAnnouncementMsgQueue* g_pAnnouncementMsgs = LTNULL;

// Retail 1015f3a0.
void CHUDAnnouncementMsgQueue::UpdateLayout()
{
	const char *pTag = "AnnouncementMessageQueue";

	m_bTopJustify = LTFALSE;
	m_BasePos = g_pLayoutMgr->GetPoint(pTag,"BasePos");

	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(pTag,"Font");
	m_MsgFormat.pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_MsgFormat.nFontSize = (uint8)g_pLayoutMgr->GetInt(pTag,"FontSize");
	m_MsgFormat.nTextColor = argbWhite;
	m_MsgFormat.eJustify = kMsgCenter;
	m_MsgFormat.fDuration = g_pLayoutMgr->GetFloat(pTag,"MessageTime");
	m_MsgFormat.fFadeDur  = g_pLayoutMgr->GetFloat(pTag,"MessageFade");
	m_MsgFormat.nWidth  = (uint16) g_pLayoutMgr->GetInt(pTag,"Width");

	m_nMaxActiveMsgs = (uint8)g_pLayoutMgr->GetInt(pTag,"MaxMessages");
	m_nMaxHistoryMsgs = (uint8)g_pLayoutMgr->GetInt(pTag,"MaxHistory");

	// Retail sets only the color of the message type that it uses. This port uses it for all types.
	LTVector vCol = g_pLayoutMgr->GetVector(pTag,"TextColor");
	uint32 nColor = SET_ARGB(0xFF,(uint8)vCol.x,(uint8)vCol.y,(uint8)vCol.z);
	for (int i = 0; i < kNumChatMsgTypes; ++i)
	{
		m_nMsgColors[i] = nColor;
	}
}

// Retail 1015f540: no message goes only to the history.
void CHUDAnnouncementMsgQueue::AddMessage(const char *pszString, eChatMsgType type)
{
	MsgCreate fmt = m_MsgFormat;
	fmt.sString = pszString;
	fmt.nTextColor = m_nMsgColors[type];
	CHUDMessageQueue::AddMessage(fmt, false);
}
