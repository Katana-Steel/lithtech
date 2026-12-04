#include "StdAfx.h"
#include "ProjectileBall.h"
#include "FXButeMgr.h"
#include "WeaponFireInfo.h"
#include "Weapon.h"
#include "SubroutineButes.h"
#include "VersionMgr.h"
#include "MsgIDs.h"
#include "SFXMsgIds.h"
#include "SurfaceFunctions.h"


BEGIN_CLASS(CProjectileBall)
END_CLASS_DEFAULT_FLAGS(CProjectileBall, CGrenade, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CCorrupticDims)
END_CLASS_DEFAULT_FLAGS(CCorrupticDims, CProjectile, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CProjectileBallLauncher)
END_CLASS_DEFAULT_FLAGS(CProjectileBallLauncher, CCorrupticDims, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CProjectileDrunkenDims)
END_CLASS_DEFAULT_FLAGS(CProjectileDrunkenDims, CCorrupticDims, NULL, NULL, CF_HIDDEN)

static PROJECTILECLASSDATA* GetProjectileClassData( AMMO const* pAmmo )
{
	if( !pAmmo || !pAmmo->pProjectileFX )
		return LTNULL;
	return pAmmo->pProjectileFX->pClassData;
}

static bool BallDebug()
{
	static const bool s_bDebug = ( LTNULL != getenv( "LT_DEBUG_GRENADE" ));
	return s_bDebug;
}

CProjectileBall::CProjectileBall()
:	m_bProximityBomb( false ),
	m_bArmed( false )
{
}

BALLCLASSDATA const* CProjectileBall::GetClassData() const
{
	return dynamic_cast< BALLCLASSDATA const* >( GetProjectileClassData( m_pAmmoData ));
}

LTBOOL CProjectileBall::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	if( !CGrenade::Setup( pWeapon, info ))
		return LTFALSE;

	if( !GetClassData() )
	{
		g_pLTServer->CPrint( "CProjectileBall: projectile %s has no BALLCLASSDATA, it never becomes a proximity bomb", m_pAmmoData->pProjectileFX->szName );
	}
	return LTTRUE;
}

// Retail 0x10033f00 and 0x10034010: a proximity bomb has its own update. It has no lifetime.
uint32 CProjectileBall::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	if( MID_UPDATE == messageID && m_bProximityBomb )
	{
		UpdateProximityBomb();
		SetNextUpdate( UPDATE_NEXT_FRAME );
		return 1;
	}
	return CGrenade::EngineMessageFn( messageID, pData, fData );
}

// Retail 0x10033f60.
bool CProjectileBall::HandleCollision( CollisionRecord const& rec )
{
	BALLCLASSDATA const* pData = GetClassData();
	CollisionInfo cInfo = rec.cInfo;
	const SurfaceType eType = GetSurfaceType( cInfo );
	if( pData && ST_SKY != eType && ST_INVISIBLE != eType && !m_bProximityBomb &&
		g_pLTServer->GetTime() - m_fStartTime < pData->fProximityThreshold &&
		!IsCharacter( rec.hObject ) && !IsCharacterHitBox( rec.hObject ) &&
		(LTFLOAT)fabs( rec.iInfo.m_Plane.m_Normal.y ) < 0.1f )
	{
		BecomeProximityBomb( rec );
		return true;
	}
	return CGrenade::HandleCollision( rec );
}

