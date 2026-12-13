#include "Stdafx.h"
#include "TestBot.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include "WeaponMgr.h"
#include <math.h>
#include <sstream>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// sweep: the area is safe before the story step. The player kills the hostile AIs of an area one by one, with the
// refills between the fights (m02-02: the CellBlock fight drained the PRod, then the DS1 fight started with energy 6).
namespace
{
	const float kSweepPoll			= 0.4f;
	const float kSweepThreats		= 6000.0f;	// the radius of the threat request: the items and the AIs of the whole area
	const float kSweepItemReach		= 3000.0f;
	const float kSweepNearFight		= 700.0f;	// a visible enemy this near is fought from where the player stands
	const float kSweepWalkRadius	= 350.0f;
	const float kSweepWalkTime		= 30.0f;
	const float kSweepUseTime		= 40.0f;
	const float kSweepRouteLegTime	= 60.0f;
	const int	kSweepWalkFails		= 3;		// then the AI is not reachable for this sweep
	const int	kSweepEmptyFights	= 3;		// fights in a row that end at once: walk to the AI instead
	const float kSweepUselessFight	= 8.0f;
	const float kSweepDumpReach		= 900.0f;
	const float kSweepRefillPause	= 10.0f;
	const float kSweepHitterMargin	= 300.0f;
	const uint32 kSweepKeepDumpHealth	= 40;
	const float kSnipePress			= 0.4f;
	const float kSnipeRelease		= 0.3f;
	const float kSnipeFollowMoved	= 200.0f;
	const float kSnipeFollowRadius	= 150.0f;
	// Retail FinderExplosionAmmo: AreaDamage 300 in a radius of 256. A Finder destroyed nearer kills the player.
	const float kSnipeBlastKeep		= 320.0f;

