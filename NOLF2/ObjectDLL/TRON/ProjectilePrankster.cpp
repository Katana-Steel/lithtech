// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectilePrankster.cpp
//
// PURPOSE : The projectile of the Prankster Bit
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ProjectilePrankster.h"
#include "Character.h"
#include "AI.h"
#include "AIGoalMgr.h"
#include "Weapon.h"
#include "WeaponFireInfo.h"
#include "FXButeMgr.h"
#include "SubroutineButes.h"
#include "ServerUtilities.h"
#include "DamageTypes.h"
#include "PlayerObj.h"
#include "MsgIDs.h"
#include "SFXMsgIds.h"

BEGIN_CLASS(CProjectilePrankster)
END_CLASS_DEFAULT_FLAGS(CProjectilePrankster, CProjectile, NULL, NULL, CF_HIDDEN)

namespace
{
	// Retail damage of the implosion (constant 0x10294974): it kills the victim.
	const LTFLOAT kfImplodeDamage = 10000.0f;

	bool IsWorldBlocker( HOBJECT hObj, void* )
	{
		if ( IsMainWorld( hObj ) )
		{
			return true;
		}
		if ( GetObjectType( hObj ) != OT_WORLDMODEL )
		{
			return false;
		}
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags( hObj, OFT_Flags, dwFlags );
		return ( dwFlags & FLAG_SOLID ) != 0;
	}
}

// The pitch of a player is the angle of its view (PlayerObj.cpp, CLIENTUPDATE_PLAYERROT),
// but GetRotationWithPitch reads the pitch as a percentage, as the AI pitch is.
static LTRotation GetViewRotation( CCharacter* pCharacter )
{
	if ( !IsPlayer( pCharacter->m_hObject ) )
	{
		return pCharacter->GetRotationWithPitch();
	}
	LTRotation rRot;
	g_pLTServer->GetObjectRotation( pCharacter->m_hObject, &rRot );
	rRot.Rotate( rRot.Right(), pCharacter->GetPitchPercent() );
	return rRot;
}

CProjectilePrankster::CProjectilePrankster()
:	m_eState( kState_Flying ),
	m_fAcquireStartTime( 0.0f ),
	m_fVictimSpeed( 0.0f ),
	m_fDeathRadius( 0.0f ),
	m_fMaxDistance( 0.0f ),
	m_fStasisTime( 0.0f ),
	m_fStasisTimeRange( 0.0f ),
	m_fTimeToAcquire( 0.0f )
{
}

// Retail 0x1003f5c0. With a Prankster_bit subroutine, the version and the corruption
// choose the class data and the lifetime. Without it, the projectile FX values stay.
LTBOOL CProjectilePrankster::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	if ( !CProjectile::Setup( pWeapon, info ) )
	{
		return LTFALSE;
	}

	SendOwnerMessages( MPROJ_START_SENDING_MESSAGES );

	PROJECTILEFX const* pFX = m_pAmmoData ? m_pAmmoData->pProjectileFX : LTNULL;
	PRANKSTERCLASSDATA const* pData = pFX ? dynamic_cast< PRANKSTERCLASSDATA const* >( pFX->pClassData ) : LTNULL;

	char const* pszSubroutine = pWeapon ? pWeapon->GetWeaponData()->szSubroutineNeeded : LTNULL;
	if ( kSubroutineVersionNone != info.nSubroutineVersion && pszSubroutine && pszSubroutine[0] )
	{
		const std::string strClassData = GetSubroutineVersionString( pszSubroutine, "ClassDataName", info.nSubroutineVersion, info.bSubroutineCorrupt );
		PRANKSTERCLASSDATA const* pVersionData = strClassData.empty() ? LTNULL :
			dynamic_cast< PRANKSTERCLASSDATA const* >( g_pFXButeMgr->GetProjectileClassData( strClassData.c_str() ) );
		if ( pVersionData )
		{
			pData = pVersionData;
		}
		else if ( !strClassData.empty() )
		{
			g_pLTServer->CPrint( "CProjectilePrankster: no PRANKSTERCLASSDATA %s, the bit uses its projectile class data", strClassData.c_str() );
		}

		LTFLOAT fLifeTime = 0.0f;
		if ( GetSubroutineVersionFloat( pszSubroutine, "Lifetime", info.nSubroutineVersion, info.bSubroutineCorrupt, fLifeTime ) )
		{
			m_fLifeTime = fLifeTime;
		}
	}

	if ( !pData )
	{
		g_pLTServer->CPrint( "CProjectilePrankster: no PRANKSTERCLASSDATA, the bit catches no target" );
		return LTTRUE;
	}

	m_fVictimSpeed = pData->fBaseVelocity + GetRandom( -pData->fVelocityRange, pData->fVelocityRange );
	m_fDeathRadius = pData->fDeathRadius;
	m_fMaxDistance = pData->fMaxDistance;
	m_fStasisTime = pData->fTimeVictimStasis;
	m_fStasisTimeRange = pData->fTimeVictimStasisRange;
	m_fTimeToAcquire = pData->fTimeToAcquireTargets;
	m_strEliminateFX = pData->szEliminateTargetsFX;
	return LTTRUE;
}

