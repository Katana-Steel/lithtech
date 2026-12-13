#ifndef __TEST_BOT_PERCEPT_H__
#define __TEST_BOT_PERCEPT_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// The local perception map of the test bot: a grid of 32-unit cells, aligned to the world, around the player.
// For each cell it keeps the floors (a cell can have floors at more than one height), their head room and damage
// volumes. For each passage to a next cell it keeps the body layers (feet, knee, waist, chest, head) that a ray finds
// blocked, the result of a player box sweep, and whether a world model that can move (a door, a platform) blocks it.
// Update senses some cells in each frame, inside a time budget: the cells that a block or a fall marks, then the cells
// on the route, then the cells near the player, then the old cells. The grid search of TestBotNav reads the map and
// adds what it senses itself. The map also keeps what the walks learned: the jumps that failed, the walks that a
// block stopped and the falls. A new world or a load clears it.
namespace TestBotPercept
{
	enum Layer { kFeet, kKnee, kWaist, kChest, kHead, kLayers };

	const float kCell = 32.0f;

	// The player box sweep: an object with the player flags and dims slides from cell to cell over the steps.
	// Make it and remove it inside one frame: a solid object must never stay in the world between frames.
	class BoxProbe
	{
	public:
		BoxProbe(const LTVector& vHalfDims, bool bOn);
		~BoxProbe();
		bool IsOn() const { return !!m_hObject; }
		// fFloor is the higher floor of the two cells. False if the box stops short.
		bool IsOpen(float x0, float z0, float x1, float z1, float fFloor) const;
	private:
		HOBJECT		m_hObject;
		LTVector	m_vHalfDims;
		float		m_fStair;
		BoxProbe(const BoxProbe&);
		BoxProbe& operator=(const BoxProbe&);
	};

	// True for the object of the probe that exists now. Each ray filter must skip it: the object is solid, and the
	// sweeps leave it on the passages that the rays of the same frame test.
	bool	IsProbe(HOBJECT hObj);
	// True if a ray of the map or of the grid search must stop at the object: a solid object that is not the player, the probe or a character.
	bool	IsWalkObstacle(HOBJECT hObj);

	// The height of each body layer over the floor, for the player dims of the last Update.
	float	LayerHeight(int nLayer);
	const char*	LayerName(int nLayer);

	// Clears the map and the learned facts.
	void	Reset(const std::string& sWhy);
	// Senses cells inside the budget of a frame. aRoute is the rest of the walk (floor points), first the next point.
	void	Update(const LTVector& vFeet, const LTVector& vHalfDims, const std::vector<LTVector>& aRoute);
	// All that the map sensed is old: call it after an activation, which can show, hide or move a world model anywhere.
	void	MarkWorldChanged();
	// The cells within fRadius of the point are old: Update senses them again first.
	void	MarkDirty(const LTVector& vPos, float fRadius);

	// The highest floor under (x, z) from fTop down to fBottom, as two floor rays find it. The map keeps each answer as an
	// interval of the column with no floor in it (and the floor at its bottom), and answers from it when it can.
	bool	FloorIn(float x, float z, float fTop, float fBottom, float& fFloor);

	struct Passage
	{
		Passage() : nBlocked(0), nBox(0), bMover(false) {}
		unsigned	nBlocked;	// a bit for each body layer that a ray finds blocked
		int			nBox;		// 0: not tested, 1: the box passes, 2: the box stops
		bool		bMover;		// a world model that is not in the fixed list stops a ray or the box
		bool IsOpen() const { return !nBlocked && nBox != 2; }
	};
	// The passage from one cell centre to a next one, over the floor fHigh (the higher floor of the two). With a probe,
	// the box sweep is part of it. The map keeps the answer: 60 s, or 1 s if a world model that can move stops it.
	Passage	GetPassage(float x0, float z0, float x1, float z1, float fHigh, const BoxProbe* pProbe);
	// True if the map holds a fresh answer for that passage and the passage is closed. It senses nothing.
	bool	PeekClosed(float x0, float z0, float x1, float z1, float fHigh);
	// The floor of the cell at (x, z) that the map knows nearest to the height y, within fBand. False if the map has none.
	bool	KnownFloorNear(float x, float z, float y, float fBand, float& fFloor);

	// The drop beside a floor point: the deepest fall within fRadius (0 if none), from the cells that the map knows.
	// pLanding gets the floor under the deepest fall, or no floor (-1e9) for a fall into a void.
	float	DropNear(const LTVector& vFeet, float fRadius, float* pLanding = LTNULL);

	// The learned facts. A jump is the same jump if both ends are within 48 units flat and 24 units of height. After two
	// failures of a jump up, a jump up as high or higher from the same floor within 1024 units counts as failed too.
	void	RecordFailedJump(const LTVector& vFrom, const LTVector& vTo);
	int		FailedJumps(const LTVector& vFrom, const LTVector& vTo);
	void	RecordFall(const LTVector& vFrom, const LTVector& vTo);
	// A walk from vFrom toward vTo that a block stopped: the grid search does not use a passage on that line for 30 s.
	void	RecordBlocked(const LTVector& vFrom, const LTVector& vTo);
	bool	IsBlocked(const LTVector& vFrom, const LTVector& vTo);

	// The counts of the map and of the sensing, for the log and the percept command.
	std::string	Describe();
	// The floors, the passages and the drops of the cell at (x, z).
	std::string	DescribeAt(float x, float z);
	// The time of the longest frame of sensing since the last call, in ms, and the queries in that frame.
	float	TakeLongestFrame(int* pQueries = LTNULL);
	// The percentiles of the sensing time of a frame since the game started, and the frames over the budget.
	std::string	FrameCost();
}

#endif
