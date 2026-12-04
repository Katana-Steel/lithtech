// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponSuffusion.cpp
//
// PURPOSE : The client weapon of the Suffusion
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponSuffusion.h"
#include "GameClientShell.h"
#include "MsgIDs.h"
#include "PlayerStats.h"
#include "VersionMgr.h"

namespace
{
	HMODELANIM const INVALID_ANI = static_cast< HMODELANIM >( -1 );
}

CClientWeaponSuffusion::CClientWeaponSuffusion()
:	m_nPostFullChargeFireAni( INVALID_ANI ),
	m_fCharge( 0.0f ),
	m_fChargeStartTime( 0.0f ),
	m_fChargeEnergyPerSecond( 0.0f ),
	m_fEnergyDrainRate( 0.0f )
{
}

// Retail 0x1001c4f0. Retail adds the saved charge time to a field that it does
// not read again. The port starts the charge timer again from that time.
void CClientWeaponSuffusion::Load( ILTMessage_Read *pMsg )
{
	if ( !pMsg ) return;

	if ( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronClientWeaponState )
	{
		m_fCharge = pMsg->Readfloat();
		m_fChargeStartTime = g_pLTClient->GetTime() - LTMAX( pMsg->Readfloat(), 0.0f );
		m_fChargeEnergyPerSecond = pMsg->Readfloat();
	}
	// Retail CTronClientWeapon saves the drain (+0x204).
	if ( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronWeaponEnergyDrain )
	{
		m_fEnergyDrainRate = pMsg->Readfloat();
	}
	CClientWeapon::Load( pMsg );
}

// Retail 0x1001c570.
void CClientWeaponSuffusion::Save( ILTMessage_Write *pMsg )
{
	if ( !pMsg ) return;

	pMsg->Writefloat( m_fCharge );
	pMsg->Writefloat( g_pLTClient->GetTime() - m_fChargeStartTime );
	pMsg->Writefloat( m_fChargeEnergyPerSecond );
	pMsg->Writefloat( m_fEnergyDrainRate );
	CClientWeapon::Save( pMsg );
}

// Retail 0x100982d0: the base weapon drains the energy of an active drain each frame.
WeaponState CClientWeaponSuffusion::Update( bool bFire, FireType eFireType )
{
	const bool bPaused = g_pGameClientShell->IsServerPaused() || m_bPaused;
	if ( m_fEnergyDrainRate != 0.0f && !m_bDisabled && !bPaused )
	{
		UseEnergy( g_pGameClientShell->GetFrameTime() * m_fEnergyDrainRate );
	}
	return CClientWeapon::Update( bFire, eFireType );
}

// Retail 0x10096a10: the selection stops the drain.
void CClientWeaponSuffusion::Select()
{
	StopCharge();
	CClientWeapon::Select();
}

// Retail 0x10096e60: the deselection stops the drain.
bool CClientWeaponSuffusion::PlayDeselectAnimation()
{
	StopCharge();
	return CClientWeapon::PlayDeselectAnimation();
}

// Retail 0x1001c720: a charge that started can go on with any energy left.
bool CClientWeaponSuffusion::HasEnoughEnergy() const
{
	if ( W_FIRING == GetState() )
	{
		return g_pPlayerStats->GetEnergy() > 1.0e-11f;
	}
	return CClientWeapon::HasEnoughEnergy();
}

// Retail 0x1001c420.
bool CClientWeaponSuffusion::IsFireAni( uint32 dwAni, bool bCheckNormalOnly ) const
{
	if ( !bCheckNormalOnly && ( INVALID_ANI != dwAni ) && ( m_nPostFullChargeFireAni == dwAni ) )
	{
		return true;
	}
	return CClientWeapon::IsFireAni( dwAni, bCheckNormalOnly );
}

// Retail 0x1001be40: the charge drains the energy of one shot over the pre-fire animation.
void CClientWeaponSuffusion::InitAnimations( bool bAllowSelectOverride )
{
	m_nPostFullChargeFireAni = g_pLTClient->GetAnimIndex( m_hObject, "PostFullChargeFire" );
	CClientWeapon::InitAnimations( bAllowSelectOverride );

	uint32 nLength = 0;
	const HMODELANIM hPreFireAni = GetPreFireAni();
	if ( INVALID_ANI == hPreFireAni ||
		LT_OK != g_pModelLT->GetAnimLength( m_hObject, hPreFireAni, nLength ) || 0 == nLength )
	{
		g_pLTClient->CPrint( "Suffusion: no pre-fire animation length. The charge does not drain energy." );
		return;
	}
	m_fChargeEnergyPerSecond = GetEnergyCost() / ( (float)nLength * 0.001f );
}

void CClientWeaponSuffusion::StartCharge()
{
	m_fCharge = 0.0f;
	m_fChargeStartTime = g_pLTClient->GetTime();
	m_fEnergyDrainRate = m_fChargeEnergyPerSecond;
}