// Retail 0x10034a60: the ball stops on the wall, faces along its normal and arms after a delay.
void CProjectileBall::BecomeProximityBomb( CollisionRecord const& rec )
{
	BALLCLASSDATA const* pData = GetClassData();

	LTVector vZero( 0.0f, 0.0f, 0.0f );
	g_pPhysicsLT->SetVelocity( m_hObject, &vZero );
	g_pCommonLT->SetObjectFlags( m_hObject, OFT_Flags, FLAG_GOTHRUWORLD,
		FLAG_GOTHRUWORLD | FLAG_GRAVITY | FLAG_TOUCH_NOTIFY | FLAG_SOLID );

	m_ArmTimer.Start( pData->fProximitySecondsToArm );
	m_bProximityBomb = true;
	m_bArmed = false;
	RotateToRest();

	const LTVector vNormal = rec.iInfo.m_Plane.m_Normal;
	LTVector vRef( 0.0f, 1.0f, 0.0f );
	const LTFLOAT fUp = vNormal.Dot( vRef );
	if( fUp > 0.9f || fUp < -0.9f )
	{
		vRef.Init( vNormal.y, vNormal.z, vNormal.x );
	}
	LTVector vRight = vRef.Cross( vNormal );
	vRight.Normalize();
	LTRotation rRot( vNormal, vNormal.Cross( vRight ));
	g_pLTServer->SetObjectRotation( m_hObject, &rRot );

	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_SFX_MESSAGE );
	cMsg.Writeuint8( SFX_PROJECTILE_ID );
	cMsg.WriteObject( m_hObject );
	cMsg.Writeuint8( PFX_RESTART_CLIENTFX );
	cMsg.WriteString( pData->szProximityBombEffectName );
	g_pLTServer->SendToClient( cMsg.Read(), LTNULL, MESSAGE_GUARANTEED );

	if( BallDebug() )
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		char szName[ 64 ] = "";
		if( rec.hObject )
		{
			g_pLTServer->GetObjectName( rec.hObject, szName, sizeof( szName ));
		}
		g_pLTServer->CPrint( "LTGRENADE stick obj=%s pos=(%.0f %.0f %.0f) n=(%.2f %.2f %.2f) flight=%.3f arm=%.1f fx=%s t=%.3f",
			szName, vPos.x, vPos.y, vPos.z, vNormal.x, vNormal.y, vNormal.z, g_pLTServer->GetTime() - m_fStartTime,
			pData->fProximitySecondsToArm, pData->szProximityBombEffectName, g_pLTServer->GetTime() );
	}
}

// Retail filter 0x1003ee70: the solid world and the solid world models block the view of the bomb.
static bool BallViewFilterFn( HOBJECT hObj, void* )
{
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( hObj, OFT_Flags, dwFlags );
	if( !( dwFlags & FLAG_SOLID ))
	{
		return false;
	}
	if( LT_YES == g_pPhysicsLT->IsWorldObject( hObj ))
	{
		return true;
	}
	uint32 dwType = OT_NORMAL;
	g_pCommonLT->GetObjectType( hObj, &dwType );
	return OT_WORLDMODEL == dwType;
}

// Retail 0x10034030: two segments, one each way, because a polygon blocks only from its front.
bool CProjectileBall::CanSee( HOBJECT hCharacter, LTVector const& vPos ) const
{
	LTVector vTarget;
	g_pLTServer->GetObjectPos( hCharacter, &vTarget );
	LTVector vDir = vTarget - vPos;
	const LTFLOAT fDist = vDir.Mag();
	if( fDist > 0.0f )
	{
		vDir /= fDist;
	}
	const LTVector vFrom = vPos + vDir;

	IntersectQuery iQuery;
	IntersectInfo iInfo;
	iQuery.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	iQuery.m_FilterFn = BallViewFilterFn;
	iQuery.m_pUserData = LTNULL;

	iQuery.m_From = vFrom;
	iQuery.m_To = vTarget;
	const bool bHitOut = !!g_pLTServer->IntersectSegment( &iQuery, &iInfo );

	iQuery.m_From = vTarget;
	iQuery.m_To = vFrom;
	const bool bHitBack = !!g_pLTServer->IntersectSegment( &iQuery, &iInfo );

	return !bHitOut && !bHitBack;
}

