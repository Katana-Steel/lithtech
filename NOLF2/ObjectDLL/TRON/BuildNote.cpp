// BuildNote: a Tron build note in the world (retail OBJECT.LTO class BuildNote).

#include "StdAfx.h"
#include "BuildNote.h"
#include "TronPlayerObj.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "AIUtils.h"

BEGIN_CLASS(BuildNote)
	ADD_STRINGPROP(NoteName, "")
END_CLASS_DEFAULT(BuildNote, GameBase, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(BuildNote)
CMDMGR_END_REGISTER_CLASS(BuildNote, GameBase)

namespace
{
	// Retail dims. The activation ray must hit them.
	const LTVector kvBuildNoteDims(10.0f, 40.0f, 10.0f);

	// A level can put a note on a platform, a bridge or an archive bin. Those floors are objects.
	bool FloorFilterFn(HOBJECT hObj, void *pUserData)
	{
		return hObj != (HOBJECT)pUserData && !IsCharacter(hObj);
	}
}

BuildNote::BuildNote() : GameBase()
{
	m_bHidden = false;
}

// An ObjectRemover of the level can remove the note. Its effect must go with it.
BuildNote::~BuildNote()
{
	if (m_hBaseFX)
		g_pLTServer->RemoveObject(m_hBaseFX);
}

uint32 BuildNote::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadProp((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			// The engine does not save the dims.
			g_pPhysicsLT->SetObjectDims(m_hObject, const_cast<LTVector*>(&kvBuildNoteDims), 0);
			if (fData != INITIALUPDATE_SAVEGAME)
			{
				MoveToFloor();
				SetHidden(false);
			}
			SetNextUpdate(UPDATE_NEVER);
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
			Save((ILTMessage_Write*)pData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_LOADOBJECT:
		{
			Load((ILTMessage_Read*)pData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void BuildNote::ReadProp(ObjectCreateStruct *pData)
{
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("NoteName", &genProp) == LT_OK)
		m_sNoteName = genProp.m_String;
	if (m_sNoteName.empty())
		g_pLTServer->CPrint("BuildNote %s: no NoteName. The player gets no note from it.", pData->m_Name);

	// The activation ray of the client ignores a non-solid object. The player walks through the note.
	pData->m_Flags |= FLAG_RAYHIT | FLAG_SOLID | FLAG_CLIENTNONSOLID | FLAG_FORCECLIENTUPDATE;
	pData->m_Flags2 |= FLAG2_SERVERDIMS;
}

// Retail puts the note on the floor under its level position.
void BuildNote::MoveToFloor()
{
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos;
	IQuery.m_To = vPos - LTVector(0.0f, 10000.0f, 0.0f);
	IQuery.m_Flags = INTERSECT_HPOLY | INTERSECT_OBJECTS | IGNORE_NONSOLID;
	IQuery.m_FilterFn = FloorFilterFn;
	IQuery.m_pUserData = m_hObject;

	if (!g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		g_pLTServer->CPrint("BuildNote %s: no floor under the note. It stays where the level put it.", GetObjectName(m_hObject));
		return;
	}

	vPos.y = IInfo.m_Point.y + kvBuildNoteDims.y + 0.1f;
	g_pLTServer->SetObjectPos(m_hObject, &vPos);
}

void BuildNote::SetHidden(bool bHidden)
{
	m_bHidden = bHidden;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, bHidden ? 0 : USRFLG_CAN_ACTIVATE, USRFLG_CAN_ACTIVATE);

	if (bHidden)
	{
		if (m_hBaseFX)
			g_pLTServer->RemoveObject(m_hBaseFX);
		m_hBaseFX = LTNULL;
		return;
	}
	if (m_hBaseFX)
		return;

	HCLASS hClass = g_pLTServer->GetClass("SpecialFX");
	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	g_pLTServer->GetObjectPos(m_hObject, &ocs.m_Pos);
	g_pLTServer->GetObjectRotation(m_hObject, &ocs.m_Rotation);
	BaseClass* pFX = hClass ? (BaseClass*)g_pLTServer->CreateObjectProps(hClass, &ocs, "FxName WORLDS_buildnote_base;Loop 1;SmoothShutdown 0") : LTNULL;
	if (!pFX)
	{
		g_pLTServer->CPrint("BuildNote %s: cannot create the WORLDS_buildnote_base effect.", GetObjectName(m_hObject));
		return;
	}
	m_hBaseFX = pFX->m_hObject;
}

bool BuildNote::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");
	static CParsedMsg::CToken s_cTok_Hidden("HIDDEN");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Hidden && cMsg.GetArgCount() > 1)
		SetHidden(IsTrueChar(*cMsg.GetArg(1)));

	return GameBase::OnTrigger(hSender, cMsg);
}

void BuildNote::HandleActivate(HOBJECT hSender)
{
	if (m_bHidden || !IsPlayer(hSender))
		return;

	CTronPlayerObj* pPlayer = (CTronPlayerObj*)g_pLTServer->HandleToObject(hSender);
	if (!pPlayer || pPlayer->IsDead())
		return;

	// The player gives the build points and sends the note to the client.
	char szMsg[160];
	LTSNPrintF(szMsg, sizeof(szMsg), "ACQUIRENOTE %s", m_sNoteName.c_str());
	SendTriggerMsgToObject(this, hSender, LTFALSE, szMsg);

	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, 0, USRFLG_CAN_ACTIVATE);
	if (m_hBaseFX)
		g_pLTServer->RemoveObject(m_hBaseFX);
	m_hBaseFX = LTNULL;

	LTVector vPos;
	LTRotation rRot;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	PlayClientFX("WORLDS_buildnote_remove", LTNULL, &vPos, &rRot, 0);

	g_pLTServer->RemoveObject(m_hObject);
}

void BuildNote::Save(ILTMessage_Write *pMsg)
{
	pMsg->WriteString(m_sNoteName.c_str());
	SAVE_bool(m_bHidden);
	SAVE_HOBJECT(m_hBaseFX);
}

void BuildNote::Load(ILTMessage_Read *pMsg)
{
	char szName[128];
	pMsg->ReadString(szName, sizeof(szName));
	m_sNoteName = szName;
	LOAD_bool(m_bHidden);
	LOAD_HOBJECT(m_hBaseFX);
}
