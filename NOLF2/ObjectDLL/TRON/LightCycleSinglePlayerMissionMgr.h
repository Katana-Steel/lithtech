#ifndef __LIGHT_CYCLE_SINGLE_PLAYER_MISSION_MGR_H__
#define __LIGHT_CYCLE_SINGLE_PLAYER_MISSION_MGR_H__

#include "SinglePlayerMissionMgr.h"
#include "GameStartPoint.h"

// The single player light cycle game: circuit play and custom play.
// The client keeps the lives. The server keeps the wave and its speed and trail settings.
class CLightCycleSinglePlayerMissionMgr : public CSinglePlayerMissionMgr
{
	public:

		CLightCycleSinglePlayerMissionMgr();

		// Returns the mission manager of a light cycle game, or NULL.
		static CLightCycleSinglePlayerMissionMgr* Get();

		virtual void	LevelStarted();

		// The player messages of the light cycle worlds.
		void	OnWaveComplete();
		void	OnSpawnAICycles();

		// Bit N: the powerups of LightCyclePowerupType N can show. Custom play allows the powerups of its
		// configuration. The other games allow all powerups.
		static uint16	GetAllowedPowerups();
		static bool		IsCustomGame();

	protected:

		virtual bool	StartGame( ILTMessage_Read& msg );

	private:

		// Applies the speed and the trail length of the wave on the server.
		void	SetWave(uint8 nWave);
		void	SendGameSettings();

		uint8	m_nMode;
		uint8	m_nWave;
		uint8	m_nWaveCount;
};

// Keeps the start points of the game type of the light cycle game, or of the campaign.
// A start point without a game type matches all game types.
void FilterStartPointsByGameType(GameStartPoint::StartPointList& lstStartPts, uint8 nLightCycleMode);

#endif // __LIGHT_CYCLE_SINGLE_PLAYER_MISSION_MGR_H__
