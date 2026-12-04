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
		};

		~CLightCycleLooseWalls() { Clear(); }

		void	Clear();

		// The cut part waits TrailDerezDelay, then sinks in TrailDerezTime.
		void	AddSevered(uint8 nColorId, const std::vector<LTVector>& points, float fNow);

		// A spike wall grows from vFrom to vTo at TrailSpikeSpeed, stays TrailSpikeDelay, then sinks in TrailDerezTime.
		void	AddSpike(uint8 nColorId, const LTVector& vFrom, const LTVector& vTo);

		// A cycle grows one spike at a time: a new spike stops the growth of the old one, which then waits and sinks.
		// Retail (OBJECT.LTO 0x100bdbdf) moves the two growing walls of the cycle to the new spike.
		void	StopSpikes(uint8 nColorId, float fNow);

		void	Update(float fNow, float fFrameTime);

		bool	Sweep(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit) const;
		float	Distance(const LTVector& vPoint) const;

		uint32		GetNumWalls() const { return (uint32)m_Walls.size(); }
		const Wall&	GetWall(uint32 i) const { return *m_Walls[i]; }

	private :

		std::vector<Wall*>	m_Walls;
};

#endif // __LIGHT_CYCLE_LOOSE_WALLS_H__
