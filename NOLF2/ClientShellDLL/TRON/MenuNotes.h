// ----------------------------------------------------------------------- //
//
// MODULE  : MenuNotes.h
//
// PURPOSE : Retail Tron in-game menus that list notes: Help Files and Emails
//
// ----------------------------------------------------------------------- //

#ifndef __MENU_NOTES_H__
#define __MENU_NOTES_H__

#include "BaseMenu.h"
#include "PopupText.h"
#include "TronNoteList.h"

// Retail CSHELL.DLL CMenuHelp (101c2270) and CMenuEmails (101c1b90): a list of the
// notes of some types. A click shows the note in the PopupItem of its type.
class CMenuNotes : public CBaseMenu
{
public:
	// bOpenUnread: as the retail Help Files menu, show the unread notes in another colour, and open
	// the newest note at once if it is unread.
	CMenuNotes(eMenuID eId, int nTitleId, int nCommand, int nMinType, int nMaxType, bool bOpenUnread);

	virtual LTBOOL	Init();
	virtual void	Term();

	virtual void OnFocus(LTBOOL bFocus);

	virtual LTBOOL  OnUp ( );
	virtual LTBOOL  OnDown ( );
	virtual LTBOOL  OnLeft ( );
	virtual LTBOOL  OnRight ( );
	virtual LTBOOL  OnEnter ( );
	virtual LTBOOL	OnEscape ();

	virtual LTBOOL  HandleKeyDown(int key, int rep);
	virtual LTBOOL  OnLButtonDown(int x, int y);

	virtual void Render ();

	virtual uint32 OnCommand(uint32 nCommand, uintptr_t nParam1, uint32 nParam2);

private:
	bool	IsListed(int nType) const { return nType >= m_nMinType && nType <= m_nMaxType; }
	void	GetNoteName(int nTextId, char *pBuf, int nBufSize);
	bool	ClosePopupIfVisible();
	void	OpenNote(uint32 nIndex, CLTGUITextCtrl* pCtrl);
	void	SetNoteColors(uint32 nIndex, CLTGUITextCtrl* pCtrl);

	eMenuID			m_eId;
	int				m_nTitleId;		// retail CRES string
	int				m_nCommand;		// retail action that opens the menu
	int				m_nMinType;
	int				m_nMaxType;
	bool			m_bOpenUnread;
	CPopupText		m_PopupText;
};

#endif
