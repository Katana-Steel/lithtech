// ----------------------------------------------------------------------- //
//
// MODULE  : TronNoteList.h
//
// PURPOSE : The emails, build notes and help files that the player has
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_NOTE_LIST_H__
#define __TRON_NOTE_LIST_H__

#include "GameButeMgr.h"
#include <string>
#include <vector>

// The notes of the retail Attributes\Inventory.txt ([Note<n>]).
// Type 0 is an email, type 1 is a build note, and a higher type is a help file.
// The type is also the PopupItem that shows the note.
class CTronNoteList : public CGameButeMgr
{
public:
	enum
	{
		kTypeEmail		= 0,
		kTypeBuildNote	= 1,
		kTypeFirstHelp	= 2,
	};

	struct Note
	{
		std::string	sName;
		int			nType;
		int			nTextId;
		std::string	sImage;
	};

	LTBOOL		Init(const char* szAttributeFile = "Attributes\\Inventory.txt") override;

	enum { kUnknownPlace = 0xFF };

	// Adds a note by its name, once, with the mission and level where the player got it.
	// Returns NULL for an unknown name. pbNew gets false if the player already has the note.
	const Note*	Add(const char* pszName, uint8 nMission, uint8 nLevel, bool* pbNew = LTNULL);
	void		Clear() { m_aAcquired.clear(); }

	// The notes of this type that the player has. A mission or level of kUnknownPlace matches all.
	uint32		CountType(int nType, uint8 nMission = kUnknownPlace, uint8 nLevel = kUnknownPlace) const;

	// A note of the table, acquired or not. NULL for an unknown name.
	const Note*	FindNote(const char* pszName) const;

	uint32		GetCount() const { return (uint32)m_aAcquired.size(); }
	const Note*	Get(uint32 nIndex) const;
	// The mission and level where the player got the note. kUnknownPlace for a note of an old save.
	void		GetPlace(uint32 nIndex, uint8& nMission, uint8& nLevel) const;

	// Retail note byte +7: the player opened the note in the Help Files menu.
	bool		IsRead(uint32 nIndex) const;
	void		SetRead(uint32 nIndex);

	void		Save(ILTMessage_Write *pMsg);
	// bHasPlace: the save stores the mission and level of each note (save version 12 and later).
	// bHasRead: the save stores the read flag of each note (save version 16 and later).
	void		Load(ILTMessage_Read *pMsg, bool bHasPlace, bool bHasRead);

private:
	int			Find(const char* pszName) const;

	std::vector<Note>	m_aNotes;
	struct Acquired
	{
		int		nIndex;		// into m_aNotes
		uint8	nMission;
		uint8	nLevel;
		bool	bRead;
	};
	std::vector<Acquired>	m_aAcquired;	// in the order the player got them
};

#endif
