// ----------------------------------------------------------------------- //
//
// MODULE  : HostConfig.h
//
// PURPOSE : Server configurations of the host screens (ServerData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#ifndef __HOST_CONFIG_H__
#define __HOST_CONFIG_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

class CButeMgr;

// Retail game type values of the [Settings] GameType key.
enum HostGameType
{
	kHostGameDiscArena = 5,
	kHostGameDiscTournament = 6,
	kHostGameLightCycles = 7,
};

// One retail server configuration. The file keeps the sections that the port does not read.
class CHostConfig
{
public:
	CHostConfig();
	~CHostConfig();

	// Fills names with the configurations in ServerData, sorted.
	static void	GetNames(std::vector<std::string>& names);

	// Reads the configuration sName. If the file is missing, the values are the retail defaults.
	bool		Load(const char* sName);
	bool		Save();

	bool		Create(const char* sName);
	bool		Rename(const char* sNewName);
	bool		Delete();

	const std::string& GetName() const { return m_sName; }

	// A key of a game type section. Without a configuration file, Get returns nDefault.
	int			GetInt(const char* sSection, const char* sKey, int nDefault);
	void		SetInt(const char* sSection, const char* sKey, int nValue);

	// The maps of a game type section: the keys Map00, Map01... up to the first missing key.
	void		GetMaps(const char* sSection, std::vector<std::string>& maps);
	// Retail writes kMaxSavedMaps keys. The keys after the last map are empty.
	void		SetMaps(const char* sSection, const std::vector<std::string>& maps);
	static const uint32 kMaxSavedMaps = 32;

	std::string	m_sServerName;
	std::string	m_sPassword;
	uint8		m_nGameType;
	uint16		m_nPort;
	uint8		m_nBandwidth;
	uint16		m_nBandwidthCustom;
	bool		m_bLocked;
	bool		m_bDedicated;
	bool		m_bLANOnly;

private:
	void		SetDefaults();
	static std::string GetFileName(const char* sName);

	std::string	m_sName;
	CButeMgr*	m_pBute;
};

CHostConfig& GetHostConfig();

#endif
