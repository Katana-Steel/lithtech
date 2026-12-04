#ifndef __TEST_BOT_NAV_H__
#define __TEST_BOT_NAV_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// The local path search of the test bot, for the places without AI volumes. It probes the world with rays
// on a grid of floor cells: a floor ray finds the floor of each cell, a knee and a chest ray test the
// passage to the next cell. A step up to fMaxClimb needs a jump, and a gap up to fMaxGap is a jump.
namespace TestBotNav
{
	struct PathPoint
	{
		PathPoint() : vPos(0.0f, 0.0f, 0.0f), bJump(false), cKind('m') {}
		LTVector	vPos;		// a floor point
		bool		bJump;		// the player must jump on the way from the last point to this one
		// The way from the last point on an AI volume path: m (walk), u (jump up), d (drop down), o (jump over a gap),
		// l (ladder), r (through a door).
		char		cKind;
		std::string	sLink;		// the AI volume link "<volume>><volume>" of the point, or empty
	};
	// A dry run of the player mover on the walk from vFrom to vTo (feet points): an object with the flags and the dims of the
	// player moves with MoveObject and falls after each step, so the engine does the stair steps and the player blockers.
	// A ledge up to fMaxClimb or a gap up to fMaxGap adds a take-off point and a landing point (bJump) to aJumps.
	// A corner on the line adds a walk point to the side.
	// A character does not block it. The empty string if the walk is open, else the reason. vEnd gets the feet at the end of the dry run.
	// A world model that stops the box (a door, a gate, a platform that the level moves) does not block the leg: the real walk
	// tests it. If bDoor is true, the leg passes a door, and the box passes a world model before it tries a jump.
	std::string	CheckLeg(const LTVector& vFrom, const LTVector& vTo, const LTVector& vPlayerDims, bool bDoor, float fMaxClimb, float fMaxGap,
					std::vector<PathPoint>& aJumps, LTVector& vEnd, std::string* pTrace = LTNULL);

	// True if a damage volume is over the floor: a pus pit, a fall, a fire. Plain volume brushes (CC_VOLUME) can
	// damage too, but most of them do not: bPlainVolumes adds them.
	bool	IsHazard(float x, float fFloor, float z, bool bPlainVolumes);

	// The volume brushes that damage, from the server: the client cannot see their damage. IsHazard counts the boxes
	// that are on, at the height of the player body.
	struct DamageVolume
	{
		std::string	sName;
		LTVector	vMin, vMax;
		bool		bOn;
		bool		bPad;	// a teleport pad (a data stream), not a damage volume
	};
	void	SetDamageVolumes(const std::vector<DamageVolume>& aVolumes);
	// The name of a damage volume that is on, over the floor point, or an empty string.
	std::string	DamageVolumeAt(float x, float fFloor, float z);
	// True if the floor point is on a teleport pad of the server list.
	bool	PadAt(float x, float fFloor, float z);

	// The highest floor under the point, from fTop down 4000 units. False if none.
	bool	FloorUnder(float x, float z, float fTop, float& fFloor);
	// The highest floor under the box of the player (half width fHalfWidth) at the point: the player stands on it.
	bool	BoxFloorUnder(float x, float z, float fTop, float fHalfWidth, float& fFloor);

	// vFrom is the feet of the player. If bFloorGoal is false, vTo is the centre of an object: a floor
	// from 250 under it to 200 over it is a goal. False if no path is found; sNote then tells why.
	// fMaxClimb is the highest ledge that a jump reaches. fMaxGap is the longest jump, from cell to cell.
	// If bProbe is true, a probe with the player box also tests each walk: it is slower and stricter near walls.
	bool	Plan(const LTVector& vFrom, const LTVector& vTo, const LTVector& vPlayerDims, float fRadius, bool bFloorGoal, float fMaxClimb, float fMaxGap, bool bProbe,
				std::vector<PathPoint>& aPath, std::string& sNote);
}

#endif
