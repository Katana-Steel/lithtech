// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleCustomConfig.h
//
// PURPOSE : Configurations of light cycle custom play (LightCycleGameData\<name>.txt)
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_CUSTOM_CONFIG_H__
#define __LIGHT_CYCLE_CUSTOM_CONFIG_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// One retail custom play configuration: the play list and the custom settings.
class CLightCycleCustomConfig
{
public:
	CLightCycleCustomConfig();

	// The configuration that has no file. Retail does not save it.
	static const char* const kDefaultName;
	static const uint32 kMaxMaps = 32;
	static const uint8 kMaxOpponents = 8;
	// OpponentSkill: 1 easy to 4 expert, the CycleMod of LightCycles.txt. 5 is mixed.
	static const uint8 kSkillMixed = 5;
	// OpponentCycleType: 0 light cycle, 1 super light cycle, 2 mixed.
	static const uint8 kTypeMixed = 2;

	// Fills names with the configurations in LightCycleGameData, sorted. The default is not in the list.
	static void	GetNames(std::vector<std::string>& names);
	static bool	IsDefault(const std::string& sName);

	// Reads the configuration sName. A missing file gives the retail defaults.
	bool	Load(const char* sName);
	bool	Save();

	bool	Create(const char* sName);
	bool	Rename(const char* sNewName);
	bool	Delete();

	const std::string& GetName() const { return m_sName; }

	// The worlds of the play list, as Circuits.txt names them (for example "LC_01s01.dat").
	std::vector<std::string>	m_Maps;
	uint8	m_nMaxOpponents;
	uint8	m_nOpponentSkill;
	uint8	m_nOpponentType;
	uint8	m_nGameSpeed;		// [GameSpeedScalars] ValueN of LightCycles.txt
	uint8	m_nTrailLength;		// [TrailLengthValues] ValueN of LightCycles.txt
	uint16	m_nPowerups;		// bit N: the LightCyclePowerupType N is allowed

private:
	void	SetDefaults();
	static std::string	GetFileName(const char* sName);

	std::string	m_sName;
};

CLightCycleCustomConfig& GetLightCycleCustomConfig();

#endif
