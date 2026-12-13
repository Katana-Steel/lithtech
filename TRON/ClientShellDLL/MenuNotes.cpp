// ----------------------------------------------------------------------- //
//
// MODULE  : MenuNotes.cpp
//
// PURPOSE : Retail Tron in-game menus that list notes: Help Files and Emails
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "MenuNotes.h"
#include "InterfaceMgr.h"
#include "TRONPlayerStats.h"
#include "RetailStrings.h"
#include "ClientUtilities.h"

namespace
{
	enum eLocalMenuCmds
	{
		MC_NOTE = MC_CUSTOM,
	};

	// Retail 101c2610: the colour of an unread help file that is not selected.
	const uint32 kUnreadColor = 0xFFFFCB00;

	CTronNoteList* GetNoteList()
	{
		return ((CTronPlayerStats*)g_pPlayerStats)->GetNoteList();
	}
}

CMenuNotes::CMenuNotes(eMenuID eId, int nTitleId, int nCommand, int nMinType, int nMaxType, bool bOpenUnread)
{
	m_bOpenUnread = bOpenUnread;
	m_eId = eId;
	m_nTitleId = nTitleId;
	m_nCommand = nCommand;
	m_nMinType = nMinType;
	m_nMaxType = nMaxType;
}

LTBOOL CMenuNotes::Init()
{
	m_MenuID = m_eId;
	if (!CBaseMenu::Init()) return LTFALSE;

	char szTitle[64] = "";
	if (!LoadRetailString(m_nTitleId, szTitle, sizeof(szTitle)))
	{
		g_pLTClient->CPrint("CMenuNotes: the retail string %d is missing. The menu has no title.", m_nTitleId);
	}
	m_Title.SetString(szTitle);

	g_pInterfaceMgr->GetMenuMgr()->RegisterCommand(m_nCommand, m_eId);
	m_PopupText.Init(false);
	return LTTRUE;
}

void CMenuNotes::Term()
{
	CBaseMenu::Term();
	m_PopupText.Term();
}

uint32 CMenuNotes::OnCommand(uint32 nCommand, uintptr_t nParam1, uint32 nParam2)
{
	if (ClosePopupIfVisible())
		return 1;

	if (nCommand == MC_NOTE)
	{
		OpenNote((uint32)nParam1, (CLTGUITextCtrl*)m_List.GetSelectedControl());
		return 1;
	}
	return CBaseMenu::OnCommand(nCommand, nParam1, nParam2);
}

// Retail CSHELL.DLL 101c2310: the newest note first.
void CMenuNotes::OnFocus(LTBOOL bFocus)
{
	if (!m_PopupText.IsVisible())
	{
		ClearSelection();
	}

	if (bFocus)
	{
		CTronNoteList* pList = GetNoteList();
		uint16 nextItem = 0;
		int nNewest = -1;
		CLTGUITextCtrl* pNewestCtrl = LTNULL;
		char szTemp[512];
		for (uint32 i = 0; i < pList->GetCount(); i++)
		{
			uint32 nIndex = (pList->GetCount() - i) - 1;
			const CTronNoteList::Note* pNote = pList->Get(nIndex);
			if (!pNote || !IsListed(pNote->nType))
				continue;

			GetNoteName(pNote->nTextId, szTemp, sizeof(szTemp));

			CLTGUITextCtrl* pCtrl = LTNULL;
			if (nextItem < m_List.GetNumControls())
			{
				pCtrl = (CLTGUITextCtrl*)m_List.GetControl(nextItem);
				if (pCtrl)
				{
					pCtrl->SetString(szTemp);
					pCtrl->Show(LTTRUE);
				}
			}
			else
			{
				uint16 ndx = AddControl(szTemp, MC_NOTE);
				pCtrl = (CLTGUITextCtrl*)m_List.GetControl(ndx);
			}
			nextItem++;
			if (nNewest < 0)
			{
				nNewest = (int)nIndex;
				pNewestCtrl = pCtrl;
			}
			if (pCtrl)
			{
				pCtrl->SetParam1(nIndex);
				SetNoteColors(nIndex, pCtrl);
			}
		}

		for (uint16 nIndex = nextItem; nIndex < m_List.GetNumControls(); nIndex++)
		{
			CLTGUITextCtrl* pCtrl = (CLTGUITextCtrl*)m_List.GetControl(nIndex);
			if (pCtrl)
				pCtrl->Show(LTFALSE);
		}

		if (m_fScale != g_pInterfaceResMgr->GetYRatio())
		{
			ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
		}
		SetSelection(GetIndex(&m_List));

		// Retail 101c26c3: after a hot key opened a menu once, the newest listed note opens.
		// Retail tests the read flag of the newest note of any type, not of the listed note.
		// Only this menu sets the flag, so after a new email or build note the newest help
		// file opens each time.
		bool bNewestUnread = pList->GetCount() > 0 && !pList->IsRead(pList->GetCount() - 1);
		if (m_bOpenUnread && nNewest >= 0 && g_pInterfaceMgr->GetMenuMgr()->WasOpenedByHotKey() && bNewestUnread)
			OpenNote((uint32)nNewest, pNewestCtrl);
	}
}

