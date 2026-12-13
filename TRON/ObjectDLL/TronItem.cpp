#include "StdAfx.h"
#include "TronItem.h"
#include "CommandMgr.h"
#include "ServerUtilities.h"
#include "SubroutineButes.h"
#include "TronPlayerObj.h"

namespace
{
	std::string ReadItemStringProp(const char* pszName, int nItem)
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

	uint8 IndexOf(const std::string& s, const char* const* ppNames, int nNames)
	{
		for (int i = 0; i < nNames; ++i)
		{
			if (stricmp(s.c_str(), ppNames[i]) == 0)
				return (uint8)i;
		}
		return 0;
	}

	bool IsType(const TronItem& item, const char* pszType)
	{
		return stricmp(item.sType.c_str(), pszType) == 0;
	}
}

TronItem ReadTronItemProps(int nItem, bool bReadCustom)
{
	TronItem item;
	item.sType = ReadItemStringProp("Type", nItem);
	if (item.IsEmpty())
		return item;

	item.sBuild = ReadItemStringProp("SubroutineBuild", nItem);
	item.sCondition = ReadItemStringProp("SubroutineCondition", nItem);
	if (bReadCustom)
		item.sCustomCmd = ReadItemStringProp("CustomCmd", nItem);

	if (IsType(item, "Subroutine"))
		item.sName = ReadItemStringProp("SubroutineName", nItem);
	else if (IsType(item, "Procedural"))
		item.sName = ReadItemStringProp("ProceduralName", nItem);
	else if (IsType(item, "Primitive"))
		item.sName = ReadItemStringProp("PrimitiveName", nItem);
	else if (IsType(item, "Email"))
		item.sName = ReadItemStringProp("EmailName", nItem);
	else if (IsType(item, "HelpFile"))
		item.sName = ReadItemStringProp("HelpFile", nItem);
	else if (IsType(item, "Custom") && bReadCustom)
		item.sName = ReadItemStringProp("CustomCmdName", nItem);

	char szProp[32];
	sprintf(szProp, "PSetNumber%d", nItem);
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric(szProp, &genProp) == LT_OK)
		item.nPSet = (int)genProp.m_Long;

	return item;
}

bool GiveTronItem(GameBase* pSender, const TronItem& item, HOBJECT hPlayer)
{
	char szMsg[256];
	if (IsType(item, "Permission Set"))
		sprintf(szMsg, "ACQUIREPSET %d", item.nPSet);
	else if (IsType(item, "Subroutine"))
		sprintf(szMsg, "ACQUIRESUB %s %s %s", item.sName.c_str(), item.sBuild.c_str(), item.sCondition.c_str());
	else if (IsType(item, "Procedural"))
		sprintf(szMsg, "ACQUIREPROC %s", item.sName.c_str());
	else if (IsType(item, "Primitive"))
		sprintf(szMsg, "ACQUIREPRIM %s", item.sName.c_str());
	else if (IsType(item, "Email") || IsType(item, "HelpFile"))
		sprintf(szMsg, "ACQUIRENOTE %s", item.sName.c_str());
	else if (IsType(item, "Custom"))
	{
		if (!item.sCustomCmd.empty() && g_pCmdMgr->IsValidCmd(item.sCustomCmd.c_str()))
			g_pCmdMgr->Process(item.sCustomCmd.c_str(), pSender->m_hObject, hPlayer);
		return true;
	}
	else
	{
		g_pLTServer->CPrint("%s: item type %s is not supported. The item is not given.",
			GetObjectName(pSender->m_hObject), item.sType.c_str());
		return false;
	}

	SendTriggerMsgToObject(pSender, hPlayer, LTFALSE, szMsg);
	return true;
}

uint8 TronItemBuildIndex(const std::string& sBuild)
{
	static const char* const kBuilds[] = {"Alpha", "Beta", "Gold"};
	return IndexOf(sBuild, kBuilds, 3);
}

uint8 TronItemConditionIndex(const std::string& sCondition)
{
	static const char* const kConditions[] = {"Normal", "Infected", "Foreign"};
	return IndexOf(sCondition, kConditions, 3);
}

namespace
{
	enum ETronItemCondition
	{
		kCondition_Normal	= 0,
		kCondition_Infected	= 1,
		kCondition_Foreign	= 2,
	};

	const char* const kVirusScan = "Virus_scan";

