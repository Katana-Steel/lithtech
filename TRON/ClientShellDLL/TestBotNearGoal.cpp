#include "Stdafx.h"
#include "TestBot.h"
#include <stdio.h>

// An AI volume path can take a long way round to a goal near the player. m04-03 t73d: from (3940 4704 -7464),
// on the floor of Health01, the path went down to the lower level (4136 4544 -7422), and the grid found no way
// down. The bot stood until the timeout. When the grid cannot reach the next point of the path and the goal is near,
// the grid plans to the goal.
namespace
{
	const float kNearGoal = 600.0f;
}

bool CTestBot::PlanGridToNearGoal(Mover& move)
{
	const TestBotNav::PathPoint& goal = move.aPoints.back();
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims)) return false;
	LTVector vFlat = goal.vPos - vPos;
	vFlat.y = 0.0f;
	if (vFlat.Mag() > kNearGoal) return false;
	std::vector<TestBotNav::PathPoint> aPath;
	if (!PlanGrid(move, goal.vPos, move.bFloorGoal, aPath))
	{
		Log(m_bCurrent ? m_Current.sId : "-", "info", "no grid path to the goal either: " + move.sNote);
		return false;
	}
	char sz[160];
	snprintf(sz, sizeof(sz), "the grid plans to the goal (%.0f %.0f %.0f), %.0f away, and skips the AI volume path: ",
		goal.vPos.x, goal.vPos.y, goal.vPos.z, vFlat.Mag());
	Log(m_bCurrent ? m_Current.sId : "-", "info", sz + move.sNote);
	SetPath(move, aPath);
	return true;
}
