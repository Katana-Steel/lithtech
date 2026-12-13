#ifndef __ARCHIVEBIN_ITEM_TEXT_H__
#define __ARCHIVEBIN_ITEM_TEXT_H__

#include "ltbasetypes.h"

// Writes the display name of an archive bin item into pBuf.
// pszType is the item type of the level ("Subroutine", "Email", ...).
// pszName is its name: a subroutine or procedural name, a primitive name,
// the string ID of an email, or the number of a permission set.
void FormatArchiveBinItemName(const char* pszType, const char* pszName, char* pBuf, uint32 nBufLen);

#endif
