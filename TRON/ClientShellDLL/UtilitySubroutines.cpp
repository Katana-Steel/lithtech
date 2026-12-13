// ----------------------------------------------------------------------- //
//
// MODULE  : UtilitySubroutines.cpp
//
// PURPOSE : Client effects of the retail utility subroutines
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "UtilitySubroutines.h"
#include "SubroutineMgr.h"
#include "MsgIDs.h"
#include "HUDMgr.h"
#include "RetailStrings.h"
#include "ClientServerShared.h"
#include "TronPlayerMgr.h"
#include <string>

namespace
{
	bool	s_bDirty = true;
	HOBJECT	s_hSentTo = LTNULL;
	// The Triangulate state of the last send. Retail 100a6e30 updates the zoom with each new state.
	int		s_nTriangulateState = -1;

	bool DebugLog()
	{
		static const bool s_bLog = getenv( "LT_DEBUG_UTILITY" ) != LTNULL;
		return s_bLog;
	}

	void SendState( HOBJECT hPlayer, const TronSubroutine *pRecord )
	{
		const PlayerSubroutine *pSub = g_pSubroutineMgr->FindInstalledSubroutine( pRecord->szName );
		const bool bActive = ( pSub != LTNULL );
		const bool bCorrupt = bActive && ( pSub->eState == SUBSTATE_CORRUPT );
		const uint8 nVersion = bActive ? (uint8)pSub->eVersion : (uint8)VERSION_ALPHA;

		CAutoMessage cMsg;
		cMsg.Writeuint8( MID_OBJECT_MESSAGE );
		cMsg.WriteObject( hPlayer );
		cMsg.Writeuint32( MID_UTILITY_SUBROUTINE );
		cMsg.WriteString( pRecord->szName );
		cMsg.Writebool( bActive );
		cMsg.Writebool( bCorrupt );
		cMsg.Writeuint8( nVersion );
		g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );

		if ( DebugLog() && bActive )
		{
			g_pLTClient->CPrint( "LTUTIL send %s active=1 corrupt=%d version=%d", pRecord->szName, (int)bCorrupt, (int)nVersion );
		}

		const int nState = ( bActive ? 1 : 0 ) | ( bCorrupt ? 2 : 0 );
		if ( !stricmp( pRecord->szName, "Triangulate" ) && nState != s_nTriangulateState )
		{
			s_nTriangulateState = nState;
			if ( g_pTronPlayerMgr )
			{
				g_pTronPlayerMgr->OnTriangulateStateChange( bActive, bCorrupt );
			}
		}
	}
}

bool UtilitySubroutines::IsInstalled( const char *pszName )
{
	return g_pSubroutineMgr && g_pSubroutineMgr->FindInstalledSubroutine( pszName ) != LTNULL;
}

bool UtilitySubroutines::GetValue( const char *pszName, const char *pszKey, float &fValue )
{
	if ( !IsInstalled( pszName ) )
	{
		return false;
	}
	fValue = g_pSubroutineMgr->GetInstalledSubroutineValue( pszName, pszKey, fValue );
	return true;
}

