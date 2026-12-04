// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectileClusterDisc.cpp
//
// PURPOSE : Projectile disc class - implementation
//
// CREATED : 4/15/2002
//
// (c) 1997-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#include "StdAfx.h"
#include "FXButeMgr.h"
#include "ProjectileDisc.h"
#include "ProjectileClusterDisc.h"
#include "WeaponFireInfo.h"
#include "Weapons.h"
#include "Weapon.h"
#include "Explosion.h"
#include "SubroutineButes.h"
#include "VersionMgr.h"

//
// LithTech Macros
//
BEGIN_CLASS(CClusterDisc)
END_CLASS_DEFAULT_FLAGS(CClusterDisc, CDisc, NULL, NULL, CF_HIDDEN)


CClusterDisc::CClusterDisc()
	: CDisc()
{
}

CClusterDisc::~CClusterDisc()
{
}

// Retail 0x10035c40 and 0x10035ce0 save the burst times relative to the server time.
void CClusterDisc::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CDisc::Save( pMsg, dwSaveFlags );
	if ( !pMsg )
	{
		return;
	}

	SAVE_BYTE( m_nBurstExplosionAmmoId );
	SAVE_TIME( m_fBurstStartTime );
	SAVE_FLOAT( m_fExplosionSuppressTime );
}

void CClusterDisc::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CDisc::Load( pMsg, dwLoadFlags );
	if ( !pMsg || g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronDiscFlight )
	{
		return;
	}

	if ( g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronClusterBurst )
	{
		// Older saves have the shard angles and the shard count, and no burst times.
		uint32 nAngles;
		LOAD_DWORD( nAngles );
		for ( uint32 i = 0; i < nAngles; ++i )
		{
			float fUnused;
			LOAD_FLOAT( fUnused );
			LOAD_FLOAT( fUnused );
		}
		int nUnused;
		LOAD_INT( nUnused );
		LOAD_BYTE( m_nBurstExplosionAmmoId );
		m_fBurstStartTime = g_pLTServer->GetTime();
		CLUSTERDISCCLASSDATA const *pClusterData = m_pAmmoData && m_pAmmoData->pProjectileFX ?
			dynamic_cast< CLUSTERDISCCLASSDATA const* >( m_pAmmoData->pProjectileFX->pClassData ) : LTNULL;
		m_fExplosionSuppressTime = pClusterData ? pClusterData->fInitialExplosionSuppressTime : 0.0f;
		g_pLTServer->CPrint( "CClusterDisc: old save, the burst time starts at the load" );
		return;
	}

	LOAD_BYTE( m_nBurstExplosionAmmoId );
	LOAD_TIME( m_fBurstStartTime );
	LOAD_FLOAT( m_fExplosionSuppressTime );
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CClusterDisc::Setup()
//
//	PURPOSE:	Retail 0x10035540: the burst cannot start before the
//				InitialExplosionSuppressTime of the class data.
//
// ----------------------------------------------------------------------- //

