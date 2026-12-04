// Server reader of ATTRIBUTES\BOSSES.TXT, the values of the
// Tron boss Thorne.

#ifndef __BOSS_BUTES_H__
#define __BOSS_BUTES_H__

#include <string>
#include <vector>

// The states of Thorne. The value is also the index of its animation list.
enum EnumThorneState
{
	kThorne_Disrupt,
	kThorne_Summon,
	kThorne_Angry,
	kThorne_CreateBall,
	kThorne_ChargeBall,
	kThorne_ThrowBall,
	kThorne_StateCount,
};

struct ThorneButes
{
	float		fBaseBallHealth;
	float		fChargeTimeMin;
	float		fChargeTimeMax;
	LTVector	vFireOffset;
	std::string	strFireSocket;
	std::vector<std::string> astrAnimations[kThorne_StateCount];
};

// Reads the [Thorne] section at the first call. Logs the values that do not exist.
const ThorneButes& GetThorneButes();

#endif // __BOSS_BUTES_H__
