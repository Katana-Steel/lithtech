// ----------------------------------------------------------------------- //
//
// MODULE  : TronSaveProvenance.h
//
// PURPOSE : Text file next to each save file: the commit, the save version and the date
//           of the build that wrote it. The save file format does not change.
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_SAVE_PROVENANCE_H__
#define __TRON_SAVE_PROVENANCE_H__

// Call after SaveObjects wrote pszSaveFile. Writes <pszSaveFile>.build.
void TronWriteSaveProvenance( char const* pszSaveFile );

// Call before RestoreObjects reads pszSaveFile. Logs the build file and the current build.
void TronLogSaveBeforeRestore( char const* pszSaveFile );

// Call after RestoreObjects. Logs the save version that the objects of pszSaveFile hold.
void TronLogSaveAfterRestore( char const* pszSaveFile, bool bRestored );

#endif // __TRON_SAVE_PROVENANCE_H__
