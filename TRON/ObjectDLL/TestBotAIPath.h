#ifndef __TEST_BOT_AI_PATH_H__
#define __TEST_BOT_AI_PATH_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// The path of the test bot on the AI volumes. It is a copy of CAIPathMgr::BuildVolumePath and
// CAIPathMgr::BuildPath for the player: the same volume graph, path weights, door locks and JumpUp,
// JumpOver and Ladder rules. The player limits replace the AI limits: the height of a jump and the
// length of a gap. It writes no state on the volumes and reserves no gate, so the AIs path as before.
namespace TestBotAIPath
{
	struct Request
	{
		LTVector	vFrom;		// the feet of the player
		LTVector	vTo;
		bool		bFloorGoal;	// vTo is a floor point, not the centre of an object
		float		fClimb;		// the highest ledge that a jump reaches
		float		fGap;		// the longest gap that a jump crosses
		float		fDrop;		// the deepest jump down that the player survives
		std::vector<std::string>	aExclude;	// links "<volume>><volume>" that the player box cannot pass
	};

	// The reply: "<n> <kind> <x> <y> <z> <link> ..." then ";<note>". Each point is a floor point. The kind
	// tells how to go from the last point to this one: m (walk), u (jump up), d (drop down), o (jump over a
	// gap), l (ladder), r (through a door). False if the start or the goal is off the volumes, or no path
	// exists: sOut then tells why.
	bool	Find(HOBJECT hPlayer, const Request& req, std::string& sOut);
}

#endif
