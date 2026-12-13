// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineButes.cpp
//
// PURPOSE : Server reader of the weapon strings of SUBROUTINES.TXT
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "SubroutineButes.h"
#include "GameButeMgr.h"
#include "GameServerShell.h"
#include <set>

namespace
{
	class CSubroutineButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "CSubroutineButes: cannot read %s", szAttributeFile );
				return LTFALSE;
			}
			return LTTRUE;
		}

		std::string FindTag( const char *pszName )
		{
			char szTag[32];
			for ( int i = 0; i < 100; ++i )
			{
				LTSNPrintF( szTag, sizeof( szTag ), "Subroutine%d", i );
				if ( !m_buteMgr.Exist( szTag ) )
				{
					continue;
				}
				char szName[64];
				m_buteMgr.GetString( szTag, "Name", "", szName, sizeof( szName ) );
				if ( !stricmp( szName, pszName ) )
				{
					return szTag;
				}
			}
			return std::string();
		}

		std::string GetString( const char *pszTag, const char *pszKey )
		{
			if ( !m_buteMgr.Exist( pszTag, pszKey ) )
			{
				return std::string();
			}
			char szValue[128];
			m_buteMgr.GetString( pszTag, pszKey, "", szValue, sizeof( szValue ) );
			return szValue;
		}

		bool GetVersionFloat( const char *pszTag, const char *pszKey, uint8 nVersion, float &fValue )
		{
			if ( !m_buteMgr.Exist( pszTag, pszKey ) )
			{
				return false;
			}
			CAVector vValue = m_buteMgr.GetVector( pszTag, pszKey, CAVector( 0, 0, 0 ) );
			const double aValue[3] = { vValue.Geti(), vValue.Getj(), vValue.Getk() };
			fValue = (float)aValue[ LTMIN( nVersion, (uint8)2 ) ];
			return true;
		}
	};

	const char *s_aVersion[] = { "Alpha", "Beta", "Gold" };
	const char *s_aDifficulty[] = { "Easy", "Normal", "Hard", "VeryHard" };

	CSubroutineButes &GetButes()
	{
		static CSubroutineButes s_Butes;
		static bool s_bLoaded = false;
		if ( !s_bLoaded )
		{
			s_bLoaded = true;
			s_Butes.Init( "Attributes\\Subroutines.txt" );
		}
		return s_Butes;
	}

	const char *GetDifficultyName()
	{
		int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
		return s_aDifficulty[ LTCLAMP( nDifficulty, 0, 3 ) ];
	}

	void LogMissingOnce( const char *pszSubroutine, const char *pszKey )
	{
		static std::set<std::string> s_LoggedMissing;
		if ( s_LoggedMissing.insert( std::string( pszSubroutine ) + "." + pszKey ).second )
		{
			g_pLTServer->CPrint( "CSubroutineButes: no %s in subroutine %s", pszKey, pszSubroutine );
		}
	}
}

std::string GetSubroutineVersionString( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt )
{
	char szKey[96];
	LTSNPrintF( szKey, sizeof( szKey ), "%s%s%s%s", pszKey, s_aVersion[ LTMIN( nVersion, (uint8)2 ) ],
		bCorrupt ? "Corrupt" : "", GetDifficultyName() );

	CSubroutineButes &butes = GetButes();
	const std::string strTag = butes.FindTag( pszSubroutine );
	const std::string strValue = strTag.empty() ? std::string() : butes.GetString( strTag.c_str(), szKey );
	if ( strValue.empty() )
	{
		LogMissingOnce( pszSubroutine, szKey );
	}
	return strValue;
}

bool GetSubroutineVersionFloat( const char *pszSubroutine, const char *pszKey, uint8 nVersion, bool bCorrupt, float &fValue )
{
	char szKey[96];
	LTSNPrintF( szKey, sizeof( szKey ), "%s%s%s", pszKey, bCorrupt ? "Corrupt" : "", GetDifficultyName() );

	CSubroutineButes &butes = GetButes();
	const std::string strTag = butes.FindTag( pszSubroutine );
	if ( strTag.empty() || !butes.GetVersionFloat( strTag.c_str(), szKey, nVersion, fValue ) )
	{
		LogMissingOnce( pszSubroutine, szKey );
		return false;
	}
	return true;
}

bool IsSubroutineName( const char *pszName )
{
	return pszName && !GetButes().FindTag( pszName ).empty();
}