	std::string Text(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float FlatGap(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}

	bool IsNumberText(const std::string& s)
	{
		char* pEnd = LTNULL;
		strtod(s.c_str(), &pEnd);
		return !s.empty() && pEnd && *pEnd == 0;
	}

	std::string LowerText(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	struct SweepEnemy
	{
		std::string	sName;
		LTVector	vPos;
		float		fDist;
		bool		bLos;
		bool		bShoot;
		bool		bFinder;
	};

	struct SweepItem
	{
		std::string	sName;
		LTVector	vPos;
		float		fHealth;
		float		fEnergy;
		int			nItems;
		bool		bDump;
	};

	bool ReadTallyCounts(const std::string& s, int& nKilled, int& nRemoved)
	{
		return sscanf(s.c_str(), "killed %d removed %d", &nKilled, &nRemoved) == 2;
	}
}

bool CTestBot::SweepFighting() const
{
	return m_bCurrent && m_Current.sVerb == "sweep" && m_Sweep.eSub == Sweep::kFight;
}

// tally: the kills and the removals that the server counted since the last load.
CTestBot::Status CTestBot::UpdateTallyCommand(Command& cmd, std::string& sResult)
{
	if (!cmd.nRequest)
	{
		cmd.nRequest = SendRequest("tally");
		return kRunning;
	}
	const Reply* pReply = GetReply(cmd.nRequest);
	if (!pReply || !pReply->bDone) return kRunning;
	std::istringstream in(pReply->sText);
	std::string sLine, sKilled, sRemoved, sAlive, sFinders;
	std::getline(in, sResult);
	while (std::getline(in, sLine))
	{
		if (sLine.size() < 3) continue;
		std::string sRest = sLine.substr(2);
		if (sLine[0] == 'K') sKilled += " " + sRest;
		else if (sLine[0] == 'R') sRemoved += " " + sRest;
		else if (sLine[0] == 'A') sAlive += " " + sRest.substr(0, sRest.find(' ')) + "(" + sRest.substr(sRest.find(' ') + 1) + ")";
		else if (sLine[0] == 'F') sFinders += " " + sRest;
	}
	sResult += ";killed" + sKilled + ";removed" + sRemoved + ";alive" + sAlive + ";finders" + sFinders;
	return pReply->bOk ? kOk : kFail;
}

// sweep <x> <y> <z> <radius> [height <h>] [fight <r>] [minhealth <percent>] [health <part>] [energy <part>] [quiet <s>] [anchor <x> <y> <z>] [lure <s>] [noitem <name>]...
CTestBot::Status CTestBot::UpdateSweep(Command& cmd, std::string& sResult)
{
	Sweep& w = m_Sweep;
	const std::vector<std::string>& a = cmd.aArgs;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		w = Sweep();
		if (a.size() < 4)
		{
			sResult = "needs an area: sweep <x> <y> <z> <radius> [height <h>] [fight <r>] [minhealth <percent>] [health <part>] [energy <part>] [quiet <s>] [anchor <x> <y> <z>] [lure <s>] [noitem <name>]...";
			return kFail;
		}
		w.vCenter = LTVector((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
		w.fRadius = (float)atof(a[3].c_str());
		for (size_t i = 4; i < a.size(); ++i)
		{
			std::string sKey = LowerText(a[i]);
			const bool bValue = i + 1 < a.size();
			if (sKey == "height" && bValue) w.fHeight = (float)atof(a[++i].c_str());
			else if (sKey == "fight" && bValue) w.fFightRadius = (float)atof(a[++i].c_str());
			else if (sKey == "minhealth" && bValue) w.sMinHealth = a[++i];
			else if (sKey == "health" && bValue) w.fHealthWant = (float)atof(a[++i].c_str());
			else if (sKey == "energy" && bValue) w.fEnergyWant = (float)atof(a[++i].c_str());
			else if (sKey == "quiet" && bValue) w.fQuiet = (float)atof(a[++i].c_str());
			else if (sKey == "noitem" && bValue) w.setSkipItems.insert(LowerText(a[++i]));
			else if (sKey == "lure" && bValue) w.fLure = (float)atof(a[++i].c_str());
			else if (sKey == "reach" && bValue) w.fReach = (float)atof(a[++i].c_str());
			else if (sKey == "route" && bValue)
			{
				w.sRouteItem = a[++i];
				while (i + 3 < a.size() && IsNumberText(a[i + 1]))
				{
					w.aRoute.push_back(LTVector((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str())));
					i += 3;
				}
				if (w.aRoute.size() < 2)
				{
					sResult = "route needs an item and two points or more: route <item> <x> <y> <z> <x> <y> <z>...";
					return kFail;
				}
				w.setSkipItems.insert(LowerText(w.sRouteItem));
			}
			else if (sKey == "anchor" && i + 3 < a.size())
			{
				w.vAnchor = LTVector((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str()));
				w.bAnchor = true;
				i += 3;
			}
			else
			{
				sResult = "unknown option " + a[i];
				return kFail;
			}
		}
		w.nHealthStart = g_pPlayerStats->GetHealth();
		w.nLowHealth = w.nHealthStart;
		w.bToAnchor = w.bAnchor;
		w.nTally = SendRequest("tally");
		cmd.nStage = 1;
	}
	if (g_pPlayerMgr->IsPlayerDead())
	{
		ReleaseAll();
		sResult = Text("the player died after %d fights", w.nFights);
		return kFail;
	}
	const uint32 nHealth = g_pPlayerStats->GetHealth();
	if (nHealth < w.nLowHealth) w.nLowHealth = nHealth;
	std::string sSummary = Text("%d fights, %d walks, %d refills, %d Finder hits, %d fights without damage, health %u -> %u (lowest %u), energy %u, %.0f s at the anchor for the ICs", w.nFights, w.nWalks, w.nUses,
		w.nFinderHits, w.nUselessFights, w.nHealthStart, nHealth, w.nLowHealth, g_pPlayerStats->GetEnergy(), w.fLureTotal);

	// The tally at the start, then at the end: the kills of this sweep.
	if (w.nTally)
	{
		const Reply* pReply = GetReply(w.nTally);
		if (pReply && pReply->bDone)
		{
			w.nTally = 0;
			int nKilled = 0, nRemoved = 0;
			if (!ReadTallyCounts(pReply->sText, nKilled, nRemoved))
			{
				sResult = "no tally from the server: " + pReply->sText;
				return kFail;
			}
			if (w.nKilledStart < 0)
			{
				w.nKilledStart = nKilled;
				w.nRemovedStart = nRemoved;
			}
			else if (w.bEnding)
			{
				std::string sLeft;
				for (std::set<std::string>::const_iterator it = w.setUnreachable.begin(); it != w.setUnreachable.end(); ++it) sLeft += " " + *it;
				sResult = Text("area clear after %.0f s: %d killed, %d removed by the level in this sweep (%d killed since the load); ",
					fNow - cmd.fStart, nKilled - w.nKilledStart, nRemoved - w.nRemovedStart, nKilled) + sSummary +
					(sLeft.empty() ? "" : "; not reachable:" + sLeft);
				return kOk;
			}
		}
		if (w.nKilledStart < 0 || w.bEnding) return kRunning;
	}

	// The threats of the whole area, from the server.
	if (w.nThreats)
	{
		const Reply* pReply = GetReply(w.nThreats);
		if (pReply && pReply->bDone)
		{
			w.nThreats = 0;
			w.sThreats = pReply->sText;
			w.bFresh = true;
			// Only the disc destroys a Finder: a hit of a Finder sends the player back to the anchor.
			const uint32 nNowHealth = g_pPlayerStats->GetHealth();
			char szDamager[128] = "";
			int nType = 0;
			const size_t nL = w.sThreats.find("\nL ");
			if (w.nPollHealth && nNowHealth < w.nPollHealth && !HasDisc() && nL != std::string::npos &&
				sscanf(w.sThreats.c_str() + nL + 1, "L %127s %d", szDamager, &nType) == 2 && LowerText(szDamager).compare(0, 6, "finder") == 0)
			{
				w.bFinderHit = true;
				w.nFinderHits++;
			}
			else if (w.nPollHealth && nNowHealth < w.nPollHealth && nL != std::string::npos && szDamager[0])
				w.sHitBy = szDamager;
			w.nPollHealth = nNowHealth;
		}
	}
	if (!w.nThreats && fNow - w.fPoll >= kSweepPoll)
	{
		w.nThreats = SendRequest(Text("threats %.0f", kSweepThreats));
		w.fPoll = fNow;
	}
	// A sub command runs: a fight, a refill or a walk to the next AI.
	if (w.eSub != Sweep::kNone)
	{
		std::string sSub;
		Status eSub = w.eSub == Sweep::kFight ? UpdateFight(w.sub, sSub) : UpdateCommand(w.sub, sSub);
		if (eSub == kRunning && fNow - w.sub.fStart > w.sub.fTimeout)
		{
			eSub = kFail;
			sSub = "timeout: " + sSub;
		}
		// A hunt walk or a refill stops for an enemy that can shoot the player: the fight comes first. The walk back to
		// the anchor goes on: it leaves the sight of a Finder. A refill after a fight lost on low health, or without the
		// energy for a fight, goes on too.
		std::string sArmedNow;
		// A core dump decays 50 s after the death of its IC: the walk to one with items goes on under fire (m02-02: the
		// Suffusion of Regular04 lost during a fight of 30 s).
		const bool bKeepDump = w.eSub == Sweep::kUse && w.bSubItems && g_pPlayerStats->GetHealth() >= kSweepKeepDumpHealth;
		const bool bStops = (w.eSub == Sweep::kWalk && w.sSubTarget != "anchor") || (w.eSub == Sweep::kUse && !w.bForceHealth && !bKeepDump && IsArmed(sArmedNow));
		if (eSub == kRunning && bStops && w.bFresh)
		{
			std::istringstream in(w.sThreats);
			std::string sLine;
			while (eSub == kRunning && std::getline(in, sLine))
			{
				char szName[128] = "";
				LTVector v, vVel;
				float fHalf = 0.0f, fDist = 0.0f;
				int nLos = 0, nTargets = 0, nShoot = 0;
				if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &v.x, &v.y, &v.z, &vVel.x, &vVel.y, &vVel.z,
					&fHalf, &fDist, &nLos, &nTargets, &nShoot) == 12 && nShoot && fDist < w.fFightRadius)
				{
					eSub = kOk;
					sSub = Text("%s at %.0f can shoot the player: fight", szName, fDist);
					// A refill that a shooter stops starts again at once when the shooter is out of the reach of a fight:
					// the player goes out and back under fire (m02-02 a20: 12 times in 30 s, then death).
					if (w.eSub == Sweep::kUse) w.fNoRefillUntil = fNow + kSweepRefillPause;
				}
			}
			w.bFresh = false;
		}
		// A fight that deals no damage while the player takes hits: the PRod (range 130) against an IC that throws discs
		// from 350 to 1000. The player leaves its line of fire; at the anchor the IC comes nearer.
		if (w.eSub == Sweep::kFight && m_Fight.fDamageDealt > w.fFightDamage)
		{
			w.fFightDamage = m_Fight.fDamageDealt;
			w.fDamageTime = fNow;
		}
		if (eSub == kRunning && w.eSub == Sweep::kFight && !m_Fight.bRetreat && !HasAmmoDamageWeapon() &&
			fNow - w.fDamageTime > kSweepUselessFight && fNow - m_fLastHurt < 2.0f)
		{
			eSub = kOk;
			sSub = Text("no damage dealt for %.0f s, the player takes hits (health %u, energy %u): leave the line of fire (%d hits, %.0f damage dealt in the fight)",
				fNow - w.fDamageTime, g_pPlayerStats->GetHealth(), g_pPlayerStats->GetEnergy(), m_Fight.nHits, m_Fight.fDamageDealt);
			w.bToAnchor = w.bAnchor;
			w.nUselessFights++;
		}
		if (eSub == kRunning && (w.bFinderHit || w.bToAnchor) && w.bAnchor && w.eSub != Sweep::kUse && w.eSub != Sweep::kRoute && !(w.eSub == Sweep::kWalk && w.sSubTarget == "anchor"))
		{
			LTVector vAt, vAtDims;
			GetPlayerPos(vAt, vAtDims);
			if (FlatGap(vAt, w.vAnchor) > 200.0f)
			{
				eSub = kOk;
				sSub = "a Finder hits the player and the player has no disc: back to the anchor";
			}
		}
		if (eSub == kRunning)
		{
			sResult = Text("%s %s, ", w.eSub == Sweep::kFight ? "fight" : (w.eSub == Sweep::kUse ? "refill at" : "walk to"), w.sSubTarget.c_str()) + sSummary;
			return kRunning;
		}
		ReleaseAll();
		Log(w.sub.sId, eSub == kOk ? "ok" : "fail", sSub);
		if (w.eSub == Sweep::kRoute && eSub == kOk && ++w.nRouteLine < w.aRouteLines.size())
		{
			StartSweepLine(cmd.sId + Text("r%d.%u", w.nRoutes, (unsigned)w.nRouteLine), w.aRouteLines[w.nRouteLine], kSweepRouteLegTime);
			return kRunning;
		}
		if (w.eSub == Sweep::kRoute && eSub != kOk)
		{
			w.nRouteFails++;
			Log(cmd.sId, "info", Text("sweep: the route to %s failed on line %u (%d fails)", w.sRouteItem.c_str(), (unsigned)w.nRouteLine + 1, w.nRouteFails));
		}
		if (w.eSub == Sweep::kRoute) w.fNoRefillUntil = fNow + kSweepRefillPause;
		if (w.eSub == Sweep::kFight)
		{
			if (eSub == kFail && sSub.compare(0, 10, "low health") == 0) w.bForceHealth = true;
			w.fLastFightEnd = fNow;
			w.nEmptyFights = (fNow - w.sub.fStart < 3.0f) ? w.nEmptyFights + 1 : 0;
		}
		else if (w.eSub == Sweep::kUse && eSub != kOk) w.setBadItems.insert(w.sSubTarget);
		else if (w.eSub == Sweep::kUse)
		{
			w.bForceHealth = false;
			// A searched core dump stays in the world when the player has its items already.
			if (sSub.find("Search Core Dump") != std::string::npos) w.setBadItems.insert(w.sSubTarget);
		}
		else if (w.eSub == Sweep::kWalk && w.sSubTarget == "anchor")
		{
			w.nAnchorFails = eSub == kOk ? 0 : w.nAnchorFails + 1;
			if (w.nAnchorFails >= kSweepWalkFails)
			{
				w.bAnchor = false;
				w.bFinderHit = w.bToAnchor = false;
				Log(cmd.sId, "info", Text("sweep: the anchor is not reachable after %d walks: the sweep goes on without it", kSweepWalkFails));
			}
		}
		else if (w.eSub == Sweep::kWalk && w.sSubTarget != "anchor" && eSub != kOk && sSub.find("can shoot the player") == std::string::npos)
		{
			if (++w.mapWalkFails[w.sSubTarget] >= kSweepWalkFails)
			{
				w.setUnreachable.insert(w.sSubTarget);
				Log(cmd.sId, "info", Text("sweep: %s is not reachable after %d walks: no more walks to it", w.sSubTarget.c_str(), kSweepWalkFails));
			}
		}
		w.eSub = Sweep::kNone;
		w.bFresh = false;
	}

	if (!w.bFresh)
	{
		sResult = "wait for the threats, " + sSummary;
		return kRunning;
	}
	w.bFresh = false;

	LTVector vPlayer, vDims;
	GetPlayerPos(vPlayer, vDims);
	std::vector<SweepEnemy> aEnemies;
	std::vector<SweepItem> aItems;
	std::string sFindersLeft;
	{
		std::istringstream in(w.sThreats);
		std::string sLine;
		while (std::getline(in, sLine))
		{
			char szName[128] = "", szClass[64] = "";
			LTVector v, vVel;
			float fHalf = 0.0f, fDist = 0.0f, fHealth = 0.0f, fEnergy = 0.0f;
			int nLos = 0, nTargets = 0, nShoot = 0, nSees = 0, nItems = 0;
			SweepEnemy e;
			if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &v.x, &v.y, &v.z, &vVel.x, &vVel.y, &vVel.z,
				&fHalf, &fDist, &nLos, &nTargets, &nShoot) == 12)
			{
				e.sName = szName, e.vPos = v, e.fDist = fDist, e.bLos = nLos != 0, e.bShoot = nShoot != 0, e.bFinder = false;
			}
			else if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f", szName, &v.x, &v.y, &v.z, &nSees, &fHealth) == 6 && fHealth > 0.0f)
			{
				// Only the disc destroys a Finder.
				if (FlatGap(v, w.vCenter) <= w.fRadius && fabsf(v.y - w.vCenter.y) <= w.fHeight && !HasDisc()) sFindersLeft += std::string(" ") + szName;
				if (!HasDisc()) continue;
				e.sName = szName, e.vPos = v, e.fDist = v.Dist(vPlayer), e.bLos = nSees != 0, e.bShoot = nSees != 0, e.bFinder = true;
			}
			else if (sscanf(sLine.c_str(), "H %127s %f %f %f %63s %f %f %d", szName, &v.x, &v.y, &v.z, szClass, &fHealth, &fEnergy, &nItems) >= 7)
			{
				if (w.setSkipItems.count(LowerText(szName)) || w.setBadItems.count(szName)) continue;
				SweepItem item;
				item.sName = szName, item.vPos = v, item.fHealth = fHealth, item.fEnergy = fEnergy, item.nItems = nItems, item.bDump = strcmp(szClass, "CoreDump") == 0;
				aItems.push_back(item);
				continue;
			}
			else continue;
			if (FlatGap(e.vPos, w.vCenter) > w.fRadius || fabsf(e.vPos.y - w.vCenter.y) > w.fHeight) continue;
			aEnemies.push_back(e);
		}
	}

	// 1. An enemy that can shoot the player: fight it now.
	const SweepEnemy* pShooter = LTNULL;
	const SweepEnemy* pNearest = LTNULL;
	for (size_t i = 0; i < aEnemies.size(); ++i)
	{
		const SweepEnemy& e = aEnemies[i];
		if (e.bShoot && e.fDist < w.fFightRadius && (!pShooter || e.fDist < pShooter->fDist)) pShooter = &e;
		if (w.setUnreachable.count(e.sName)) continue;
		if (!pNearest || e.fDist < pNearest->fDist) pNearest = &e;
	}
	// The server can say "cannot shoot" for an IC that hits the player (m02-02: 5 hits at the anchor and a death).
	const SweepEnemy* pHitter = LTNULL;
	for (size_t i = 0; i < aEnemies.size() && !w.sHitBy.empty(); ++i)
		if (aEnemies[i].sName == w.sHitBy) pHitter = &aEnemies[i];
	if (!pHitter) w.sHitBy.clear();
	else if (!pShooter && pHitter->fDist < w.fFightRadius + kSweepHitterMargin)
		pShooter = pHitter;
	if (pHitter) pNearest = pHitter;

	// 2. Low health or energy, and nothing shoots: a refill first. The disc needs no energy.
	const float fHealthPart = (float)nHealth / LTMAX(1.0f, (float)g_pPlayerStats->GetMaxHealth());
	const float fEnergyPart = (float)g_pPlayerStats->GetEnergy() / LTMAX(1.0f, (float)g_pPlayerStats->GetMaxEnergy());
	const bool bNeedHealth = fHealthPart < w.fHealthWant || w.bForceHealth;
	std::string sArmed;
	const bool bArmed = IsArmed(sArmed);
	const bool bNeedEnergy = !HasDisc() && (fEnergyPart < w.fEnergyWant || !bArmed);
	const SweepItem* pItem = LTNULL;
	if ((!pShooter || w.bForceHealth || !bArmed) && (bNeedHealth || bNeedEnergy) && (fNow >= w.fNoRefillUntil || w.bForceHealth || !bArmed))
	{
		float fBest = kSweepItemReach;
		for (size_t i = 0; i < aItems.size(); ++i)
		{
			const SweepItem& it = aItems[i];
			// A patch routine without end sends a negative value.
			const bool bHealth = it.fHealth < 0.0f || it.fHealth >= 5.0f;
			const bool bEnergy = it.fEnergy < 0.0f || it.fEnergy >= 10.0f;
			if (!((bNeedHealth && bHealth && it.fHealth != 0.0f) || (bNeedEnergy && !w.bForceHealth && bEnergy && it.fEnergy != 0.0f))) continue;
			float d = it.vPos.Dist(vPlayer);
			if (d < fBest)
			{
				fBest = d;
				pItem = &it;
			}
		}
		std::string sNeed = Text("health %.0f %%, energy %.0f %%", fHealthPart * 100.0f, fEnergyPart * 100.0f);
		if (!pItem && w.sNoItemLogged != sNeed)
		{
			w.sNoItemLogged = sNeed;
			Log(cmd.sId, "info", "sweep: low (" + sNeed + "), but no item gives it within " + Text("%.0f", kSweepItemReach));
		}
	}

	const float fFromAnchor = w.bAnchor ? FlatGap(vPlayer, w.vAnchor) : 0.0f;
	const bool bAtAnchor = w.bAnchor && fFromAnchor <= 150.0f;
	if (!bAtAnchor) w.fAnchorSince = -1.0f;
	else if (w.fAnchorSince < 0.0f) w.fAnchorSince = fNow;
	if (bAtAnchor) w.bFinderHit = w.bToAnchor = false;
	// The rod hits only near: a fight that starts at range in the open loses health and deals none (m02-02).
	if (pShooter && w.fReach > 0.0f && w.bAnchor && !bAtAnchor && !w.bToAnchor && pShooter->fDist > w.fReach)
	{
		w.bToAnchor = true;
		Log(cmd.sId, "info", Text("sweep: %s at %.0f can shoot the player, out of the reach %.0f: back to the anchor", pShooter->sName.c_str(), pShooter->fDist, w.fReach));
	}
	const bool bBack = w.bFinderHit || w.bToAnchor;
	// The core dumps of the dead ICs decay: take them after each fight (they hold permission sets and subroutines too).
	if (!pItem && !pShooter)
	{
		float fBest = kSweepDumpReach;
		for (size_t i = 0; i < aItems.size(); ++i)
		{
			if (!aItems[i].bDump) continue;
			float d = aItems[i].vPos.Dist(vPlayer);
			if (d < fBest)
			{
				fBest = d;
				pItem = &aItems[i];
			}
		}
	}
	w.nSubs++;
	// Without a weapon that can fight, no fight: an energy refill, also under fire (m02-02 DS1: a fight with energy 6 lost).
	const bool bFightFirst = pShooter && bArmed && !(w.bForceHealth && pItem) && !(bBack && w.bAnchor && fFromAnchor > 200.0f);
	if (bFightFirst || (bArmed && !bBack && pNearest && !pItem && pNearest->bLos && pNearest->fDist < kSweepNearFight && w.nEmptyFights < kSweepEmptyFights))
	{
		const SweepEnemy& e = bFightFirst ? *pShooter : *pNearest;
		w.sub = Command();
		w.sub.sId = cmd.sId + Text("f%d", w.nSubs);
		w.sub.sVerb = "fight";
		w.sub.aArgs.push_back(Text("%.0f", w.fFightRadius));
		w.sub.aArgs.push_back("chasewithin");
		w.sub.aArgs.push_back(Text("%.0f", w.fFightRadius));
		w.sub.aArgs.push_back("minhealth");
		w.sub.aArgs.push_back(w.sMinHealth);
		w.sub.sLine = "fight";
		for (size_t i = 0; i < w.sub.aArgs.size(); ++i) w.sub.sLine += " " + w.sub.aArgs[i];
		w.sub.fStart = fNow;
		w.sub.fTimeout = 120.0f;
		w.sub.fStageTime = fNow;
		w.eSub = Sweep::kFight;
		w.sSubTarget = e.sName;
		const bool bHitter = e.sName == w.sHitBy;
		w.sHitBy.clear();
		w.fFightDamage = 0.0f;
		w.fDamageTime = fNow;
		w.nFights++;
		w.fQuietSince = -1.0f;
		Log(w.sub.sId, "start", w.sub.sLine + Text(" (sweep: %s at %.0f%s)", e.sName.c_str(), e.fDist, bHitter ? " hits the player" : e.bShoot ? " can shoot the player" : ", in view"));
		sResult = "fight, " + sSummary;
		return kRunning;
	}
	// The route: the only energy item without end can need a chain of jumps (m02-02: PatchRoutine10 on the decks).
	const bool bRoute = !w.sRouteItem.empty() && w.nRouteFails < kSweepWalkFails && bNeedEnergy && !w.bForceHealth && (!pShooter || !bArmed) &&
		(!pItem || (pItem->fEnergy >= 0.0f && pItem->fEnergy < 10.0f)) && (fNow >= w.fNoRefillUntil || !bArmed);
	if (bRoute)
	{
		const std::vector<LTVector>& p = w.aRoute;
		std::string sUp = "jumps", sDown = "jumps";
		for (size_t i = 1; i < p.size(); ++i) sUp += Text(" %.0f %.0f %.0f", p[i].x, p[i].y, p[i].z);
		for (size_t i = p.size() - 1; i-- > 0;) sDown += Text(" %.0f %.0f %.0f", p[i].x, p[i].y, p[i].z);
		const LTVector& vTop = p.back();
		w.aRouteLines.clear();
		w.aRouteLines.push_back(Text("goto %.0f %.0f %.0f 20", p[0].x, p[0].y, p[0].z));
		w.aRouteLines.push_back(sUp);
		w.aRouteLines.push_back("goto " + w.sRouteItem + " 60");
		w.aRouteLines.push_back("use " + w.sRouteItem);
		w.aRouteLines.push_back(Text("goto %.0f %.0f %.0f 30", vTop.x, vTop.y, vTop.z));
		w.aRouteLines.push_back(sDown);
		w.nRouteLine = 0;
		w.nRoutes++;
		w.eSub = Sweep::kRoute;
		w.sSubTarget = w.sRouteItem;
		w.nUses++;
		Log(cmd.sId, "info", Text("sweep: energy %.0f %%%s: the route up to %s", fEnergyPart * 100.0f, bArmed ? "" : (", unarmed: " + sArmed).c_str(), w.sRouteItem.c_str()));
		StartSweepLine(cmd.sId + Text("r%d.0", w.nRoutes), w.aRouteLines[0], kSweepRouteLegTime);
		sResult = "route, " + sSummary;
		return kRunning;
	}
	if (pItem)
	{
		w.sub = Command();
		w.sub.sId = cmd.sId + Text("u%d", w.nSubs);
		w.sub.sVerb = "use";
		w.sub.aArgs.push_back(pItem->sName);
		w.sub.sLine = "use " + pItem->sName;
		w.eSub = Sweep::kUse;
		w.sSubTarget = pItem->sName;
		w.bSubItems = pItem->bDump && pItem->nItems > 0;
		w.nUses++;
		uint32 nLastActionTotal = m_nLastActionTotal;
		size_t nLastStartMsgs = m_nLastStartMsgs;
		StartCommand(w.sub);
		m_nLastActionTotal = nLastActionTotal;
		m_nLastStartMsgs = nLastStartMsgs;
		w.sub.fTimeout = kSweepUseTime;
		Log(w.sub.sId, "start", w.sub.sLine + Text(" (sweep %s: health %.0f %%, energy %.0f %%, the item at %.0f%s)", pItem->bDump && !bNeedHealth && !bNeedEnergy ? "core dump" : "refill",
			fHealthPart * 100.0f, fEnergyPart * 100.0f, pItem->vPos.Dist(vPlayer), bArmed ? "" : (", unarmed: " + sArmed).c_str()));
		sResult = "refill, " + sSummary;
		return kRunning;
	}
	// With an anchor: back to it after each fight or hunt, then a wait there for the ICs to come.
	if (w.bAnchor && !bAtAnchor && (bBack || !w.bHunting || !pNearest))
	{
		{
			w.bHunting = false;
			w.sub = Command();
			w.sub.sId = cmd.sId + Text("a%d", w.nSubs);
			w.sub.sVerb = "goto";
			w.sub.aArgs.push_back(Text("%.0f", w.vAnchor.x));
			w.sub.aArgs.push_back(Text("%.0f", w.vAnchor.y));
			w.sub.aArgs.push_back(Text("%.0f", w.vAnchor.z));
			w.sub.aArgs.push_back("60");
			w.sub.sLine = "goto " + w.sub.aArgs[0] + " " + w.sub.aArgs[1] + " " + w.sub.aArgs[2] + " 60";
			w.eSub = Sweep::kWalk;
			w.sSubTarget = "anchor";
			uint32 nLastActionTotal = m_nLastActionTotal;
			size_t nLastStartMsgs = m_nLastStartMsgs;
			StartCommand(w.sub);
			m_nLastActionTotal = nLastActionTotal;
			m_nLastStartMsgs = nLastStartMsgs;
			w.sub.fTimeout = kSweepWalkTime;
			Log(w.sub.sId, "start", w.sub.sLine + Text(" (sweep: back to the anchor, %.0f away%s)", fFromAnchor, w.bFinderHit ? ", a Finder hit the player" : ""));
			sResult = "to the anchor, " + sSummary;
			return kRunning;
		}
	}
	if (pNearest && bAtAnchor && !pHitter && fNow - w.fAnchorSince < w.fLure)
	{
		if (w.fLureLast >= 0.0f) w.fLureTotal += fNow - w.fLureLast;
		w.fLureLast = fNow;
		sResult = Text("at the anchor, wait for the ICs (%.0f of %.0f s), ", fNow - w.fAnchorSince, w.fLure) + sSummary;
		return kRunning;
	}
	w.fLureLast = -1.0f;
	if (pNearest)
	{
		w.bHunting = true;
		w.sub = Command();
		w.sub.sId = cmd.sId + Text("w%d", w.nSubs);
		w.sub.sVerb = "goto";
		w.sub.aArgs.push_back(Text("%.0f", pNearest->vPos.x));
		w.sub.aArgs.push_back(Text("%.0f", pNearest->vPos.y));
		w.sub.aArgs.push_back(Text("%.0f", pNearest->vPos.z));
		w.sub.aArgs.push_back(Text("%.0f", kSweepWalkRadius));
		w.sub.sLine = "goto " + w.sub.aArgs[0] + " " + w.sub.aArgs[1] + " " + w.sub.aArgs[2] + " " + w.sub.aArgs[3];
		w.eSub = Sweep::kWalk;
		w.sSubTarget = pNearest->sName;
		w.nWalks++;
		w.nEmptyFights = 0;
		w.fQuietSince = -1.0f;
		uint32 nLastActionTotal = m_nLastActionTotal;
		size_t nLastStartMsgs = m_nLastStartMsgs;
		StartCommand(w.sub);
		m_nLastActionTotal = nLastActionTotal;
		m_nLastStartMsgs = nLastStartMsgs;
		w.sub.fTimeout = kSweepWalkTime;
		Log(w.sub.sId, "start", w.sub.sLine + Text(" (sweep: to %s at %.0f%s)", pNearest->sName.c_str(), pNearest->fDist, pNearest->bLos ? "" : ", out of view"));
		sResult = "walk, " + sSummary;
		return kRunning;
	}

	// 3. No enemy left in the area for the quiet time: the area is clear.
	if (w.fQuietSince < 0.0f)
	{
		w.fQuietSince = fNow;
		std::string sLeft;
		for (size_t i = 0; i < aEnemies.size(); ++i) sLeft += " " + aEnemies[i].sName;
		Log(cmd.sId, "info", Text("sweep: no enemy to fight in the area%s%s%s", sLeft.empty() ? "" : "; not reachable:", sLeft.c_str(),
			sFindersLeft.empty() ? "" : ("; Finders without the disc:" + sFindersLeft).c_str()));
	}
	if (fNow - w.fQuietSince >= w.fQuiet)
	{
		w.bEnding = true;
		w.nTally = SendRequest("tally");
	}
	sResult = "quiet, " + sSummary;
	return kRunning;
}