// Retail Setup step 6 and RemoveObject 0x10040810. The weapon of the owner
// forwards the detonate message of the client to the bits on its list.
void CProjectilePrankster::SendOwnerMessages( uint8 nSubType ) const
{
	if ( !m_hFiredFrom )
	{
		return;
	}

	CAutoMessage cMsg;
	cMsg.Writeuint32( MID_PROJECTILE );
	cMsg.Writeuint8( nSubType );
	cMsg.Writeuint8( 1 );
	cMsg.WriteObject( m_hObject );
	g_pLTServer->SendToObject( cMsg.Read(), m_hObject, m_hFiredFrom, MESSAGE_GUARANTEED );
}

// The client of the owner shows its weapon again and can fire a new bit.
void CProjectilePrankster::RemoveFromWorld()
{
	if ( m_bObjectRemoved )
	{
		return;
	}

	SendOwnerMessages( MPROJ_STOP_SENDING_MESSAGES );

	CPlayerObj* pPlayer = IsPlayer( m_hFiredFrom ) ? dynamic_cast< CPlayerObj* >( g_pLTServer->HandleToObject( m_hFiredFrom ) ) : LTNULL;
	if ( pPlayer && pPlayer->GetClient() )
	{
		CAutoMessage cMsg;
		cMsg.Writeuint8( MID_PROJECTILE );
		cMsg.Writeuint8( MPROJ_PRANKSTER_REMOVED );
		g_pLTServer->SendToClient( cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED );
	}

	CProjectile::RemoveObject();
}

// Retail 0x1003fea0.
uint32 CProjectilePrankster::ObjectMessageFn( HOBJECT hSender, ILTMessage_Read *pMsg )
{
	pMsg->SeekTo( 0 );
	pMsg->Readuint32();
	uint8 nSubType = pMsg->Readuint8();
	if ( nSubType == MPROJ_PRANKSTER_DETONATE && m_eState == kState_Flying && m_bSetup )
	{
		Detonate( LTNULL );
	}
	pMsg->SeekTo( 0 );
	return CProjectile::ObjectMessageFn( hSender, pMsg );
}

uint32 CProjectilePrankster::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	uint32 dwRet = CProjectile::EngineMessageFn( messageID, pData, fData );

	if ( messageID == MID_UPDATE && m_bSetup && !m_bObjectRemoved )
	{
		if ( m_eState == kState_Flying )
		{
			UpdateFlight();
		}
		else if ( m_eState == kState_Eliminating )
		{
			UpdateElimination();
		}
	}
	return dwRet;
}

// Retail 0x10040600: the bit flies where the owner looks.
void CProjectilePrankster::UpdateFlight()
{
	CCharacter* pOwner = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( m_hFiredFrom ) );
	if ( !pOwner )
	{
		return;
	}
	LTVector vVel = GetViewRotation( pOwner ).Forward() * m_fVelocity;
	g_pPhysicsLT->SetVelocity( m_hObject, &vVel );
}

// The base Detonate removes the object after the impact. Retail Detonate
// (0x1003f700) starts the elimination there, so that removal is caught here.
void CProjectilePrankster::RemoveObject()
{
	if ( m_eState == kState_Flying && m_bDetonated && !m_bObjectRemoved )
	{
		StartElimination();
		return;
	}
	RemoveFromWorld();
}

