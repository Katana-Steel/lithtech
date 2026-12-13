// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineButes.h
//
// PURPOSE : Server reader of the weapon strings of SUBROUTINES.TXT
//
// ----------------------------------------------------------------------- //

#ifndef __SUBROUTINE_BUTES_H__
#define __SUBROUTINE_BUTES_H__

#include <string>

// The subroutine version that a fire message gives when the weapon has no subroutine.
const uint8 kSubroutineVersionNone = 0xff;

// Reads <Key><Alpha|Beta|Gold>[Corrupt]<Difficulty> of the record of a subroutine.
// Returns an empty string, with a log line, if the value does not exist.
std::string GetSubroutineVersionString( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt );

// Reads the <Alpha, Beta, Gold> vector <Key>[Corrupt]<Difficulty> of the record of a subroutine,
// and gives the component of the version. Returns false, with a log line, if the value does not exist.
bool GetSubroutineVersionFloat( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt, float &fValue );

// True if SUBROUTINES.TXT has a subroutine with this name.
bool IsSubroutineName( const char *pszName );

#endif // __SUBROUTINE_BUTES_H__
