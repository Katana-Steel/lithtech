#ifndef __LIGHT_CYCLE_LOOSE_WALLS_H__
#define __LIGHT_CYCLE_LOOSE_WALLS_H__

#include "LightCycleTrail.h"
#include <vector>

// Walls that belong to no cycle: the cut part of a trail that a missile severs, and the walls of a
// trail spike. The server and the client keep the same list from the same events.
class CLightCycleLooseWalls
{
	public :

		struct Wall
		{
			uint8				nColorId;
			CLightCycleTrail	Trail;
			LTVector			vGrowTo;
			bool				bGrowing;
			// The server keeps the cyclist id of the owner (-1: none) and the order of the piece in the pieces of
			// that cyclist (see CLightCycleMgr::GetSensedPiece).
			int32				nOwnerId;
			uint32				nPiece;
		};

		~CLightCycleLooseWalls() { Clear(); }

		void	Clear();

		// The cut part waits TrailDerezDelay, then sinks in TrailDerezTime.
		void	AddSevered(uint8 nColorId, const std::vector<LTVector>& points, float fNow, int32 nOwnerId = -1, uint32 nPiece = 0);

		// A spike wall grows from vFrom to vTo at TrailSpikeSpeed, stays TrailSpikeDelay, then sinks in TrailDerezTime.
		void	AddSpike(uint8 nColorId, const LTVector& vFrom, const LTVector& vTo, int32 nOwnerId = -1, uint32 nPiece = 0);

		// A cycle grows one spike at a time: a new spike stops the growth of the old one, which then waits and sinks.
		// Retail (OBJECT.LTO 0x100bdbdf) moves the two growing walls of the cycle to the new spike.
		void	StopSpikes(uint8 nColorId, float fNow);

		// The walls of the owner belong to no cyclist after this call (a new trail of the owner).
		void	Disown(int32 nOwnerId);

		void	Update(float fNow, float fFrameTime);

		bool	Sweep(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit) const;
		int		SideGap(const LTVector& vFrom, const LTVector& vTo, int nHalfWidth, int nBest) const;

		uint32		GetNumWalls() const { return (uint32)m_Walls.size(); }
		const Wall&	GetWall(uint32 i) const { return *m_Walls[i]; }

	private :

		std::vector<Wall*>	m_Walls;
};

#endif // __LIGHT_CYCLE_LOOSE_WALLS_H__
