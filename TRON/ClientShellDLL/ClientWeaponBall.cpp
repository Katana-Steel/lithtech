// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponBall.cpp
//
// PURPOSE : The client weapon of the Ball
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponBall.h"
#include "FXButeMgr.h"
#include "MsgIDs.h"
#include "VersionMgr.h"

namespace
{
	HMODELANIM const INVALID_ANI = static_cast< HMODELANIM >( -1 );
}

CClientWeaponBall::CClientWeaponBall()
:	m_fFireKeyDownTime( 1.0f )
{
}

// Retail 0x100178b0: the save keeps the time since the fire key went down.
void CClientWeaponBall::Load( ILTMessage_Read *pMsg )
{
	if ( !pMsg ) return;

	if ( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronClientWeaponState )
	{
		m_fFireKeyDownTime = pMsg->Readfloat() + g_pLTClient->GetTime();
	}
	CClientWeapon::Load( pMsg );
}

// Retail 0x100178f0.
void CClientWeaponBall::Save( ILTMessage_Write *pMsg )
{
	if ( !pMsg ) return;

	pMsg->Writefloat( m_fFireKeyDownTime - g_pLTClient->GetTime() );
	CClientWeapon::Save( pMsg );
}

// Retail 0x10017b90. It does not call the base: the ball has no alternate fire.
void CClientWeaponBall::HandleFireKeyDownTransition()
{
	m_fFireKeyDownTime = g_pLTClient->GetTime();
}

// Retail 0x10017930. Unlike the base, the main fire animation holds while the
// fire key is down, and the release of the key plays the post-fire animation.
// Retail plays each animation at the rate 1.
bool CClientWeaponBall::PlayFireAnimation( bool bResetAni )
{
	uint32 dwAni			= g_pLTClient->GetModelAnimation( m_hObject );
	uint32 dwState			= g_pLTClient->GetModelPlaybackState( m_hObject );

	uint32 dwPreFireAni		= GetPreFireAni();
	uint32 dwFireAni		= GetFireAni( m_eLastFireType );
	uint32 dwPostFireAni	= GetPostFireAni();

	bool bHasPreFireAni		= ( INVALID_ANI != dwPreFireAni );
	bool bHasFireAni		= ( INVALID_ANI != dwFireAni );
	bool bHasPostFireAni	= ( INVALID_ANI != dwPostFireAni );

	bool bIsFireAni			= IsFireAni( dwAni );
	bool bIsMainFireAni		= IsFireAni( dwAni, true );
	bool bIsPreFireAni		= IsPreFireAni( dwAni );
	bool bIsPostFireAni		= IsPostFireAni( dwAni );

	bool bIsCurAniDone		= !!( dwState & MS_PLAYDONE );

	if ( !bIsFireAni )
	{
		if ( bResetAni )
		{
			if ( bHasPreFireAni )
			{
				PlayAnimation( dwPreFireAni, true, 1.0f, false );
				return true;
			}
			if ( bHasFireAni )
			{
				PlayAnimation( dwFireAni, true, 1.0f, false );
				return true;
			}
			if ( bHasPostFireAni )
			{
				PlayAnimation( dwPostFireAni, true, 1.0f, false );
				return true;
			}
			return false;
		}
	}
	else if ( bIsPreFireAni && bIsCurAniDone )
	{
		if ( bResetAni )
		{
			if ( bHasFireAni )
			{
				PlayAnimation( dwFireAni, true, 1.0f, true );
				return true;
			}
		}
		else if ( bHasPostFireAni )
		{
			PlayAnimation( dwPostFireAni, true, 1.0f, false );
			return true;
		}
	}
	else if ( bIsMainFireAni )
	{
		if ( bResetAni )
		{
			return true;
		}
		if ( bHasPostFireAni )
		{
			PlayAnimation( dwPostFireAni, true, 1.0f, false );
			return true;
		}
	}
	else if ( !bIsCurAniDone )
	{
		return true;
	}

	DoSpecialEndFire();

	if ( bIsPostFireAni && bResetAni && bIsCurAniDone )
	{
		if ( bHasPreFireAni )
		{
			PlayAnimation( dwPreFireAni, true, 1.0f, false );
			return true;
		}
		if ( bHasFireAni )
		{
			PlayAnimation( dwFireAni, true, 1.0f, false );
			return true;
		}
		if ( bHasPostFireAni )
		{
			PlayAnimation( dwPostFireAni, true, 1.0f, false );
			return true;
		}
	}
	return false;
}

// Retail 0x10017bb0. Retail does not add MinThrowVelocity in the interpolation.
float CClientWeaponBall::GetThrowVelocity() const
{
	BALLCLASSDATA const *pBallData = ( m_pAmmo && m_pAmmo->pProjectileFX ) ?
		dynamic_cast< BALLCLASSDATA const * >( m_pAmmo->pProjectileFX->pClassData ) : LTNULL;
	if ( !pBallData )
	{
		g_pLTClient->CPrint( "Weapon %s: the ammo has no ball class data. The ball uses the velocity of its ProjectileFX.",
			m_pWeapon ? m_pWeapon->szName : "?" );
		return 0.0f;
	}

	float fHeldTime = g_pLTClient->GetTime() - m_fFireKeyDownTime;
	if ( pBallData->fMinThrowTime > fHeldTime )
	{
		return pBallData->fMinThrowVelocity;
	}
	if ( pBallData->fMaxThrowTime < fHeldTime )
	{
		return pBallData->fMaxThrowVelocity;
	}
	return ( pBallData->fMaxThrowVelocity - pBallData->fMinThrowVelocity ) /
		( pBallData->fMaxThrowTime - pBallData->fMinThrowTime ) * fHeldTime;
}

void CClientWeaponBall::AddExtraFireMessageInfo( bool bFire, ILTMessage_Write *pMsg )
{
	pMsg->Writefloat( GetThrowVelocity() );
}
