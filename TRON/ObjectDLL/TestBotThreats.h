#ifndef __TEST_BOT_THREATS_H__
#define __TEST_BOT_THREATS_H__

#include <string>
#include "ltbasetypes.h"

class CPlayerObj;

// The fight data of the test bot, from the retail AI state on the server. One line for each item:
//  E <name> <x y z> <vx vy vz> <half height> <distance> <los> <targets the player> <can shoot the player>
//    <health> <max health> <attack ranged min> <attack ranged max> <weapon>
//    <AI weapon type: 1 ranged, 2 melee, 3 thrown> <range status of the brain for that weapon: 0 ok, 1 too close, 2 too far, -1 no target>
//    <attack thrown min> <attack thrown max> <attack melee max> <AI burst interval min> <max> <ammo damage>
//    <ammo area damage radius> <projectile speed, 0 for a vector or melee weapon> <AI state>
//  P <x y z> <vx vy vz> <firer> <weapon>    a projectile of an AI near the player
//  F <name> <x y z> <clear line to the player> <hit points> <max hit points>  a Finder sentry (hitscan)
//  H <name> <x y z> <class> <health> <energy>  a core dump or a patch routine, with what it gives now (-1: no end)
//  C <name> <x y z>                         a cover node that no hostile AI sees (Cover request only)
//  L <name> <damage type> <damage>          the last damager of the player
//  S <throws> <wall> <enemy> <other character> <other>  the throws of the player and the first impact of each disc, since the start
//    of the server (a disc that hits nothing counts only as a throw), then the point of the last wall impact,
//    the enemy impacts that a block stopped and the enemy of the last enemy impact
namespace TestBotThreats
{
	std::string	Describe(CPlayerObj* pPlayer, float fRadius, const LTVector* pViewFrom = LTNULL);
	std::string	DescribeCover(CPlayerObj* pPlayer, float fRadius, bool bFinders);
	// The retail data of each hostile AI: template, brain (attack ranges, dodge, block, cover times), weapon, ammo, goal set and goals.
	std::string	DescribeAIData(CPlayerObj* pPlayer, float fRadius);
	// The first impact of a disc that the player throws: the fight counts the throws that hit a wall.
	void		NoteDiscThrow(HOBJECT hFirer, HOBJECT hDisc);
	void		NoteDiscImpact(HOBJECT hFirer, HOBJECT hDisc, HOBJECT hObj);
	// The touch queue of the disc gives the surface and the block result.
	void		NoteDiscCollision(HOBJECT hFirer, HOBJECT hDisc, HOBJECT hObj, bool bInvisibleSurface, bool bBlocked);
	// The line of a disc throw, with the rules of the projectile: a point that passes the invisible surfaces and stops at
	// the world, a solid world model or the box of a character. One word: clear, or the first thing in the way.
	std::string	DescribeFireLine(CPlayerObj* pPlayer, const LTVector& vFrom, const LTVector& vTo);
	// The hostile AIs that would see the player if it stood at the floor point now (the retail sight test of each AI),
	// and the Finders in range with a clear line. Each item: " <name>:<distance>", a "~" before a Finder that does not face
	// the point now: it still counts. " -" if none.
	std::string	DescribeSeen(CPlayerObj* pPlayer, const LTVector& vFeet, bool bWhy);
	// The ends of the hostile AIs and the Finders, sampled each frame: a death and a removal by the level stay apart.
	// A new player object (a world load, a save load) starts a new count.
	void		UpdateTally(CPlayerObj* pPlayer);
	// CCharacter::StartDeath calls it. A dead IC derezzes and can leave the AI list before a tally sample sees it dead.
	void		NoteDeath(HOBJECT hCharacter);
	// Finder::HandleDestroy calls it. A destroyed Finder leaves the world before a tally sample reads its death count.
	void		NoteFinderDeath(HOBJECT hFinder, uint32 nDeaths);
	std::string	DescribeTally();
	// The bot saves and loads the tally with each save slot, so that a count goes on after a load in the same game.
	// The snapshots stay in memory: a save of an earlier game has none.
	std::string	SaveTally(int nSlot);
	std::string	LoadTally(int nSlot);
}

#endif
