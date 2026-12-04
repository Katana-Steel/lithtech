// ----------------------------------------------------------------------- //
//
// MODULE  : TronSaveProvenance.cpp
//
// PURPOSE : Text file next to each save file: the commit, the save version and the date
//           of the build that wrote it. The save file format does not change.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "TronSaveProvenance.h"
#include "TronVersionMgr.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <string>

namespace
{
	struct SaveProvenance
	{
		std::string	sCommit;
		std::string	sDate;
		uint32		nSaveVersion = 0;
		long long	nSaveSize = -1;
	};

	std::string GetProvenanceFile( char const* pszSaveFile )
	{
		return std::string( pszSaveFile ) + ".build";
	}

	long long GetFileSize( char const* pszFile )
	{
		struct stat st;
		if( stat( pszFile, &st ) != 0 )
			return -1;
		return st.st_size;
	}

	bool ReadProvenance( char const* pszSaveFile, SaveProvenance& provenance )
	{
		FILE* pFile = fopen( GetProvenanceFile( pszSaveFile ).c_str( ), "r" );
		if( !pFile )
			return false;

		char szLine[256];
		while( fgets( szLine, sizeof( szLine ), pFile ))
		{
			szLine[strcspn( szLine, "\r\n" )] = '\0';
			char* pszValue = strchr( szLine, '=' );
			if( !pszValue )
				continue;
			*pszValue++ = '\0';

			if( !strcmp( szLine, "commit" ))
				provenance.sCommit = pszValue;
			else if( !strcmp( szLine, "date" ))
				provenance.sDate = pszValue;
			else if( !strcmp( szLine, "save_version" ))
				provenance.nSaveVersion = (uint32)strtoul( pszValue, NULL, 10 );
			else if( !strcmp( szLine, "save_size" ))
				provenance.nSaveSize = strtoll( pszValue, NULL, 10 );
		}
		fclose( pFile );
		return true;
	}

	void WarnIfNewer( char const* pszSaveFile, uint32 nSaveVersion, char const* pszSource )
	{
		uint32 nCurrent = g_pVersionMgr->GetSaveVersion( );
		if( nSaveVersion > nCurrent )
		{
			g_pLTServer->CPrint( "Save: WARNING %s has save version %u (%s), newer than version %u of this build %s. "
				"This build does not know the newer data: the load can fail or read wrong values.",
				pszSaveFile, nSaveVersion, pszSource, nCurrent, CTronVersionMgr::GetBuildCommit( ));
		}
	}
}

void TronWriteSaveProvenance( char const* pszSaveFile )
{
	std::string sFile = GetProvenanceFile( pszSaveFile );
	FILE* pFile = fopen( sFile.c_str( ), "w" );
	if( !pFile )
	{
		g_pLTServer->CPrint( "Save: WARNING cannot write %s: %s. The save has no build file.", sFile.c_str( ), strerror( errno ));
		return;
	}

	char szDate[32];
	time_t now = time( NULL );
	strftime( szDate, sizeof( szDate ), "%Y-%m-%dT%H:%M:%SZ", gmtime( &now ));

	fprintf( pFile, "commit=%s\nsave_version=%u\ndate=%s\nsave_size=%lld\n",
		CTronVersionMgr::GetBuildCommit( ), g_pVersionMgr->GetSaveVersion( ), szDate, GetFileSize( pszSaveFile ));
	fclose( pFile );

	g_pLTServer->CPrint( "Save: wrote %s, save version %u, commit %s", pszSaveFile,
		g_pVersionMgr->GetSaveVersion( ), CTronVersionMgr::GetBuildCommit( ));
}

void TronLogSaveBeforeRestore( char const* pszSaveFile )
{
	// The objects of the save set the version again when they load.
	g_pVersionMgr->SetCurrentSaveVersion( 0 );

	SaveProvenance provenance;
	if( !ReadProvenance( pszSaveFile, provenance ))
	{
		g_pLTServer->CPrint( "Save: load %s, no build file: the commit that wrote it is unknown. This build: save version %u, commit %s",
			pszSaveFile, g_pVersionMgr->GetSaveVersion( ), CTronVersionMgr::GetBuildCommit( ));
		return;
	}

	g_pLTServer->CPrint( "Save: load %s, written with save version %u by commit %s on %s. This build: save version %u, commit %s",
		pszSaveFile, provenance.nSaveVersion, provenance.sCommit.c_str( ), provenance.sDate.c_str( ),
		g_pVersionMgr->GetSaveVersion( ), CTronVersionMgr::GetBuildCommit( ));

	long long nSize = GetFileSize( pszSaveFile );
	if( provenance.nSaveSize >= 0 && provenance.nSaveSize != nSize )
	{
		g_pLTServer->CPrint( "Save: WARNING the build file of %s is for a save of %lld bytes, the save has %lld bytes. "
			"Another build wrote the save after it: the build file is old.", pszSaveFile, provenance.nSaveSize, nSize );
		return;
	}

	WarnIfNewer( pszSaveFile, provenance.nSaveVersion, "build file" );
}

void TronLogSaveAfterRestore( char const* pszSaveFile, bool bRestored )
{
	char const* pszResult = bRestored ? "loaded" : "FAILED to load";
	uint32 nLoaded = g_pVersionMgr->GetLoadedSaveVersion( );
	if( !nLoaded )
	{
		g_pLTServer->CPrint( "Save: %s %s, no object gave a save version", pszResult, pszSaveFile );
		return;
	}

	g_pLTServer->CPrint( "Save: %s %s, the objects hold save version %u", pszResult, pszSaveFile, nLoaded );
	WarnIfNewer( pszSaveFile, nLoaded, "objects" );
}
