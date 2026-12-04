#include "StdAfx.h"
#include "IONode.h"
#include "PSets.h"
#include "TronPlayerObj.h"
#include "CommandMgr.h"
#include "ParsedMsg.h"
#include "MsgIDs.h"
#include "ServerUtilities.h"
#include "ServerSoundMgr.h"
#include "ModelButeMgr.h"
#include "VersionMgr.h"
#include <algorithm>
#include <vector>

// The retail PropTypes.txt has a prop type for the node, but retail takes the model from the ModelButes.txt
// record "IONode". Its skin 4 replaces skin 0 while the node has no ping.
#define IONODE_PROP_TYPE		"IONode_prop"
#define IONODE_MODEL			"IONode"
#define IONODE_OFF_SKIN			4
#define IONODE_ACTIVATE_TYPE	"Engage IONode"

// As retail, a node that the player engages closes when the player moves this far from the node.
#define IONODE_CLOSE_DIST		8.0f
#define IONODE_UPDATE_PERIOD	0.01f
#define IONODE_SOUND_RADIUS		1000.0f

BEGIN_CLASS(IONode)
	ADD_STRINGPROP(PingName, "")
	ADD_STRINGPROP(TriggerCommand, "")
	ADD_PSETS_PROP(PF_GROUP(2))
END_CLASS_DEFAULT(IONode, PropType, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(IONode)
CMDMGR_END_REGISTER_CLASS(IONode, PropType)

namespace
{
	std::vector<IONode*> s_aNodes;
}

IONode::IONode() : PropType()
{
	m_sPropType = IONODE_PROP_TYPE;
	m_byPSets = 0;
	m_bPinged = false;
	m_eState = kState_Off;
	m_vEngagerPos.Init();
	s_aNodes.push_back(this);
}

IONode::~IONode()
{
	s_aNodes.erase(std::remove(s_aNodes.begin(), s_aNodes.end(), this), s_aNodes.end());
}

int IONode::SetPing(const char* pszPingName, bool bOn)
{
	int nNodes = 0;
	for (IONode* pNode : s_aNodes)
	{
		if (stricmp(pNode->m_sPingName.c_str(), pszPingName) != 0)
			continue;
		pNode->m_bPinged = bOn;
		if (bOn && pNode->m_eState == kState_Off)
			pNode->SetState(kState_Ready);
		else if (!bOn && pNode->m_eState == kState_Ready)
			pNode->SetState(kState_Off);
		else
			pNode->UpdateCanActivate();
		++nNodes;
	}
	return nNodes;
}

void IONode::SendIOCamera(HCLIENT hClient, const CParsedMsg &cMsg)
{
	// As retail, the word after IOCAM is not read: a location turns the camera on.
	CAutoMessage cOut;
	cOut.Writeuint8(MID_IOCAM);
	if (cMsg.GetArgCount() < 3)
	{
		cOut.Writeuint8(0);
		g_pLTServer->SendToClient(cOut.Read(), hClient, MESSAGE_GUARANTEED);
		return;
	}

	HOBJECT hLocation = LTNULL;
	if (FindNamedObject(cMsg.GetArg(2), hLocation) != LT_OK || !hLocation)
	{
		g_pLTServer->CPrint("IOCAM: no object %s. The I/O node camera stays off.", cMsg.GetArg(2).c_str());
		return;
	}

	HOBJECT hTarget = LTNULL;
	if (cMsg.GetArgCount() > 3 && (FindNamedObject(cMsg.GetArg(3), hTarget) != LT_OK || !hTarget))
		g_pLTServer->CPrint("IOCAM: no target %s. The client does not draw the camera view.", cMsg.GetArg(3).c_str());

	LTVector vPos;
	LTRotation rRot;
	g_pLTServer->GetObjectPos(hLocation, &vPos);
	g_pLTServer->GetObjectRotation(hLocation, &rRot);

	cOut.Writeuint8(1);
	cOut.WriteLTVector(vPos);
	cOut.WriteLTRotation(rRot);
	cOut.WriteObject(hTarget);
	g_pLTServer->SendToClient(cOut.Read(), hClient, MESSAGE_GUARANTEED);
}

uint32 IONode::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadIONodeProps();
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			if (dwRet && (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP))
				SetupModel((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_UPDATE:
		{
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			Update();
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			Save((ILTMessage_Write*)pData);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = PropType::EngineMessageFn(messageID, pData, fData);
			Load((ILTMessage_Read*)pData);
			return dwRet;
		}

		default: break;
	}

	return PropType::EngineMessageFn(messageID, pData, fData);
}

void IONode::ReadIONodeProps()
{
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("PingName", &genProp) == LT_OK)
		m_sPingName = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("TriggerCommand", &genProp) == LT_OK)
		m_sTriggerCommand = genProp.m_String;
	HANDLE_READ_PSETS_PROPS(m_byPSets);
}

