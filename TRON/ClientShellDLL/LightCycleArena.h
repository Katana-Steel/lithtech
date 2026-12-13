#ifndef __LIGHT_CYCLE_ARENA_H__
#define __LIGHT_CYCLE_ARENA_H__

#include "ltbasetypes.h"
#include <map>
#include <string>
#include <vector>

class CLightCycleClientMgr;
struct LIGHTCYCLE_SPEEDS;

// LT_LC_TRACE=<file>: one JSON line per call (the time first), for the analysis of the fight mode.
void LightCycleTrace(const char* szFormat, ...);

// The fight mode of the light cycle autopilot (a test tool, "ride fight" of the test bot). It needs no route:
// - At the start of a ride it builds a grid of the arena (cells of kArenaCell) with rays from the start point: the floor
//   of each cell and the walls between cells. The build runs over some frames.
// - Each update it puts the trails on the grid and tracks each rider: head, heading, speed.
// - For each move (on, left, right) a flood fill with time gives the cells that the local cycle reaches before
//   every rider (a Voronoi split of the free space). A move is unsafe if a rider can reach a cell of its road
//   before the local cycle plus a margin. The best safe move has the most own cells less the cells of the riders,
//   and a move with fewer own cells than the riders is taken only without another one.
// - Without a goal, a look-ahead chooses the move (Search): 1.6 s of each plan (a first move now, at most one more turn
//   later), with each rider moved by the retail chase rule and the exact trails. A plan that crashes scores by the time
//   of its crash. A plan that lives scores the cells that the cycle reaches before a rider at its end (a rider claims
//   cells for 0.8 s only), more for each rider that crashes, less for each turn and for riders near.
// - Hunt: after kHuntAfter without a rider crash, the most own cells choose the move again (it fights near the riders).
// - A race end (a player trigger of the test bot list, on the grid) that is unlocked, or any of them after the last rider
//   crashed, makes it ride the shortest free way there.
// - Without a powerup and with a safe move, it rides to a shown powerup in the open that it reaches first in a few seconds.
// - A trap: a move whose free space is less than a third of the best move, or less than 4 s of ride. It is taken
//   only without another move. A second turn to the same side within 2.5 s needs more gain (no spiral into the trail).
// - Loops: the third turn to the same side in a row costs more, in the look-ahead and in the hunt. A plan that ends in a
//   pocket with a narrow mouth that a rider can reach soon scores only the cells of the pocket (PocketCells); in the hunt,
//   a move into such a pocket counts only its cells.
// - Turbo: to win a race to a cell against a rider, on a long free road to the goal, or to escape when a rider can
//   reach every road first. Shield: when a rider can cut the road, or when each move is a trap. The other
//   powerups: when a rider is ahead. The log gives each pickup and each use.
class CLightCycleArena
{
	public :

		struct Goal
		{
			std::string	sName;
			float		x0, z0, x1, z1;
			bool		bLocked;
		};

		// The test bot gives the player triggers near the cycle.
		static void	SetGoals(const std::vector<Goal>& aGoals);

		CLightCycleArena();

		void	Reset();

		// One frame of the ride. Returns -1 (turn left), 0 or 1 (turn right). bTurnOk: the time since the last turn
		// allows a turn that is not forced; fTurnWait: the time until it does; fTurnGap: the time between two turns that
		// are not forced. Returns false while the grid is not ready: the caller steers.
		bool	Update(CLightCycleClientMgr& cycleMgr, bool bTurnOk, float fTurnWait, float fTurnGap, int& nTurn, std::string& sWhy);

		struct Segment
		{
			float	x0, z0, x1, z1;
		};

	private :