void CMenuNotes::SetNoteColors(uint32 nIndex, CLTGUITextCtrl* pCtrl)
{
	bool bUnread = m_bOpenUnread && !GetNoteList()->IsRead(nIndex);
	pCtrl->SetColors(m_SelectedColor, bUnread ? kUnreadColor : m_NonSelectedColor, m_DisabledColor);
}

// Retail 101c2770.
void CMenuNotes::OpenNote(uint32 nIndex, CLTGUITextCtrl* pCtrl)
{
	CTronNoteList* pList = GetNoteList();
	const CTronNoteList::Note* pNote = pList->Get(nIndex);
	if (!pNote)
		return;

	if (m_bOpenUnread && !pList->IsRead(nIndex))
	{
		pList->SetRead(nIndex);
		if (pCtrl)
			SetNoteColors(nIndex, pCtrl);
	}
	m_PopupText.Show((uint32)pNote->nTextId, (uint8)pNote->nType, pNote->sImage.c_str());
	g_pInterfaceMgr->GetMenuMgr()->EnableMenuBar(false);
}

// Retail CSHELL.DLL 101c2030: the text before '@', or the first line cut at
// 24 characters with "...". The colour tags of a help file do not count.
void CMenuNotes::GetNoteName(int nTextId, char *pBuf, int nBufSize)
{
	char szText[512] = "";
	LoadString(nTextId, szText, sizeof(szText));

	const char* pStart = szText;
	while (strncmp(pStart, "<color", 6) == 0)
	{
		const char* pEnd = strchr(pStart, '>');
		if (!pEnd)
			break;
		pStart = pEnd + 1;
	}
	SAFE_STRCPY(pBuf, pStart);

	if (strchr(pBuf, '@'))
	{
		strtok(pBuf, "@");
		return;
	}

	strtok(pBuf, "\n\t,");
	int nLen = (int)strlen(pBuf);
	int nCut = LTMIN(nLen, 24);
	if (nCut + 4 > nBufSize)
		return;
	strcpy(pBuf + nCut, "...");
}

bool CMenuNotes::ClosePopupIfVisible()
{
	if (!m_PopupText.IsVisible())
		return false;

	m_PopupText.Close();
	g_pInterfaceMgr->UseCursor(LTTRUE);
	g_pLTClient->ClearInput();
	g_pInterfaceMgr->GetMenuMgr()->EnableMenuBar(true);
	return true;
}

void CMenuNotes::Render()
{
	if (!IsVisible()) return;

	CBaseMenu::Render();
	if (m_PopupText.IsVisible())
	{
		g_pInterfaceMgr->UseCursor(LTFALSE, LTTRUE);
		m_PopupText.Update();
		m_PopupText.Draw();
	}
}

LTBOOL CMenuNotes::OnUp()			{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnUp(); }
LTBOOL CMenuNotes::OnDown()			{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnDown(); }
LTBOOL CMenuNotes::OnLeft()			{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnLeft(); }
LTBOOL CMenuNotes::OnRight()		{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnRight(); }
LTBOOL CMenuNotes::OnEnter()		{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnEnter(); }
LTBOOL CMenuNotes::OnEscape()		{ return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnEscape(); }

LTBOOL CMenuNotes::OnLButtonDown(int x, int y)
{
	return ClosePopupIfVisible() ? LTTRUE : CBaseMenu::OnLButtonDown(x, y);
}

LTBOOL CMenuNotes::HandleKeyDown(int key, int rep)
{
	if (key != SDLK_ESCAPE && ClosePopupIfVisible())
		return LTTRUE;
	return CBaseMenu::HandleKeyDown(key, rep);
}
