#include "Stdafx.h"
#include "TestBotSubs.h"
#include "Ratings.h"
#include <algorithm>
#include <map>

namespace
{
	struct WorthRow
	{
		const char*	pszName;
		float		fCombat;
		float		fStealth;
	};

	// The bot throws the disc most, so the disc subroutines come first. YAmp stays out: it changes the jump
	// height, and the walk planner of the bot uses the jump of the player without YAmp.
	const WorthRow s_aWorth[] =
	{
		{ "Sequencer",			9.0f, 7.0f },
		{ "Cluster",			7.0f, 5.0f },
		{ "Ball_launcher",		7.0f, 5.0f },
		{ "Energy_claw",		6.0f, 4.0f },
		{ "Suffusion",			6.0f, 4.0f },
		{ "LOL",				6.0f, 4.0f },
		{ "Prankster_bit",		5.0f, 4.0f },
		{ "Drunken_dims",		4.0f, 3.0f },
		{ "mithril",			8.0f, 8.0f },
		{ "viral_shield",		8.0f, 8.0f },
		{ "submask",			6.0f, 6.0f },
		{ "truncate_plate",		6.0f, 6.0f },
		{ "peripheral_seal",	6.0f, 6.0f },
		{ "support_safeguard",	6.0f, 6.0f },
		{ "base_damping",		6.0f, 6.0f },
		{ "MegaHurtz",			7.0f, 4.0f },
		{ "Virus_scan",			5.0f, 5.0f },
		{ "Shield_prism",		5.0f, 4.0f },
		{ "Primitive_charge",	4.0f, 2.0f },
		{ "Corrode",			4.0f, 2.0f },
		{ "Fuzzy_signature",	3.0f, 9.0f },
		{ "Profiler",			1.0f, 3.0f },
		{ "Triangulate",		1.0f, 1.0f },
		{ "YAmp",				0.0f, 0.0f },
	};

	const char* const s_aBuilds[] = { "alpha", "beta", "gold" };
	const char* const s_aStates[] = { "okay", "foreign", "corrupt", "unusable", "deleted" };

	bool IsPlayerFunction(const PlayerSubroutine* pSub)
	{
		const SubFunction e = pSub->pTronSubroutine->eFunction;
		return e == FUNCTION_COMBAT || e == FUNCTION_DEFENSE || e == FUNCTION_UTILITY;
	}

	bool InLibrary(const PlayerSubroutine* pSub)
	{
		return pSub->nTempSlot >= 100 && pSub->nTempSlot < 400;
	}

	bool ByScore(TestBotSubs::Profile eProfile, const PlayerSubroutine* a, const PlayerSubroutine* b)
	{
		const float fA = TestBotSubs::Score(a, eProfile), fB = TestBotSubs::Score(b, eProfile);
		if (fA != fB)
			return fA > fB;
		return TestBotSubs::InMemory(a) && !TestBotSubs::InMemory(b);
	}
}

using TestBotSubs::Profile;

bool TestBotSubs::ParseProfile(const std::string& sName, Profile& eProfile)
{
	if (sName.empty() || !stricmp(sName.c_str(), "combat"))
		eProfile = kCombat;
	else if (!stricmp(sName.c_str(), "stealth"))
		eProfile = kStealth;
	else
		return false;
	return true;
}

const char* TestBotSubs::ProfileName(Profile eProfile)
{
	return eProfile == kStealth ? "stealth" : "combat";
}

namespace
{
	bool s_bKeepYAmp = false;
	std::vector<std::string> s_aFirst;
	bool s_bHealthFirst = false;
}

void TestBotSubs::SetFirst(const std::vector<std::string>& aNames)
{
	s_aFirst = aNames;
}

void TestBotSubs::SetHealthFirst(bool bFirst)
{
	s_bHealthFirst = bFirst;
}

bool TestBotSubs::HealthFirst()
{
	return s_bHealthFirst;
}

void TestBotSubs::SetKeepYAmp(bool bKeep)
{
	s_bKeepYAmp = bKeep;
}

float TestBotSubs::Worth(const char* pszName, Profile eProfile)
{
	if (s_bKeepYAmp && !stricmp(pszName, "YAmp"))
		return 20.0f;
	for (size_t i = 0; i < s_aFirst.size(); ++i)
	{
		if (!stricmp(s_aFirst[i].c_str(), pszName)) return 19.0f - (float)i;
	}
	for (const WorthRow& row : s_aWorth)
	{
		if (!stricmp(row.pszName, pszName))
			return eProfile == kStealth ? row.fStealth : row.fCombat;
	}
	return 1.0f;
}

int TestBotSubs::Size(const PlayerSubroutine* pSub)
{
	return 3 - (int)pSub->eVersion;
}

float TestBotSubs::Score(const PlayerSubroutine* pSub, Profile eProfile)
{
	static const float s_aBuildFactor[] = { 1.0f, 1.4f, 1.8f };
	const float fBuild = pSub->eVersion < LAST_VERSION ? s_aBuildFactor[pSub->eVersion] : 1.0f;
	return Worth(pSub->pTronSubroutine->szName, eProfile) * fBuild * (pSub->eState == SUBSTATE_CORRUPT ? 0.5f : 1.0f);
}

bool TestBotSubs::InMemory(const PlayerSubroutine* pSub)
{
	return pSub->nTempSlot >= 0 && pSub->nTempSlot < 100;
}

bool TestBotSubs::IsFixed(const PlayerSubroutine* pSub)
{
	return !IsPlayerFunction(pSub);
}

