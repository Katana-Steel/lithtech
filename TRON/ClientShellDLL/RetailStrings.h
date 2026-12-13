#ifndef __RETAIL_STRINGS_H__
#define __RETAIL_STRINGS_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// Copies the string nId from the retail CRES.DLL string table into pBuf.
// The retail dialogue text is only in that DLL (GameDLL.rez). Returns the length, or 0.
uint32 LoadRetailString(int nId, char* pBuf, uint32 nBufLen);

// Returns the TEXT resource sName of the retail CRES.DLL as a NUL-terminated
// code page 1252 string, or NULL. The credits use it.
const char* LoadRetailText(const char* sName);

// Copies the retail string nId into pBuf and puts nArg1 and nArg2 at its %1!d! and %2!d! inserts.
// Returns the length, or 0 if the retail string is missing.
uint32 FormatRetailString(int nId, char* pBuf, uint32 nBufLen, int nArg1, int nArg2);

// Copies the retail string nId into pBuf and puts pszArg1 at its %1!s! inserts.
// Returns the length, or 0 if the retail string is missing.
uint32 FormatRetailText(int nId, char* pBuf, uint32 nBufLen, const char* pszArg1);

// Returns the retail string nId. If it is missing, logs it and returns an empty string.
std::string RetailString(int nId);

// The help IDs of a screen that are retail CRES strings. The other help IDs are port IDS_ strings.
class CRetailHelp
{
public:
	void	Use(uint32 nId);
	// Copies the retail help nId into pBuf. Returns false if nId is not a retail help ID of the screen.
	bool	Get(uint32 nId, char* pBuf, int nBufLen) const;

private:
	std::vector<uint32>	m_Ids;
};

#endif
