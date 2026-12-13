#ifndef __TEST_BOT_POSE_H__
#define __TEST_BOT_POSE_H__

#include "ltbasetypes.h"
#include <string>
#include <vector>

// The activation poses of the test bot: the places where the player can stand and activate an object.
// A pose is a floor point with room for the player box, and a point to aim at. From the eye of the player at that
// pose, the activation ray of the game (CTargetMgr::ProbeActivation) reaches the object within the activation range.
namespace TestBotPose
{
	struct Target
	{
		HOBJECT		hObject;	// the client object
		LTVector	vCenter;
		LTVector	vDims;		// half dims
		bool		bOwnHit;	// the ray must hit the object itself: a part at the same place does not count (a binary bit)
		bool		bCharacter;	// the object is a character: a hit box counts
	};

	struct Pose
	{
		LTVector	vFeet;
		LTVector	vAim;
		float		fRayDist;	// the distance of the ray hit
		float		fRange;		// the activation range for the hit object
		float		fCost;		// lower is better
		std::string	sNote;
	};

	struct RayResult
	{
		HOBJECT		hHit;		// the press target of the ray, or null
		float		fDist;
		float		fRange;
		bool		bOk;		// the ray reaches the target within the range
	};

	// The activation ray from vEye toward vAim, with the rules of the use command: the target itself, or for a
	// target that is not a character and not bOwnHit, an object that can be activated at the same place.
	RayResult	TestRay(const Target& target, const LTVector& vEye, const LTVector& vAim);

	// The first aim point with an activation ray from vEye: the near side of the object at the eye height, its
	// centre, up and down its height, then a lattice over its box. Returns the index of the aim point, or -1. hMiss gets another object that a ray hits.
	int			FindAim(const Target& target, const LTVector& vEye, LTVector& vAim, RayResult& ray, HOBJECT& hMiss);

	// The poses around the target, best first (near the player, on the floor height of the player). fEyeHeight is the
	// camera height over the feet. sNote tells how many places were tested and why they failed.
	void		Find(const Target& target, const LTVector& vPlayerFeet, const LTVector& vPlayerDims, float fEyeHeight,
					std::vector<Pose>& aPoses, std::string& sNote);
}

#endif