	// Retail 0x1028f404.
	const float kFalseConditionChance = 0.5f;

	bool IsVirusScanCorrupt(const CTronPlayerObj* pPlayer)
	{
		return pPlayer && pPlayer->GetUtilitySubroutines().IsCorrupt(kVirusScan);
	}

	// Retail rolls the Corrupt values of the version that it names. The retail values are the same for each version.
	bool RollCorruptVirusScanValue(const char* pszKey, uint8 nVersion)
	{
		float fChance = 0.0f;
		if (!GetSubroutineVersionFloat(kVirusScan, pszKey, nVersion, true, fChance))
			return false;
		return GetRandom(0.0f, 1.0f) < fChance;
	}
}

uint8 RollTronItemFalseCondition(uint8 nCondition)
{
	if (GetRandom(0.0f, 1.0f) >= kFalseConditionChance)
		return nCondition;
	// Retail writes no value for a Foreign item, so the slot keeps its initial value Normal.
	return (nCondition == kCondition_Normal) ? (uint8)kCondition_Infected : (uint8)kCondition_Normal;
}

VirusScanView RollVirusScanView(const CTronPlayerObj* pPlayer, const char* pszWindowName)
{
	VirusScanView view;
	if (!IsVirusScanCorrupt(pPlayer))
		return view;

	view.bHideInfection = RollCorruptVirusScanValue("FailureChance", 0);
	view.bShowFalseCondition = RollCorruptVirusScanValue("FailureChance", 1);
	g_pLTServer->CPrint("%s: the corrupt Virus_scan rolls: hide infection %d, false conditions %d.",
		pszWindowName, (int)view.bHideInfection, (int)view.bShowFalseCondition);
	return view;
}

uint8 GetShownTronItemCondition(const VirusScanView& view, const std::string& sType, const std::string& sCondition, uint8 nFalseCondition)
{
	const uint8 nCondition = TronItemConditionIndex(sCondition);
	if (stricmp(sType.c_str(), "Subroutine") != 0)
		return nCondition;
	if (view.bHideInfection)
		return (nCondition == kCondition_Infected) ? (uint8)kCondition_Normal : nCondition;
	if (view.bShowFalseCondition)
		return nFalseCondition;
	return nCondition;
}

void RollVirusScanInfection(const CTronPlayerObj* pPlayer, const std::string& sType, const std::string& sName,
	std::string& sCondition, const char* pszWindowName)
{
	if (stricmp(sType.c_str(), "Subroutine") != 0 || !IsVirusScanCorrupt(pPlayer))
		return;
	if (TronItemConditionIndex(sCondition) == kCondition_Foreign)
		return;
	if (!RollCorruptVirusScanValue("ChanceToCorrupt", 0))
		return;

	g_pLTServer->CPrint("%s: the corrupt Virus_scan infects the downloaded subroutine %s.", pszWindowName, sName.c_str());
	sCondition = "Infected";
}

void SaveTronItems(ILTMessage_Write* pMsg, const TronItemArray& aItems)
{
	pMsg->Writeuint8((uint8)aItems.size());
	for (const TronItem& item : aItems)
	{
		pMsg->WriteString(item.sType.c_str());
		pMsg->WriteString(item.sName.c_str());
		pMsg->WriteString(item.sBuild.c_str());
		pMsg->WriteString(item.sCondition.c_str());
		pMsg->WriteString(item.sCustomCmd.c_str());
		pMsg->Writeint32(item.nPSet);
	}
}

void LoadTronItems(ILTMessage_Read* pMsg, TronItemArray& aItems)
{
	char szBuf[1024];
	aItems.clear();
	const uint8 nItems = pMsg->Readuint8();
	for (uint8 i = 0; i < nItems; ++i)
	{
		TronItem item;
		pMsg->ReadString(szBuf, sizeof(szBuf)); item.sType = szBuf;
		pMsg->ReadString(szBuf, sizeof(szBuf)); item.sName = szBuf;
		pMsg->ReadString(szBuf, sizeof(szBuf)); item.sBuild = szBuf;
		pMsg->ReadString(szBuf, sizeof(szBuf)); item.sCondition = szBuf;
		pMsg->ReadString(szBuf, sizeof(szBuf)); item.sCustomCmd = szBuf;
		item.nPSet = pMsg->Readint32();
		aItems.push_back(item);
	}
}
