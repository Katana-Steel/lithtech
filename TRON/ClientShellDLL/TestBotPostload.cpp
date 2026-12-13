#include "Stdafx.h"
#include "TestBot.h"
#include "InterfaceMgr.h"
#include "ScreenMgr.h"
#include "ScreenPostload.h"
#include <stdio.h>
#include <stdlib.h>

namespace
{
	std::string DwellText(const char* szPrefix, float fSeconds)
	{
		char szText[160];
		snprintf(szText, sizeof(szText), "%s %.1f s", szPrefix, fSeconds);
		return szText;
	}
}

// Retail Tron shows the post-load screen after each single player load ("Press any key to continue.").
// The bot reads the screen state and presses a key as a player does, after a dwell. The dwell leaves frames
// of the screen for the dumps and a moment of silence for the music logs.
void CTestBot::UpdatePostload()
{
	CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
	CScreenPostload* pScreen = (CScreenPostload*)pScreenMgr->GetScreenFromID(SCREEN_ID_POSTLOAD);
	const bool bWaiting = g_pInterfaceMgr->GetGameState() == GS_SCREEN &&
		pScreenMgr->GetCurrentScreenID() == SCREEN_ID_POSTLOAD && pScreen && pScreen->IsWaitingForKey();
	if (!bWaiting)
	{
		m_fPostloadSeen = -1.0f;
		return;
	}
	const std::string sId = m_bCurrent ? m_Current.sId : "-";
	if (m_fPostloadSeen < 0.0f)
	{
		m_fPostloadSeen = Now();
		Log(sId, "info", m_fPostloadDwell < 0.0f ? std::string("post-load screen waits for a key; the bot holds it") :
			DwellText("post-load screen waits for a key; the bot presses one after", m_fPostloadDwell));
	}
	if (m_fPostloadDwell < 0.0f || Now() - m_fPostloadSeen < m_fPostloadDwell) return;
	Log(sId, "info", DwellText("post-load screen: press Space after", Now() - m_fPostloadSeen));
	if (g_pInterfaceMgr->IsMessageBoxVisible()) Log(sId, "info", "post-load screen: a message box is open and takes the key");
	g_pInterfaceMgr->OnKeyDown(SDLK_SPACE, 0);
	m_fPostloadSeen = Now();
}

// postload <seconds>: the dwell on the post-load screen before the key (default 1). postload hold: no key.
CTestBot::Status CTestBot::SetPostload(const std::vector<std::string>& aArgs, std::string& sResult)
{
	if (!aArgs.empty())
	{
		char* pEnd = NULL;
		const float fDwell = (float)strtod(aArgs[0].c_str(), &pEnd);
		if (aArgs[0] == "hold") m_fPostloadDwell = -1.0f;
		else if (pEnd && *pEnd == 0 && fDwell >= 0.0f) m_fPostloadDwell = fDwell;
		else
		{
			sResult = "postload <seconds>|hold";
			return kFail;
		}
	}
	sResult = m_fPostloadDwell < 0.0f ? std::string("the bot holds the post-load screen") :
		DwellText("the bot passes the post-load screen after", m_fPostloadDwell);
	return kOk;
}