float UtilitySubroutines::GetWeaponEnergyUseMultiplier( bool bPlayerPrimitive )
{
	float fTotal = 0.0f;
	float fValue = 0.0f;
	if ( GetValue( "MegaHurtz", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	fValue = 0.0f;
	if ( GetValue( "Corrode", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	fValue = 0.0f;
	if ( bPlayerPrimitive && GetValue( "Primitive_charge", "EnergyUseMultiplier", fValue ) )
	{
		fTotal += fValue;
	}
	return fTotal;
}

int UtilitySubroutines::ScaleFootstepVolume( int nVolume )
{
	float fScalar = 1.0f;
	if ( !GetValue( "Fuzzy_signature", "AISoundVolumeScalar", fScalar ) )
	{
		return nVolume;
	}
	const int nScaled = (int)( (float)nVolume * fScalar + 0.5f );
	if ( DebugLog() )
	{
		g_pLTClient->CPrint( "LTUTIL footstep volume %d -> %d", nVolume, nScaled );
	}
	return nScaled;
}

void UtilitySubroutines::MarkDirty()
{
	s_bDirty = true;
	if ( g_pHUDMgr )
		g_pHUDMgr->QueueUpdate( kHUDUtility );
}

void UtilitySubroutines::Update()
{
	HOBJECT hPlayer = g_pLTClient->GetClientObject();
	if ( !hPlayer || !g_pSubroutineMgr )
	{
		return;
	}
	if ( !s_bDirty && hPlayer == s_hSentTo )
	{
		return;
	}
	s_bDirty = false;
	s_hSentTo = hPlayer;

	for ( uint16 i = 0; i < g_pSubroutineMgr->GetNumSubroutines(); ++i )
	{
		const TronSubroutine *pRecord = g_pSubroutineMgr->GetSubroutineByIndex( i );
		if ( pRecord && pRecord->eFunction == FUNCTION_UTILITY )
		{
			SendState( hPlayer, pRecord );
		}
	}
}

namespace
{
	const float kProfileQueryPeriod = 0.2f;

	HOBJECT	s_hProfileTarget = LTNULL;
	float	s_fNextProfileQuery = 0.0f;
	char	s_szProfile[1024] = "";

	void ClearProfile()
	{
		s_hProfileTarget = LTNULL;
		s_szProfile[0] = '\0';
	}

	const PlayerSubroutine* InstalledProfiler()
	{
		return g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine( "Profiler" ) : LTNULL;
	}

	// Replaces the inserts %1!s!, %1!d! and %2!d! of a retail CRES string.
	void AppendRetail( std::string &strOut, int nId, const char *pszArg1, int nArg1, int nArg2 )
	{
		char szFormat[256];
		if ( !LoadRetailString( nId, szFormat, sizeof( szFormat ) ) )
		{
			g_pLTClient->CPrint( "Profiler: no retail string %d, its line is not shown", nId );
			return;
		}
		for ( const char *p = szFormat; *p; ++p )
		{
			if ( p[0] == '%' && ( p[1] == '1' || p[1] == '2' ) && p[2] == '!' )
			{
				const char *pEnd = strchr( p + 3, '!' );
				if ( pEnd )
				{
					if ( p[1] == '1' && p[3] == 's' )
					{
						strOut += pszArg1 ? pszArg1 : "";
					}
					else
					{
						strOut += std::to_string( p[1] == '1' ? nArg1 : nArg2 );
					}
					p = pEnd;
					continue;
				}
			}
			strOut += *p;
		}
	}

	std::string RetailText( int nId )
	{
		char szText[256] = "";
		if ( nId )
		{
			LoadRetailString( nId, szText, sizeof( szText ) );
		}
		return szText;
	}
}

void UtilitySubroutines::UpdateProfiler( HOBJECT hTarget, uint32 dwUserFlags, float fDistance )
{
	const PlayerSubroutine *pProfiler = InstalledProfiler();
	float fRange = 0.0f;
	if ( !pProfiler || !hTarget || !( dwUserFlags & USRFLG_CHARACTER ) ||
		!g_pSubroutineMgr->GetVersionValue( "Profiler", "Distance", pProfiler->eVersion, fRange ) || fDistance > fRange )
	{
		ClearProfile();
		return;
	}
	if ( hTarget != s_hProfileTarget )
	{
		s_szProfile[0] = '\0';
		s_hProfileTarget = hTarget;
		s_fNextProfileQuery = 0.0f;
	}
	const float fNow = g_pLTClient->GetTime();
	if ( fNow < s_fNextProfileQuery )
	{
		return;
	}
	s_fNextProfileQuery = fNow + kProfileQueryPeriod;

	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_OBJECT_MESSAGE );
	cMsg.WriteObject( hTarget );
	cMsg.Writeuint32( MID_QUERY_TARGET_PROPERTIES );
	cMsg.Writeuint8( 1 );
	cMsg.Writeuint8( TARGET_PROP_PROFILE );
	g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );
}

void UtilitySubroutines::ReadProfile( HOBJECT hTarget, ILTMessage_Read *pMsg )
{
	const uint16 nNameId = pMsg->Readuint16();
	const uint16 nHealth = pMsg->Readuint16();
	const uint16 nMaxHealth = pMsg->Readuint16();
	const uint16 nArmor = pMsg->Readuint16();
	const uint16 nMaxArmor = pMsg->Readuint16();
	const uint16 nTriviaId = pMsg->Readuint16();
	uint16 aItemTypes[3];
	uint16 aItemIds[3];
	for ( int i = 0; i < 3; ++i )
	{
		aItemTypes[i] = pMsg->Readuint16();
		aItemIds[i] = pMsg->Readuint16();
	}

	const PlayerSubroutine *pProfiler = InstalledProfiler();
	if ( !pProfiler || hTarget != s_hProfileTarget )
	{
		return;
	}

	std::string strText;
	if ( nNameId )
	{
		const std::string strName = RetailText( nNameId );
		if ( strName.empty() )
		{
			AppendRetail( strText, 3289, LTNULL, nNameId, 0 );
		}
		else
		{
			AppendRetail( strText, 3288, strName.c_str(), 0, 0 );
		}
	}
	if ( nHealth && nMaxHealth )
	{
		if ( nHealth == 0xffff )
		{
			AppendRetail( strText, 3309, LTNULL, 0, 0 );
		}
		else
		{
			AppendRetail( strText, 3290, LTNULL, nHealth, nMaxHealth );
		}
	}
	if ( pProfiler->eVersion >= VERSION_BETA )
	{
		if ( nArmor && nMaxArmor )
		{
			AppendRetail( strText, 3291, LTNULL, nArmor, nMaxArmor );
		}
		// Retail CSHELL.DLL 0x100aed75 formats the TriviaId string with CRES 3296. That string is
		// "Points" and has no insert, so the line shows only "Points".
		if ( nTriviaId )
		{
			AppendRetail( strText, 3296, RetailText( nTriviaId ).c_str(), 0, 0 );
		}
	}
	if ( pProfiler->eVersion >= VERSION_GOLD )
	{
		for ( int i = 0; i < 3; ++i )
		{
			if ( aItemTypes[i] == 0 )
			{
				AppendRetail( strText, 3293, RetailText( aItemIds[i] ).c_str(), 0, 0 );
			}
			else if ( aItemTypes[i] == 3 )
			{
				AppendRetail( strText, 3294, LTNULL, aItemIds[i], 0 );
			}
		}
	}

	if ( DebugLog() && strcmp( strText.c_str(), s_szProfile ) )
	{
		g_pLTClient->CPrint( "LTUTIL profile \"%s\"", strText.c_str() );
	}
	strncpy( s_szProfile, strText.c_str(), sizeof( s_szProfile ) - 1 );
	s_szProfile[ sizeof( s_szProfile ) - 1 ] = '\0';
}

const char* UtilitySubroutines::GetProfileText()
{
	return s_szProfile;
}

bool UtilitySubroutines::IsProfilerCorrupt()
{
	const PlayerSubroutine *pProfiler = InstalledProfiler();
	return pProfiler && pProfiler->eState == SUBSTATE_CORRUPT;
}
