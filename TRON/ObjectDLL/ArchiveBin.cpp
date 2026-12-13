#include "StdAfx.h"
#include "ArchiveBin.h"
#include "PSets.h"
#include "TronPlayerObj.h"
#include "CommandMgr.h"
#include "ParsedMsg.h"
#include "ModelButeMgr.h"
#include "VersionMgr.h"
#include "ServerSoundMgr.h"
#include "TronItem.h"
#include "ObjectMsgs.h"

// The retail ActivateTypes.txt has the HUD text.
#define ARCHIVEBIN_ACTIVATE_TYPE "Open Archivebin"

// Retail CRES string: "You do not have enough energy to complete this transfer."
#define ARCHIVEBIN_INSUFFICIENT_ENERGY_STRING 3803

#define ADD_ARCHIVEBIN_ITEM_PROPS(n) \
	ADD_STRINGPROP(Type##n, "<none>") \
	ADD_STRINGPROP(SubroutineName##n, "<none>") \
	ADD_STRINGPROP(SubroutineBuild##n, "<none>") \
	ADD_STRINGPROP(SubroutineCondition##n, "<none>") \
	ADD_STRINGPROP(ProceduralName##n, "<none>") \
	ADD_LONGINTPROP(PSetNumber##n, 0) \
	ADD_STRINGPROP(PrimitiveName##n, "<none>") \
	ADD_STRINGPROP(EmailName##n, "<none>") \
	ADD_STRINGPROP(HelpFile##n, "<none>") \
	ADD_STRINGPROP(CustomCmdName##n, "<none>") \
	ADD_STRINGPROP(CustomCmd##n, "<none>") \
	ADD_REALPROP(Cost##n, 0.0f) \
	ADD_STRINGPROP(OnWithdraw##n, "")

BEGIN_CLASS(ArchiveBin)
	ADD_STRINGPROP(ModelTemplate, "ArchiveBin_1")
	ADD_REALPROP(Radius, 300.0f)
	ADD_BOOLPROP(StartCompressed, LTTRUE)
	ADD_STRINGPROP(OnUseCmd, "")
	ADD_STRINGPROP(InvalidPSetCommand, "")
	ADD_PSETS_PROP(PF_GROUP(2))
	ADD_ARCHIVEBIN_ITEM_PROPS(1)
	ADD_ARCHIVEBIN_ITEM_PROPS(2)
	ADD_ARCHIVEBIN_ITEM_PROPS(3)
	ADD_ARCHIVEBIN_ITEM_PROPS(4)
	ADD_ARCHIVEBIN_ITEM_PROPS(5)
	ADD_ARCHIVEBIN_ITEM_PROPS(6)
END_CLASS_DEFAULT(ArchiveBin, Prop, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(ArchiveBin)
CMDMGR_END_REGISTER_CLASS(ArchiveBin, Prop)

BEGIN_CLASS(Berry)
END_CLASS_DEFAULT_FLAGS(Berry, GameBase, NULL, NULL, CF_HIDDEN)

CMDMGR_BEGIN_REGISTER_CLASS(Berry)
CMDMGR_END_REGISTER_CLASS(Berry, GameBase)

namespace
{
	std::string ReadStringProp(const char* pszName, int nItem)
	{
		char szProp[64];
		sprintf(szProp, "%s%d", pszName, nItem);
		GenericProp genProp;
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) != LT_OK)
			return "";
		if (stricmp(genProp.m_String, "<none>") == 0)
			return "";
		return genProp.m_String;
	}

	void WriteItemString(ILTMessage_Write *pMsg, const std::string &s)
	{
		pMsg->WriteString(s.c_str());
	}

	std::string ReadItemString(ILTMessage_Read *pMsg)
	{
		char szBuf[1024];
		pMsg->ReadString(szBuf, sizeof(szBuf));
		return szBuf;
	}
}

ArchiveBin::ArchiveBin() : Prop()
{
	m_byPSets = 0;
	m_fRadius = 300.0f;
	m_bCheckContentModels = false;
	for (Item &item : m_aItems)
	{
		item.nPSet = 0;
		item.fCost = 0.0f;
		item.bWithdrawn = false;
		item.nFalseCondition = 0;
	}
}

ArchiveBin::~ArchiveBin()
{
}

uint32 ArchiveBin::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadArchiveBinProps((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			Save((ILTMessage_Write*)pData);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = Prop::EngineMessageFn(messageID, pData, fData);
			Load((ILTMessage_Read*)pData);
			m_bCheckContentModels = true;
			SetNextUpdate(UPDATE_NEXT_FRAME);
			return dwRet;
		}

		case MID_UPDATE:
		{
			// The restored attachments exist only after all objects are loaded, so check here and not in Load.
			if (m_bCheckContentModels)
			{
				m_bCheckContentModels = false;
				g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_LONG_ACTIVATION, USRFLG_LONG_ACTIVATION);
				g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, 0, FLAG_CLIENTNONSOLID);
				m_dwFlags &= ~FLAG_CLIENTNONSOLID;
				UpdateActivateFlag();
				SetPSetUserFlags();
				char szName[128];
				sprintf(szName, "%s_Frame", GetObjectName(m_hObject));
				ObjArray<HOBJECT, 1> objArray;
				g_pLTServer->FindNamedObjects(szName, objArray);
				if (objArray.NumObjects() == 0)
				{
					g_pLTServer->CPrint("ArchiveBin %s: the save has no frame and berries (older save). They are created now.",
						GetObjectName(m_hObject));
					CreateContentModels();
				}
			}
			break;
		}

		default: break;
	}

	return Prop::EngineMessageFn(messageID, pData, fData);
}

// Retail ArchiveBin is a GameBase with no damage. Prop would remove a bin that a disc kills,
// and the frame and the berries would stay in the air.
uint32 ArchiveBin::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	uint32 messageID = pMsg->Readuint32();
	pMsg->SeekTo(0);
	if (messageID == MID_DAMAGE)
		return 0;
	return Prop::ObjectMessageFn(hSender, pMsg);
}

void ArchiveBin::ReadArchiveBinProps(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;

	std::string sTemplate = "ArchiveBin_1";
	if (g_pLTServer->GetPropGeneric("ModelTemplate", &genProp) == LT_OK && genProp.m_String[0])
		sTemplate = genProp.m_String;

	ModelId eModel = g_pModelButeMgr->GetModelId(sTemplate.c_str());
	if (eModel == eModelIdInvalid)
	{
		g_pLTServer->CPrint("ArchiveBin %s: unknown model template %s.", pStruct->m_Name, sTemplate.c_str());
	}
	else
	{
		SAFE_STRCPY(pStruct->m_Filename, g_pModelButeMgr->GetModelFilename(eModel));
		g_pModelButeMgr->CopySkinFilenames(eModel, 0, (char*)pStruct->m_SkinNames, MAX_CS_FILENAME_LEN + 1);
		g_pModelButeMgr->CopyRenderStyleFilenames(eModel, pStruct);
	}

	if (g_pLTServer->GetPropGeneric("OnUseCmd", &genProp) == LT_OK)
		m_sOnUseCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("InvalidPSetCommand", &genProp) == LT_OK)
		m_sInvalidPSetCmd = genProp.m_String;

	if (g_pLTServer->GetPropGeneric("Radius", &genProp) == LT_OK)
		m_fRadius = genProp.m_Float;

	HANDLE_READ_PSETS_PROPS(m_byPSets);

	for (int i = 0; i < ARCHIVEBIN_MAX_ITEMS; ++i)
	{
		Item &item = m_aItems[i];
		int nItem = i + 1;
		item.sType = ReadStringProp("Type", nItem);
		item.sOnWithdraw = ReadStringProp("OnWithdraw", nItem);
		item.sBuild = ReadStringProp("SubroutineBuild", nItem);
		item.sCondition = ReadStringProp("SubroutineCondition", nItem);
		item.sCustomCmd = ReadStringProp("CustomCmd", nItem);

		if (stricmp(item.sType.c_str(), "Subroutine") == 0)
			item.sName = ReadStringProp("SubroutineName", nItem);
		else if (stricmp(item.sType.c_str(), "Procedural") == 0)
			item.sName = ReadStringProp("ProceduralName", nItem);
		else if (stricmp(item.sType.c_str(), "Primitive") == 0)
			item.sName = ReadStringProp("PrimitiveName", nItem);
		else if (stricmp(item.sType.c_str(), "Email") == 0)
			item.sName = ReadStringProp("EmailName", nItem);
		else if (stricmp(item.sType.c_str(), "HelpFile") == 0)
			item.sName = ReadStringProp("HelpFile", nItem);
		else if (stricmp(item.sType.c_str(), "Custom") == 0)
			item.sName = ReadStringProp("CustomCmdName", nItem);

		char szProp[32];
		sprintf(szProp, "PSetNumber%d", nItem);
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) == LT_OK)
			item.nPSet = (int)genProp.m_Long;
		sprintf(szProp, "Cost%d", nItem);
		if (g_pLTServer->GetPropGeneric(szProp, &genProp) == LT_OK)
			item.fCost = genProp.m_Float;
	}
	RollFalseConditions();
}

void ArchiveBin::RollFalseConditions()
{
	for (Item &item : m_aItems)
		item.nFalseCondition = RollTronItemFalseCondition(TronItemConditionIndex(item.sCondition));
}

bool ArchiveBin::Setup()
{
	m_dwFlags |= FLAG_VISIBLE | FLAG_SOLID | FLAG_RAYHIT;
	// Prop makes a prop lighter than the player non-solid on the client. Retail bins are solid: the player stands on them.
	m_dwFlags &= ~FLAG_CLIENTNONSOLID;
	m_dwUsrFlgs |= USRFLG_CAN_ACTIVATE | USRFLG_LONG_ACTIVATION;
	m_ActivateTypeHandler.SetActivateType(ARCHIVEBIN_ACTIVATE_TYPE);
	if (!Prop::Setup())
		return false;
	m_damage.SetCanDamage(LTFALSE);

	UpdateActivateFlag();
	SetPSetUserFlags();
	CreateContentModels();
	return true;
}

// As retail, the client reads the permission sets of the bin from its user flags. It shows them
// in the ring around the reticle and warns the player who does not have them.
void ArchiveBin::SetPSetUserFlags()
{
	const uint32 dwPSetMask = (0xffu << 13) | USRFLG_PSET_RING;
	const uint32 dwPSetFlags = ((uint32)m_byPSets << 13) | USRFLG_PSET_RING;
	m_dwUsrFlgs = (m_dwUsrFlgs & ~dwPSetMask) | dwPSetFlags;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwPSetFlags, dwPSetMask);
}

// The retail bin shows its frame and one berry for each item, in the sockets of its model.
void ArchiveBin::CreateContentModels()
{
	char szName[128];
	sprintf(szName, "%s_Frame", GetObjectName(m_hObject));
	CreateAttachedModel("ArchiveBin_Frame", "Frame", szName);

	for (int i = 0; i < ARCHIVEBIN_MAX_ITEMS; ++i)
	{
		const Item &item = m_aItems[i];
		if (item.sType.empty() || item.bWithdrawn)
			continue;

		const char* pszTemplate = "Berry";
		if (stricmp(item.sType.c_str(), "Subroutine") == 0)
			pszTemplate = "SubroutineBerry";
		else if (stricmp(item.sType.c_str(), "Permission Set") == 0)
			pszTemplate = "PSetBerry";
		else if (stricmp(item.sType.c_str(), "Email") == 0)
			pszTemplate = "DocumentBerry";

		char szSocket[16];
		sprintf(szSocket, "Socket%d", i + 1);
		GetBerryName(i, szName, sizeof(szName));
		CreateAttachedModel(pszTemplate, szSocket, szName);
	}
}

HOBJECT ArchiveBin::CreateAttachedModel(const char* pszTemplate, const char* pszSocket, const char* pszName)
{
	ModelId eModel = g_pModelButeMgr->GetModelId(pszTemplate);
	if (eModel == eModelIdInvalid)
	{
		g_pLTServer->CPrint("ArchiveBin %s: unknown model template %s. The bin shows no %s.",
			GetObjectName(m_hObject), pszTemplate, pszTemplate);
		return LTNULL;
	}

	ObjectCreateStruct theStruct;
	INIT_OBJECTCREATESTRUCT(theStruct);
	theStruct.m_ObjectType = OT_MODEL;
	theStruct.m_Flags = FLAG_VISIBLE | FLAG_GOTHRUWORLD;
	theStruct.m_Flags2 = FLAG2_DYNAMICDIRLIGHT;
	g_pLTServer->GetObjectPos(m_hObject, &theStruct.m_Pos);
	g_pLTServer->GetObjectRotation(m_hObject, &theStruct.m_Rotation);
	SAFE_STRCPY(theStruct.m_Name, pszName);
	SAFE_STRCPY(theStruct.m_Filename, g_pModelButeMgr->GetModelFilename(eModel));
	g_pModelButeMgr->CopySkinFilenames(eModel, 0, (char*)theStruct.m_SkinNames, MAX_CS_FILENAME_LEN + 1);
	g_pModelButeMgr->CopyRenderStyleFilenames(eModel, &theStruct);

	HCLASS hClass = g_pLTServer->GetClass("Berry");
	LPBASECLASS pModel = g_pLTServer->CreateObject(hClass, &theStruct);
	if (!pModel)
	{
		g_pLTServer->CPrint("ArchiveBin %s: cannot create the %s model.", GetObjectName(m_hObject), pszTemplate);
		return LTNULL;
	}

	LTVector vOffset(0.0f, 0.0f, 0.0f);
	LTRotation rOffset;
	HATTACHMENT hAttachment;
	if (g_pLTServer->CreateAttachment(m_hObject, pModel->m_hObject, pszSocket, &vOffset, &rOffset, &hAttachment) != LT_OK)
	{
		g_pLTServer->CPrint("ArchiveBin %s: the model has no socket %s. The %s model is removed.",
			GetObjectName(m_hObject), pszSocket, pszTemplate);
		g_pLTServer->RemoveObject(pModel->m_hObject);
		return LTNULL;
	}

	return pModel->m_hObject;
}

void ArchiveBin::GetBerryName(int nItem, char* pBuf, size_t nBufLen)
{
	snprintf(pBuf, nBufLen, "%s_Berry%d", GetObjectName(m_hObject), nItem + 1);
}

void ArchiveBin::RemoveBerry(int nItem)
{
	char szName[128];
	GetBerryName(nItem, szName, sizeof(szName));

	ObjArray<HOBJECT, 1> objArray;
	g_pLTServer->FindNamedObjects(szName, objArray);
	if (objArray.NumObjects() == 0)
		return;

	HOBJECT hBerry = objArray.GetObject(0);
	HATTACHMENT hAttachment;
	if (g_pLTServer->FindAttachment(m_hObject, hBerry, &hAttachment) == LT_OK)
		g_pLTServer->RemoveAttachment(hAttachment);
	g_pLTServer->RemoveObject(hBerry);
}

bool ArchiveBin::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");

	if (cMsg.GetArg(0) == s_cTok_Activate)
	{
		HandleActivate(hSender);
		return true;
	}

	return Prop::OnTrigger(hSender, cMsg);
}

void ArchiveBin::HandleActivate(HOBJECT hSender)
{
	CTronPlayerObj* pPlayer = static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer());
	if (!pPlayer)
		return;

	if ((pPlayer->GetPSets() & m_byPSets) != m_byPSets)
	{
		g_pLTServer->CPrint("ArchiveBin %s: the player has permission sets 0x%02x, the bin needs 0x%02x. Use is refused.",
			GetObjectName(m_hObject), pPlayer->GetPSets(), m_byPSets);
		if (!m_sInvalidPSetCmd.empty() && g_pCmdMgr->IsValidCmd(m_sInvalidPSetCmd.c_str()))
			g_pCmdMgr->Process(m_sInvalidPSetCmd.c_str(), m_hObject, hSender);
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "ArchiveBinInvalidPSet");
		return;
	}

	if (!m_sOnUseCmd.empty() && g_pCmdMgr->IsValidCmd(m_sOnUseCmd.c_str()))
		g_pCmdMgr->Process(m_sOnUseCmd.c_str(), m_hObject, hSender);

	ShowWindow(true);
}

bool ArchiveBin::IsEmpty() const
{
	for (const Item &item : m_aItems)
	{
		if (!item.sType.empty() && !item.bWithdrawn)
			return false;
	}
	return true;
}

// Sends the download window with one entry for each of the six slots. As retail, the client
// times the download and reports each finished slot. The server pays and gives the item then.
void ArchiveBin::ShowWindow(bool bShow)
{
	if (bShow && IsEmpty())
	{
		g_pLTServer->CPrint("ArchiveBin %s: the bin is empty. No download window.", GetObjectName(m_hObject));
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "Empty_archloop_01", 600.0f, SOUNDPRIORITY_MISC_MEDIUM);
		return;
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.Writeuint8(bShow ? LTTRUE : LTFALSE);
	if (bShow)
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "Interface\\snd\\archive_up.wav", m_fRadius, SOUNDPRIORITY_MISC_MEDIUM);
		cMsg.Writeuint8(LTFALSE);
		cMsg.Writeuint8(kDecisionWindow_ArchiveBin);
		const VirusScanView view = RollVirusScanView(static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer()), GetObjectName(m_hObject));
		for (const Item &item : m_aItems)
		{
			bool bPresent = !item.sType.empty() && !item.bWithdrawn;
			cMsg.Writeuint8(bPresent ? 1 : 0);
			if (!bPresent)
				continue;
			cMsg.WriteString(item.sType.c_str());
			cMsg.WriteString(item.sName.c_str());
			cMsg.Writeuint8(TronItemBuildIndex(item.sBuild));
			cMsg.Writeuint8(GetShownTronItemCondition(view, item.sType, item.sCondition, item.nFalseCondition));
			cMsg.Writeuint8((uint8)item.nPSet);
			cMsg.Writefloat(item.fCost);
		}
		cMsg.WriteObject(m_hObject);
		cMsg.Writefloat(m_fRadius);
	}
	else
	{
		cMsg.WriteObject(m_hObject);
	}
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