std::string TestBotSubs::Describe(const PlayerSubroutine* pSub)
{
	std::string s = pSub->pTronSubroutine->szName;
	s += " ";
	s += pSub->eVersion < LAST_VERSION ? s_aBuilds[pSub->eVersion] : "?";
	s += " ";
	s += pSub->eState < SUBSTATE_LAST ? s_aStates[pSub->eState] : "?";
	return s;
}

void TestBotSubs::PlanHooks(const PlayerSubroutineArray& aSubs, Profile eProfile, std::vector<Hook>& aHooks, std::vector<std::string>& aNotes)
{
	for (int i = 0; i < g_pSubroutineMgr->GetNumProcedurals(); ++i)
	{
		Procedural* pProc = g_pSubroutineMgr->GetProcedural(i);
		if (!pProc->bPlayerHasThis || pProc->pSub)
			continue;
		PlayerSubroutine* pBest = LTNULL;
		std::string sBestWhy;
		for (PlayerSubroutine* pSub : aSubs)
		{
			if (pSub->bWorking || pSub->nTempSlot >= 400 || !g_pSubroutineMgr->CanProcHookSub(pProc, pSub))
				continue;
			std::string sWhy;
			if (pSub->eState == SUBSTATE_UNUSABLE)
			{
				// Base code is unusable too, but the screen cannot pick it up, so defrag cannot take it.
				if (!InMemory(pSub) || pSub->pTronSubroutine->eFunction == FUNCTION_BASECODE)
					continue;
				sWhy = "a bad block takes system memory";
			}
			else if (pSub->eState == SUBSTATE_CORRUPT)
			{
				sWhy = InMemory(pSub) ? "corrupt in memory, it spreads" : "corrupt in the library";
			}
			else if (pSub->eState == SUBSTATE_FOREIGN)
			{
				const PlayerSubroutine* pOwned = LTNULL;
				for (const PlayerSubroutine* pOther : aSubs)
				{
					if (pOther != pSub && pOther->pTronSubroutine == pSub->pTronSubroutine && pOther->nTempSlot < 400 &&
						pOther->eState != SUBSTATE_FOREIGN && pOther->eState != SUBSTATE_DELETED)
						pOwned = pOther;
				}
				if (pOwned && pOwned->eVersion >= pSub->eVersion)
				{
					aNotes.push_back("leave the foreign " + Describe(pSub) + ": the player has " + Describe(pOwned));
					continue;
				}
				if (Worth(pSub->pTronSubroutine->szName, eProfile) <= 0.0f)
				{
					aNotes.push_back("leave the foreign " + Describe(pSub) + ": the bot does not use it");
					continue;
				}
				sWhy = pOwned ? "foreign, better than " + Describe(pOwned) : "foreign, a new subroutine";
			}
			else
			{
				continue;
			}
			// A subroutine in memory comes first, then the best score.
			if (!pBest || (InMemory(pSub) && !InMemory(pBest)) ||
				(InMemory(pSub) == InMemory(pBest) && Score(pSub, eProfile) > Score(pBest, eProfile)))
			{
				pBest = pSub;
				sBestWhy = sWhy;
			}
		}
		if (pBest)
		{
			Hook hook = { pProc, pBest, sBestWhy };
			aHooks.push_back(hook);
		}
	}
}

void TestBotSubs::PlanLoadout(const PlayerSubroutineArray& aSubs, Profile eProfile, std::vector<PlayerSubroutine*>& aWant)
{
	int nFree = 24;
	std::vector<PlayerSubroutine*> aCandidates;
	for (PlayerSubroutine* pSub : aSubs)
	{
		if (InMemory(pSub) && IsFixed(pSub))
		{
			nFree -= Size(pSub);
			continue;
		}
		if (!IsPlayerFunction(pSub) || pSub->nTempSlot < 0 || pSub->nTempSlot >= 400)
			continue;
		const bool bFixing = pSub->eState == SUBSTATE_CORRUPT && pSub->bWorking && InMemory(pSub);
		if ((pSub->eState != SUBSTATE_OKAY && !bFixing) || Worth(pSub->pTronSubroutine->szName, eProfile) <= 0.0f)
			continue;
		aCandidates.push_back(pSub);
	}
	std::stable_sort(aCandidates.begin(), aCandidates.end(),
		[eProfile](const PlayerSubroutine* a, const PlayerSubroutine* b) { return ByScore(eProfile, a, b); });
	std::map<const TronSubroutine*, bool> mapTaken;
	for (PlayerSubroutine* pSub : aCandidates)
	{
		if (mapTaken[pSub->pTronSubroutine] || Size(pSub) > nFree)
			continue;
		mapTaken[pSub->pTronSubroutine] = true;
		nFree -= Size(pSub);
		aWant.push_back(pSub);
	}
}

void TestBotSubs::OptimizerTargets(const std::vector<PlayerSubroutine*>& aWant, Profile eProfile, std::vector<PlayerSubroutine*>& aTargets)
{
	for (PlayerSubroutine* pSub : aWant)
	{
		if (pSub->eVersion < VERSION_GOLD && pSub->eState == SUBSTATE_OKAY)
			aTargets.push_back(pSub);
	}
	std::stable_sort(aTargets.begin(), aTargets.end(),
		[eProfile](const PlayerSubroutine* a, const PlayerSubroutine* b) { return ByScore(eProfile, a, b); });
}

const std::vector<int>& TestBotSubs::RatingOrder(Profile eProfile)
{
	static const std::vector<int> s_aCombat = { Rating_Health, Rating_Energy, Rating_WeaponEfficiency, Rating_Health, Rating_Energy, Rating_Processor, Rating_TransferRate };
	static const std::vector<int> s_aStealth = { Rating_Health, Rating_Energy, Rating_TransferRate, Rating_Processor, Rating_WeaponEfficiency };
	return eProfile == kStealth ? s_aStealth : s_aCombat;
}