void IONode::SetupModel(ObjectCreateStruct *pStruct)
{
	ModelId eModel = g_pModelButeMgr->GetModelId(IONODE_MODEL);
	if (eModel == eModelIdInvalid)
	{
		g_pLTServer->CPrint("IONode %s: no model %s in ModelButes. The node keeps the prop type %s.",
			pStruct->m_Name, IONODE_MODEL, IONODE_PROP_TYPE);
		return;
	}
	SAFE_STRCPY(pStruct->m_Filename, g_pModelButeMgr->GetModelFilename(eModel));
	g_pModelButeMgr->CopySkinFilenames(eModel, 0, (char*)pStruct->m_SkinNames, MAX_CS_FILENAME_LEN + 1);
	g_pModelButeMgr->CopyRenderStyleFilenames(eModel, pStruct);
	const char* pszOffSkin = g_pModelButeMgr->GetSkinFilename(eModel, IONODE_OFF_SKIN);
	if (pszOffSkin && pszOffSkin[0])
		SAFE_STRCPY(pStruct->m_SkinNames[0], pszOffSkin);
}

void IONode::SetSkin(bool bOn)
{
	ModelId eModel = g_pModelButeMgr->GetModelId(IONODE_MODEL);
	if (eModel == eModelIdInvalid || !m_hObject)
		return;
	ObjectCreateStruct ocs;
	SAFE_STRCPY(ocs.m_Filename, g_pModelButeMgr->GetModelFilename(eModel));
	g_pModelButeMgr->CopySkinFilenames(eModel, 0, (char*)ocs.m_SkinNames, MAX_CS_FILENAME_LEN + 1);
	g_pModelButeMgr->CopyRenderStyleFilenames(eModel, &ocs);
	const char* pszOffSkin = g_pModelButeMgr->GetSkinFilename(eModel, IONODE_OFF_SKIN);
	if (!bOn && pszOffSkin && pszOffSkin[0])
		SAFE_STRCPY(ocs.m_SkinNames[0], pszOffSkin);
	g_pCommonLT->SetObjectFilenames(m_hObject, &ocs);
}

void IONode::PlayAnim(const char* pszAnim, bool bLoop)
{
	HMODELANIM hAnim = g_pLTServer->GetAnimIndex(m_hObject, const_cast<char*>(pszAnim));
	if (hAnim == INVALID_ANI)
	{
		g_pLTServer->CPrint("IONode %s: the model has no animation %s.", GetObjectName(m_hObject), pszAnim);
		return;
	}
	g_pLTServer->SetModelAnimation(m_hObject, hAnim);
	g_pLTServer->SetModelLooping(m_hObject, bLoop);
	g_pLTServer->ResetModelAnimation(m_hObject);
}

void IONode::PlaySound(const char* pszSound)
{
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pServerSoundMgr->PlaySoundFromPos(vPos, const_cast<char*>(pszSound), IONODE_SOUND_RADIUS, SOUNDPRIORITY_AI_LOW);
}

// The retail node has these animations and sounds:
// - Default, looped, before the first use and after Close.
// - Open and the sound IONode_open when the node engages, then Idle, looped.
// - Close and the sound IONode_close when the node closes.
void IONode::SetState(State eState)
{
	m_eState = eState;
	switch (eState)
	{
		case kState_Off:
			SetSkin(false);
			break;
		case kState_Ready:
			SetSkin(true);
			break;
		case kState_Opening:
			PlayAnim("Open", false);
			PlaySound("IONode_open");
			SetNextUpdate(IONODE_UPDATE_PERIOD);
			break;
		case kState_Open:
			PlayAnim("Idle", true);
			if (m_hEngager)
				g_pLTServer->GetObjectPos(m_hEngager, &m_vEngagerPos);
			break;
		case kState_Closing:
			PlayAnim("Close", false);
			PlaySound("IONode_close");
			SetNextUpdate(IONODE_UPDATE_PERIOD);
			break;
	}
	UpdateCanActivate();
}

bool IONode::Setup()
{
	m_ActivateTypeHandler.SetActivateType(IONODE_ACTIVATE_TYPE);
	if (!PropType::Setup())
		return false;

	// PropType::Setup applies the files of the prop type again. Retail uses the ModelButes files,
	// and the node is solid, but the prop type is not.
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_SOLID, FLAG_SOLID);
	m_eState = m_bPinged ? kState_Ready : kState_Off;
	SetSkin(m_bPinged);
	UpdateCanActivate();
	return true;
}

void IONode::UpdateCanActivate()
{
	if (!m_hObject)
		return;
	// As retail, the user flags also carry the permission sets of the node and the ring flag,
	// so the reticle shows the permission ring on the node.
	const uint32 dwMask = USRFLG_CAN_ACTIVATE | (0xffu << 13) | USRFLG_PSET_RING;
	uint32 dwFlags = ((uint32)m_byPSets << 13) | USRFLG_PSET_RING;
	if (m_bPinged && m_eState == kState_Ready)
		dwFlags |= USRFLG_CAN_ACTIVATE;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwFlags, dwMask);
}