// nCode 0 to 5: the client finished the download of that slot.
// kArchiveBinClose*: the window closed.
void ArchiveBin::HandleChoose(uint8 nCode)
{
	if (nCode < ARCHIVEBIN_MAX_ITEMS)
	{
		CTronPlayerObj* pPlayer = static_cast<CTronPlayerObj*>(g_pCharacterMgr->FindPlayer());
		if (pPlayer)
			Withdraw(nCode, pPlayer);
		return;
	}

	// 0xfc: the client closed the window because each download is done.
	if (nCode != kArchiveBinCloseDone)
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "Interface\\snd\\archive_dn.wav", m_fRadius, SOUNDPRIORITY_MISC_MEDIUM);
}

void ArchiveBin::Withdraw(int nItem, CTronPlayerObj* pPlayer)
{
	Item &item = m_aItems[nItem];
	if (item.sType.empty() || item.bWithdrawn)
	{
		g_pLTServer->CPrint("ArchiveBin %s: the client finished slot %d, but the slot is empty.", GetObjectName(m_hObject), nItem + 1);
		return;
	}

	CDestructible* pDamage = pPlayer->GetDestructible();
	if (pDamage->GetEnergy() < item.fCost)
	{
		g_pLTServer->CPrint("ArchiveBin %s: item %d (%s) costs %.0f energy, the player has %.0f. The item stays in the bin.",
			GetObjectName(m_hObject), nItem + 1, item.sType.c_str(), item.fCost, pDamage->GetEnergy());
		return;
	}

	Item download = item;
	RollVirusScanInfection(pPlayer, download.sType, download.sName, download.sCondition, GetObjectName(m_hObject));
	if (!GiveItem(download, pPlayer->m_hObject))
		return;

	pDamage->SetEnergy(pDamage->GetEnergy() - item.fCost);
	item.bWithdrawn = true;
	RemoveBerry(nItem);
	g_pLTServer->CPrint("ArchiveBin %s: downloaded item %d (%s %s) for %.0f energy.",
		GetObjectName(m_hObject), nItem + 1, item.sType.c_str(), item.sName.c_str(), item.fCost);

	if (IsEmpty())
		UpdateActivateFlag();

	if (!item.sOnWithdraw.empty() && g_pCmdMgr->IsValidCmd(item.sOnWithdraw.c_str()))
		g_pCmdMgr->Process(item.sOnWithdraw.c_str(), m_hObject, pPlayer->m_hObject);
}