		// What a rider knows (AILightCycle): the state of Decide (kRider_*), the side of states 2 and 3 (-1 left, 1 right,
		// 0 none) and the point where state 3 last saw the trail of the player; the view of LookAtPlayer: in sight, the view
		// point and its distance (the local cycle, or the point that blocks the line), the point of the last sighting and
		// whether the rider can see it.
		enum { kRider_Ride = 0, kRider_Chase = 1, kRider_TurnToSide = 2, kRider_Alongside = 3, kRider_Powerup = 4 };
		// The cause of a crash in the plans. Only the first three are kills of the local cycle.
		enum { kKill_None = 0, kKill_BotTrail = 1, kKill_BotBody = 2, kKill_Missile = 3, kKill_OtherTrail = 4, kKill_RiderBody = 5, kKill_Box = 6 };
		static bool	BotKill(int nCause) { return nCause >= kKill_BotTrail && nCause <= kKill_Missile; }
		// The part of the kill value for a kill of this cause: the hit rate of such kill plans in the game, over the best one.
		static float	KillSureness(int nCause, bool bBlind);
		struct RiderMind
		{
			int		nState;
			int		nSide;
			float	fSavedX, fSavedZ;
			bool	bSight;
			bool	bLastSeenVisible;
			bool	bSeenOnce;
			float	fViewX, fViewZ, fViewDist;
			float	fSeenX, fSeenZ;
			// State 4: the points of the ride to a powerup (the point of the line level with it, then the powerup), and the
			// powerup. bHeld: the rider holds a powerup and looks for none.
			int		nPath;
			float	aPath[2][2];
			float	fGoalX, fGoalZ;
			bool	bHeld;
		};

		struct Rider
		{
			LTVector	vLast;
			float		fLastTime;
			float		fSpeed;
			int			nHeading;
			bool		bSeen;
			// The mind of the rider, tracked at each decision (TrackRiderView), and its heading at the last decision.
			RiderMind	mind;
			int			nViewHeading;
			bool		bModelLogged;
			bool		bOffGrid;
			// The zone add of the rider (CLightCycleSpeed): tracked from its zone at each update, with the rates of its color.
			float		fZoneAdd;
			float		fNormal;	// the speed without the zone add
			float		fZoneUp, fZoneDown;
			// The client saw the rider take a powerup: it holds one up to this time (the retail hold time of most types).
			float		fHeldUntil;
		};

		int		CellAt(float x, float z) const;
		// All cells within nRadius cells are free floor without a trail.
		bool	IsInOpen(int nCell, int nRadius) const;
		bool	IsOpen(int nCell, int nHeading) const;
		// The run cost of a plan: its turns that make the third (or later) turn of a run (SameSideRun).
		float	PlanRunCost(int nMove, int nTurnStep, int nSecondMove) const;
		bool	WorldFree(int nCell, int nHeading, float fDist) const;
		// The speed zones of the grid (GetLightCycleZone at the floor), sampled at 4 points of each free cell after the build.
		// Returns kLightCycleZone_None, _Speed or _Slow.
		int		ZoneAt(float x, float z) const;
		// Retail 0x1002c430 and 0x1002c490: a zone acts on a rider whose box (the half length along the heading, kRiderHalfWidth
		// across) is in it, a speed zone first.
		int		RiderZone(float x, float z, int nHeading) const;
		int		CellZone(int nCell) const;
		void	SampleZones(int nBudget);
		int		Neighbor(int nCell, int nHeading) const;
		void	BuildStep(int nRayBudget);
		bool	TestEdge(int nCell, int nHeading);
		void	MarkWalls(const std::vector< std::vector<LTVector> >& aWalls);
		// Time flood fill from nStart (reached at fStart), with no step back to nBack. aTime gets seconds per cell.
		// With speed zones on the grid, the speed of the flood follows the zones: up to the zone speed in a speed zone, down to
		// the slow zone speed in a slow zone, and back to fBase out of them: down at fDown, up at twice that (the turns of a path are
		// not known).
		void	Flood(int nStart, int nBack, float fStart, float fSpeed, std::vector<float>& aTime, float fBase = 0.0f, float fDown = 0.0f) const;
		void	GoalCells(const Goal& goal, std::vector<int>& aCells) const;
		void	GoalField(std::vector<int>& aDist) const;
		struct PowerupCase
		{
			float	fMargin;
			float	fFront;
			bool	bRiderAhead;
			bool	bGoal;
			bool	bBoxed;		// each move is a trap, or no move is free
			bool	bAnySafe;
			bool	bSearch;		// the look-ahead chose the move
			bool	bAllCrash;		// each plan of the look-ahead crashes
			bool	bTurbo;			// the look-ahead wants the turbo now
			const char*	szTurboWhy;
			bool	bMissile;		// the look-ahead wants the missile now
			const char*	szMissileWhy;
			bool	bMissileLine;	// a rider will be on the line of a missile
			bool	bRiderBeside;	// a rider rides beside the cycle (a trail spike)
			float	fHeld;			// the time since the pickup
		};
		void	UsePowerup(CLightCycleClientMgr& cycleMgr, const PowerupCase& pc);
		// A held powerup that the look-ahead can replace: none, or one of no use to the bot.
		static bool	IsFreeSlot(uint8 nPowerup);

