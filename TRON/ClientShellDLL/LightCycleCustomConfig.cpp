// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleCustomConfig.cpp
//
// PURPOSE : Configurations of light cycle custom play (LightCycleGameData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleCustomConfig.h"
#include "LightCycleShared.h"
#include "butemgr.h"

#include <algorithm>
#include <filesystem>
#include <stdio.h>

namespace
{
#ifdef __LINUX
	const char* const kDataDir = "LightCycleGameData/";
#else
	const char* const kDataDir = "LightCycleGameData\\";
#endif
	const char* const kDataExt = ".txt";
	const char* const kSettings = "CustomSettings";
	const char* const kMaps = "CustomMaps";

	// The PowerupAllow keys of CSHELL.DLL 0x10048750, in the order of LightCyclePowerupType.
	const char* const kPowerupKeys[kLCPowerup_Random] =
	{
		"PowerupAllowShield", "PowerupAllowTurbo", "PowerupAllowTrailSpike", "PowerupAllowMissile",
		"PowerupAllowWallExtender", "PowerupAllowTurboCurse", "PowerupAllowGrab", "PowerupAllowTrailReset",
		"PowerupAllowForceUse",
	};
}

const char* const CLightCycleCustomConfig::kDefaultName = ".Default";

CLightCycleCustomConfig& GetLightCycleCustomConfig()
{
	static CLightCycleCustomConfig s_Config;
	return s_Config;
}

CLightCycleCustomConfig::CLightCycleCustomConfig()
{
	m_sName = kDefaultName;
	SetDefaults();
}

void CLightCycleCustomConfig::SetDefaults()
{
	// The retail defaults (CSHELL.DLL 0x10048670).
	m_Maps.clear();
	m_nMaxOpponents = 4;
	m_nOpponentSkill = 2;
	m_nOpponentType = 0;
	m_nGameSpeed = 1;
	m_nTrailLength = 1;
	m_nPowerups = (uint16)((1 << kLCPowerup_Random) - 1);
}

bool CLightCycleCustomConfig::IsDefault(const std::string& sName)
{
	return sName.empty() || sName == kDefaultName;
}

std::string CLightCycleCustomConfig::GetFileName(const char* sName)
{
	return std::string(kDataDir) + sName + kDataExt;
}

void CLightCycleCustomConfig::GetNames(std::vector<std::string>& names)
{
	names.clear();
	std::error_code ec;
	size_t nExtLen = strlen(kDataExt);
	for (const auto& entry : std::filesystem::directory_iterator(kDataDir, ec))
	{
		std::string sFile = entry.path().filename().string();
		if (entry.is_regular_file(ec) && sFile.size() > nExtLen &&
			stricmp(sFile.c_str() + sFile.size() - nExtLen, kDataExt) == 0)
		{
			names.push_back(sFile.substr(0, sFile.size() - nExtLen));
		}
	}
	std::sort(names.begin(), names.end());
}

bool CLightCycleCustomConfig::Load(const char* sName)
{
	SetDefaults();
	m_sName = (sName && sName[0]) ? sName : kDefaultName;
	if (IsDefault(m_sName))
		return true;

	std::string sFile = GetFileName(m_sName.c_str());
	CButeMgr bute;
	if (!bute.Parse(sFile.c_str()))
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: cannot read %s. The configuration has the default values.", sFile.c_str());
		return false;
	}

	m_nMaxOpponents = (uint8)bute.GetInt(kSettings, "MaxAICyclists", m_nMaxOpponents);
	m_nOpponentSkill = (uint8)bute.GetInt(kSettings, "OpponentSkill", m_nOpponentSkill);
	m_nOpponentType = (uint8)bute.GetInt(kSettings, "OpponentCycleType", m_nOpponentType);
	m_nGameSpeed = (uint8)bute.GetInt(kSettings, "GameSpeed", m_nGameSpeed);
	m_nTrailLength = (uint8)bute.GetInt(kSettings, "TrailLength", m_nTrailLength);
	m_nPowerups = 0;
	for (int i = 0; i < kLCPowerup_Random; i++)
	{
		if (bute.GetBool(kSettings, kPowerupKeys[i], true))
			m_nPowerups |= (uint16)(1 << i);
	}

	// Retail reads Map00 to Map31 and skips the empty keys.
	for (uint32 i = 0; i < kMaxMaps; i++)
	{
		char szKey[16];
		sprintf(szKey, "Map%02u", i);
		if (!bute.Exist(kMaps, szKey))
			break;
		char szMap[256];
		bute.GetString(kMaps, szKey, "", szMap, sizeof(szMap));
		if (szMap[0])
			m_Maps.push_back(szMap);
	}

	if (m_nMaxOpponents > kMaxOpponents)
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: %s has MaxAICyclists %d. The value is now %d.", sFile.c_str(), m_nMaxOpponents, kMaxOpponents);
		m_nMaxOpponents = kMaxOpponents;
	}
	return true;
}

