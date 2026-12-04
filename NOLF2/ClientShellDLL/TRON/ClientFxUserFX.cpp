// ----------------------------------------------------------------------- //
//
// MODULE  : ClientFxUserFX.cpp
//
// PURPOSE : Retail Tron SFX 60: the ClientFX of a model, shown and hidden
//           by model keys and by strings from the server
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "ClientFxUserFX.h"
#include "FxFlags.h"

extern CClientFXMgr* g_pClientFXMgr;

namespace
{
	const int kMaxCommandLen = 80;

	bool DebugClientFxUser()
	{
		static const bool s_bDebug = getenv( "LT_DEBUG_ATTACHFX" ) != nullptr;
		return s_bDebug;
	}
}

CClientFxUser::CClientFxUser()
:	m_hObject	( LTNULL ),
	m_eModelId	( eModelIdInvalid )
{
}

CClientFxUser::~CClientFxUser()
{
	RemoveAll();
}

void CClientFxUser::Init( HOBJECT hObject, ModelId eModelId )
{
	if( m_hObject || !hObject )
		return;

	m_hObject = hObject;

	// The client gets the model keys of the object only with this flag.
	g_pCommonLT->SetObjectFlags( m_hObject, OFT_Client, CF_NOTIFYMODELKEYS, CF_NOTIFYMODELKEYS );

	SetModel( eModelId );
}

void CClientFxUser::SetModel( ModelId eModelId )
{
	if( eModelId == m_eModelId )
		return;

	RemoveAll();
	m_eModelId = eModelId;
	CreateAll();
}

void CClientFxUser::CreateAll()
{
	RemoveAll();

	if( m_eModelId == eModelIdInvalid )
		return;

	// Keep one node for each ClientFX of the model, so the index in a command is the node index.
	int nNumClientFX = g_pModelButeMgr->GetNumClientFX( m_eModelId );
	for( int i = 0; i < nNumClientFX; ++i )
	{
		CLIENTFX_LINK_NODE* pNode = debug_new( CLIENTFX_LINK_NODE );
		CreateClientFX( i, pNode );
		m_ClientFX.AddToEnd( pNode );
	}
}

void CClientFxUser::RemoveAll()
{
	for( CLIENTFX_LINK_NODE* pNode = m_ClientFX.m_pNext; pNode; pNode = pNode->m_pNext )
	{
		if( pNode->m_Link.IsValid() && g_pClientFXMgr )
		{
			g_pClientFXMgr->ShutdownClientFX( &pNode->m_Link );
		}
	}
	m_ClientFX.DeleteList();
}

void CClientFxUser::CreateClientFX( int nIndex, CLIENTFX_LINK_NODE* pNode )
{
	if( !pNode || !g_pClientFXMgr )
		return;

	if( pNode->m_Link.IsValid() )
	{
		g_pClientFXMgr->ShutdownClientFX( &pNode->m_Link );
	}

	const char* pName = g_pModelButeMgr->GetClientFX( m_eModelId, nIndex );
	if( !pName || !pName[0] )
		return;

	CLIENTFX_CREATESTRUCT fxInit( pName, FXFLAG_LOOP, m_hObject );
	g_pClientFXMgr->CreateClientFX( &pNode->m_Link, fxInit, LTFALSE );
	if( !pNode->m_Link.IsValid() )
	{
		g_pLTClient->CPrint( "CClientFxUser: cannot create the ClientFX %s of model %d.", pName, (int)m_eModelId );
		return;
	}

	pNode->m_Link.GetInstance()->Hide();
}

CLIENTFX_LINK_NODE* CClientFxUser::GetNode( int nIndex )
{
	if( nIndex < 0 )
		return LTNULL;

	CLIENTFX_LINK_NODE* pNode = m_ClientFX.m_pNext;
	for( ; pNode && nIndex > 0; --nIndex )
	{
		pNode = pNode->m_pNext;
	}
	return pNode;
}

void CClientFxUser::SetVisible( CLIENTFX_LINK_NODE* pNode, bool bVisible )
{
	if( !pNode || !pNode->m_Link.IsValid() )
		return;

	if( bVisible )
		pNode->m_Link.GetInstance()->Show();
	else
		pNode->m_Link.GetInstance()->Hide();
}

