// ----------------------------------------------------------------------- //
//
// MODULE  : SpectatorObjectFX.cpp
//
// PURPOSE : Retail Tron SFX 62 (CSHELL 0x101bc460, 0x101bc4d0)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "SpectatorObjectFX.h"

namespace
{
	bool DebugSpectator()
	{
		static const bool s_bDebug = getenv( "LT_DEBUG_SPECTATOR" ) != nullptr;
		return s_bDebug;
	}
}

CSpectatorObjectFX::CSpectatorObjectFX()
:	m_bPrimary	( false )
{
	m_vRotationEuler.Init();
}

LTBOOL CSpectatorObjectFX::Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg )
{
	if( !CSpecialFX::Init( hServObj, pMsg ))
		return LTFALSE;

	Read( pMsg );
	return LTTRUE;
}

LTBOOL CSpectatorObjectFX::OnServerMessage( ILTMessage_Read *pMsg )
{
	if( !CSpecialFX::OnServerMessage( pMsg ))
		return LTFALSE;

	Read( pMsg );
	return LTTRUE;
}

// Retail reads the rotation from the SFX message too. That message ends after Primary, so the rotation is zero.
void CSpectatorObjectFX::Read( ILTMessage_Read *pMsg )
{
	m_bPrimary = pMsg->Readbool();
	m_vRotationEuler.Init();
	if( pMsg->TellEnd() >= sizeof( LTVector ) * 8 )
		m_vRotationEuler = pMsg->ReadLTVector();

	if( DebugSpectator() )
		g_pLTClient->CPrint( "SpectatorObjectFX %p: primary %d, rotation (%.3f %.3f %.3f)", (void*)m_hServerObject, m_bPrimary, m_vRotationEuler.x, m_vRotationEuler.y, m_vRotationEuler.z );
}
