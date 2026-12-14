// ----------------------------------------------------------------------- //
//
// MODULE  : ClientFxUserFX.h
//
// PURPOSE : Retail Tron SFX 60: the ClientFX of a model, shown and hidden
//           by model keys and by strings from the server (Thorne ball)
//
// ----------------------------------------------------------------------- //

#ifndef __CLIENTFX_USER_FX_H__
#define __CLIENTFX_USER_FX_H__

#include "SpecialFX.h"
#include "ClientFXMgr.h"
#include "ModelButeMgr.h"

// One looped ClientFX for each ClientFX of the model, created hidden.
// Commands, from a model key or a server string:
//   SHOW_ATTACHFX [n], HIDE_ATTACHFX [n]: show or hide the ClientFX n, or all of them.
//   RESET_ATTACHFX [n]: create the ClientFX n again, or all of them, hidden.
// n is the 0-based index of the ClientFX in the model butes.
class CClientFxUser
{
	public:

		CClientFxUser();
		~CClientFxUser();
		CClientFxUser( const CClientFxUser& ) = delete;
		CClientFxUser& operator=( const CClientFxUser& ) = delete;

		void	Init( HOBJECT hObject, ModelId eModelId );
		void	OnModelKey( ArgList* pArgs );
		bool	OnServerMessage( ILTMessage_Read* pMsg );

	private:

		void	SetModel( ModelId eModelId );
		void	CreateAll();
		void	RemoveAll();
		void	CreateClientFX( int nIndex, CLIENTFX_LINK_NODE* pNode );
		void	SetVisible( CLIENTFX_LINK_NODE* pNode, bool bVisible );
		void	SetAllVisible( bool bVisible );
		CLIENTFX_LINK_NODE* GetNode( int nIndex );
		void	HandleCommand( int nArgs, const char* const* pArgs );

		CLIENTFX_LINK_NODE	m_ClientFX;
		HOBJECT				m_hObject;
		ModelId				m_eModelId;
};

// Message format, after SFX_CLIENTFXUSER_ID: uint8 model id.
// Server message: uint8 2, then a command string.
class CClientFxUserFX : public CSpecialFX
{
	public:

		CClientFxUserFX();

		virtual LTBOOL	Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg );
		virtual LTBOOL	CreateObject( ILTClient* pClientDE );
		virtual LTBOOL	Update() { return !m_bWantRemove; }
		virtual void	OnModelKey( HLOCALOBJ hObj, ArgList *pArgs );
		virtual LTBOOL	OnServerMessage( ILTMessage_Read *pMsg );
		virtual uint32	GetSFXID() { return SFX_CLIENTFXUSER_ID; }

	private:

		ModelId			m_eModelId;
		CClientFxUser	m_ClientFxUser;
};

#endif // __CLIENTFX_USER_FX_H__
