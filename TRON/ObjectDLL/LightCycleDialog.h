#ifndef _LIGHTCYCLEDIALOG_H_
#define _LIGHTCYCLEDIALOG_H_

#include "LightCycleButeMgr.h"
#include <vector>

// The voice lines of the light cycle riders (retail OBJECT.LTO 0x1004f350, 0x1004f5b0 and the manager update
// 0x10050611). The riders request lines. After each interval the request with the highest priority plays
// one of its lines and clears the other requests.
class CLightCycleDialog
{
	public :

		CLightCycleDialog();

		void	Reset();

		// Ignores the request during the interval after the last line.
		void	Request(HOBJECT hSpeaker, uint8 nColorId, int nKind, const LTVector& vSpeakerPos, const LTVector* pvPlayerPos);

		// Clears the requests and the interval: the next request plays at the next update.
		void	PlayNext();

		// isRiding(hSpeaker) tells if a speaker still rides: a line of a gone rider does not play.
		template <class IsRiding>
		void	Update(bool bHasPlayer, IsRiding isRiding)
		{
			if (m_Requests.empty() || !IntervalDone()) return;
			int nBest = -1;
			for (uint32 i = 0; i < m_Requests.size(); i++)
			{
				if (!isRiding(m_Requests[i].hSpeaker)) continue;
				if (nBest < 0 || m_Requests[i].fPriority > m_Requests[nBest].fPriority) nBest = (int)i;
			}
			if (nBest >= 0) Play(m_Requests[nBest]);
			m_Requests.clear();
			StartInterval(bHasPlayer);
		}

	private :

		struct LineRequest
		{
			LTObjRef	hSpeaker;
			int			nDialog;
			int			nKind;
			float		fPriority;
			LTVector	vPos;
		};

		bool	IntervalDone() const;
		void	StartInterval(bool bHasPlayer);
		void	Play(const LineRequest& request);

		std::vector<LineRequest>	m_Requests;
		float						m_fLastTime;
		float						m_fInterval;
		bool						m_bDebug;
};

#endif // _LIGHTCYCLEDIALOG_H_
