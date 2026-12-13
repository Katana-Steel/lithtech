#ifndef __LIGHT_CYCLE_SHARED_H__
#define __LIGHT_CYCLE_SHARED_H__

#include "MsgIDs.h"
#include "ContainerCodes.h"

// Sub-messages of MID_LIGHT_CYCLE_INFO. MsgIDs.h defines 1 to 3:
//   LCI_ADD_CYCLIST     S->C  cyclist id, object, color id, crashed, trail points
//   LCI_REMOVE_CYCLIST  S->C  cyclist id
//   LCI_DEREZ_CYCLIST   S->C  cyclist id, crash point
#define LCI_TRAIL_CORNER			4	// S->C cyclist id, point. C->S point of a player turn.
#define LCI_TRAIL_START				5	// C->S first point of the player trail
#define LCI_CRASH					6	// C->S the player cycle hit a wall at a point
#define LCI_RACE_REPLY				7	// C->S bool: true retries the race, false skips it
#define LCI_RACE_SKIP				8	// S->C bool: a RACETRIGGERNO target exists
#define LCI_POWERUP_SHOW			9	// S->C object, powerup type, bool shown
#define LCI_POWERUP_GIVE			10	// S->C powerup type: the player cycle picks it up
#define LCI_POWERUP_USE				11	// C->S powerup type, floor point, direction: the player uses a missile or a spike
#define LCI_MISSILE_FIRE			12	// S->C missile id, point, direction
#define LCI_MISSILE_END				13	// S->C missile id, point
#define LCI_TRAIL_SEVER				14	// S->C cyclist id, point: the cut part of the trail becomes a loose wall
#define LCI_WALL_SPIKE				15	// S->C color id, from, to, first wall of the spike: a spike wall grows
#define LCI_TURBO_CURSE				16	// S->C duration: another cycle used a turbo curse
#define LCI_TRAIL_EXTEND			17	// S->C cyclist id, max trail length: a wall extender
#define LCI_POWERUP_FORCE			18	// S->C the player cycle must use its powerup now (force use)
#define LCI_POWERUP_TAKEN			19	// S->C name id of the taker: another cycle grabbed the powerup of the player
#define LCI_TRAIL_RESET				20	// S->C a wall reset: the player trail starts again under the cycle
#define LCI_CYCLE_DIALOG			21	// S->C dialogue sound id, local to player, rider point, radius: a rider voice line
#define LCI_GRAB_RESULT				22	// S->C ELightCycleGrab, name id of the cycle that lost its powerup
#define LCI_SHIELD_GONE				23	// C->S point: the shield of the player took a hit on a trail there (the server severs the trail)
#define LCI_GAME_SETTINGS			24	// S->C speed scalar, trail length (0: cycle type), wave, wave count: the light cycle game
#define LCI_MAX_ZOOM				25	// S->C float: MAXZOOM, the largest zoom of the cycle camera
#define LCI_CAMERA_VIEW				26	// S->C bool: 3PCAM (true) or 1PCAM (false)
#define LCI_RIDER_DIMS				27	// C->S vector: the dims of the rider, or 0 0 0 at the end of the ride (the player dims again)
#define LCI_CYCLE_POWERUP			28	// S->C cyclist id, powerup type: a cycle uses a powerup (the clients play its FX on the cycle)
#define LCI_SHIELD_OFF				29	// S->C cyclist id: the shield of a cycle took a trail hit and is gone
#define LCI_REZ_IN					30	// S->C cyclist id: the clients play the IntroFX of the cycle colour on the cycle
#define LCI_REZ_IN_DONE				31	// C->S cyclist id: the IntroFX of the cycle ended on this client (retail object message 1000, sub id 15)
#define LCI_AI_VOLUMES				32	// S->C count, then x0 z0 x1 z1 enabled for each AI volume (test bot only, not in retail)

enum ELightCycleGrab
{
	kLCGrab_FromCycle = 0,
	kLCGrab_FromGrid,
	kLCGrab_None
};

// Powerup types in the order of the [Powerup<n>] sections of LightCycles.txt.
enum LightCyclePowerupType
{
	kLCPowerup_Shield = 0,
	kLCPowerup_Turbo,
	kLCPowerup_TrailSpike,
	kLCPowerup_Missile,
	kLCPowerup_WallExtender,
	kLCPowerup_TurboCurse,
	kLCPowerup_Grab,
	kLCPowerup_TrailReset,
	kLCPowerup_ForceUse,
	kLCPowerup_Random,
	kLCPowerup_Count,
	kLCPowerup_None = 0xff,
};

// Names of the level property Type, and of the ClientFX WORLDS_LCPowerup_<name>_pickup, _touch and _active.
static const char* const g_aszLCPowerupNames[kLCPowerup_Count] =
{
	"Shield", "Turbo", "TrailSpike", "Missile", "WallExtender", "TurboCurse", "Grab", "TrailReset", "ForceUse", "Random",
};

// The trail points are on the floor under the cycle. The wall goes up from there.
#define LIGHTCYCLE_WALL_HEIGHT		80.0f

// Two walls on different floors do not touch if their heights differ by more than this.
#define LIGHTCYCLE_WALL_LEVEL_DIFF	LIGHTCYCLE_WALL_HEIGHT

// The size of the player cycle in the crash tests (retail OBJECT.LTO 0x100bb28e). An AI cycle uses the
// default dims of its object, 1 unit.
#define LIGHTCYCLE_PLAYER_SIZE		4.0f

// The half width of a cycle body across its heading in the crash tests (retail 0x100bbcc0).
#define LIGHTCYCLE_BODY_HALF_WIDTH	16.0f

// A sever leaves this gap on each side of the cut point (retail OBJECT.LTO 0x1028fcc8).
#define LIGHTCYCLE_SEVER_GAP		64.0f

// Container codes of LightCycleSpeedZone and LightCycleSlowZone, above the codes of ContainerCodes.h.
const ContainerCode CC_LIGHTCYCLE_SPEEDZONE	= (ContainerCode)100;
const ContainerCode CC_LIGHTCYCLE_SLOWZONE	= (ContainerCode)101;

#define LIGHTCYCLE_PLAYER_COLOR			"LightCycleBlue"
#define LIGHTCYCLE_PLAYER_SUPER_COLOR	"LightCycleBlueSuper"

#endif // __LIGHT_CYCLE_SHARED_H__
