#ifndef __LIGHT_CYCLE_PLANNER_H__
#define __LIGHT_CYCLE_PLANNER_H__

#include <string>
#include <vector>

// Route planner and driver of the light cycle autopilot (a test tool). The file has no engine types: a
// command-line simulator builds the same file to verify the planner offline.
//
// Headings: 0 = +x, 1 = +z, 2 = -x, 3 = -z.
struct LCPlanPoint
{
	float x, z;
};

struct LCPlanWall
{
	LCPlanPoint	a, b;
	float		fAppear;	// the wall is there after the local cycle rides this distance (the path ahead of a rider)
	float		fGone;		// the wall is gone after the local cycle rides this distance; kLCPlanForever: it stays
};

const float kLCPlanForever = 1.0e9f;

struct LCPlanRider
{
	LCPlanPoint	p;
	float		fSpeed;
};

struct LCPlanParams
{
	float	fLane;			// the lanes of the plan are on lines at this spacing
	float	fMinLeg;		// shortest distance between two turns
	float	fMinClear;		// distance from the map obstacles
	float	fTrailGap;		// distance from the trails
	float	fHorizon;		// each move of a hold plan needs a free path of this length
	float	fLookAhead;		// the driver tests this distance of its path against the live walls each frame
	float	fTurnCost;		// a turn costs as this distance in a path search
	float	fAreaDepth;		// a hold move scores the fewest own cells seen from its path points up to this distance
	float	fAreaLen;		// a hold move with a free path of this length competes by its own cells
	float	fRiderMargin;	// seconds: a cell is the own cell of the local cycle if it is there this much before a rider
	int		nMaxExpand;		// search limit
};

class CLightCyclePlanner
{
	public :

		CLightCyclePlanner();

		// The clearance grid that plan.mjs writes ("LCG1"). Returns false with a message in sError.
		bool	LoadGrid(const char* szFile, std::string& sError);
		bool	HasGrid() const { return !m_aClear.empty(); }

		LCPlanParams&		Params() { return m_Params; }
		const LCPlanParams&	Params() const { return m_Params; }

		// Distance to the nearest map obstacle at a point. 0 off the grid.
		float	MapClearance(float x, float z) const;

		// Free distance from p along a heading, up to fMax: a map obstacle stops it. A rider path ends there.
		float	MapRun(const LCPlanPoint& p, int nHeading, float fMax) const;

		// A hold plan stays in this rectangle. The other plans and tests use the whole grid.
		void	SetRegion(bool bOn, float x0, float z0, float x1, float z1);
		// Closed gates: boxes x0 z0 x1 z1 that the plan does not cross.
		void	SetClosedBoxes(const std::vector<float>& aBoxes) { m_aClosed = aBoxes; }
		// The live walls: trails, loose walls, the paths ahead of the riders.
		void	SetWalls(const std::vector<LCPlanWall>& aWalls) { m_aWalls = aWalls; }
		// The heads of the riders, and the speed of the local cycle.
		void	SetRiders(const std::vector<LCPlanRider>& aRiders, float fOwnSpeed) { m_aRiders = aRiders; m_fOwnSpeed = fOwnSpeed; }

		// The cycle rides from a to b (one axis) and reaches a at fStartDist. The caller leaves the newest part of
		// the own trail out of the walls: it is behind the cycle. bMap: test the map obstacles too.
		bool	IsEdgeFree(const LCPlanPoint& a, const LCPlanPoint& b, float fStartDist, bool bMap = true) const;

		// Turn points from vFrom with heading nHeading, as long as possible up to the horizon. fSinceTurn is
		// the distance from the last turn to vFrom. Returns the length of the path.
		float	PlanHold(const LCPlanPoint& vFrom, int nHeading, float fSinceTurn, float fStartDist, std::vector<LCPlanPoint>& aPath);

		// Turn points from vFrom to vTo. The cycle reaches vTo with a heading other than the reverse of nNextHeading
		// (-1: any heading). Returns false if there is no path.
		bool	PlanTo(const LCPlanPoint& vFrom, int nHeading, float fSinceTurn, float fStartDist, const LCPlanPoint& vTo, int nNextHeading,
			std::vector<LCPlanPoint>& aPath);

		int		GetLastExpanded() const { return m_nExpanded; }
		// Without a free move, a plan can leave out the walls that are not there yet (the rider paths) and keep a
		// smaller gap to the trails.
		void	SetPresentWallsOnly(bool bOn) { m_bPresentOnly = bOn; }
		// The own cells (reached before the riders) of the move of the last hold plan.
		int		GetLastArea() const { return m_nLastArea; }
		// The fewest own cells seen from the turn points of aPath (aPath[0] is the start, reached at fStartDist).
		// Returns -1 without a region.
		int		ScorePath(const std::vector<LCPlanPoint>& aPath, float fStartDist);

	private :

		struct Edge
		{
			LCPlanPoint	a, b;
		};

		float	TrailGap() const;
		float	MinLeg() const;
		bool	IsMapEdgeFree(const LCPlanPoint& a, const LCPlanPoint& b) const;
		bool	InRegion(const LCPlanPoint& p) const;
		float	NextLine(float fPos, int nSign, float fMinDist, float fOrigin, const float* pfExtra) const;
		bool	HitsPath(const LCPlanPoint& a, const LCPlanPoint& b, const std::vector<Edge>& aPath) const;