// snipe <finder>: the weapon in the hand kills a Finder at range. The fight targets a Finder only with the disc, but the
// m02-02 player has no disc in area A, and a ported Suffusion kills Finder01 with one burst (10 hit points, 9 a shot).
CTestBot::Status CTestBot::UpdateSnipe(Command& cmd, std::string& sResult)
{
	Snipe& s = m_Snipe;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		s = Snipe();
		if (cmd.aArgs.empty())
		{
			sResult = "needs a Finder: snipe <finder>";
			return kFail;
		}
		s.sFinder = LowerText(cmd.aArgs[0]);
		for (size_t i = 1; i < cmd.aArgs.size(); ++i)
		{
			if (LowerText(cmd.aArgs[i]) == "walk" && i + 3 < cmd.aArgs.size())
			{
				s.vWalk = LTVector((float)atof(cmd.aArgs[i + 1].c_str()), (float)atof(cmd.aArgs[i + 2].c_str()), (float)atof(cmd.aArgs[i + 3].c_str()));
				s.bWalk = true;
				i += 3;
			}
			else if (LowerText(cmd.aArgs[i]) == "follow")
				s.bFollow = s.bWalk = true;
			else
			{
				sResult = "unknown option " + cmd.aArgs[i] + ": snipe <finder> [walk <x> <y> <z> | follow]";
				return kFail;
			}
		}
		cmd.nStage = 1;
	}
	if (g_pPlayerMgr->IsPlayerDead())
	{
		ReleaseAll();
		sResult = Text("the player died, %d bursts", s.nBursts);
		return kFail;
	}
	if (!s.nThreats && fNow - s.fPoll >= 0.2f)
	{
		s.nThreats = SendRequest(Text("threats %.0f", kSweepThreats));
		s.fPoll = fNow;
	}
	const Reply* pReply = s.nThreats ? GetReply(s.nThreats) : LTNULL;
	if (pReply && pReply->bDone)
	{
		s.nThreats = 0;
		bool bFound = false;
		std::istringstream in(pReply->sText);
		std::string sLine;
		while (std::getline(in, sLine))
		{
			char szName[128] = "";
			LTVector v;
			int nSees = 0;
			float fHealth = 0.0f;
			if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f", szName, &v.x, &v.y, &v.z, &nSees, &fHealth) != 6 || LowerText(szName) != s.sFinder) continue;
			bFound = fHealth > 0.0f;
			s.vFinder = v;
			s.bSees = nSees != 0;
			s.bKnown = true;
		}
		if (!bFound)
		{
			ReleaseAll();
			if (!s.bKnown || !s.nBursts)
			{
				sResult = "no Finder " + cmd.aArgs[0] + " with health on the server";
				return s.bKnown ? kOk : kFail;
			}
			sResult = Text("%s is down after %d bursts, %.1f s", cmd.aArgs[0].c_str(), s.nBursts, fNow - cmd.fStart);
			return kOk;
		}
	}
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	sResult = Text("%d bursts, %s at %.0f, %s", s.nBursts, cmd.aArgs[0].c_str(), s.bKnown ? s.vFinder.Dist(vPos) : -1.0f, s.bSees ? "it sees the player" : "it does not see the player");
	// walk: the player walks to the point until the Finder sees it, then stops and fires: a walk under its fire only adds hits.
	// follow: no fixed point and no wait for a patrol. The goal moves with the Finder, and the walk plans again when the
	// Finder is far from the last goal.
	if (s.bFollow && !s.bSees)
	{
		if (!s.bKnown) return kRunning;
		const LTVector vUnder(s.vFinder.x, vPos.y - vDims.y, s.vFinder.z);
		const float fFlat = sqrtf((vUnder.x - s.vWalk.x) * (vUnder.x - s.vWalk.x) + (vUnder.z - s.vWalk.z) * (vUnder.z - s.vWalk.z));
		if (cmd.move.eState == Mover::kIdle || fFlat > kSnipeFollowMoved)
		{
			s.vWalk = vUnder;
			s.bWalk = true;
			StartMove(cmd.move, s.vWalk, kSnipeFollowRadius, Mover::kVolumes, false, true);
		}
		const Mover::State eMove = UpdateMove(cmd.move);
		if (eMove == Mover::kFailed)
		{
			ReleaseAll();
			sResult = Text("the walk to %s at (%.0f %.0f %.0f) failed before it saw the player", cmd.aArgs[0].c_str(), s.vWalk.x, s.vWalk.y, s.vWalk.z);
			return kFail;
		}
		if (eMove == Mover::kArrived) ReleaseAll();
		return kRunning;
	}
	if (s.bWalk && !s.bSees)
	{
		if (cmd.move.eState == Mover::kIdle) StartMove(cmd.move, s.vWalk, 40.0f, Mover::kVolumes, false, true);
		const Mover::State eMove = UpdateMove(cmd.move);
		if (eMove == Mover::kFailed)
		{
			ReleaseAll();
			sResult = Text("the walk to (%.0f %.0f %.0f) failed before %s saw the player", s.vWalk.x, s.vWalk.y, s.vWalk.z, cmd.aArgs[0].c_str());
			return kFail;
		}
		if (eMove != Mover::kArrived) return kRunning;
		s.bWalk = false;
	}
	if (s.bWalk && (cmd.move.eState != Mover::kIdle || s.bFollow))
	{
		ReleaseAll();
		cmd.move.eState = Mover::kIdle;
		if (s.bFollow) s.bWalk = false;
		Log(cmd.sId, "info", Text("%s sees the player: stop the walk at (%.0f %.0f %.0f)", cmd.aArgs[0].c_str(), vPos.x, vPos.y - vDims.y, vPos.z));
	}
	if (!s.bKnown) return kRunning;
	const float fNear = s.vFinder.Dist(vPos);
	if (s.bSees && fNear < kSnipeBlastKeep)
	{
		if (s.bFiring)
		{
			s.bFiring = false;
			ReleaseAll();
		}
		if (!s.bBackOff || cmd.move.eState == Mover::kIdle)
		{
			LTVector vAway(vPos.x - s.vFinder.x, 0.0f, vPos.z - s.vFinder.z);
			const float fFlat = vAway.Mag();
			vAway = fFlat > 1.0f ? vAway / fFlat : LTVector(1.0f, 0.0f, 0.0f);
			const LTVector vGoal = LTVector(vPos.x, vPos.y - vDims.y, vPos.z) + vAway * (kSnipeBlastKeep - fNear + 80.0f);
			StartMove(cmd.move, vGoal, 40.0f, Mover::kVolumes, false, true);
			if (!s.bBackOff) Log(cmd.sId, "info", Text("%s is %.0f away, in its blast radius: walk back to (%.0f %.0f %.0f)", cmd.aArgs[0].c_str(), fNear, vGoal.x, vGoal.y, vGoal.z));
			s.bBackOff = true;
		}
		const Mover::State eBack = UpdateMove(cmd.move);
		if (eBack == Mover::kFailed || eBack == Mover::kArrived) cmd.move.eState = Mover::kIdle;
		return kRunning;
	}
	if (s.bBackOff)
	{
		ReleaseAll();
		cmd.move.eState = Mover::kIdle;
		s.bBackOff = false;
	}
	AimAt(s.vFinder);
	// The fire key only while the line is clear both ways: a shot into a wall spends the energy.
	if (s.bSees)
	{
		if (!s.bFiring)
		{
			s.nBursts++;
			s.fBurstStart = fNow;
			Log(cmd.sId, "info", Text("burst %d at %s (%.0f %.0f %.0f), %.0f away, energy %u", s.nBursts, cmd.aArgs[0].c_str(), s.vFinder.x, s.vFinder.y, s.vFinder.z, s.vFinder.Dist(vPos), g_pPlayerStats->GetEnergy()));
		}
		s.bFiring = true;
		// A press, then a release: with the key held down, no shot of the Suffusion leaves (pk13: 60 s, no hit).
		if (fmodf(fNow - s.fBurstStart, kSnipePress + kSnipeRelease) < kSnipePress) Hold(COMMAND_ID_FIRING);
	}
	else if (s.bFiring)
	{
		s.bFiring = false;
		Log(cmd.sId, "info", Text("burst %d ends: %s does not see the player, energy %u", s.nBursts, cmd.aArgs[0].c_str(), g_pPlayerStats->GetEnergy()));
	}
	return kRunning;
}