void CClientWeaponSuffusion::StopCharge()
{
	m_fEnergyDrainRate = 0.0f;
}

float CClientWeaponSuffusion::GetChargeOfCurrentAnimation() const
{
	uint32 nLength = 0;
	if ( LT_OK != g_pModelLT->GetCurAnimLength( m_hObject, MAIN_TRACKER, nLength ) || 0 == nLength )
	{
		return 0.0f;
	}
	return ( g_pLTClient->GetTime() - m_fChargeStartTime ) / ( (float)nLength * 0.001f );
}

// The start of the retail fire sequence: the pre-fire animation charges the shot.
bool CClientWeaponSuffusion::StartFireSequence()
{
	const uint32 dwPreFireAni = GetPreFireAni();
	if ( INVALID_ANI != dwPreFireAni )
	{
		StartCharge();
		PlayAnimation( dwPreFireAni, true, 1.0f, false );
		UseEnergy( GetEnergyCost() );
		return true;
	}

	const uint32 dwFireAni = GetFireAni( m_eLastFireType );
	if ( INVALID_ANI != dwFireAni )
	{
		m_fCharge = 0.0f;
		StopCharge();
		PlayAnimation( dwFireAni, true, 1.0f, true );
		return true;
	}

	const uint32 dwPostFireAni = GetPostFireAni();
	if ( INVALID_ANI != dwPostFireAni )
	{
		PlayAnimation( dwPostFireAni, true, 1.0f, false );
		return true;
	}
	return false;
}

// Retail 0x1001bed0.
bool CClientWeaponSuffusion::PlayFireAnimation( bool bResetAni )
{
	const uint32 dwAni		= g_pLTClient->GetModelAnimation( m_hObject );
	const uint32 dwState	= g_pLTClient->GetModelPlaybackState( m_hObject );

	const uint32 dwFireAni		= GetFireAni( m_eLastFireType );
	const uint32 dwPostFireAni	= GetPostFireAni();

	const bool bHasFireAni		= ( INVALID_ANI != dwFireAni );
	const bool bHasPostFireAni	= ( INVALID_ANI != dwPostFireAni );
	const bool bHasFullChargeAni = ( INVALID_ANI != m_nPostFullChargeFireAni );

	const bool bIsFullChargeAni	= ( INVALID_ANI != dwAni ) && ( m_nPostFullChargeFireAni == dwAni );
	const bool bIsCurAniDone	= !!( dwState & MS_PLAYDONE );

	if ( IsFireAni( dwAni ) )
	{
		if ( IsPreFireAni( dwAni ) )
		{
			if ( bIsCurAniDone )
			{
				if ( bHasFireAni )
				{
					m_fCharge = 1.0f;
					StopCharge();
					PlayAnimation( dwFireAni, true, 1.0f, true );
					return true;
				}
				if ( !bHasPostFireAni )
				{
					return true;
				}
				m_fCharge = GetChargeOfCurrentAnimation();
				StopCharge();
				PlayAnimation( dwPostFireAni, true, 1.0f, false );
				return true;
			}

			if ( bResetAni )
			{
				// Without the energy for the next frame of charge, the shot leaves with its charge now.
				const float fNextDrain = g_pGameClientShell->GetFrameTime() * m_fChargeEnergyPerSecond;
				if ( (float)g_pPlayerStats->GetEnergy() - fNextDrain < 0.0f )
				{
					StopCharge();
					PlayAnimation( dwPostFireAni, true, 1.0f, false );
				}
				return true;
			}

			if ( bHasPostFireAni )
			{
				m_fCharge = GetChargeOfCurrentAnimation();
				StopCharge();
				PlayAnimation( dwPostFireAni, true, 1.0f, false );
			}
			return true;
		}

		if ( IsFireAni( dwAni, true ) )
		{
			if ( !bResetAni )
			{
				if ( bHasFullChargeAni )
				{
					PlayAnimation( m_nPostFullChargeFireAni, true, 1.0f, false );
				}
				else if ( bHasPostFireAni )
				{
					PlayAnimation( dwPostFireAni, true, 1.0f, false );
				}
			}
			return true;
		}

		if ( ( IsPostFireAni( dwAni ) || bIsFullChargeAni ) && !bIsCurAniDone )
		{
			return true;
		}
	}
	else if ( !bResetAni )
	{
		DoSpecialEndFire();
		return false;
	}
	else
	{
		return StartFireSequence();
	}

	DoSpecialEndFire();
	if ( !bResetAni )
	{
		return false;
	}
	return StartFireSequence();
}

// Retail 0x1001c480: the charge and the number of vectors, which the charge raises.
void CClientWeaponSuffusion::AddExtraFireMessageInfo( bool bFire, ILTMessage_Write *pMsg )
{
	pMsg->Writefloat( m_fCharge );
	const int nVectors = (int)( ( 1.0f + m_fCharge ) * (float)GetVectorsPerRound() );
	pMsg->Writeuint8( (uint8)LTCLAMP( nVectors, 0, 255 ) );
}