// Retail 0x1003ff40: the payload of the base projectile, with the Prankster effect id.
void CProjectilePrankster::AddSpecialFX()
{
	if ( !m_pWeaponData || !m_pAmmoData )
	{
		return;
	}

	uint8 nShooterId = 0xFF;
	CPlayerObj* pPlayer = IsPlayer( m_hFiredFrom ) ? dynamic_cast< CPlayerObj* >( g_pLTServer->HandleToObject( m_hFiredFrom ) ) : LTNULL;
	if ( pPlayer )
	{
		nShooterId = (uint8)g_pLTServer->GetClientID( pPlayer->GetClient() );
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8( SFX_PRANKSTERPROJECTILE_ID );
	cMsg.Writeuint8( m_pWeaponData->nId );
	cMsg.Writeuint8( m_pAmmoData->nId );
	cMsg.Writeuint8( nShooterId );
	g_pLTServer->SetObjectSFXMessage( m_hObject, cMsg.Read() );
}

// Retail SetState(2) 0x1004109c. The empty effect name stops the trail of the bit on the clients.
void CProjectilePrankster::StartElimination()
{
	m_eState = kState_Eliminating;
	m_fAcquireStartTime = g_pLTServer->GetTime();

	CAutoMessage cSFXMsg;
	cSFXMsg.Writeuint8( MID_SFX_MESSAGE );
	cSFXMsg.Writeuint8( SFX_PRANKSTERPROJECTILE_ID );
	cSFXMsg.WriteObject( m_hObject );
	cSFXMsg.Writeuint8( PFX_RESTART_CLIENTFX );
	cSFXMsg.WriteString( "" );
	g_pLTServer->SendToClient( cSFXMsg.Read(), LTNULL, MESSAGE_GUARANTEED );

	g_pCommonLT->SetObjectFlags( m_hObject, OFT_Flags, 0, FLAG_VISIBLE );

	if ( !m_strEliminateFX.empty() )
	{
		LTVector vPos;
		LTRotation rRot;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		g_pLTServer->GetObjectRotation( m_hObject, &rRot );
		PlayClientFX( const_cast< char* >( m_strEliminateFX.c_str() ), LTNULL, &vPos, &rRot, 0 );
	}
}

// Retail 0x100406e0.
void CProjectilePrankster::UpdateElimination()
{
	if ( g_pLTServer->GetTime() - m_fAcquireStartTime < m_fTimeToAcquire )
	{
		FindVictims();
		UpdateVictims();
		return;
	}

	if ( IsAnyVictimSpecialDamaged() )
	{
		UpdateVictims();
		return;
	}

	m_eState = kState_Done;
	UpdateVictims();
	RemoveFromWorld();
}

bool CProjectilePrankster::IsAnyVictimSpecialDamaged() const
{
	for ( std::vector<Victim>::const_iterator it = m_aVictims.begin(); it != m_aVictims.end(); ++it )
	{
		CAI* pAI = it->hObject ? dynamic_cast< CAI* >( g_pLTServer->HandleToObject( it->hObject ) ) : LTNULL;
		if ( pAI && pAI->GetGoalMgr() && pAI->GetGoalMgr()->FindGoalByType( kGoal_SpecialDamage ) )
		{
			return true;
		}
	}
	return false;
}

// Retail 0x10040950. MaxTargets is read by retail but not used.
void CProjectilePrankster::FindVictims()
{
	LTVector vBitPos;
	g_pLTServer->GetObjectPos( m_hObject, &vBitPos );

	ObjectList* pList = g_pLTServer->FindObjectsTouchingSphere( &vBitPos, m_fMaxDistance );
	if ( !pList )
	{
		return;
	}

	HCLASS hSpeaker = g_pLTServer->GetClass( "Speaker" );
	for ( ObjectLink* pLink = pList->m_pFirstLink; pLink; pLink = pLink->m_pNext )
	{
		HOBJECT hObj = pLink->m_hObject;
		if ( !IsCharacter( hObj ) || IsPlayer( hObj ) || HasVictim( hObj ) )
		{
			continue;
		}
		if ( hSpeaker && g_pLTServer->IsKindOf( g_pLTServer->GetObjectClass( hObj ), hSpeaker ) )
		{
			continue;
		}
		if ( !CanSee( hObj, vBitPos ) )
		{
			continue;
		}

		Victim victim;
		victim.hObject = hObj;
		victim.fStartTime = g_pLTServer->GetTime();
		victim.fStasisTime = m_fStasisTime + GetRandom( -m_fStasisTimeRange, m_fStasisTimeRange );
		m_aVictims.push_back( victim );
	}
	g_pLTServer->RelinquishList( pList );
}

bool CProjectilePrankster::HasVictim( HOBJECT hObject ) const
{
	for ( std::vector<Victim>::const_iterator it = m_aVictims.begin(); it != m_aVictims.end(); ++it )
	{
		if ( it->hObject == hObject )
		{
			return true;
		}
	}
	return false;
}

// Retail 0x10041210: the main world and solid world models block the view, in both directions.
bool CProjectilePrankster::CanSee( HOBJECT hObject, LTVector const& vBitPos ) const
{
	LTVector vPos;
	g_pLTServer->GetObjectPos( hObject, &vPos );

	IntersectQuery iQuery;
	IntersectInfo iInfo;
	iQuery.m_Flags = INTERSECT_HPOLY | INTERSECT_OBJECTS | IGNORE_NONSOLID;
	iQuery.m_FilterFn = IsWorldBlocker;

	iQuery.m_From = vBitPos;
	iQuery.m_To = vPos;
	if ( g_pLTServer->IntersectSegment( &iQuery, &iInfo ) )
	{
		return false;
	}
	iQuery.m_From = vPos;
	iQuery.m_To = vBitPos;
	return !g_pLTServer->IntersectSegment( &iQuery, &iInfo );
}

// Retail 0x10040c50. A victim in stasis takes the Prankster damage type with no damage,
// so its SpecialDamage goal holds it. After the stasis, the implosion kills it.
void CProjectilePrankster::UpdateVictims()
{
	const LTFLOAT fNow = g_pLTServer->GetTime();
	LTVector vBitPos;
	g_pLTServer->GetObjectPos( m_hObject, &vBitPos );
	HOBJECT hOwner = m_hFiredFrom;

	for ( std::vector<Victim>::iterator it = m_aVictims.begin(); it != m_aVictims.end(); ++it )
	{
		if ( !it->hObject )
		{
			continue;
		}

		DamageStruct damage;
		damage.hDamager = hOwner;
		if ( fNow - it->fStartTime < it->fStasisTime )
		{
			damage.eType = DT_PRANKSTERBIT;
			damage.fDamage = 0.0f;
			damage.DoDamage( g_pLTServer->HandleToObject( hOwner ), it->hObject );
			continue;
		}

		LTVector vVictimPos;
		g_pLTServer->GetObjectPos( it->hObject, &vVictimPos );
		LTVector vDir = vBitPos - vVictimPos;
		if ( vDir.MagSqr() > 0.0f )
		{
			vDir.Normalize();
		}

		CCharacter* pVictim = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( it->hObject ) );
		if ( pVictim )
		{
			pVictim->SetPranksterImplode( vBitPos, m_fVictimSpeed, m_fDeathRadius );
		}

		damage.eType = DT_PRANKSTERBITIMPLODE;
		damage.fDamage = kfImplodeDamage;
		damage.vDir = vDir;
		damage.DoDamage( this, it->hObject );
	}
}

