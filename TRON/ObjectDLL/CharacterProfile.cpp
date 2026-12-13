// ----------------------------------------------------------------------- //
//
// MODULE  : CharacterProfile.cpp
//
// PURPOSE : Server answer to the Profiler subroutine of the client
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "CharacterProfile.h"
#include "Character.h"
#include "AI.h"
#include "AIUtils.h"
#include "AIGoalMgr.h"
#include "PlayerObj.h"
#include "ModelButeMgr.h"
#include "MsgIDs.h"
#include "UtilitySubroutineState.h"
#include "GameButeMgr.h"
#include <map>
#include <string>

namespace
{
	// MODELBUTES.TXT gives a range of names to each model: NameId = [first, last].
	class CModelNameButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "CharacterProfile: cannot read %s, the profiles have no name", szAttributeFile );
				return LTFALSE;
			}
			char szTag[32];
			for ( int i = 0; i < 1000; ++i )
			{
				LTSNPrintF( szTag, sizeof( szTag ), "Model%d", i );
				if ( !m_buteMgr.Exist( szTag ) )
				{
					break;
				}
				char szName[64];
				m_buteMgr.GetString( szTag, "Name", "", szName, sizeof( szName ) );
				if ( !m_buteMgr.Exist( szTag, "NameId" ) )
				{
					continue;
				}
				CARange range = m_buteMgr.GetRange( szTag, "NameId" );
				m_Ranges[ szName ] = std::make_pair( (int)range.GetMin(), (int)range.GetMax() );
			}
			return LTTRUE;
		}

		bool GetRange( const char *pszModel, int &nFirst, int &nLast ) const
		{
			std::map<std::string, std::pair<int, int> >::const_iterator it = m_Ranges.find( pszModel );
			if ( it == m_Ranges.end() )
			{
				return false;
			}
			nFirst = it->second.first;
			nLast = it->second.second;
			return true;
		}

	private:
		std::map<std::string, std::pair<int, int> >	m_Ranges;
	};

	// Retail uses the NameId property of the level. Without it, retail picks a name in the range of
	// the model once, and saves it. The port picks it from the object name, so the character keeps
	// its name without a save.
	uint16 CharacterNameId( CCharacter *pCharacter )
	{
		if ( pCharacter->GetProfileNameId() )
		{
			return pCharacter->GetProfileNameId();
		}
		static CModelNameButes s_Butes;
		static bool s_bLoaded = false;
		if ( !s_bLoaded )
		{
			s_bLoaded = true;
			s_Butes.Init( "Attributes\\ModelButes.txt" );
		}
		int nFirst = 0;
		int nLast = 0;
		const char *pszModel = g_pModelButeMgr->GetModelName( pCharacter->GetModelId() );
		if ( !pszModel || !s_Butes.GetRange( pszModel, nFirst, nLast ) || nLast < nFirst )
		{
			return 0;
		}
		uint32 nHash = 2166136261u;
		for ( const char *p = GetObjectName( pCharacter->m_hObject ); p && *p; ++p )
		{
			nHash = ( nHash ^ (uint8)*p ) * 16777619u;
		}
		return (uint16)( nFirst + (int)( nHash % (uint32)( nLast - nFirst + 1 ) ) );
	}

	// Retail truncates the points.
	uint16 PointsToWord( float fPoints )
	{
		return ( fPoints > 0.0f ) ? (uint16)LTMIN( fPoints, 65534.0f ) : (uint16)0;
	}

	// Retail OBJECT.LTO 0x10129805: the health is 0xffff ("Health: ERROR" on the client) only for an AI
	// with the FCon Monster goal. Retail does not test CanDamage.
	bool IsHealthHidden( CCharacter *pCharacter )
	{
		if ( !IsAI( pCharacter->m_hObject ) )
		{
			return false;
		}
		CAIGoalMgr *pGoalMgr = static_cast<CAI*>( pCharacter )->GetGoalMgr();
		return pGoalMgr && pGoalMgr->FindGoalByType( kGoal_FConMonster );
	}

	// Retail item types: 0 is a subroutine (its NameId), 3 a permission set (its number).
	void WriteItem( ILTMessage_Write *pMsg, const TronItem *pItem )
	{
		uint16 nType = 0xffff;
		uint16 nId = 0;
		if ( pItem && !stricmp( pItem->sType.c_str(), "Subroutine" ) )
		{
			nType = 0;
			nId = GetSubroutineNameId( pItem->sName.c_str() );
		}
		else if ( pItem && !stricmp( pItem->sType.c_str(), "Permission Set" ) )
		{
			nType = 3;
			nId = (uint16)pItem->nPSet;
		}
		pMsg->Writeuint16( nType );
		pMsg->Writeuint16( nId );
	}
}

bool HandleProfileQuery( CCharacter *pCharacter, HOBJECT hSender, ILTMessage_Read *pMsg )
{
	const uint32 nStart = pMsg->Tell();
	const uint8 nProps = pMsg->Readuint8();
	bool bProfile = false;
	for ( uint8 i = 0; i < nProps; ++i )
	{
		if ( pMsg->Readuint8() == TARGET_PROP_PROFILE )
		{
			bProfile = true;
		}
	}
	if ( !bProfile )
	{
		pMsg->SeekTo( nStart );
		return false;
	}

	CPlayerObj *pPlayer = IsPlayer( hSender ) ? (CPlayerObj*)g_pLTServer->HandleToObject( hSender ) : LTNULL;
	if ( !pPlayer )
	{
		return true;
	}

	CDestructible *pDamage = pCharacter->GetDestructible();
	CAutoMessage cProfile;
	cProfile.Writeuint8( TARGET_PROP_PROFILE );
	cProfile.Writeuint16( CharacterNameId( pCharacter ) );
	cProfile.Writeuint16( IsHealthHidden( pCharacter ) ? (uint16)0xffff : PointsToWord( pDamage->GetHitPoints() ) );
	cProfile.Writeuint16( PointsToWord( pDamage->GetMaxHitPoints() ) );
	cProfile.Writeuint16( PointsToWord( pDamage->GetArmorPoints() ) );
	cProfile.Writeuint16( PointsToWord( pDamage->GetMaxArmorPoints() ) );
	cProfile.Writeuint16( pCharacter->GetProfileTriviaId() );

	const TronItemArray &aItems = pCharacter->GetTronItems();
	for ( int i = 0; i < kMaxCharacterTronItems; ++i )
	{
		WriteItem( cProfile, ( i < (int)aItems.size() && !aItems[i].IsEmpty() ) ? &aItems[i] : LTNULL );
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_QUERY_TARGET_PROPERTIES );
	cMsg.WriteObject( pCharacter->m_hObject );
	cMsg.Writeuint8( 1 );
	cMsg.WriteMessage( cProfile.Read() );
	g_pLTServer->SendToClient( cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED );
	return true;
}
