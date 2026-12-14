#ifndef __TEST_BOT_SUBS_H__
#define __TEST_BOT_SUBS_H__

#include "SubroutineMgr.h"
#include <string>
#include <vector>

// The subroutine choices of the test bot, for the open subroutines screen. The functions read the screen places
// (nTempSlot) of the subroutines: 0 to 99 is system memory, 100 to 399 a library, 400 the shredder.
namespace TestBotSubs
{
	enum Profile { kCombat, kStealth };

	bool		ParseProfile(const std::string& sName, Profile& eProfile);
	const char*	ProfileName(Profile eProfile);

	// The worth of a subroutine in memory for the profile. 0: the bot never installs it.
	float		Worth(const char* pszName, Profile eProfile);
	// With true, YAmp has the highest worth: a level with a gap that only a YAmp jump crosses.
	void		SetKeepYAmp(bool bKeep);
	// The subroutines that come next after YAmp, in this order (subs auto first <name>).
	void		SetFirst(const std::vector<std::string>& aNames);
	// With true, the build points go to health first, then in the order of the profile.
	void		SetHealthFirst(bool bFirst);
	bool		HealthFirst();
	int			Size(const PlayerSubroutine* pSub);
	float		Score(const PlayerSubroutine* pSub, Profile eProfile);
	bool		InMemory(const PlayerSubroutine* pSub);
	bool		IsFixed(const PlayerSubroutine* pSub);
	std::string	Describe(const PlayerSubroutine* pSub);

	struct Hook
	{
		Procedural*			pProc;
		PlayerSubroutine*	pSub;
		std::string			sWhy;
	};

	// The procedurals to start, one for each idle procedural of the player:
	//  - defrag on a bad block in memory;
	//  - disinfect on a corrupt subroutine, the installed ones first, because they spread;
	//  - port on a foreign subroutine, but not on a copy that is not better than an owned copy.
	// aNotes gets the foreign copies that the bot leaves.
	void		PlanHooks(const PlayerSubroutineArray& aSubs, Profile eProfile, std::vector<Hook>& aHooks, std::vector<std::string>& aNotes);

	// The subroutines to have in memory: the best score first, one copy for each name, while free memory stays.
	// A corrupt subroutine stays only if it is in memory and a procedural works on it.
	void		PlanLoadout(const PlayerSubroutineArray& aSubs, Profile eProfile, std::vector<PlayerSubroutine*>& aWant);

	// The subroutines for an optimizer, best first: the ones in aWant that are not gold.
	void		OptimizerTargets(const std::vector<PlayerSubroutine*>& aWant, Profile eProfile, std::vector<PlayerSubroutine*>& aTargets);

	// The ratings to raise, in turn, until the points end or each rating is at its maximum.
	const std::vector<int>&	RatingOrder(Profile eProfile);
}

#endif