// Retail: an empty bin cannot be activated, so the player sees no prompt on it.
void ArchiveBin::UpdateActivateFlag()
{
	uint32 dwFlag = IsEmpty() ? 0 : USRFLG_CAN_ACTIVATE;
	m_dwUsrFlgs = (m_dwUsrFlgs & ~USRFLG_CAN_ACTIVATE) | dwFlag;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwFlag, USRFLG_CAN_ACTIVATE);
}

bool ArchiveBin::GiveItem(Item &item, HOBJECT hPlayer)
{
	char szMsg[256];
	const char* pszType = item.sType.c_str();

	if (stricmp(pszType, "Permission Set") == 0)
		sprintf(szMsg, "ACQUIREPSET %d", item.nPSet);
	else if (stricmp(pszType, "Subroutine") == 0)
		sprintf(szMsg, "ACQUIRESUB %s %s %s", item.sName.c_str(), item.sBuild.c_str(), item.sCondition.c_str());
	else if (stricmp(pszType, "Procedural") == 0)
		sprintf(szMsg, "ACQUIREPROC %s", item.sName.c_str());
	else if (stricmp(pszType, "Primitive") == 0)
		sprintf(szMsg, "ACQUIREPRIM %s", item.sName.c_str());
	else if (stricmp(pszType, "Email") == 0 || stricmp(pszType, "HelpFile") == 0)
		sprintf(szMsg, "ACQUIRENOTE %s", item.sName.c_str());
	else if (stricmp(pszType, "Custom") == 0)
	{
		if (!item.sCustomCmd.empty() && g_pCmdMgr->IsValidCmd(item.sCustomCmd.c_str()))
			g_pCmdMgr->Process(item.sCustomCmd.c_str(), m_hObject, hPlayer);
		return true;
	}
	else
	{
		g_pLTServer->CPrint("ArchiveBin %s: item type %s is not supported. The item stays in the bin.",
			GetObjectName(m_hObject), pszType);
		return false;
	}

	SendTriggerMsgToObject(this, hPlayer, LTFALSE, szMsg);
	return true;
}

