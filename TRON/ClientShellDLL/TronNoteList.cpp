// ----------------------------------------------------------------------- //
//
// MODULE  : TronNoteList.cpp
//
// PURPOSE : The emails, build notes and help files that the player has
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronNoteList.h"

LTBOOL CTronNoteList::Init(const char* szAttributeFile)
{
	m_aNotes.clear();
	m_aAcquired.clear();
	if (!Parse(szAttributeFile))
	{
		g_pLTClient->CPrint("CTronNoteList: cannot read %s. The Help Files and Emails menus stay empty.", szAttributeFile);
		return LTFALSE;
	}

	char szTag[32];
	char szBuf[128];
	for (int i = 0; ; ++i)
	{
		sprintf(szTag, "Note%d", i);
		if (!m_buteMgr.Exist(szTag))
			break;

		Note note;
		szBuf[0] = 0;
		m_buteMgr.GetString(szTag, "Name", "", szBuf, sizeof(szBuf));
		note.sName = szBuf;
		note.nType = m_buteMgr.GetInt(szTag, "Type", kTypeFirstHelp);
		note.nTextId = m_buteMgr.GetInt(szTag, "TextId", 0);
		szBuf[0] = 0;
		m_buteMgr.GetString(szTag, "Image", "", szBuf, sizeof(szBuf));
		note.sImage = szBuf;
		m_aNotes.push_back(note);
	}
	m_buteMgr.Term();
	return LTTRUE;
}

int CTronNoteList::Find(const char* pszName) const
{
	for (size_t i = 0; i < m_aNotes.size(); ++i)
	{
		if (stricmp(m_aNotes[i].sName.c_str(), pszName) == 0)
			return (int)i;
	}
	return -1;
}

const CTronNoteList::Note* CTronNoteList::FindNote(const char* pszName) const
{
	int nIndex = Find(pszName);
	return nIndex < 0 ? LTNULL : &m_aNotes[nIndex];
}

const CTronNoteList::Note* CTronNoteList::Add(const char* pszName, uint8 nMission, uint8 nLevel, bool* pbNew)
{
	if (pbNew)
		*pbNew = false;
	int nIndex = Find(pszName);
	if (nIndex < 0)
	{
		g_pLTClient->CPrint("CTronNoteList: unknown note %s.", pszName);
		return LTNULL;
	}
	for (const Acquired& have : m_aAcquired)
	{
		if (have.nIndex == nIndex)
			return &m_aNotes[nIndex];
	}
	m_aAcquired.push_back(Acquired{ nIndex, nMission, nLevel, false });
	if (pbNew)
		*pbNew = true;
	return &m_aNotes[nIndex];
}

uint32 CTronNoteList::CountType(int nType, uint8 nMission, uint8 nLevel) const
{
	uint32 nCount = 0;
	for (const Acquired& have : m_aAcquired)
	{
		if (m_aNotes[have.nIndex].nType != nType)
			continue;
		if (nMission != kUnknownPlace && (have.nMission != nMission || have.nLevel != nLevel))
			continue;
		++nCount;
	}
	return nCount;
}

const CTronNoteList::Note* CTronNoteList::Get(uint32 nIndex) const
{
	if (nIndex >= m_aAcquired.size())
		return LTNULL;
	return &m_aNotes[m_aAcquired[nIndex].nIndex];
}

void CTronNoteList::GetPlace(uint32 nIndex, uint8& nMission, uint8& nLevel) const
{
	nMission = nLevel = kUnknownPlace;
	if (nIndex >= m_aAcquired.size())
		return;
	nMission = m_aAcquired[nIndex].nMission;
	nLevel = m_aAcquired[nIndex].nLevel;
}

bool CTronNoteList::IsRead(uint32 nIndex) const
{
	return nIndex < m_aAcquired.size() && m_aAcquired[nIndex].bRead;
}

void CTronNoteList::SetRead(uint32 nIndex)
{
	if (nIndex < m_aAcquired.size())
		m_aAcquired[nIndex].bRead = true;
}

void CTronNoteList::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint16((uint16)m_aAcquired.size());
	for (const Acquired& have : m_aAcquired)
	{
		pMsg->WriteString(m_aNotes[have.nIndex].sName.c_str());
		pMsg->Writeuint8(have.nMission);
		pMsg->Writeuint8(have.nLevel);
		pMsg->Writebool(have.bRead);
	}
}

void CTronNoteList::Load(ILTMessage_Read *pMsg, bool bHasPlace, bool bHasRead)
{
	m_aAcquired.clear();
	uint16 nCount = pMsg->Readuint16();
	char szName[128];
	for (uint16 i = 0; i < nCount; ++i)
	{
		pMsg->ReadString(szName, sizeof(szName));
		uint8 nMission = kUnknownPlace;
		uint8 nLevel = kUnknownPlace;
		if (bHasPlace)
		{
			nMission = pMsg->Readuint8();
			nLevel = pMsg->Readuint8();
		}
		bool bRead = bHasRead ? pMsg->Readbool() : true;
		bool bNew = false;
		Add(szName, nMission, nLevel, &bNew);
		if (bNew && bRead)
			SetRead((uint32)m_aAcquired.size() - 1);
	}
	if (!bHasRead && nCount)
		g_pLTClient->CPrint("CTronNoteList: the save is older than save version 16 and has no read flags. The %d notes of this save count as read.", (int)nCount);
	if (!bHasPlace && nCount)
		g_pLTClient->CPrint("CTronNoteList: the save is older than save version 12. The HUD build note count of the level omits the %d notes of this save.", (int)nCount);
}
