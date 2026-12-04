// ----------------------------------------------------------------------- //
//
// MODULE  : BodyStatePranksterImplode.cpp
//
// PURPOSE : The body of a character that the Prankster Bit kills
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "BodyStatePranksterImplode.h"
#include "Body.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(State, CBodyStatePranksterImplode, kState_BodyPranksterImplode);

CBodyStatePranksterImplode::CBodyStatePranksterImplode()
:	m_bStopped( false ),
	m_vEndNormal( 0.0f, 0.0f, 0.0f ),
	m_fEndDist( 0.0f ),
	m_hAniLoop( INVALID_ANI ),
	m_hAniStop( INVALID_ANI )
{
}

// Retail 0x1021c5b0.
void CBodyStatePranksterImplode::Init(Body* pBody)
{
	CBodyState::Init(pBody);

	LTVector vDir = pBody->GetDeathDir();
	if ( vDir.y < 0.0f )
	{
		vDir.y = 0.01f;
	}
	vDir.Normalize();

	LTRotation rRot;
	g_pLTServer->GetObjectRotation( m_pBody->m_hObject, &rRot );
	const bool bForward = rRot.Forward().Dot( vDir ) >= 0.0f;
	m_pBody->FaceDir( bForward ? vDir : -vDir );

	m_hAniLoop = g_pLTServer->GetAnimIndex( m_pBody->m_hObject, bForward ? "DPFLoop" : "DPBLoop" );
	m_hAniStop = g_pLTServer->GetAnimIndex( m_pBody->m_hObject, bForward ? "DPFStop" : "DPBStop" );

	const PranksterImplodeInfo& implode = pBody->GetPranksterImplode();
	const LTVector vEnd = implode.vBitPos - vDir * implode.fDeathRadius;
	m_vEndNormal = -vDir;
	m_fEndDist = m_vEndNormal.Dot( vEnd );

	if ( m_hAniLoop == INVALID_ANI )
	{
		char szName[64];
		g_pLTServer->GetObjectName( m_pBody->m_hObject, szName, sizeof( szName ) );
		g_pLTServer->CPrint( "CBodyStatePranksterImplode: the body %s has no DP%cLoop animation, it falls as a normal body",
			szName, bForward ? 'F' : 'B' );
		// This deletes this state: no member is used after it.
		m_pBody->SetState( kState_BodyNormal );
		return;
	}

	g_pLTServer->SetModelAnimation( m_pBody->m_hObject, m_hAniLoop );
	g_pLTServer->SetModelLooping( m_pBody->m_hObject, LTFALSE );
	g_pCommonLT->SetObjectFlags( m_pBody->m_hObject, OFT_Flags, 0, FLAG_GOTHRUWORLD );

	LTVector vVel = vDir * implode.fSpeed;
	g_pPhysicsLT->SetVelocity( m_pBody->m_hObject, &vVel );

	LTVector vDims;
	if ( g_pCommonLT->GetModelAnimUserDims( m_pBody->m_hObject, &vDims, m_hAniLoop ) == LT_OK )
	{
		g_pPhysicsLT->SetObjectDims( m_pBody->m_hObject, &vDims, 0 );
	}
}

// Retail 0x1021c910 takes the forward pair after a load.
void CBodyStatePranksterImplode::InitLoad(Body* pBody)
{
	CBodyState::InitLoad(pBody);

	m_hAniLoop = g_pLTServer->GetAnimIndex( m_pBody->m_hObject, "DPFLoop" );
	m_hAniStop = g_pLTServer->GetAnimIndex( m_pBody->m_hObject, "DPFStop" );
}

// Retail 0x1021ca20.
void CBodyStatePranksterImplode::Update()
{
	CBodyState::Update();

	if ( m_bStopped )
	{
		return;
	}

	const HMODELANIM hAni = g_pLTServer->GetModelAnimation( m_pBody->m_hObject );
	if ( hAni != m_hAniLoop && hAni != INVALID_ANI )
	{
		return;
	}

	LTVector vPos;
	g_pLTServer->GetObjectPos( m_pBody->m_hObject, &vPos );
	if ( m_vEndNormal.Dot( vPos ) - m_fEndDist < 0.0f )
	{
		PlayStop();
	}
}

// Retail 0x1021c960.
void CBodyStatePranksterImplode::HandleTouch(HOBJECT hObject)
{
	if ( m_bStopped || !hObject )
	{
		return;
	}

	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( hObject, OFT_Flags, dwFlags );
	if ( IsMainWorld( hObject ) || ( dwFlags & FLAG_SOLID ) )
	{
		PlayStop();
	}
}

void CBodyStatePranksterImplode::PlayStop()
{
	m_bStopped = true;
	if ( m_hAniStop != INVALID_ANI )
	{
		g_pLTServer->SetModelAnimation( m_pBody->m_hObject, m_hAniStop );
		g_pLTServer->SetModelLooping( m_pBody->m_hObject, LTFALSE );
	}
}

void CBodyStatePranksterImplode::Save(ILTMessage_Write *pMsg)
{
	CBodyState::Save(pMsg);

	SAVE_bool( m_bStopped );
	SAVE_VECTOR( m_vEndNormal );
	SAVE_FLOAT( m_fEndDist );
}

void CBodyStatePranksterImplode::Load(ILTMessage_Read *pMsg)
{
	CBodyState::Load(pMsg);

	LOAD_bool( m_bStopped );
	LOAD_VECTOR( m_vEndNormal );
	LOAD_FLOAT( m_fEndDist );
}
