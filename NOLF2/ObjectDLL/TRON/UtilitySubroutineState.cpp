// ----------------------------------------------------------------------- //
//
// MODULE  : UtilitySubroutineState.cpp
//
// PURPOSE : Server state of the utility subroutines of a player
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "UtilitySubroutineState.h"
#include "GameButeMgr.h"
#include "GameServerShell.h"
#include <set>

namespace
{
	class CUtilityButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "CUtilitySubroutineState: cannot read %s, the utility subroutines have no effect", szAttributeFile );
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

		int GetInt( const char *pszTag, const char *pszKey )
		{
			return m_buteMgr.Exist( pszTag, pszKey ) ? m_buteMgr.GetInt( pszTag, pszKey ) : 0;
		}

		bool GetVector( const char *pszTag, const char *pszKey, LTVector &vValue )
		{
			if ( !m_buteMgr.Exist( pszTag, pszKey ) )
			{
				return false;
			}
			CAVector v = m_buteMgr.GetVector( pszTag, pszKey );
			vValue.Init( (float)v.Geti(), (float)v.Getj(), (float)v.Getk() );
			return true;
		}
	};

	CUtilityButes& Butes()
	{
		static CUtilityButes s_Butes;
		static bool s_bLoaded = false;
		if ( !s_bLoaded )
		{
			s_bLoaded = true;
			s_Butes.Init( "Attributes\\Subroutines.txt" );
		}
		return s_Butes;
	}

	bool DebugLog()
	{
		static const bool s_bLog = getenv( "LT_DEBUG_UTILITY" ) != LTNULL;
		return s_bLog;
	}
}

void CUtilitySubroutineState::Read( ILTMessage_Read *pMsg )
{
	char szName[64];
	pMsg->ReadString( szName, sizeof( szName ) );
	const bool bActive = pMsg->Readbool();
	const bool bCorrupt = pMsg->Readbool();
	const uint8 nVersion = pMsg->Readuint8();

	for ( std::vector<Entry>::iterator it = m_Active.begin(); it != m_Active.end(); ++it )
	{
		if ( !stricmp( it->strName.c_str(), szName ) )
		{
			m_Active.erase( it );
			break;
		}
	}
	if ( bActive )
	{
		Entry entry;
		entry.strName = szName;
		entry.bCorrupt = bCorrupt;
		entry.nVersion = LTMIN( nVersion, (uint8)2 );
		m_Active.push_back( entry );
	}
	if ( DebugLog() && bActive )
	{
		g_pLTServer->CPrint( "LTUTIL server %s active=1 corrupt=%d version=%d", szName, (int)bCorrupt, (int)nVersion );
	}
}

const CUtilitySubroutineState::Entry* CUtilitySubroutineState::Find( const char *pszName ) const
{
	for ( std::vector<Entry>::const_iterator it = m_Active.begin(); it != m_Active.end(); ++it )
	{
		if ( !stricmp( it->strName.c_str(), pszName ) )
		{
			return &*it;
		}
	}
	return LTNULL;
}

bool CUtilitySubroutineState::IsActive( const char *pszName ) const
{
	return Find( pszName ) != LTNULL;
}

bool CUtilitySubroutineState::IsCorrupt( const char *pszName ) const
{
	const Entry *pEntry = Find( pszName );
	return pEntry && pEntry->bCorrupt;
}

bool CUtilitySubroutineState::GetValue( const char *pszName, const char *pszKey, float &fValue ) const
{
	static const char *s_aDifficulty[] = { "Easy", "Normal", "Hard", "VeryHard" };
	static std::set<std::string> s_LoggedMissing;

	const Entry *pEntry = Find( pszName );
	if ( !pEntry )
	{
		return false;
	}

	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	nDifficulty = LTCLAMP( nDifficulty, 0, 3 );
	char szKey[96];
	LTSNPrintF( szKey, sizeof( szKey ), "%s%s%s", pszKey, pEntry->bCorrupt ? "Corrupt" : "", s_aDifficulty[ nDifficulty ] );

	LTVector vValue;
	const std::string strTag = Butes().FindTag( pszName );
	if ( strTag.empty() || !Butes().GetVector( strTag.c_str(), szKey, vValue ) )
	{
		if ( s_LoggedMissing.insert( std::string( pszName ) + "." + szKey ).second )
		{
			g_pLTServer->CPrint( "CUtilitySubroutineState: no %s in subroutine %s, it has no effect", szKey, pszName );
		}
		return false;
	}
	fValue = ( pEntry->nVersion == 0 ) ? vValue.x : ( pEntry->nVersion == 1 ) ? vValue.y : vValue.z;
	return true;
}

uint16 GetSubroutineNameId( const char *pszName )
{
	const std::string strTag = Butes().FindTag( pszName );
	return strTag.empty() ? (uint16)0 : (uint16)Butes().GetInt( strTag.c_str(), "NameId" );
}