void CClientFxUser::SetAllVisible( bool bVisible )
{
	for( CLIENTFX_LINK_NODE* pNode = m_ClientFX.m_pNext; pNode; pNode = pNode->m_pNext )
	{
		SetVisible( pNode, bVisible );
	}
}

void CClientFxUser::HandleCommand( int nArgs, const char* const* pArgs )
{
	if( nArgs < 1 || !pArgs[0] )
		return;

	const char* pKey = pArgs[0];
	bool bHasIndex = ( nArgs > 1 && pArgs[1] );
	int nIndex = bHasIndex ? atoi( pArgs[1] ) : -1;

	if( DebugClientFxUser() )
	{
		g_pLTClient->CPrint( "LT_DEBUG_ATTACHFX model %d: %s %s", (int)m_eModelId, pKey, bHasIndex ? pArgs[1] : "" );
	}

	if( stricmp( pKey, "SHOW_ATTACHFX" ) == 0 )
	{
		if( bHasIndex )
			SetVisible( GetNode( nIndex ), true );
		else
			SetAllVisible( true );
	}
	else if( stricmp( pKey, "HIDE_ATTACHFX" ) == 0 )
	{
		if( bHasIndex )
			SetVisible( GetNode( nIndex ), false );
		else
			SetAllVisible( false );
	}
	else if( stricmp( pKey, "RESET_ATTACHFX" ) == 0 )
	{
		if( bHasIndex )
			CreateClientFX( nIndex, GetNode( nIndex ));
		else
			CreateAll();
	}
}

void CClientFxUser::OnModelKey( ArgList* pArgs )
{
	if( !pArgs || pArgs->argc < 1 || !pArgs->argv || !pArgs->argv[0] )
		return;

	HandleCommand( pArgs->argc, pArgs->argv );
}

bool CClientFxUser::OnServerMessage( ILTMessage_Read* pMsg )
{
	uint8 nMsgId = pMsg->Readuint8();
	if( nMsgId != CLIENTFXUSER_COMMAND )
	{
		g_pLTClient->CPrint( "CClientFxUser: unknown server message %u", (unsigned)nMsgId );
		return false;
	}

	char szCommand[kMaxCommandLen];
	pMsg->ReadString( szCommand, sizeof( szCommand ));

	ConParse cParse;
	cParse.Init( szCommand );
	while( g_pCommonLT->Parse( &cParse ) == LT_OK )
	{
		if( cParse.m_nArgs > 0 )
		{
			HandleCommand( cParse.m_nArgs, cParse.m_Args );
		}
	}

	return true;
}

CClientFxUserFX::CClientFxUserFX()
:	CSpecialFX	(),
	m_eModelId	( eModelIdInvalid )
{
}

LTBOOL CClientFxUserFX::Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg )
{
	if( !hServObj || !pMsg ) return LTFALSE;
	if( !CSpecialFX::Init( hServObj, pMsg )) return LTFALSE;

	uint8 nModelId = pMsg->Readuint8();
	m_eModelId = ( nModelId == (uint8)eModelIdInvalid ) ? eModelIdInvalid : (ModelId)nModelId;
	return LTTRUE;
}

LTBOOL CClientFxUserFX::CreateObject( ILTClient* pClientDE )
{
	if( !CSpecialFX::CreateObject( pClientDE ) || !m_hServerObject )
		return LTFALSE;

	m_ClientFxUser.Init( m_hServerObject, m_eModelId );
	return LTTRUE;
}

void CClientFxUserFX::OnModelKey( HLOCALOBJ hObj, ArgList *pArgs )
{
	if( !hObj )
		return;

	m_ClientFxUser.OnModelKey( pArgs );
}

LTBOOL CClientFxUserFX::OnServerMessage( ILTMessage_Read *pMsg )
{
	if( !pMsg )
		return LTFALSE;

	return m_ClientFxUser.OnServerMessage( pMsg ) ? LTTRUE : LTFALSE;
}
