#include "StdAfx.h"
#include "InfoString.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "PlayerObj.h"
#include "SurfaceFunctions.h"
#include "MsgIDs.h"

BEGIN_CLASS(InfoString)
	ADD_LONGINTPROP(ID, 0)
	ADD_VECTORPROP_VAL_FLAG(Dims, 10.0f, 10.0f, 10.0f, PF_DIMS)
END_CLASS_DEFAULT_FLAGS(InfoString, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( InfoString )
	CMDMGR_ADD_MSG( ID, 2, NULL, "ID <string id>" )
CMDMGR_END_REGISTER_CLASS( InfoString, GameBase )

InfoString::InfoString() : GameBase(OT_NORMAL)
{
	m_nStringID = 0;
	m_vDims.Init(10.0f, 10.0f, 10.0f);
}

uint32 InfoString::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
				ReadProp((ObjectCreateStruct*)pData);
			break;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			UpdateFlags();
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
			ILTMessage_Write* pMsg = (ILTMessage_Write*)pData;
			pMsg->Writeuint32(m_nStringID);
			pMsg->WriteLTVector(m_vDims);
			break;
		}

		case MID_LOADOBJECT:
		{
			ILTMessage_Read* pMsg = (ILTMessage_Read*)pData;
			m_nStringID = pMsg->Readuint32();
			m_vDims = pMsg->ReadLTVector();
			// The engine does not save the dims.
			UpdateFlags();
			break;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void InfoString::ReadProp(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	if( g_pLTServer->GetPropGeneric("ID", &genProp) == LT_OK ) m_nStringID = (uint32)genProp.m_Long;
	if( g_pLTServer->GetPropGeneric("Dims", &genProp) == LT_OK ) m_vDims = genProp.m_Vec;

	// Not visible and not solid: only rays hit it.
	pStruct->m_Flags |= FLAG_RAYHIT | FLAG_FORCECLIENTUPDATE;
	pStruct->m_Flags2 |= FLAG2_SERVERDIMS;
}

void InfoString::UpdateFlags()
{
	g_pPhysicsLT->SetObjectDims(m_hObject, &m_vDims, 0);

	// As retail: the invisible surface, so impacts and footsteps ignore the box.
	uint32 dwSurface = SurfaceToUserFlag(ST_INVISIBLE);
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwSurface | (m_nStringID ? USRFLG_INFO_STRING : 0), dwSurface | USRFLG_INFO_STRING);
}

bool InfoString::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_ID("ID");

	if( cMsg.GetArg(0) == s_cTok_ID && cMsg.GetArgCount() > 1 )
	{
		m_nStringID = (uint32)atoi(cMsg.GetArg(1).c_str());
		UpdateFlags();
		return true;
	}

	return GameBase::OnTrigger(hSender, cMsg);
}

// The client asks for the string id when the crosshair is on the box.
uint32 InfoString::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	if( pMsg->Readuint32() != MID_QUERY_TARGET_PROPERTIES )
		return GameBase::ObjectMessageFn(hSender, pMsg);

	CPlayerObj* pPlayer = IsPlayer(hSender) ? (CPlayerObj*)g_pLTServer->HandleToObject(hSender) : LTNULL;
	if( !pPlayer || !m_nStringID )
		return LT_OK;

	bool bWanted = false;
	uint8 nProps = pMsg->Readuint8();
	for( uint8 i = 0; i < nProps; ++i )
	{
		if( pMsg->Readuint8() == TARGET_PROP_STRING_OVERRIDE )
			bWanted = true;
	}
	if( !bWanted )
		return LT_OK;

	CAutoMessage cProps;
	cProps.Writeuint8(TARGET_PROP_STRING_OVERRIDE);
	cProps.Writeuint32(m_nStringID);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_QUERY_TARGET_PROPERTIES);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(1);
	cMsg.WriteMessage(cProps.Read());
	g_pLTServer->SendToClient(cMsg.Read(), pPlayer->GetClient(), MESSAGE_GUARANTEED);
	return LT_OK;
}