		void	BuildCoarseMap();
		void	BuildRiderTime();
		void	BuildAreaCells(float fStartDist);
		void	BuildHoldGrids(float fStartDist);
		int		VoronoiArea(const std::vector<Edge>& aPath, size_t nEdges, float fStart) const;
		int		PathArea(const std::vector<Edge>& aPath, float fStart) const;
		void	BuildCoarse(std::vector<unsigned char>& aOut, float fAt, float fAppearUntil) const;
		bool	IsCoarseFree(float x, float z) const;
		bool	FirstEdge(const LCPlanPoint& p, int nHeading, int h, float fSinceTurn, float fDist, Edge& e) const;
		float	FreeRun(const LCPlanPoint& p, int nHeading, float fMax) const;
		bool	HoldSearch(const LCPlanPoint& p, int nHeading, float fSinceTurn, float fDist, std::vector<Edge>& aStack);

		LCPlanParams			m_Params;
		int						m_nX, m_nZ;
		float					m_fOX, m_fOZ, m_fCell;
		std::vector<unsigned char>	m_aClear;
		bool					m_bRegion;
		bool					m_bInHold;		// the region limits the hold search only
		float					m_aRegion[4];
		std::vector<float>		m_aClosed;
		std::vector<LCPlanWall>	m_aWalls;
		std::vector<LCPlanRider>	m_aRiders;
		float					m_fOwnSpeed;
		std::vector<float>		m_aRiderTime;	// per coarse cell: the first time a rider can be there
		std::vector<unsigned char>	m_aFixed;		// coarse cells: the map and the rider trails
		std::vector<float>		m_aOwnGone;		// coarse cells: the own trail is gone after this distance
		int						m_nLastArea;
		bool					m_bPresentOnly;

		// Hold search state
		std::vector<unsigned char>	m_aCoarseMap;	// the map obstacles, cells of fLane
		std::vector<unsigned char>	m_aCoarse;		// and the walls at the start of the plan
		int						m_nLimit;		// expansion limit of the search of one first move
		int						m_nCX, m_nCZ;
		float					m_fCX0, m_fCZ0;
		float					m_fHoldStart;
		std::vector<Edge>		m_aBest;
		float					m_fBestLen;
		int						m_nExpanded;
};

// Follows a path of turn points and plans again when a live wall blocks it. Hold mode keeps the cycle alive in
// the planner region until the caller gives a new path.
class CLightCycleDriver
{
	public :

		enum Result
		{
			kResult_None,
			kResult_Turn,		// nNewHeading is the heading to take now
			kResult_End,		// the end of the path is reached (not in hold mode)
			kResult_Failed		// no plan: the caller stops the driver
		};

		CLightCycleDriver();

		CLightCyclePlanner&	Planner() { return m_Planner; }

		// Follow aPoints (aPoints[0] is behind or at the cycle). If a wall blocks the path, the driver plans a
		// way to a later point of the path.
		void	SetPath(const std::vector<LCPlanPoint>& aPoints);
		// The region of a hold, also of a hold that waits to come back to a path. Call it after SetPath or SetLoop.
		// Without it, the hold stays near the path.
		void	SetHoldRegion(float x0, float z0, float x1, float z1)
		{
			m_Planner.SetRegion(true, x0, z0, x1, z1);
			m_bOwnRegion = true;
		}
		// Hold in the region of the planner (SetRegion) until the caller gives a new path.
		void	SetHold();
		// Ride aApproach (it ends at aLap[0]), then the closed loop aLap. A detour plan goes to a later point.
		void	SetLoop(const std::vector<LCPlanPoint>& aApproach, const std::vector<LCPlanPoint>& aLap);
		// Leave the hold or the loop: on a loop, ride to aAfter[0] if it is a loop point; else plan a way to
		// aAfter[0]. Then follow aAfter.
		void	SetExit(const std::vector<LCPlanPoint>& aAfter);
		bool	IsHold() const { return m_bHold; }
		const std::vector<LCPlanPoint>&	Path() const { return m_aPath; }
		size_t	Next() const { return m_nNext; }

		// One frame. vPos is the floor point of the cycle, nHeading its heading. sLog gets the events of the frame.
		Result	Update(const LCPlanPoint& vPos, int nHeading, float fSpeed, float fFrameTime, int& nNewHeading, std::string& sLog);

	private :

		bool	Replan(const LCPlanPoint& vPos, int nHeading, float fMove, std::string& sLog, const char* szWhy, float fMinHold = 0.0f);
		bool	IsAheadFree(const LCPlanPoint& vPos, float fLook, int* pnBlockedPoint) const;
		void	ExtendLoop();
		bool	PlanToOneOf(const LCPlanPoint& vPos, const LCPlanPoint& q, int nHeading, float fSince, float fLead,
			const std::vector<LCPlanPoint>& aTargets, const std::vector<int>& aFollowFrom, const std::vector<LCPlanPoint>& aFollow,
			size_t nTries, std::string& sLog, const char* szWhy);
		bool	TryResume(const LCPlanPoint& vPos, const LCPlanPoint& q, int nHeading, float fSince, float fLead, std::string& sLog);

		CLightCyclePlanner			m_Planner;
		std::vector<LCPlanPoint>	m_aPath;		// turn points; m_aPath[m_nNext] is the next one
		size_t						m_nNext;
		std::vector<LCPlanPoint>	m_aAfter;		// the fixed path after an exit plan
		std::vector<LCPlanPoint>	m_aResume;		// the rest of a fixed path that a hold waits to rejoin
		bool						m_bOwnRegion;	// the caller set the hold region
		std::vector<LCPlanPoint>	m_aLoop;
		bool						m_bLoop;
		bool						m_bHold;
		bool						m_bExit;
		LCPlanPoint					m_vLastTurn;
		float						m_fLook;		// the distance of the path tested against the live walls
		float						m_fSincePlan;	// distance since the last hold plan
		int							m_nHoldPlans;
		float						m_fFrameTime;	// smoothed: a single slow frame does not move the turn point
		int							m_nFailures;
		int							m_nHoldArea;	// the own cells of the last hold plan
};

#endif
