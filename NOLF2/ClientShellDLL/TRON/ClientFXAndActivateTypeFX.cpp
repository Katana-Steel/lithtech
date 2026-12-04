// ----------------------------------------------------------------------- //
//
// MODULE  : ClientFXAndActivateTypeFX.cpp
//
// PURPOSE : Client side of a Tron prop with a model, the ClientFX of its
//           model and an activate type
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientFXAndActivateTypeFX.h"
#include "FxFlags.h"

extern CClientFXMgr* g_pClientFXMgr;

CClientFXAndActivateTypeFX::CClientFXAndActivateTypeFX()
:	CSpecialFX	(),
	m_eModelId	( eModelIdInvalid )
{
}

CClientFXAndActivateTypeFX::~CClientFXAndActivateTypeFX()
{
	RemoveAttachClientFX();
}

LTBOOL CClientFXAndActivateTypeFX::Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg )
{
	if( !hServObj || !pMsg ) return LTFALSE;
	if( !CSpecialFX::Init( hServObj, pMsg )) return LTFALSE;

	uint8 nModelId = pMsg->Readuint8();
	m_eModelId = ( nModelId == (uint8)eModelIdInvalid ) ? eModelIdInvalid : (ModelId)nModelId;

	if( !m_ActivateObjectHandler.Init( hServObj ))
		return LTFALSE;

	m_ActivateObjectHandler.m_nId		= pMsg->Readuint8();
	m_ActivateObjectHandler.m_bDisabled	= pMsg->Readbool();
	m_ActivateObjectHandler.m_eState	= (ACTIVATETYPE::State)pMsg->Readuint8();

	return LTTRUE;
}

LTBOOL CClientFXAndActivateTypeFX::CreateObject( ILTClient* pClientDE )
{
	if( !CSpecialFX::CreateObject( pClientDE ) || !m_hServerObject )
		return LTFALSE;

	// The client gets the model keys of the object only with this flag.
	g_pCommonLT->SetObjectFlags( m_hServerObject, OFT_Client, CF_NOTIFYMODELKEYS, CF_NOTIFYMODELKEYS );

	CreateAttachClientFX();
	return LTTRUE;
}

void CClientFXAndActivateTypeFX::CreateAttachClientFX()
{
	RemoveAttachClientFX();

	if( m_eModelId == eModelIdInvalid || !g_pClientFXMgr )
		return;

	// Keep one node for each ClientFX of the model, so the index of a model key is the node index.
	int nNumClientFX = g_pModelButeMgr->GetNumClientFX( m_eModelId );
	for( int i = 0; i < nNumClientFX; ++i )
	{
		CLIENTFX_LINK_NODE* pNode = debug_new( CLIENTFX_LINK_NODE );
		m_AttachClientFX.AddToEnd( pNode );

		const char* pName = g_pModelButeMgr->GetClientFX( m_eModelId, i );
		if( !pName || !pName[0] )
			continue;

		CLIENTFX_CREATESTRUCT fxInit( pName, FXFLAG_LOOP, m_hServerObject );
		g_pClientFXMgr->CreateClientFX( &pNode->m_Link, fxInit, LTTRUE );
		if( pNode->m_Link.IsValid() )
		{
			pNode->m_Link.GetInstance()->Hide();
		}
		else
		{
			g_pLTClient->CPrint( "CClientFXAndActivateTypeFX: cannot create the attached ClientFX %s.", pName );
		}
	}
}

void CClientFXAndActivateTypeFX::RemoveAttachClientFX()
{
	for( CLIENTFX_LINK_NODE* pCurr = m_AttachClientFX.m_pNext; pCurr; pCurr = pCurr->m_pNext )
	{
		if( pCurr->m_Link.IsValid() && g_pClientFXMgr )
		{
			g_pClientFXMgr->ShutdownClientFX( &pCurr->m_Link );
		}
	}
	m_AttachClientFX.DeleteList();
}

void CClientFXAndActivateTypeFX::SetAttachClientFXVisible( int nIndex, bool bVisible )
{
	int i = 0;
	for( CLIENTFX_LINK_NODE* pCurr = m_AttachClientFX.m_pNext; pCurr; pCurr = pCurr->m_pNext, ++i )
	{
		if( nIndex >= 0 && i != nIndex )
			continue;

		if( pCurr->m_Link.IsValid() )
		{
			if( bVisible )
				pCurr->m_Link.GetInstance()->Show();
			else
				pCurr->m_Link.GetInstance()->Hide();
		}
	}
}

void CClientFXAndActivateTypeFX::OnModelKey( HLOCALOBJ hObj, ArgList *pArgs )
{
	if( !hObj || !pArgs || pArgs->argc < 1 || !pArgs->argv[0] )
		return;

	const char* pKey = pArgs->argv[0];
	const char* pArg = ( pArgs->argc > 1 ) ? pArgs->argv[1] : LTNULL;

	static const bool s_bDebugAttachFX = getenv( "LT_DEBUG_ATTACHFX" ) != nullptr;
	if( s_bDebugAttachFX )
	{
		g_pLTClient->CPrint( "LT_DEBUG_ATTACHFX model key %s %s", pKey, pArg ? pArg : "" );
	}

	if( stricmp( pKey, "SHOW_ATTACHFX" ) == 0 )
	{
		SetAttachClientFXVisible( pArg ? atoi( pArg ) : -1, true );
	}
	else if( stricmp( pKey, "HIDE_ATTACHFX" ) == 0 )
	{
		SetAttachClientFXVisible( pArg ? atoi( pArg ) : -1, false );
	}
	else if( stricmp( pKey, "RESET_ATTACHFX" ) == 0 )
	{
		CreateAttachClientFX();
	}
	else if( stricmp( pKey, "FX" ) == 0 && pArg && g_pClientFXMgr )
	{
		CLIENTFX_CREATESTRUCT fxInit( pArg, 0, m_hServerObject );
		g_pClientFXMgr->CreateClientFX( LTNULL, fxInit, LTTRUE );
	}
}

LTBOOL CClientFXAndActivateTypeFX::OnServerMessage( ILTMessage_Read *pMsg )
{
	if( !CSpecialFX::OnServerMessage( pMsg )) return LTFALSE;

	uint8 nMsgId = pMsg->Readuint8();
	switch( nMsgId )
	{
		case ACTIVATEFX_DISABLED:
			m_ActivateObjectHandler.m_bDisabled = pMsg->Readbool();
			break;

		case ACTIVATEFX_STATE:
			m_ActivateObjectHandler.m_eState = (ACTIVATETYPE::State)pMsg->Readuint8();
			break;

		default:
			g_pLTClient->CPrint( "CClientFXAndActivateTypeFX: unknown server message %u", (unsigned)nMsgId );
			return LTFALSE;
	}

	return LTTRUE;
}
