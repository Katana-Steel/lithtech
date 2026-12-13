// ----------------------------------------------------------------------- //
//
// MODULE  : ClientFXAndActivateTypeFX.h
//
// PURPOSE : Client side of a Tron prop with a model, the ClientFX of its
//           model and an activate type (for example the SecRezzer console)
//
// ----------------------------------------------------------------------- //

#ifndef __CLIENTFX_AND_ACTIVATETYPE_FX_H__
#define __CLIENTFX_AND_ACTIVATETYPE_FX_H__

#include "SpecialFX.h"
#include "ActivateObjectFX.h"
#include "ClientFXMgr.h"
#include "ModelButeMgr.h"

// Message format, after SFX_CLIENTFXANDACTIVATETYPE_ID:
//   uint8 model id (eModelIdInvalid for no ClientFX), then the data of
//   CActivateTypeHandler::WriteActivateTypeMsg().
// The ClientFX of the model start hidden. The model keys SHOW_ATTACHFX n,
// HIDE_ATTACHFX n and RESET_ATTACHFX change them. The model key FX plays a ClientFX once.
class CClientFXAndActivateTypeFX : public CSpecialFX
{
	public:

		CClientFXAndActivateTypeFX();
		~CClientFXAndActivateTypeFX();
		CClientFXAndActivateTypeFX& operator=(const CClientFXAndActivateTypeFX&)=delete;

		virtual LTBOOL	Init( HLOCALOBJ hServObj, ILTMessage_Read *pMsg );
		virtual LTBOOL	CreateObject( ILTClient* pClientDE );
		virtual LTBOOL	Update() { return !m_bWantRemove; }
		virtual void	OnModelKey( HLOCALOBJ hObj, ArgList *pArgs );
		virtual LTBOOL	OnServerMessage( ILTMessage_Read *pMsg );
		virtual uint32	GetSFXID() { return SFX_CLIENTFXANDACTIVATETYPE_ID; }

	private:

		void	CreateAttachClientFX();
		void	RemoveAttachClientFX();
		void	SetAttachClientFXVisible( int nIndex, bool bVisible );

		ModelId					m_eModelId;
		CLIENTFX_LINK_NODE		m_AttachClientFX;
		CActivateObjectHandler	m_ActivateObjectHandler;
};

#endif // __CLIENTFX_AND_ACTIVATETYPE_FX_H__