// Retail 0x10034030: after the arm delay, any character in the radius that the bomb sees
// detonates it, the thrower too.
void CProjectileBall::UpdateProximityBomb()
{
	if( m_bDetonated || m_bObjectRemoved )
	{
		return;
	}
	if( !m_bArmed )
	{
		if( m_ArmTimer.Stopped() )
		{
			m_bArmed = true;
			if( BallDebug() )
			{
				g_pLTServer->CPrint( "LTGRENADE armed t=%.3f", g_pLTServer->GetTime() );
			}
		}
		return;
	}

	BALLCLASSDATA const* pData = GetClassData();
	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	ObjectList* pList = g_pLTServer->FindObjectsTouchingSphere( &vPos, pData->fProximityDistance );
	if( !pList )
	{
		return;
	}
	HOBJECT hTrigger = LTNULL;
	for( ObjectLink* pLink = pList->m_pFirstLink; pLink; pLink = pLink->m_pNext )
	{
		if( IsCharacter( pLink->m_hObject ) && CanSee( pLink->m_hObject, vPos ))
		{
			hTrigger = pLink->m_hObject;
			break;
		}
	}
	g_pLTServer->RelinquishList( pList );

	if( hTrigger )
	{
		if( BallDebug() )
		{
			char szName[ 64 ] = "";
			g_pLTServer->GetObjectName( hTrigger, szName, sizeof( szName ));
			g_pLTServer->CPrint( "LTGRENADE proximity detonate by=%s t=%.3f", szName, g_pLTServer->GetTime() );
		}
		Detonate( LTNULL );
	}
}

void CProjectileBall::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CGrenade::Save( pMsg, dwSaveFlags );
	if( !pMsg )
	{
		return;
	}
	SAVE_bool( m_bProximityBomb );
	SAVE_bool( m_bArmed );
	m_ArmTimer.Save( pMsg );
}

void CProjectileBall::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CGrenade::Load( pMsg, dwLoadFlags );
	if( !pMsg || g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronBallProximity )
	{
		return;
	}
	LOAD_bool( m_bProximityBomb );
	LOAD_bool( m_bArmed );
	m_ArmTimer.Load( pMsg );
}

CCorrupticDims::CCorrupticDims()
:	m_vLinePos( 0.0f, 0.0f, 0.0f ),
	m_vLineDir( 0.0f, 0.0f, 1.0f ),
	m_vOffset( 0.0f, 0.0f, 0.0f ),
	m_fLastUpdateTime( 0.0f ),
	m_fRandomnessMultiplier( 1.0f )
{
}

CORRUPTICDIMSCLASSDATA const* CCorrupticDims::GetClassData() const
{
	return dynamic_cast< CORRUPTICDIMSCLASSDATA const* >( GetProjectileClassData( m_pAmmoData ));
}

LTBOOL CCorrupticDims::Setup( CWeapon const* pWeapon, WeaponFireInfo const& info )
{
	if( !CProjectile::Setup( pWeapon, info ))
		return LTFALSE;

	if( !GetClassData() )
	{
		g_pLTServer->CPrint( "CCorrupticDims: projectile %s has no CorrupticDimsClassData, it flies straight",
			m_pAmmoData->pProjectileFX->szName );
	}

	g_pLTServer->GetObjectPos( m_hObject, &m_vLinePos );
	m_vLineDir = m_vDir;
	m_vOffset.Init();
	m_fLastUpdateTime = g_pLTServer->GetTime();
	m_hTarget = info.hTestObj;

	char const* pszSubroutine = pWeapon ? pWeapon->GetWeaponData()->szSubroutineNeeded : LTNULL;
	if( kSubroutineVersionNone != info.nSubroutineVersion && pszSubroutine && pszSubroutine[0] )
	{
		GetSubroutineVersionFloat( pszSubroutine, "RandomnessMultiplier", info.nSubroutineVersion, info.bSubroutineCorrupt, m_fRandomnessMultiplier );
		GetSubroutineVersionFloat( pszSubroutine, "ExplosionDamageMultiplier", info.nSubroutineVersion, info.bSubroutineCorrupt, m_fExplosionDamageMultiplier );
	}
	return LTTRUE;
}

uint32 CCorrupticDims::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	if( messageID == MID_UPDATE && m_bSetup && !m_bObjectRemoved )
	{
		UpdateFlight();
	}
	return CProjectile::EngineMessageFn( messageID, pData, fData );
}

