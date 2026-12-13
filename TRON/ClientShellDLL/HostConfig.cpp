// ----------------------------------------------------------------------- //
//
// MODULE  : HostConfig.cpp
//
// PURPOSE : Server configurations of the host screens (ServerData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HostConfig.h"
#include "butemgr.h"
#include "NetDefs.h"
#include "ProfileMgr.h"

#include <algorithm>
#include <filesystem>
#include <stdio.h>

namespace
{
#ifdef __LINUX
	const char* const kServerDataDir = "ServerData/";
#else
	const char* const kServerDataDir = "ServerData\\";
#endif
	const char* const kServerDataExt = ".txt";
	const char* const kSettings = "Settings";

	// Retail defaults (the configuration constructor in CSHELL.DLL).
	const uint8 kDefaultBandwidth = 3;
}

CHostConfig& GetHostConfig()
{
	static CHostConfig s_Config;
	return s_Config;
}

CHostConfig::CHostConfig()
{
	m_pBute = LTNULL;
	SetDefaults();
}

CHostConfig::~CHostConfig()
{
	delete m_pBute;
}

void CHostConfig::SetDefaults()
{
	CUserProfile* pProfile = g_pProfileMgr ? g_pProfileMgr->GetCurrentProfile() : LTNULL;
	m_sServerName = pProfile ? pProfile->m_ServerGameOptions.GetSessionName() : "";
	m_sPassword = "";
	m_nGameType = kHostGameDiscArena;
	m_nPort = DEFAULT_PORT;
	m_nBandwidth = kDefaultBandwidth;
	m_nBandwidthCustom = g_BandwidthServer[kDefaultBandwidth];
	m_bLocked = false;
	m_bDedicated = false;
	m_bLANOnly = false;
}

std::string CHostConfig::GetFileName(const char* sName)
{
	return std::string(kServerDataDir) + sName + kServerDataExt;
}

void CHostConfig::GetNames(std::vector<std::string>& names)
{
	names.clear();
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(kServerDataDir, ec))
	{
		std::string sFile = entry.path().filename().string();
		size_t nExtLen = strlen(kServerDataExt);
		if (entry.is_regular_file(ec) && sFile.size() > nExtLen &&
			stricmp(sFile.c_str() + sFile.size() - nExtLen, kServerDataExt) == 0)
		{
			names.push_back(sFile.substr(0, sFile.size() - nExtLen));
		}
	}
	std::sort(names.begin(), names.end());
}

bool CHostConfig::Load(const char* sName)
{
	SetDefaults();
	delete m_pBute;
	m_pBute = LTNULL;
	m_sName = sName ? sName : "";
	if (m_sName.empty())
		return false;

	std::string sFile = GetFileName(m_sName.c_str());
	m_pBute = debug_new(CButeMgr);
	if (!m_pBute->Parse(sFile.c_str()))
	{
		g_pLTClient->CPrint("HostConfig: cannot read %s. The configuration has the default values.", sFile.c_str());
		delete m_pBute;
		m_pBute = LTNULL;
		return false;
	}

	m_sServerName = m_pBute->GetString(kSettings, "ServerName", m_sServerName.c_str());
	m_sPassword = m_pBute->GetString(kSettings, "Password", m_sPassword.c_str());
	m_nGameType = (uint8)m_pBute->GetInt(kSettings, "GameType", m_nGameType);
	m_nPort = (uint16)m_pBute->GetInt(kSettings, "Port", m_nPort);
	m_nBandwidth = (uint8)m_pBute->GetInt(kSettings, "Bandwidth", m_nBandwidth);
	m_nBandwidthCustom = (uint16)m_pBute->GetInt(kSettings, "BandwidthCustom", m_nBandwidthCustom);
	m_bLocked = m_pBute->GetInt(kSettings, "Locked", m_bLocked) != 0;
	m_bDedicated = m_pBute->GetInt(kSettings, "Dedicated", m_bDedicated) != 0;
	m_bLANOnly = m_pBute->GetInt(kSettings, "LANOnly", m_bLANOnly) != 0;
	if (m_nBandwidth > eBandwidth_Custom)
	{
		g_pLTClient->CPrint("HostConfig: %s has Bandwidth %d. The value is now %d.", sFile.c_str(), m_nBandwidth, kDefaultBandwidth);
		m_nBandwidth = kDefaultBandwidth;
	}
	return true;
}

