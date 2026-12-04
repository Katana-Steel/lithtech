// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleGame.h
//
// PURPOSE : Client side of the single player light cycle game: circuit play,
//           lives, waves, and the light cycle data of the profile
//
// ----------------------------------------------------------------------- //

#ifndef __LIGHT_CYCLE_GAME_H__
#define __LIGHT_CYCLE_GAME_H__

#include "LightCycleGameOptions.h"
#include <set>
#include <string>
#include <vector>

class ILTMessage_Read;

class CLightCycleGame
{
	public:

		static CLightCycleGame& Instance();

		// The light cycle data of the current profile (Profiles\<name>\LightCycleInfo.txt).
		void	LoadProfile();
		void	SaveProfile();
		bool	IsCircuitCompleted(int nCircuit) const { return m_Completed.count(nCircuit) != 0; }
		bool	IsCircuitLocked(int nCircuit) const;
		const std::string&	GetPlayerCycle() const { return m_sPlayerCycle; }
		void	SetPlayerCycle(const char* szCycle) { m_sPlayerCycle = szCycle; }
		int		GetSelectedCircuit() const { return m_nSelectedCircuit; }
		void	SetSelectedCircuit(int nCircuit) { m_nSelectedCircuit = nCircuit; }

		// Starts the world of a circuit with the cycle of the player. Returns false and logs on an error.
		bool	StartCircuit(int nCircuit);

		// Custom play: the configuration of the profile, the unlocked worlds and the start of the play list.
		const std::string&	GetCustomConfig() const { return m_sCustomConfig; }
		void	SetCustomConfig(const char* szName) { m_sCustomConfig = szName; }
		void	GetUnlockedMaps(std::vector<std::string>& maps) const;
		uint16	GetUnlockedPowerups() const;
		bool	StartCustom();
		// The world of a Circuits.txt unlock name, without ".dat". "LC_01s01.dat" is in Worlds\RetailLightCycle.
		static std::string	GetCustomMapWorld(const std::string& sMap);

		// The mode of the game that runs now. Other games give kLCGameMode_None.
		uint8	GetMode() const;
		bool	IsCircuit() const { return GetMode() == kLCGameMode_Circuit; }
		int		GetCircuit() const;

		int		GetLives() const { return m_nLives; }
		int		GetWave() const { return m_nWave; }
		int		GetWaveCount() const { return m_nWaveCount; }
		float	GetWaveStartTime() const { return m_fWaveStartTime; }
		int		GetSpeedId() const { return m_nSpeedId; }
		int		GetTrailId() const { return m_nTrailId; }

		// LCI_GAME_SETTINGS from the server.
		void	OnGameSettings(ILTMessage_Read* pMsg);
		void	OnEnterWorld();

		// After a crash of the player. Returns false outside the light cycle game.
		bool	OnLocalCrash();

		// MID_END_GAME. Returns false outside the light cycle game.
		bool	OnEndGame();

		// Ends the game and shows the screen of its mode: circuit play or custom play.
		void	ReturnToMenu();

		// The result of the last circuit for the victory screen.
		int		GetVictoryCircuit() const { return m_nVictoryCircuit; }
		const std::set<std::string>&	GetNewUnlocks() const { return m_NewUnlocks; }
		bool	IsUnlocked(const char* szName) const;

	private:

		CLightCycleGame();

		static void	OnContinueAnswer(LTBOOL bReturn, void* pData);
		static void	OnOutOfLives(LTBOOL bReturn, void* pData);
		void	SendRaceReply(bool bRetry);
		std::string	GetProfileDataFile() const;
		bool	StartCustomMap();

		std::string				m_sProfile;
		std::set<int>			m_Completed;
		std::set<std::string>	m_Unlocked;
		std::string				m_sPlayerCycle;
		int						m_nSelectedCircuit;
		std::string				m_sCustomConfig;

		// The worlds of the custom game that runs now, and the index of the current world.
		std::vector<std::string>	m_CustomMaps;
		uint32						m_nCustomMap;

		int		m_nLives;
		int		m_nWave;
		int		m_nWaveCount;
		int		m_nSpeedId;
		int		m_nTrailId;
		float	m_fWaveStartTime;

		// After the end of the game, the crash questions and their answers do nothing.
		bool					m_bGameEnded;
		int						m_nVictoryCircuit;
		std::set<std::string>	m_NewUnlocks;
};

#endif // __LIGHT_CYCLE_GAME_H__
