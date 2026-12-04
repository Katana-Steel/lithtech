// SpectatorObject: a camera point for the spectators of a multiplayer light cycle world
// (retail OBJECT.LTO class SpectatorObject, ClassDef 0x102f8f98).

#include "StdAfx.h"
#include "SpectatorObject.h"
#include "MsgIDs.h"
#include "SFXMsgIds.h"
#include <algorithm>

BEGIN_CLASS(SpectatorObject)
	ADD_BOOLPROP(Primary, LTFALSE)
END_CLASS_DEFAULT(SpectatorObject, GameBase, NULL, NULL)

std::vector<SpectatorObject*> SpectatorObject::s_aSpectatorObjects;

SpectatorObject::SpectatorObject() : GameBase()
{
	m_vRotationEuler.Init();
	m_bPrimary = false;
}

SpectatorObject::~SpectatorObject()
{
	s_aSpectatorObjects.erase(std::remove(s_aSpectatorObjects.begin(), s_aSpectatorObjects.end(), this), s_aSpectatorObjects.end());
}

SpectatorObject* SpectatorObject::GetDefault()
{
	SpectatorObject* pDefault = LTNULL;
	for (SpectatorObject* pObject : s_aSpectatorObjects)
	{
		if (pObject->m_bPrimary || !pDefault || !pDefault->m_bPrimary)
			pDefault = pObject;
	}
	return pDefault;
}

uint32 SpectatorObject::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);

	switch (messageID)
	{
		case MID_PRECREATE:
			if (pData && fData == PRECREATE_WORLDFILE)
				ReadProp();
			break;

		// Retail saves nothing: after a load, the point is not Primary and has no rotation.
		case MID_INITIALUPDATE:
			g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_FORCECLIENTUPDATE, FLAGMASK_ALL);
			SendClientInfo();
			s_aSpectatorObjects.push_back(this);
			break;

		default: break;
	}

	return dwRet;
}

void SpectatorObject::ReadProp()
{
	g_pLTServer->GetPropRotationEuler("Rotation", &m_vRotationEuler);

	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("Primary", &genProp) == LT_OK)
		m_bPrimary = !!genProp.m_Bool;
}

// The SFX message has only the Primary bit. The update to all clients also has the rotation.
void SpectatorObject::SendClientInfo()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(SFX_SPECTATOROBJECT_ID);
	cMsg.Writebool(m_bPrimary);
	g_pLTServer->SetObjectSFXMessage(m_hObject, cMsg.Read());

	CAutoMessage cUpdate;
	cUpdate.Writeuint8(MID_SFX_MESSAGE);
	cUpdate.Writeuint8(SFX_SPECTATOROBJECT_ID);
	cUpdate.WriteObject(m_hObject);
	cUpdate.Writebool(m_bPrimary);
	cUpdate.WriteLTVector(m_vRotationEuler);
	g_pLTServer->SendToClient(cUpdate.Read(), LTNULL, MESSAGE_GUARANTEED);
}
