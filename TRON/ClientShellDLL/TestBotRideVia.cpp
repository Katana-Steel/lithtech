#include "Stdafx.h"
#include "TestBot.h"
#include "LightCycleArena.h"

// A light cycle level can be a long track of corridors and gates (m06-03). The fight mode rides only to race ends,
// so "ride fight via <x> <z> ..." gives it waypoints: the first point still ahead is its only goal.

namespace
{
	const float kViaReached = 512.0f;
	const float kViaHalfBox = 256.0f;
}

// With waypoints ahead, sets the first one as the goal of the fight mode and returns true.
bool CTestBot::RideViaGoal(Command& cmd)
{
	if (cmd.aVia.empty()) return false;
	CLightCycleArena::Goal goal;
	char szName[32];
	snprintf(szName, sizeof(szName), "via%u", (unsigned)cmd.aVia.size());
	goal.sName = szName;
	goal.x0 = cmd.aVia[0].x - kViaHalfBox;
	goal.x1 = cmd.aVia[0].x + kViaHalfBox;
	goal.z0 = cmd.aVia[0].z - kViaHalfBox;
	goal.z1 = cmd.aVia[0].z + kViaHalfBox;
	goal.bLocked = false;
	CLightCycleArena::SetGoals(std::vector<CLightCycleArena::Goal>(1, goal));
	return true;
}

// Drops the waypoints that the cycle reached. Returns true when it reached the last one.
bool CTestBot::RideViaReached(Command& cmd, const LTVector& vCycle)
{
	if (cmd.aVia.empty()) return false;
	const float dx = cmd.aVia[0].x - vCycle.x, dz = cmd.aVia[0].z - vCycle.z;
	if (dx * dx + dz * dz > kViaReached * kViaReached) return false;
	char szLine[96];
	snprintf(szLine, sizeof(szLine), "via (%.0f %.0f) reached, %u more", cmd.aVia[0].x, cmd.aVia[0].z, (unsigned)cmd.aVia.size() - 1);
	Log(cmd.sId, "info", szLine);
	cmd.aVia.erase(cmd.aVia.begin());
	if (cmd.aVia.empty()) return true;
	RideViaGoal(cmd);
	return false;
}