void CProjectilePrankster::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CProjectile::Save( pMsg, dwSaveFlags );

	SAVE_DWORD( m_eState );
	SAVE_TIME( m_fAcquireStartTime );
	SAVE_FLOAT( m_fVictimSpeed );
	SAVE_FLOAT( m_fDeathRadius );
	SAVE_FLOAT( m_fMaxDistance );
	SAVE_FLOAT( m_fStasisTime );
	SAVE_FLOAT( m_fStasisTimeRange );
	SAVE_FLOAT( m_fTimeToAcquire );
	SAVE_CHARSTRING( m_strEliminateFX.c_str() );
	SAVE_DWORD( m_aVictims.size() );
	for ( std::vector<Victim>::iterator it = m_aVictims.begin(); it != m_aVictims.end(); ++it )
	{
		SAVE_HOBJECT( it->hObject );
		SAVE_TIME( it->fStartTime );
		SAVE_FLOAT( it->fStasisTime );
	}
}

void CProjectilePrankster::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CProjectile::Load( pMsg, dwLoadFlags );

	uint32 dwState;
	LOAD_DWORD( dwState );
	m_eState = (EState)dwState;
	LOAD_TIME( m_fAcquireStartTime );
	LOAD_FLOAT( m_fVictimSpeed );
	LOAD_FLOAT( m_fDeathRadius );
	LOAD_FLOAT( m_fMaxDistance );
	LOAD_FLOAT( m_fStasisTime );
	LOAD_FLOAT( m_fStasisTimeRange );
	LOAD_FLOAT( m_fTimeToAcquire );
	char szFX[128];
	LOAD_CHARSTRING( szFX, sizeof( szFX ) );
	m_strEliminateFX = szFX;
	uint32 nVictims;
	LOAD_DWORD( nVictims );
	m_aVictims.resize( nVictims );
	for ( uint32 i = 0; i < nVictims; ++i )
	{
		LOAD_HOBJECT( m_aVictims[i].hObject );
		LOAD_TIME( m_aVictims[i].fStartTime );
		LOAD_FLOAT( m_aVictims[i].fStasisTime );
	}
}

// Retail 0x1003fc50: no touch is added after the detonation or during an invisible impact.
void CProjectilePrankster::AddCollision( HOBJECT hObj )
{
	if ( m_bProcessInvImpact || m_bDetonated )
	{
		return;
	}
	CProjectile::AddCollision( hObj );
}