		// The look-ahead of the fight mode. Each plan is a first move now and at most one more turn later. The
		// search moves the local cycle on the plan and each rider with a model of the retail chase rule
		// (AILightCycle::Decide), on the exact trail segments, and scores the end state.
		struct SimCycle
		{
			int		nId;
			float	x, z;
			int		nHeading;
			float	fSpeed, fMaxSpeed;
			float	fCornerX, fCornerZ;
			int		nLastSide;	// the side of the last turn: -1 left, 1 right, 0 not known
			// The speed (CLightCycleSpeed): max(fMin, fBase + fAdd - fTurnSub). fAdd is the trail add: it grows at the
			// wall rate (WallRate of the gap to a parallel trail) x fWallUp up to fAddMax, and falls at fAddDown away from
			// trails. A turn adds fLoss x (speed - fMin) to fTurnSub, which comes back at fRecover: with bAccel (the
			// local cycle holds the accelerator) plus the wall rate x fWallUp, else at the wall rate alone near a trail.
			float	fAdd;
			float	fAddMax;
			float	fBase, fMin, fLoss, fTurnSub, fRecover, fWallUp, fAddDown;
			bool	bAccel;
			// The zone add (CLightCycleSpeed): in a zone it goes to the zone speed at the zone rate, out of it back to 0 at fZoneUp or
			// fZoneDown. nZone: the zone at the last step; a turn in a zone costs no speed.
			float	fZoneAdd, fZoneUp, fZoneDown;
			int		nZone;
			float	fHalfWidth;	// the half width of the cycle for the wall gap
			bool	bNear;		// a trail within MaxWallDist at this step
			float	fWallRate;
			// Riders: the mind of AILightCycle::Decide (RiderMind), and the time of a homing turn that waits in the plan.
			RiderMind	mind;
			float	fBlind;
			// A rider on a cell that is not free floor of the grid, or closed ahead and behind (a part that the grid does not
			// hold): it rides on in the plans, with no crash and no decision.
			bool	bOffGrid;
			float	fKillTime;	// the time of its crash in the plan, or -1
			int		nKillCause;	// kKill_*: what crashes it in the plan
			int		nEscapes;	// a rider that the local cycle kills: its free sides (0 to 2) just before the crash
			bool	bKillBlind;	// at its crash the rider sensors do not see the trail of the local cycle
			bool	bDead;
			bool	bShield;
			// The rider sensors see its trail. A cut of the trail makes the cut part the piece that the sensors see, until it is gone
			// (CLightCycleMgr::GetSensedPiece): a plan in which a rider shield breaks the trail of the local cycle hides its trail.
			bool	bSensed;
			// Riders: the sensor lengths of the cycle type (LightCycles.txt): side, far side (FrontSensorDist x 10).
			float	fSideSensor, fFarSensor;
			float	fNotice;	// PlayerNoticeDist
			std::vector<Segment>	aPath;	// the trail that the plan adds, the last part ends at the head
		};
		// The speed of a cycle without the loss of its last turns: the speed that it rides at in the next seconds.
		static float	CruiseSpeed(const SimCycle& c);
		// A touch of the local cycle and the body box of a rider in the plans, with fAcrossBox across the rider.
		static bool	BodyTouch(const SimCycle& bot, const SimCycle& r, float fAcrossBox);
		// The cycles of a plan at the times of kPredictSteps: rider id (-1: the local cycle), x, z, speed, heading, crashed (1).
		struct PredictSet
		{
			int		n[3];
			float	a[3][8][6];
			// The riders that crash in the plan: id, kKill_*, time.
			int		nDead;
			float	aDead[8][3];
		};
		struct SearchResult
		{
			bool	bDone;
			float	aScore[3];		// the best plan of each first move
			float	aDeath[3];		// the death time of that plan (-1: it lives)
			int		nMove;			// the first move of the best plan
			int		nTurnStep;		// the step of the second turn of the best plan (-1: none)
			int		nSecondMove;
			int		nPlans;
			float	fMs;
			PredictSet	pred;		// the cycles of the best plan
			int		nBoxNow;		// the riders that the sensor rule crashes at the start state, and their ids
			int		aBoxNow[8];
			int		nPocket;		// the pocket cells at the end of the best plan (-1: no pocket)
			float	fKillValue;		// the kill value of the best plan after the variants, and its kill chance
			float	fKillChance;
			int		nKillRider;		// the first rider that the best plan kills (-1: none), when, how, and its free sides
			float	fKillTime;
			int		nKillCause;
			int		nKillEscapes;
			bool	bKillBlind;
			int		nVariants;		// the plans checked with the rider variants
			bool	bCommit;		// the best plan is the rest of the plan of the last decision
			float	fTurnAt;		// the absolute time of the second turn of the best plan
			int		nPowerup;		// the powerup that the best plan takes (index in m_aSimPowerups, -1: none)
			bool	bShieldSpent;	// the best plan breaks a trail with the shield
			bool	bTurbo;			// the best plan needs the turbo now (a held turbo makes a kill or an escape)
			const char*	szTurboWhy;
			bool	bMissile;		// the best plan fires the held missile (a kill, or a cut through the trail ahead)
			const char*	szMissileWhy;
			int		nMissileHeading;	// the heading of the shot: after the first turn of the plan if it turns
			bool	bSealable;
			bool	bHug;			// the best plan is a hug plan with its turn in the horizon (fTurnAt)
			bool	bRoute;			// each plan crashes, and the move is the first move of the route out (RouteOut)
			bool	bRide;			// each plan crashes, and the move has the longest ride (RideOut)
			float	aTerms[3][4];	// the best plan of each first move: fSpace, fChase, fEdge, fOpen
			float	aPlanRide[3];	// the best living plan of each first move: the ride after its end in seconds (PlanRide, -1: none)
			float	fPlanRideMs;
			int		nRideCut;		// the moves whose plans lose points for a short ride after the end (bits)
			int		nRawMove;		// the first move of the best plan without the turn rules (kBackCost, kTurnMargin)
			int		nBackPlans;		// the plans that lose kBackCost
			bool	bMargin;		// kTurnMargin applies to the turns now
		};
		// Each plan crashes: a drivable route out of the lanes (RouteOut). Cells of kRouteCell in a window around the cycle:
		// a cell is closed by the walls of the grid, the exact trails and the road of each rider for kRouteRiderTime. A cell
		// is clear if no closed cell touches it. A region of clear cells is room if it holds kRouteRoomTime of ride or touches
		// the edge of the window. For each first move a flood with the turn gap (a state is a cell, a heading and the cells
		// since the last turn) finds the cheapest way to room: a cell next to a closed cell costs more, so the route keeps to
		// the middle of a lane.
		struct RouteResult
		{
			bool	bDone;
			bool	bInRoom;		// the straight move reaches room within kRouteSlack: no route needed
			int		aCost[3];		// the cost of the route of each move (-1: no route, -2: the move is not possible now)
			int		nMove;			// the move of the cheapest route (-1: none)
			int		nStates;
			float	fMs;
		};
		void	RouteOut(const std::vector<SimCycle>& aStart, const float aFront[3], RouteResult& route);
		int		RouteFlood(int nMove, int nHeading, int nGap, int nAhead, int& nStates);
		// Each plan crashes: a ride of up to kRideTime for each first move, on the cells of the search window (RasterTrails)
		// and with the turn gap. The ride lays its own trail. The road of each rider for kRouteRiderTime is closed. A ride
		// is the best of three ways to ride: to the most free cells, with a wall on the left, with a wall on the right.
		// A turn now does not need the turn gap: a quick second turn can be the only way out.
		struct RideResult
		{
			bool	bDone;
			float	aSec[3];		// the ride of each move in seconds (-1: the move is not possible)
			int		nMove;		// the move of the longest ride
			float	fMs;
		};
		void	RideOut(const std::vector<SimCycle>& aStart, const float aFront[3], RideResult& ride);
		// The steps of one ride from cell (i, k) on heading nHeading, nGap steps after the last turn (nGapFull: the turn gap).
		// nPolicy: 0 the most free cells, 1 a wall on the left, 2 a wall on the right.
		int		RideSteps(int i, int k, int nHeading, int nGap, int nGapFull, int nMax, int nPolicy);
		int		RideFlood(int i, int k, int nCap);
		// The window of the search with the road of each rider for kRouteRiderTime closed (m_aRideBlock).
		void	BuildRideBlock(const std::vector<SimCycle>& aStart);
		// A ride of up to kRideTime from the end of a plan (aSim after SimulatePlan): its paths are closed. fSince: the time
		// since the last turn of the local cycle at the plan end. Returns the seconds of the longest ride.
		float	PlanRide(const std::vector<SimCycle>& aSim, float fSince);
		// The free part (0 to 1) of the cells of kRouteCell in a square of nHalf cells to each side of (fX, fZ), on the
		// window of the search (m_aFineSum). Cells out of the window are closed.
		float	OpenPart(float fX, float fZ, int nHalf, bool bClipped = false) const;
		void	BuildSegments(const std::vector< std::vector<LTVector> >& aWalls);
		// With bSkipOwn, the trail of the local cycle (m_nOwnWall and the path of aSim[0]) is not a hit.
		// With pbPlayer, it tells if the nearest hit is the trail of the local cycle.
		float	CastAxis(float x, float z, int nHeading, float fDist, const std::vector<SimCycle>& aSim, bool bEdges, bool bSkipOwn = false, bool* pbPlayer = LTNULL,
			bool bSensor = false) const;
		// The AI volume boxes of the riders (CLightCycleClientMgr::GetAIBoxes), the enabled ones, by cell of the grid.
		void	BuildBoxIndex(const CLightCycleClientMgr& cycleMgr);
		// Retail 0x1000a6d0 on an axis ray from (x, z): the distance to the nearest crossing with a top edge of an enabled
		// AI volume box, or -1. pbInside: (x, z) is in such a box (retail 0x1000a660).
		float	BoxAxis(float x, float z, int nHeading, float fDist, bool* pbInside) const;
		// A sensor ray of a rider (AILightCycle::Sense): from (x, z), 1 unit out, to fDist along the heading; the trails
		// first, then the AI volume boxes. Returns the distance from the start of the ray, or -1. bCrash: the ray starts
		// in a box and hits nothing (retail 0x10002fb7: the rider crashes).
		float	RiderRay(float x, float z, int nHeading, float fDist, const std::vector<SimCycle>& aSim, bool& bCrash, bool* pbPlayer = LTNULL, bool* pbTrail = LTNULL) const;
		// The line of sight of a rider (AILightCycle::LookAtPlayer, retail 0x10003640): no trail and no AI volume box cuts the
		// segment. If one does, pfBlock gets the part of the segment to the nearest cut.
		bool	SightClear(float x0, float z0, float x1, float z1, const std::vector<SimCycle>& aSim, float* pfBlock = LTNULL) const;
		// One think of a rider (AILightCycle::Update and Decide) on the model: the view (each kSightSteps with bSight), the
		// sensors, the turn gate and the rules of its state. fDt is the time since the last think (for a homing turn).
		// Returns the new heading, -1 for no turn, or -2 if a sensor ray in an AI volume box crashes the rider.
		// The free sides (0 to 2) of a rider: its side rays of the side sensor length hit nothing.
		// The sensor rule of RiderThink alone: a side ray or the front rays that start in a box crash the rider.
		// The wall w of aWalls for the rider sensors: the piece that they see, and its cycle (if any) is not cut in the plan.
		bool	WallSensed(int w, const std::vector<SimCycle>& aSim) const;
		bool	SensorCrash(const SimCycle& r, const std::vector<SimCycle>& aSim) const;
		int		FreeSides(const SimCycle& r, const std::vector<SimCycle>& aSim) const;
		// AILightCycle::SeekPowerup on the heading nHeading: start state 4 to the nearest shown powerup.
		void	RiderSeek(SimCycle& r, int nHeading, const SimCycle& bot, const std::vector<SimCycle>& aSim) const;
		// The rules of AILightCycle::Decide. bDecided: the turn gate let the rider decide.
		int		RiderDecide(SimCycle& r, const SimCycle& bot, const std::vector<SimCycle>& aSim, bool bSight, float fDt, bool& bDecided) const;
		int		RiderThink(SimCycle& r, const SimCycle& bot, const std::vector<SimCycle>& aSim, bool bSight, float fDt) const;
		static void	TurnCycle(SimCycle& c, int nHeading);
		// The wall rate of a cycle: CLightCycleSpeed::WallRate of the gap between its side and the nearest trail beside it.
		float	SideWallRate(const SimCycle& c, const std::vector<SimCycle>& aSim) const;
		// The free distance along a heading to a wall of the grid (no trail), up to fDist; -1 if none.
		float	WorldAxis(float x, float z, int nHeading, float fDist) const;
		// A hit at (x, z) is in a cut of a missile of the plan.
		bool	InCut(float x, float z) const;
		// One step of the missile of a plan: the rider bodies, the world, the trail cuts.
		void	MoveMissile(std::vector<SimCycle>& aSim, float fNow);
		// The speed values of a rider from its color and the difficulty (AILightCycle::GetBaseSpeed).
		void	RiderSpeeds(uint8 nColorId, const LIGHTCYCLE_SPEEDS& local, SimCycle& c);
		// The view and the state 3 of a rider at this decision, for the start of the plans.
		void	TrackRiderView(Rider& r, SimCycle& c, const SimCycle& bot, const std::vector<SimCycle>& aNone);
		// The second turn of the committed plan, between two decisions: at its time, or for a hug plan at kHugDist before the trail.
		void	FireCommittedTurn(CLightCycleClientMgr& cycleMgr, float fNow, float fFrame, bool bTurnOk, const LTVector& vPos, int& nTurn, std::string& sWhy);
		void	FirePendingMissile(CLightCycleClientMgr& cycleMgr, float fNow);
		struct PlanResult
		{
			float	fScore;
			float	fDeath;		// the crash time of the local cycle (-1: it lives)
			float	fKillValue;	// the part of fScore that the kills give
			int		nKillRider;	// the first rider that the local cycle kills (-1: none)
			float	fKillTime;
			int		nKillCause;	// kKill_* and the free sides of that rider
			int		nKillEscapes;
			bool	bKillBlind;	// the rider sensors do not see the trail of the local cycle at the kill
			int		nPowerup;	// the index in m_aSimPowerups that the local cycle takes first (-1: none)
			float	fMinRider;	// the least distance of the local cycle to a rider
			bool	bShieldSpent;
			float	fTurnTime;	// the time of the second turn in the plan (-1: none)
			float	fAddValue;	// the part of fScore that the trail add at the end gives
			float	fSpace;		// ScoreEnd
			float	fChase;		// the near-rider points
			float	fEdge;		// the cost of an end near a world wall
			float	fOpen;		// the free part of the cells around the end (OpenPart)
		};
		bool	SimulatePlan(std::vector<SimCycle>& aSim, int nMove, int nTurnStep, int nSecondMove, const float aFront[3], PlanResult& plan, PredictSet& pred);
		float	ScoreEnd(const std::vector<SimCycle>& aSim, int& nPocket, bool& bSealable);
		// The cells of kRouteCell that the plan end reaches past the trails and the plan paths, or -1 if the region is open
		// (it reaches the window edge or kFineTime of ride). The 128-unit cells do not see a pocket in a maze of narrow lanes.
		int		FinePocket(const std::vector<SimCycle>& aSim);
		// The cells of kRouteCell in a window of nHalf cells to each side of (fX, fZ), first cell nI0, nK0: 1 for a cell
		// outside the grid floor or on a trail.
		void	RasterTrails(float fX, float fZ, int nHalf, std::vector<unsigned char>& aBlock, int& nI0, int& nK0) const;
		void	BuildEdgeDist();
		void	Search(std::vector<SimCycle>& aStart, const float aFront[3], bool bTurnOk, float fNow, SearchResult& result);
		int		TurnScore(int nScore, int nMove, float fNow) const;
		// The number of the last turns in a row to the side nDir (-1 left, 1 right), each less than kRunGap after the one before.
		int		SameSideRun(int nDir, float fNow) const;
		void	RecordTurn(int nTurn, const LTVector& vPos, float fNow);
		// Pockets. GrowObstacles marks each cell next to a wall or a trail (m_aGrown); a gap of 2 cells or less between
		// obstacles is then closed. PocketCells floods from nStart over the free cells that are not grown (the cells next to
		// nStart are exempt). If it finds at most kPocketCells cells and less than half of nRegion, the cycle is in a pocket
		// with a narrow mouth: it returns the cells of the pocket, and bSealable tells if a rider can reach the pocket less
		// than kSealTime after the cycle (fArrive: the time of the cycle at nStart). Else it returns -1.
		void	GrowObstacles();
		int		PocketCells(int nStart, float fArrive, int nRegion, bool& bSealable);
		void	PrepareStamps();