bool CLightCycleCustomConfig::Save()
{
	if (IsDefault(m_sName))
		return true;

	std::error_code ec;
	std::filesystem::create_directory(kDataDir, ec);
	std::string sFile = GetFileName(m_sName.c_str());
	FILE* pFile = fopen(sFile.c_str(), "w");
	if (!pFile)
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: cannot write %s.", sFile.c_str());
		return false;
	}
	fprintf(pFile, "[%s]\n", kSettings);
	fprintf(pFile, "MaxAICyclists = %d\n", m_nMaxOpponents);
	fprintf(pFile, "OpponentSkill = %d\n", m_nOpponentSkill);
	fprintf(pFile, "OpponentCycleType = %d\n", m_nOpponentType);
	fprintf(pFile, "GameSpeed = %d\n", m_nGameSpeed);
	fprintf(pFile, "TrailLength = %d\n", m_nTrailLength);
	for (int i = 0; i < kLCPowerup_Random; i++)
		fprintf(pFile, "%s = %s\n", kPowerupKeys[i], (m_nPowerups & (1 << i)) ? "TRUE" : "FALSE");

	// Retail writes all kMaxMaps keys. The keys after the last map are empty.
	fprintf(pFile, "\n[%s]\n", kMaps);
	for (uint32 i = 0; i < kMaxMaps; i++)
		fprintf(pFile, "Map%02u = \"%s\"\n", i, i < m_Maps.size() ? m_Maps[i].c_str() : "");
	fclose(pFile);
	return true;
}

bool CLightCycleCustomConfig::Create(const char* sName)
{
	if (!sName || !sName[0] || IsDefault(sName))
		return false;

	std::error_code ec;
	if (std::filesystem::exists(GetFileName(sName), ec))
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: %s exists. It is not created again.", sName);
		return Load(sName);
	}
	SetDefaults();
	m_sName = sName;
	return Save();
}

bool CLightCycleCustomConfig::Rename(const char* sNewName)
{
	if (IsDefault(m_sName) || !sNewName || !sNewName[0] || IsDefault(sNewName))
		return false;

	std::error_code ec;
	std::string sNewFile = GetFileName(sNewName);
	if (std::filesystem::exists(sNewFile, ec))
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: %s exists. The configuration keeps its name.", sNewFile.c_str());
		return false;
	}
	std::string sOldFile = GetFileName(m_sName.c_str());
	m_sName = sNewName;
	if (!Save())
		return false;
	std::filesystem::remove(sOldFile, ec);
	return true;
}

bool CLightCycleCustomConfig::Delete()
{
	if (IsDefault(m_sName))
		return false;

	std::error_code ec;
	std::string sFile = GetFileName(m_sName.c_str());
	if (!std::filesystem::remove(sFile, ec))
	{
		g_pLTClient->CPrint("LightCycleCustomConfig: cannot delete %s.", sFile.c_str());
		return false;
	}
	Load(kDefaultName);
	return true;
}