CTestBot::Status CTestBot::NoWeaponCommand(const std::vector<std::string>& a, std::string& sResult)
{
	// m02-02: the fights fired the ported Suffusion at an IC in cover, 27 shots and no hit, and spent all the energy that
	// the PRod needs.
	if (a.size() == 1 && a[0] == "clear") m_setNoWeapons.clear();
	else
	{
		for (size_t i = 0; i < a.size(); ++i) m_setNoWeapons.insert(LowerText(a[i]));
	}
	sResult = Text("%u weapons skipped by the fights", (unsigned)m_setNoWeapons.size());
	return kOk;
}

void CTestBot::MarkNoWeapons()
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(i);
		if (pWeapon && pWeapon->szName && m_setNoWeapons.count(LowerText(pWeapon->szName))) m_Fight.mapBadWeapons[i] = true;
	}
}

void CTestBot::StartSweepLine(const std::string& sId, const std::string& sLine, float fTimeout)
{
	Sweep& w = m_Sweep;
	w.sub = Command();
	w.sub.sId = sId;
	std::istringstream in(sLine);
	in >> w.sub.sVerb;
	std::string sArg;
	while (in >> sArg) w.sub.aArgs.push_back(sArg);
	w.sub.sLine = sLine;
	uint32 nLastActionTotal = m_nLastActionTotal;
	size_t nLastStartMsgs = m_nLastStartMsgs;
	StartCommand(w.sub);
	m_nLastActionTotal = nLastActionTotal;
	m_nLastStartMsgs = nLastStartMsgs;
	w.sub.fTimeout = fTimeout;
	Log(sId, "start", sLine + " (sweep route)");
}