		// The grid
		int		m_nX, m_nZ;
		float	m_fOX, m_fOZ, m_fFloor;
		std::vector<unsigned char>	m_aCell;	// 0 unknown, 1 free, 2 no floor
		std::vector<unsigned char>	m_aEdge;	// bit h: the way to the neighbor at heading h is tested; bit 4 + h: it is open
		std::vector<int>	m_aQueue;
		size_t	m_nQueueNext;
		int		m_nFree;
		bool	m_bStarted;
		bool	m_bReady;
		float	m_fBuildStart;

		// The live state
		std::vector<unsigned char>	m_aBlocked;
		std::map<int, Rider>	m_mapRiders;
		bool	m_bRidersSeen;
		bool	m_bRidersDown;
		std::string	m_sMode;
		std::string	m_sGoal;
		std::vector<int>	m_aGoalCells;
		std::string	m_sOffGrid;		// the race ends that the log shows off the grid
		float	m_fLastDecision;
		float	m_fLastFrame;
		float	m_fLastReport;
		int		m_nLastChoice;
		int		m_nLastTurn;	// -1 left, 1 right, 0 none
		float	m_fLastTurnTime;
		unsigned char	m_nLastPowerup;
		float	m_fPickTime;
		std::string	m_sTrap;		// the trap that the log shows now
		LTVector	m_vLastTurn;
		struct TurnMark
		{
			float	fTime;
			int		nDir;
		};
		std::vector<TurnMark>	m_aTurns;
		int		m_nRunDir;		// the side of the last turns in a row, and their number (SameSideRun), for the look-ahead
		int		m_nRunLen;
		std::vector<unsigned char>	m_aGrown;
		std::vector<int>	m_aGrownStamp;	// the cells next to the trails of a plan (m_nStamp)
		std::vector<int>	m_aPocketSeen;
		std::vector<int>	m_aPocketQueue;
		int		m_nPocketStamp;
		int		m_nPlanPocket;		// the pocket of the last plan that SimulatePlan scored
		bool	m_bPlanSealable;
		int		m_nPowerupCell;
		std::vector<unsigned char>	m_aZone;	// bit q: point q of the cell is in a speed zone; bit 4 + q: in a slow zone
		std::vector<unsigned char>	m_aCellZone;	// CellZone of each cell
		mutable std::vector<float>	m_aFloodSpeed;
		mutable std::vector< std::vector<int> >	m_aFloodBuckets;
		int		m_nZoneNext;
		bool	m_bZonesReady;
		int		m_nZoneCells;
		float	m_fZoneMax, m_fZoneAccel, m_fSlowMin, m_fSlowDecel;
		std::vector<float>	m_aRiderTime;
		std::vector<float>	m_aOwnTime[3];