bool IONode::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");
	static CParsedMsg::CToken s_cTok_CineActivate("CINEACTIVATE");
	static CParsedMsg::CToken s_cTok_CineDeactivate("CINEDEACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}

	// As retail, a cinematic engages the node without the ping and permission checks.
	if (cMsg.GetArg(0) == s_cTok_CineActivate)
	{
		g_pLTServer->CPrint("IONode %s: engaged by a cinematic.", GetObjectName(m_hObject));
		Engage(LTNULL);
		return true;
	}

	if (cMsg.GetArg(0) == s_cTok_CineDeactivate)
	{
		Close();
		return true;
	}

	return PropType::OnTrigger(hSender, cMsg);
}

void IONode::HandleActivate(HOBJECT hSender)
{
	if (!m_bPinged)
	{
		g_pLTServer->CPrint("IONode %s: no active ping %s. Use is ignored.", GetObjectName(m_hObject), m_sPingName.c_str());
		return;
	}

	CTronPlayerObj* pPlayer = static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer());
	if (!pPlayer)
		return;

	if ((pPlayer->GetPSets() & m_byPSets) != m_byPSets)
	{
		g_pLTServer->CPrint("IONode %s: the player has permission sets 0x%02x, the node needs 0x%02x. Use is refused.",
			GetObjectName(m_hObject), pPlayer->GetPSets(), m_byPSets);
		return;
	}

	g_pLTServer->CPrint("IONode %s: engaged for ping %s.", GetObjectName(m_hObject), m_sPingName.c_str());
	Engage(pPlayer->m_hObject);
}

void IONode::Engage(HOBJECT hEngager)
{
	m_hEngager = hEngager;
	SetState(kState_Opening);

	if (m_sTriggerCommand.empty())
		return;
	if (!g_pCmdMgr->IsValidCmd(m_sTriggerCommand.c_str()))
	{
		g_pLTServer->CPrint("IONode %s: invalid TriggerCommand %s", GetObjectName(m_hObject), m_sTriggerCommand.c_str());
		return;
	}
	g_pCmdMgr->Process(m_sTriggerCommand.c_str(), m_hObject, m_hObject);
}

void IONode::Close()
{
	m_hEngager = LTNULL;
	SetState(kState_Closing);
}

void IONode::Update()
{
	bool bAnimDone = (g_pLTServer->GetModelPlaybackState(m_hObject) & MS_PLAYDONE) != 0;
	switch (m_eState)
	{
		case kState_Opening:
			if (bAnimDone)
				SetState(kState_Open);
			break;

		case kState_Open:
		{
			if (!m_hEngager)
				return;
			LTVector vPos;
			g_pLTServer->GetObjectPos(m_hEngager, &vPos);
			if (vPos.DistSqr(m_vEngagerPos) > IONODE_CLOSE_DIST * IONODE_CLOSE_DIST)
				Close();
			break;
		}

		case kState_Closing:
			if (bAnimDone)
			{
				PlayAnim("Default", true);
				SetState(m_bPinged ? kState_Ready : kState_Off);
				return;
			}
			break;

		default:
			return;
	}
	SetNextUpdate(IONODE_UPDATE_PERIOD);
}

void IONode::Save(ILTMessage_Write *pMsg)
{
	pMsg->WriteString(m_sPingName.c_str());
	pMsg->WriteString(m_sTriggerCommand.c_str());
	pMsg->Writeuint8(m_byPSets);
	pMsg->Writebool(m_bPinged);
	pMsg->Writeuint8((uint8)m_eState);
	pMsg->WriteObject(m_hEngager);
	pMsg->WriteLTVector(m_vEngagerPos);
}

void IONode::Load(ILTMessage_Read *pMsg)
{
	char szBuf[1024];
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sPingName = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sTriggerCommand = szBuf;
	m_byPSets = pMsg->Readuint8();
	m_bPinged = pMsg->Readbool();
	m_eState = m_bPinged ? kState_Ready : kState_Off;
	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronIONodeState)
	{
		m_eState = (State)pMsg->Readuint8();
		m_hEngager = pMsg->ReadObject();
		m_vEngagerPos = pMsg->ReadLTVector();
	}

	switch (m_eState)
	{
		case kState_Off:		SetSkin(false); break;
		case kState_Ready:		SetSkin(true); break;
		case kState_Opening:	SetSkin(m_bPinged); PlayAnim("Open", false); break;
		case kState_Open:		SetSkin(m_bPinged); PlayAnim("Idle", true); break;
		case kState_Closing:	SetSkin(m_bPinged); PlayAnim("Close", false); break;
	}
	UpdateCanActivate();
	if (m_eState != kState_Off && m_eState != kState_Ready)
		SetNextUpdate(IONODE_UPDATE_PERIOD);
}