void CCorrupticDims::UpdateFlight()
{
	CORRUPTICDIMSCLASSDATA const* pData = GetClassData();
	if( !pData )
		return;

	const LTFLOAT fTime = g_pLTServer->GetTime();
	const LTFLOAT fDelta = fTime - m_fLastUpdateTime;
	if( fDelta <= 0.0f )
		return;
	m_fLastUpdateTime = fTime;

	if( pData->bHoming && m_hTarget )
	{
		LTVector vTargetPos;
		g_pLTServer->GetObjectPos( m_hTarget, &vTargetPos );
		LTVector vWant = vTargetPos - m_vLinePos;
		if( vWant.MagSqr() > MATH_EPSILON )
		{
			vWant.Normalize();
			const LTFLOAT fCos = LTCLAMP( m_vLineDir.Dot( vWant ), -1.0f, 1.0f );
			const LTFLOAT fAngle = (LTFLOAT)acos( fCos );
			const LTFLOAT fMaxTurn = pData->fTurnRate * fDelta;
			if( fAngle <= fMaxTurn )
			{
				m_vLineDir = vWant;
			}
			else
			{
				LTVector vSide = vWant - m_vLineDir * fCos;
				if( vSide.MagSqr() > MATH_EPSILON )
				{
					vSide.Normalize();
					m_vLineDir = m_vLineDir * (LTFLOAT)cos( fMaxTurn ) + vSide * (LTFLOAT)sin( fMaxTurn );
					m_vLineDir.Normalize();
				}
			}
		}
	}

	m_vLinePos += m_vLineDir * ( m_fVelocity * fDelta );

	LTFLOAT fRamp = 1.0f;
	if( pData->fRandomnessRampUpTime > 0.0f )
	{
		fRamp = LTMIN( 1.0f, ( fTime - m_fStartTime ) / pData->fRandomnessRampUpTime );
	}

	if( GetRandom( 0.0f, 1.0f ) < pData->fRandomness * m_fRandomnessMultiplier * fRamp )
	{
		LTVector vRight = LTVector( 0.0f, 1.0f, 0.0f ).Cross( m_vLineDir );
		if( vRight.MagSqr() < MATH_EPSILON )
		{
			vRight.Init( 1.0f, 0.0f, 0.0f );
		}
		vRight.Normalize();
		LTVector vUp = m_vLineDir.Cross( vRight );
		const LTFLOAT fHorizontal = pData->fHorizontalFactor * m_fRandomnessMultiplier;
		const LTFLOAT fVertical = pData->fVerticalFactor * m_fRandomnessMultiplier;
		m_vOffset = vRight * ( GetRandom( -fHorizontal, fHorizontal ) * fRamp ) +
					vUp * ( GetRandom( -fVertical, fVertical ) * fRamp );
	}

	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	LTVector vVel = ( m_vLinePos + m_vOffset - vPos ) / fDelta;
	g_pPhysicsLT->SetVelocity( m_hObject, &vVel );

	m_vDir = m_vLineDir;
	LTRotation rRot( m_vLineDir, LTVector( 0.0f, 1.0f, 0.0f ));
	g_pLTServer->SetObjectRotation( m_hObject, &rRot );
}

void CCorrupticDims::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CProjectile::Save( pMsg, dwSaveFlags );

	SAVE_VECTOR( m_vLinePos );
	SAVE_VECTOR( m_vLineDir );
	SAVE_VECTOR( m_vOffset );
	SAVE_TIME( m_fLastUpdateTime );
	SAVE_HOBJECT( m_hTarget );
}

void CCorrupticDims::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CProjectile::Load( pMsg, dwLoadFlags );

	LOAD_VECTOR( m_vLinePos );
	LOAD_VECTOR( m_vLineDir );
	LOAD_VECTOR( m_vOffset );
	LOAD_TIME( m_fLastUpdateTime );
	LOAD_HOBJECT( m_hTarget );
}