bool CHostConfig::Save()
{
	if (!m_pBute)
		return false;

	m_pBute->SetString(kSettings, "ServerName", m_sServerName.c_str());
	m_pBute->SetString(kSettings, "Password", m_sPassword.c_str());
	m_pBute->SetInt(kSettings, "GameType", m_nGameType);
	m_pBute->SetInt(kSettings, "Port", m_nPort);
	m_pBute->SetInt(kSettings, "Bandwidth", m_nBandwidth);
	m_pBute->SetInt(kSettings, "BandwidthCustom", m_nBandwidthCustom);
	m_pBute->SetInt(kSettings, "Locked", m_bLocked);
	m_pBute->SetInt(kSettings, "Dedicated", m_bDedicated);
	m_pBute->SetInt(kSettings, "LANOnly", m_bLANOnly);

	std::string sFile = GetFileName(m_sName.c_str());
	if (!m_pBute->Save(sFile.c_str()))
	{
		g_pLTClient->CPrint("HostConfig: cannot write %s.", sFile.c_str());
		return false;
	}
	return true;
}

bool CHostConfig::Create(const char* sName)
{
	if (!sName || !sName[0])
		return false;

	std::error_code ec;
	std::filesystem::create_directory(kServerDataDir, ec);
	std::string sFile = GetFileName(sName);
	if (std::filesystem::exists(sFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: %s exists. It is not created again.", sFile.c_str());
		return Load(sName);
	}
	FILE* pFile = fopen(sFile.c_str(), "w");
	if (!pFile)
	{
		g_pLTClient->CPrint("HostConfig: cannot create %s.", sFile.c_str());
		return false;
	}
	fprintf(pFile, "[%s]\n", kSettings);
	fclose(pFile);

	Load(sName);
	return Save();
}

bool CHostConfig::Rename(const char* sNewName)
{
	if (m_sName.empty() || !sNewName || !sNewName[0])
		return false;

	std::error_code ec;
	std::string sNewFile = GetFileName(sNewName);
	if (std::filesystem::exists(sNewFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: %s exists. The configuration keeps its name.", sNewFile.c_str());
		return false;
	}
	Save();
	std::filesystem::rename(GetFileName(m_sName.c_str()), sNewFile, ec);
	if (ec)
	{
		g_pLTClient->CPrint("HostConfig: cannot rename %s: %s", m_sName.c_str(), ec.message().c_str());
		return false;
	}
	return Load(sNewName);
}

bool CHostConfig::Delete()
{
	if (m_sName.empty())
		return false;

	std::error_code ec;
	std::string sFile = GetFileName(m_sName.c_str());
	delete m_pBute;
	m_pBute = LTNULL;
	if (!std::filesystem::remove(sFile, ec))
	{
		g_pLTClient->CPrint("HostConfig: cannot delete %s.", sFile.c_str());
		return false;
	}
	m_sName.clear();
	SetDefaults();
	return true;
}

int CHostConfig::GetInt(const char* sSection, const char* sKey, int nDefault)
{
	return m_pBute ? m_pBute->GetInt(sSection, sKey, nDefault) : nDefault;
}

void CHostConfig::SetInt(const char* sSection, const char* sKey, int nValue)
{
	if (m_pBute)
		m_pBute->SetInt(sSection, sKey, nValue);
}

void CHostConfig::GetMaps(const char* sSection, std::vector<std::string>& maps)
{
	maps.clear();
	if (!m_pBute)
		return;
	char szKey[16];
	for (uint32 i = 0; ; i++)
	{
		sprintf(szKey, "Map%02d", i);
		if (!m_pBute->Exist(sSection, szKey))
			break;
		const char* sMap = m_pBute->GetString(sSection, szKey, "");
		if (sMap && sMap[0])
			maps.push_back(sMap);
	}
}

void CHostConfig::SetMaps(const char* sSection, const std::vector<std::string>& maps)
{
	if (!m_pBute)
		return;
	if (maps.size() > kMaxSavedMaps)
		g_pLTClient->CPrint("HostConfig: %s has %d maps. Retail saves the first %d.", sSection, (int)maps.size(), kMaxSavedMaps);
	char szKey[16];
	for (uint32 i = 0; i < kMaxSavedMaps; i++)
	{
		sprintf(szKey, "Map%02d", i);
		m_pBute->SetString(sSection, szKey, i < maps.size() ? maps[i].c_str() : "");
	}
}
