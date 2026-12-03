#ifndef __LIGHT_CYCLE_TRAIL_H__
#define __LIGHT_CYCLE_TRAIL_H__

#include "ltbasetypes.h"
#include <vector>

class CLightCycleTrail
{
	public :

		CLightCycleTrail();

		void	Reset();
		void	Start(const LTVector& vPoint);
		void	AddCorner(const LTVector& vPoint);

		// The head is the point under the cycle. The last wall segment goes from the last corner to the head.
		void	SetHead(const LTVector& vPoint);

		// 0 is an infinite trail. Above the length, the tail of the trail moves forward.
		void	SetMaxLength(float fLength) { m_fMaxLength = fLength; }
		float	GetMaxLength() const { return m_fMaxLength; }

		bool	IsEmpty() const { return m_Points.empty(); }
		uint32	GetNumPoints() const { return (uint32)m_Points.size(); }
		const LTVector& GetPoint(uint32 i) const { return m_Points[i]; }
		const LTVector& GetHead() const { return m_vHead; }
		bool	HasHead() const { return m_bHasHead; }

		// After fDelay seconds the wall sinks into the floor in fDuration seconds.
		void	StartDerez(float fNow, float fDelay, float fDuration);
		bool	IsDerezzing() const { return m_fDerezStart >= 0.0f; }

		// 1 for a full wall, 0 for a wall that is gone.
		float	GetHeightScale(float fNow) const;
		bool	IsGone(float fNow) const { return IsDerezzing() && GetHeightScale(fNow) <= 0.0f; }

		// Tests the move of a cycle from vFrom to vTo against the wall, on the XZ plane.
		// For the trail of the moving cycle, set bOwnTrail: the test skips the two segments at the head.
		bool	Sweep(const LTVector& vFrom, const LTVector& vTo, bool bOwnTrail, LTVector* pvHit) const;

		// The crash test of a cycle, as retail OBJECT.LTO 0x100bbba0: the coordinates are integers, and the
		// move is nHalfWidth units wide on each side. A touch is a hit. bOwnTrail is as in Sweep.
		bool	SweepWide(const LTVector& vFrom, const LTVector& vTo, int nHalfWidth, bool bOwnTrail, LTVector* pvHit) const;

		// Cuts the trail at the wall segment nearest to vPoint, with a gap of LIGHTCYCLE_SEVER_GAP on each side.
		// The trail keeps the part after the gap, up to the head.
		// rCut gets the corners of the cut part, from the tail to the gap. Returns false if the trail has no segment.
		bool	SeverAt(const LTVector& vPoint, std::vector<LTVector>& rCut);

		// Distance on the XZ plane from a point to the nearest wall segment, or a negative value if there is none.
		float	Distance(const LTVector& vPoint, bool bOwnTrail) const;

	private :

		void	Trim();
		uint32	GetNumSegments() const;
		void	GetSegment(uint32 i, LTVector& vA, LTVector& vB) const;

		std::vector<LTVector>	m_Points;
		LTVector				m_vHead;
		bool					m_bHasHead;
		float					m_fMaxLength;
		float					m_fDerezStart;
		float					m_fDerezDuration;
};

#endif // __LIGHT_CYCLE_TRAIL_H__
