#ifndef __LIGHT_CYCLE_AUTOPILOT_H__
#define __LIGHT_CYCLE_AUTOPILOT_H__

#include "ltbasetypes.h"
#include "LightCyclePlanner.h"
#include "LightCycleArena.h"
#include <string>
#include <vector>

class CLightCycleClientMgr;

// Test tool: LT_LC_AUTOPILOT=1 steers the local cycle with sensors like the AI sensors, so a race can
// run to its end without a person at the keys. The cycle can crash. It is off by default.
// LT_LC_ROUTE=<file> makes it follow a route computed offline from the map (plan.mjs). Lines:
//   grid|<file>                      the clearance grid of the planner
//   name|x z x z ... [; closed x0 z0 x1 z1 ...] [; region x0 z0 x1 z1]
// A leg is a list of turn points, "loop" + the points of a closed hold loop (after the leg "<name>-in"),
// "hold" + a region, or "exit" + points: the console variable LTAutopilotLeg starts an exit leg. "closed" lists
// the closed gates of the leg. "riders-down" starts an exit leg after the last rider crashed. A trail that
// blocks the route makes the planner find a way back to it (LightCyclePlanner).
class CLightCycleAutopilot
{
	public :

		CLightCycleAutopilot();

		static bool	IsEnabled();
		// The test bot sets a route file. It replaces LT_LC_ROUTE and turns the autopilot on. Empty turns it off.
		static void	SetBotRoute(const char* szFile);
		static const char*	GetRouteFile();
		// The test bot turns the autopilot on without a route: it rides with sensors and to LTAutopilotGoal.
		static void	SetBotRide(bool bOn);
		// The test bot rides in the fight mode (CLightCycleArena) instead of the sensor rules.
		static void	SetBotFight(bool bOn);
		// The fight mode builds its grid again at the next frame: a gate of the level opened.
		static void	RebuildArena();

		// The race of the local cycle starts again: forget the last turn.
		void	Reset();

		// Called once each frame while the local cycle rides.
		void	Update(CLightCycleClientMgr& cycleMgr);

	private :

		struct RouteLeg
		{
			enum Kind { kPath, kLoop, kHold, kExit };
			std::string			sName;
			Kind				eKind;
			std::vector<LCPlanPoint>	aPoints;
			std::vector<float>	aClosed;
			std::vector<float>	aRegion;
			bool				bRidersDown;	// an exit leg that starts by itself when no rider is left
		};

		void	Turn(CLightCycleClientMgr& cycleMgr, bool bRight, const char* szReason);
		bool	GetGoal(const LTVector& vPos, LTVector& vGoal);
		bool	LoadRoute();
		void	StartLeg(int nLeg);
		void	StartExitLeg(int nLeg, const char* szWhy);
		void	UpdateRoute(CLightCycleClientMgr& cycleMgr);
		void	PrintLog(const std::string& sLog);

		std::vector<RouteLeg>	m_aLegs;
		int		m_nLeg;			// the leg that the cycle rides, -1 without a route
		int		m_nRides;
		int		m_nBotRoute;	// the route of SetBotRoute that the rides count
		std::string	m_sLegCmd;		// the last value of LTAutopilotLeg that the autopilot used
		bool	m_bRidersSeen;
		bool	m_bRidersDownDone;
		CLightCycleDriver	m_Driver;
		CLightCycleArena	m_Arena;
		// The next grid after RebuildArena(): m_Arena steers until it is ready.
		CLightCycleArena	m_ArenaNext;
		bool				m_bArenaNext;
		std::vector<LCPlanWall>		m_aWalls;
		std::vector<LCPlanRider>	m_aRiders;

		float	m_fLastTurnTime;
		float	m_fNextWanderTime;
};

#endif
