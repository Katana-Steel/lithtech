// ----------------------------------------------------------------------- //
//
// MODULE  : ClientWeaponPrankster.cpp
//
// PURPOSE : The client weapon of the Prankster Bit
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientWeaponPrankster.h"
#include "MsgIDs.h"
#include "VersionMgr.h"

namespace
{
	HMODELANIM const INVALID_ANI = static_cast< HMODELANIM >( -1 );
	// Retail 0x1001b810 accepts this projectile message and does nothing with it.
	const uint8 kRetailIgnoredPranksterMessage = 200;
}

CClientWeaponPrankster::CClientWeaponPrankster()
:	m_eBitState( kBit_Ready )
{
}

// Retail 0x1001b1d0 and 0x1001b810.
bool CClientWeaponPrankster::OnMessage( uint8 messageID, ILTMessage_Read *pMsg )
{
	if ( MID_PROJECTILE != messageID )
	{
		return CClientWeapon::OnMessage( messageID, pMsg );
	}

	uint8 nSubType = pMsg->Readuint8();
	if ( MPROJ_PRANKSTER_REMOVED == nSubType )
	{
		m_eBitState = kBit_Ready;
		SetVisible( true );
		return true;
	}
	if ( kRetailIgnoredPranksterMessage == nSubType )
	{
		return true;
	}

	pMsg->SeekTo( 0 );
	return CClientWeapon::OnMessage( messageID, pMsg );
}

// Retail 0x1001b260. Retail also reads the time of a timer that no code starts.
void CClientWeaponPrankster::Load( ILTMessage_Read *pMsg )
{
	if ( !pMsg ) return;

	if ( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronClientWeaponState )
	{
		m_eBitState = static_cast< EBitState >( pMsg->Readuint8() );
		pMsg->Readfloat();
	}
	CClientWeapon::Load( pMsg );
}

// Retail 0x1001b2c0. The unused timer is always 0.
void CClientWeaponPrankster::Save( ILTMessage_Write *pMsg )
{
	if ( !pMsg ) return;

	pMsg->Writeuint8( (uint8)m_eBitState );
	pMsg->Writefloat( 0.0f );
	CClientWeapon::Save( pMsg );
}

// Retail 0x1001b560. Each animation plays at the rate 1.
bool CClientWeaponPrankster::PlayFireAnimation( bool bResetAni )
{
	const uint32 dwAni		= g_pLTClient->GetModelAnimation( m_hObject );
	const uint32 dwState	= g_pLTClient->GetModelPlaybackState( m_hObject );

	const uint32 dwPreFireAni	= GetPreFireAni();
	const uint32 dwFireAni		= GetFireAni( m_eLastFireType );
	const uint32 dwPostFireAni	= GetPostFireAni();

	const bool bHasPreFireAni	= ( INVALID_ANI != dwPreFireAni );
	const bool bHasFireAni		= ( INVALID_ANI != dwFireAni );
	const bool bHasPostFireAni	= ( INVALID_ANI != dwPostFireAni );

	if ( !IsFireAni( dwAni ) )
	{
		if ( !bResetAni )
		{
			DoSpecialEndFire();
			return false;
		}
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

	if ( !( dwState & MS_PLAYDONE ) )
	{
		return true;
	}

	if ( IsPreFireAni( dwAni ) )
	{
		if ( bHasFireAni && bResetAni )
		{
			PlayAnimation( dwFireAni, true, 1.0f, false );
			return true;
		}
		if ( bHasPostFireAni )
		{
			PlayAnimation( dwPostFireAni, true, 1.0f, false );
			return true;
		}
		// The fire request waits for the fire key of a new pre-fire animation.
		if ( bResetAni && kBit_FireRequested == m_eBitState && !m_bFire )
		{
			PlayAnimation( dwPreFireAni, true, 1.0f, false );
		}
	}
	else if ( IsFireAni( dwAni, true ) )
	{
		if ( bResetAni && HasEnoughEnergy() )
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
	else if ( IsPostFireAni( dwAni ) && bResetAni && bHasPreFireAni )
	{
		PlayAnimation( dwPreFireAni, true, 1.0f, false );
	}

	DoSpecialEndFire();
	return false;
}

// Retail 0x1001b230.
void CClientWeaponPrankster::Select()
{
	m_eBitState = kBit_Ready;
	CClientWeapon::Select();
}

// Retail 0x1001b4b0. After the fire key of the animation, the bit leaves the
// hand: the weapon fires once and hides. Until the server removes the bit,
// the weapon keeps its fire update and fires no other bit.
WeaponState CClientWeaponPrankster::UpdateModelState( bool bFire )
{
	WeaponState eRet = W_IDLE;

	if ( !bFire && kBit_Ready == m_eBitState )
	{
		UpdateNonFiring();
	}
	else
	{
		UpdateFiring();
	}

	if ( m_bFire )
	{
		if ( kBit_FireRequested == m_eBitState )
		{
			eRet = UpdateAmmoFromFire( m_pAmmo->eType != GADGET );
			m_eBitState = kBit_Flying;
			SetVisible( false );
		}
		m_bFire = false;
	}

	if ( m_bWeaponDeselected )
	{
		m_bWeaponDeselected = false;

		if ( m_cbDeselect )
		{
			m_cbDeselect( m_nWeaponId, m_pcbData );
			m_cbDeselect = 0;
			m_pcbData = 0;
		}

		Deactivate();
	}

	return eRet;
}

// Retail 0x1001b7c0. It does not call the base: the bit has no alternate fire.
void CClientWeaponPrankster::HandleFireKeyDownTransition()
{
	if ( kBit_Ready == m_eBitState )
	{
		m_eBitState = kBit_FireRequested;
	}
}

// Retail 0x1001b7e0.
void CClientWeaponPrankster::HandleFireKeyUpTransition()
{
	if ( kBit_Flying == m_eBitState )
	{
		SendDetonateMessage();
		m_eBitState = kBit_DetonateSent;
	}
}

// Retail 0x1001b250 jumps to 0x1001b860: if the player dies, a bit in flight
// detonates. The bit state stays.
void CClientWeaponPrankster::OnPlayerStateDead()
{
	if ( kBit_Flying == m_eBitState )
	{
		SendDetonateMessage();
		g_pLTClient->CPrint( "CClientWeaponPrankster: the player is dead, the bit in flight detonates." );
	}
}

// Retail 0x1001b980: the energy blocks only a new bit.
bool CClientWeaponPrankster::IsFireBlockedByEnergy() const
{
	if ( kBit_Ready != m_eBitState )
	{
		return false;
	}
	return CClientWeapon::IsFireBlockedByEnergy();
}

// Retail 0x1001b860 sends an object message to the player object. The port
// sends MID_PROJECTILE, which the server gives to the same player object.
void CClientWeaponPrankster::SendDetonateMessage()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_PROJECTILE );
	cMsg.Writeuint8( MPROJ_PRANKSTER_DETONATE );
	g_pLTClient->SendToServer( cMsg.Read(), MESSAGE_GUARANTEED );
}