void ArchiveBin::Save(ILTMessage_Write *pMsg)
{
	WriteItemString(pMsg, m_sOnUseCmd);
	pMsg->Writeuint8(m_byPSets);
	for (const Item &item : m_aItems)
	{
		WriteItemString(pMsg, item.sType);
		WriteItemString(pMsg, item.sName);
		WriteItemString(pMsg, item.sBuild);
		WriteItemString(pMsg, item.sCondition);
		WriteItemString(pMsg, item.sCustomCmd);
		WriteItemString(pMsg, item.sOnWithdraw);
		pMsg->Writeint32(item.nPSet);
		pMsg->Writefloat(item.fCost);
		pMsg->Writebool(item.bWithdrawn);
	}
	WriteItemString(pMsg, m_sInvalidPSetCmd);
	for (const Item &item : m_aItems)
		pMsg->Writeuint8(item.nFalseCondition);
}

void ArchiveBin::Load(ILTMessage_Read *pMsg)
{
	m_sOnUseCmd = ReadItemString(pMsg);
	m_byPSets = pMsg->Readuint8();
	for (Item &item : m_aItems)
	{
		item.sType = ReadItemString(pMsg);
		item.sName = ReadItemString(pMsg);
		item.sBuild = ReadItemString(pMsg);
		item.sCondition = ReadItemString(pMsg);
		item.sCustomCmd = ReadItemString(pMsg);
		item.sOnWithdraw = ReadItemString(pMsg);
		item.nPSet = pMsg->Readint32();
		item.fCost = pMsg->Readfloat();
		item.bWithdrawn = pMsg->Readbool();

		// Older saves have no subroutine inventory in the client data, so the player lost
		// these subroutines. The bin offers them again.
		if (item.bWithdrawn && stricmp(item.sType.c_str(), "Subroutine") == 0 &&
			g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronSubroutines)
		{
			// The player paid for it once, so the second download is free.
			item.bWithdrawn = false;
			item.fCost = 0.0f;
			g_pLTServer->CPrint("ArchiveBin %s: the save is older than the subroutine inventory. The bin offers %s again, at no cost.",
				GetObjectName(m_hObject), item.sName.c_str());
		}
	}

	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronArchiveBinPSetCmd)
		m_sInvalidPSetCmd = ReadItemString(pMsg);
	else
		g_pLTServer->CPrint("ArchiveBin %s: the save is older than the InvalidPSetCommand. The bin has no such command until a new level start.",
			GetObjectName(m_hObject));

	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronFalseConditions)
	{
		for (Item &item : m_aItems)
			item.nFalseCondition = pMsg->Readuint8();
	}
	else
	{
		RollFalseConditions();
		g_pLTServer->CPrint("ArchiveBin %s: the save is older than the false conditions of the virus scan. They are rolled again.",
			GetObjectName(m_hObject));
	}
}

int ArchiveBin::GetSlotPSet(int nSlot) const
{
	if (nSlot < 0 || nSlot >= ARCHIVEBIN_MAX_ITEMS) return 0;
	const Item &item = m_aItems[nSlot];
	if (stricmp(item.sType.c_str(), "Permission Set") != 0) return 0;
	return item.nPSet;
}