		std::vector<Segment>	m_aSegments;
		std::vector<Segment>	m_aBoxes;		// the enabled AI volume boxes: x0, z0 the low corner, x1, z1 the high corner
		std::vector<int>	m_aBoxStart;	// the boxes of cell c: m_aBoxList[m_aBoxStart[c] .. m_aBoxStart[c + 1]]
		std::vector<int>	m_aBoxList;
		uint32	m_nBoxStamp;
		std::vector<int>	m_aSegWall;		// the index in aWalls of each segment
		int		m_nOwnWall;		// the index in aWalls of the trail of the local cycle (-1: none)
		// For each wall of aWalls: the rider sensors see it (bSensor of CastAxis), it belongs to the local cycle, and the index in
		// the plan cycles of the cycle whose trail it is (-1: a loose wall or no rider of the plans).
		std::vector<char>	m_aWallSensed;
		std::vector<char>	m_aWallLocal;
		std::vector<int>	m_aWallSim;
		std::vector<unsigned char>	m_aEdgeDist;	// cells to the nearest cell that is not free floor (capped)
		// The plan of the last decision that kills a rider: its second turn at an absolute time. The next decision checks
		// its rest first, so that a kill does not fall apart between two decisions.
		struct Commit
		{
			bool	bOn;
			float	fTurnTime;
			int		nSecondMove;
			int		nRider;
			bool	bHug;		// the second turn comes at kHugDist before the trail ahead, not at fTurnTime
		};
		Commit	m_commit;
		// The attacks of this game process (not reset for each ride): an attack is a hit if its rider crashes before
		// m_fAttackEnd. The kill value of the plans follows the part of hits, so a rider model that does not fit the
		// riders of a level stops the attacks.
		int		m_nAttacks, m_nAttackHits;
		int		m_nAttackRider;		// the rider of the open attack (-1: none)
		float	m_fAttackEnd;
		float	m_fKillScale;
		float	m_fNormalMax;	// the speed of the local cycle without the trail add
		float	m_fAddUp, m_fAddDown, m_fNearDist;	// the trail add: its rates and the distance (LightCycles.txt)
		float	m_fTurboMax, m_fTurboAccel;
		bool	m_bHoldTurbo;
		// A held missile: the plans can fire it now. In a plan the missile flies MissileSpeed along the heading of the
		// fire, crashes the first rider whose body box it crosses, ends at a world wall, and cuts each trail that it
		// crosses (a gap of LIGHTCYCLE_SEVER_GAP to each side, CLightCycleMgr::SeverTrail). CastAxis rides through the cuts.
		bool	m_bHoldMissile;
		bool	m_bFastLogged;
		float	m_fRiderGatePart;	// AILightCycle::GetDifficultyFactor: the turn gate of the riders in half lengths
		float	m_fTurnWait, m_fTurnGap;	// the turn gap of the caller (Update): a second turn of a plan comes no earlier
		int		MinSecondStep(int nMove) const;
		int		m_nMissileHeading;	// a shot that waits for the cycle to turn to this heading (-1: none)
		float	m_fMissileEnd;
		const char*	m_szMissileWhy;
		float	m_fMissileSpeed;
		struct SimMissile
		{
			bool	bOn;
			float	x, z;
			int		nHeading;
			int		nVictim;	// the rider that the missile hit (-1: none)
		};
		SimMissile	m_simMissile;
		std::vector<Segment>	m_aCuts;	// x0, z0: the cut point
		struct SimPowerup
		{
			float	x, z;
			uint8	nType;
			float	fValue;
		};
		std::vector<SimPowerup>	m_aSimPowerups;	// the shown powerups that the local cycle wants now
		// All shown powerups for the riders (state 4), the ones that a cycle takes in the plan, and the last list for the pickups.
		std::vector<SimPowerup>	m_aRiderPowerups;
		mutable std::vector<char>	m_aRiderTaken;
		std::vector<SimPowerup>	m_aLastShown;
		int		m_nPlanPowerup;	// the powerup of the last chosen plan, for the log
		std::vector<int>	m_aSegStart;	// the segments of cell c: m_aSegList[m_aSegStart[c] .. m_aSegStart[c + 1]]
		std::vector<int>	m_aSegList;
		std::vector<int>	m_aStamp;		// the cells of the trails of a plan
		std::vector<int>	m_aSeen;		// the cells that the end score reached
		int		m_nStamp;
		// Hunt: no rider crashed for kHuntAfter. The look-ahead keeps away from the riders, so a race that ends only with
		// the riders down can last for ever; the hunt takes the move of the most own cells, which fights near the riders.
		bool	m_bHunt;
		// RouteOut: the window (m_nRouteW cells on each side, first cell m_nRouteI0, m_nRouteK0 of the cells of kRouteCell
		// from m_fOX, m_fOZ): 1 for a closed cell; 1 for a cell of room; the best gap of each cell and heading; the nodes of
		// the flood (cell and heading, gap, cost) and its cost buckets.
		RouteResult	m_route;
		int		m_nRouteW, m_nRouteI0, m_nRouteK0, m_nRouteG;
		std::vector<unsigned char>	m_aRouteBlock;
		std::vector<unsigned char>	m_aRouteRoom;
		std::vector<unsigned char>	m_aRouteBest;
		std::vector<int>	m_aRouteLabel;
		std::vector<int>	m_aRouteNodes;
		std::vector<int>	m_aRouteBucket[4];
		// FinePocket: the window of the search (RasterTrails), a stamp for each cell (the plan paths, the flood), the queue.
		std::vector<unsigned char>	m_aFineBlock;
		std::vector<int>	m_aFineSeen;
		std::vector<int>	m_aFineQueue;
		std::vector<int>	m_aFineSum;	// the closed cells of m_aFineBlock summed over each rectangle from the window corner
		int		m_nFineI0, m_nFineK0, m_nFineStamp;
		int		m_aFineEnd[3];	// the plans of the last search whose FinePocket flood reached the window edge, the cap, or a closed end
		int		m_nFineLower;	// the plans of the last search with a lower end score by FinePocket
		// RideOut: the window of the search with the rider roads, a stamp for the cells of each ride and of each flood.
		RideResult	m_ride;
		std::vector<unsigned char>	m_aRideBlock;
		std::vector<int>	m_aRideMine;
		std::vector<int>	m_aRideSeen;
		std::vector<int>	m_aRideQueue;
		int		m_nRideStamp, m_nRideSeenStamp;
		float	m_fCalmStart;
		int		m_nLastRiders;
		float	m_fMaxSpeed;
		bool	m_bColorWarned;
};

#endif