LTBOOL CClusterDisc::Setup( CWeapon const *pWeapon, WeaponFireInfo const &info )
{
	LTBOOL bResult = CDisc::Setup( pWeapon, info );

	CLUSTERDISCCLASSDATA const *pClusterData = m_pAmmoData && m_pAmmoData->pProjectileFX ?
		dynamic_cast< CLUSTERDISCCLASSDATA const* >( m_pAmmoData->pProjectileFX->pClassData ) : LTNULL;
	m_fExplosionSuppressTime = pClusterData ? pClusterData->fInitialExplosionSuppressTime : 0.0f;
	m_fBurstStartTime = g_pLTServer->GetTime();

	// Retail 0x100d029f: the burst makes an explosion with the ammo of the Cluster subroutine version.
	m_nBurstExplosionAmmoId = WMGR_INVALID_ID;
	if ( kSubroutineVersionNone != info.nSubroutineVersion && pWeapon && pWeapon->GetWeaponData()->szSubroutineNeeded )
	{
		const std::string strAmmo = GetSubroutineVersionString( pWeapon->GetWeaponData()->szSubroutineNeeded,
			"BurstExplosionAmmoName", info.nSubroutineVersion, info.bSubroutineCorrupt );
		AMMO const *pBurstAmmo = strAmmo.empty() ? LTNULL : g_pWeaponMgr->GetAmmo( strAmmo.c_str() );
		GetSubroutineVersionFloat( pWeapon->GetWeaponData()->szSubroutineNeeded, "ExplosionDamageMultiplier",
			info.nSubroutineVersion, info.bSubroutineCorrupt, m_fExplosionDamageMultiplier );
		if ( pBurstAmmo )
		{
			m_nBurstExplosionAmmoId = (uint8)pBurstAmmo->nId;
		}
		else if ( !strAmmo.empty() )
		{
			g_pLTServer->CPrint( "CClusterDisc: no ammo %s, the burst makes no explosion", strAmmo.c_str() );
		}
	}
	else if ( IsPlayer( info.hFiredFrom ) )
	{
		g_pLTServer->CPrint( "CClusterDisc: the shot has no Cluster subroutine version, the burst makes no explosion" );
	}

	return bResult;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CClusterDisc::EnterReturnMode()
//
//	PURPOSE:	Retail 0x10035620: a hit on the main world gives no burst.
//				A hit on another object (a character, a world model) bursts.
//				Without a hit object, the disc bursts after the suppress time.
//
// ----------------------------------------------------------------------- //

void CClusterDisc::EnterReturnMode( HOBJECT hObj )
{
	bool bBurst;
	if ( hObj )
	{
		bBurst = ( LT_YES != g_pPhysicsLT->IsWorldObject( hObj ) );
	}
	else
	{
		bBurst = ( g_pLTServer->GetTime() - m_fBurstStartTime >= m_fExplosionSuppressTime );
	}

	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		g_pLTServer->CPrint( "LTDISC cluster return obj=%s flight=%.2f burst=%d", hObj ? GetObjectName( hObj ) : "none",
			g_pLTServer->GetTime() - m_fBurstStartTime, bBurst ? 1 : 0 );
	}

	if ( bBurst )
	{
		Burst();
	}
	CDisc::EnterReturnMode( hObj );
}

// Retail 0x100356c0: the explosion, then the BurstEffectName of the subroutine. Retail data has no burst effect name.
void CClusterDisc::Burst()
{
	CreateBurstExplosion();
}

// Retail 0x100356e0: the explosion gets message 0x3f3, and its Setup also sends the ImpactFX of the burst ammo.
void CClusterDisc::CreateBurstExplosion()
{
	if ( WMGR_INVALID_ID == m_nBurstExplosionAmmoId )
	{
		return;
	}

	HCLASS hClass = g_pLTServer->GetClass( "Explosion" );
	if ( !hClass )
	{
		g_pLTServer->CPrint( "CClusterDisc: no Explosion class, the burst makes no explosion" );
		return;
	}

	ObjectCreateStruct theStruct;
	INIT_OBJECTCREATESTRUCT( theStruct );
	g_pLTServer->GetObjectPos( m_hObject, &theStruct.m_Pos );
	LTVector vDir;
	g_pPhysicsLT->GetVelocity( m_hObject, &vDir );
	if ( vDir.MagSqr() > MATH_EPSILON )
	{
		vDir.Normalize();
		LTVector const vUp = ( fabsf( vDir.y ) > 0.99f ) ? LTVector( 1.0f, 0.0f, 0.0f ) : LTVector( 0.0f, 1.0f, 0.0f );
		theStruct.m_Rotation = LTRotation( vDir, vUp );
	}
	else
	{
		g_pLTServer->GetObjectRotation( m_hObject, &theStruct.m_Rotation );
	}

	Explosion *pExplosion = (Explosion*)g_pLTServer->CreateObject( hClass, &theStruct );
	if ( pExplosion )
	{
		pExplosion->SetDamageMultiplier( m_fExplosionDamageMultiplier );
		pExplosion->SetupWithImpactFX( GetFiredFrom(), m_nBurstExplosionAmmoId );
	}
}
