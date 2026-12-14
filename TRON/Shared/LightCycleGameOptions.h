#ifndef __LIGHT_CYCLE_GAME_OPTIONS_H__
#define __LIGHT_CYCLE_GAME_OPTIONS_H__

#include "ltbasetypes.h"
#include <string>

// The single player light cycle game. Retail has the game types SingleLightCycleCircuit (1)
// and SingleLightCycleCustom (2). The port keeps eGameTypeSingle and adds this mode.
enum ELightCycleGameMode
{
	kLCGameMode_None = 0,
	kLCGameMode_Circuit,
	kLCGameMode_Custom,
};

// The values of GameStartPoint.GameType in the retail worlds.
inline const char* GetLightCycleStartPointType(uint8 nMode)
{
	switch (nMode)
	{
	case kLCGameMode_Circuit: return "SingleLightCycleCircuit";
	case kLCGameMode_Custom: return "SingleLightCycleCustom";
	default: return "Single";
	}
}

struct LightCycleGameOptions
{
	LightCycleGameOptions() { Clear(); }

	void Clear()
	{
		nMode = kLCGameMode_None;
		nCircuit = 0;
		sPlayerCycle.clear();
		nGameSpeed = 1;
		nTrailLength = 1;
		nMaxOpponents = 4;
		nOpponentSkill = 1;
		nOpponentType = 0;
		nPowerups = 0;
	}

	uint8		nMode;			// ELightCycleGameMode
	uint8		nCircuit;		// [CircuitN] of Attributes\Circuits.txt
	std::string	sPlayerCycle;	// a CycleColor name, for example "LightCycleBlue_1"

	// Custom play only.
	uint8		nGameSpeed;		// [GameSpeedScalars] ValueN
	uint8		nTrailLength;	// [TrailLengthValues] ValueN
	uint8		nMaxOpponents;
	uint8		nOpponentSkill;	// 0 easy .. 3 expert, 4 mixed
	uint8		nOpponentType;	// 0 light cycle, 1 super light cycle, 2 mixed
	uint16		nPowerups;		// bit N: powerup type N is allowed
};

#endif // __LIGHT_CYCLE_GAME_OPTIONS_H__
