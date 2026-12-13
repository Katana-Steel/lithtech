#include "Stdafx.h"
#include "ArchiveBinItemText.h"
#include "ClientUtilities.h"
#include "SubroutineMgr.h"
#include <ctype.h>
#include <string>

namespace
{
	// An email string starts with its subject, then '@', then the body.
	std::string EmailSubject(int nStringId)
	{
		char szText[2048] = "";
		LoadString(nStringId, szText, sizeof(szText));

		std::string sSubject;
		bool bInTag = false;
		for (const char* p = szText; *p && *p != '@'; ++p)
		{
			if (*p == '<')
				bInTag = true;
			else if (*p == '>')
				bInTag = false;
			else if (!bInTag)
				sSubject += *p;
		}

		size_t nStart = sSubject.find_first_not_of(' ');
		size_t nEnd = sSubject.find_last_not_of(' ');
		sSubject = (nStart == std::string::npos) ? std::string() : sSubject.substr(nStart, nEnd - nStart + 1);
		return sSubject;
	}
}

void FormatArchiveBinItemName(const char* pszType, const char* pszName, char* pBuf, uint32 nBufLen)
{
	if (!pBuf || nBufLen == 0)
		return;

	std::string sName = pszName ? pszName : "";
	uint16 nNameId = 0;

	if (stricmp(pszType, "Subroutine") == 0)
	{
		TronSubroutine* pSub = g_pSubroutineMgr ? g_pSubroutineMgr->GetSubroutine(sName.c_str()) : LTNULL;
		if (pSub)
			nNameId = pSub->nNameId;
	}
	else if (stricmp(pszType, "Procedural") == 0)
	{
		Procedural* pProc = g_pSubroutineMgr ? g_pSubroutineMgr->GetProcedural(sName.c_str()) : LTNULL;
		if (pProc)
			nNameId = pProc->nNameId;
	}
	else if (stricmp(pszType, "Email") == 0)
	{
		std::string sSubject = EmailSubject(atoi(sName.c_str()));
		sName = sSubject.empty() ? std::string("Email") : "Email: " + sSubject;
	}
	else if (stricmp(pszType, "Permission Set") == 0)
	{
		sName = "Permission Set " + sName;
	}
	else if (stricmp(pszType, "Primitive") == 0 && !sName.empty())
	{
		sName[0] = (char)toupper((unsigned char)sName[0]);
	}

	if (nNameId)
	{
		LoadString(nNameId, pBuf, nBufLen);
		if (pBuf[0])
			return;
	}

	for (char &c : sName)
	{
		if (c == '_')
			c = ' ';
	}
	strncpy(pBuf, sName.c_str(), nBufLen - 1);
	pBuf[nBufLen - 1] = 0;
}
