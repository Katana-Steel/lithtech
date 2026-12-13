#include "Stdafx.h"
#include "TestBot.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

// Two fight rules that send the player to cover and not into the fire:
// - The Finder wall rule. The server can see a clear line from a Finder to the eye of the player, but the disc hits a
//   wall (a world model) short of it (m04-02 ArchiveBin03, campaign-b3 chain7: 9 throws, 8 wall hits about 550 short
//   of Finder01, 125 health lost in 12 s). After two such misses the Finder is not a target from that stand point while
//   it stays at its place. The fight then has no line of fire back, and its cover rule or a retreat takes the player
//   out of the sight of the Finder.
// - No walk into a group. A fight without chase walks to a shooter that it cannot target. A walk to a shooter with
//   another IC near it, where one of them is a shield IC, goes into the fire of both (m04-01 ArchiveBin03, campaign-b3
//   chain8: 90 health lost in 3.5 s on the walk).
namespace
{
	const float kWallMissShort		= 150.0f;	// a disc impact this far from the Finder is a miss on a wall
	const float kWallShotRecent		= 3.0f;		// an impact this long after the throw belongs to the throw
	const int	kWallMisses			= 2;
	const float kWalledReach		= 150.0f;	// the rule holds while the player and the Finder stay this near their places
	const float kGroupReach			= 900.0f;	// an IC this near the shooter takes part in the fire on the walk

	std::string CoverFormat(const char* szFormat, ...)
	{
		char szText[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	float FlatDistance(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

void CTestBot::NoteFinderWallMiss(const LTVector& vImpact)
{
	if (m_Fight.sFinderShot.empty() || Now() - m_Fight.fLastShot > kWallShotRecent) return;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i)
	{
		const Finder& fi = m_Fight.aFinders[i];
		if (fi.sName != m_Fight.sFinderShot) continue;
		float fShort = vImpact.Dist(fi.vPos);
		if (fShort < kWallMissShort) return;
		// An impact beyond the Finder on the throw line is a miss that flew past it, not a wall in the way
		// (m03-01 r17: two discs past a moving bfin04 started the rule, then 124 health lost with no throw).
		LTVector vLine = fi.vPos - m_Fight.vFinderShotFrom;
		float fLine = vLine.MagSqr();
		if (fLine > 1.0f && (vImpact - m_Fight.vFinderShotFrom).Dot(vLine) >= fLine)
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", CoverFormat("the disc flew past the Finder %s (impact %.0f from it, beyond it): a miss, not a wall", fi.sName.c_str(), fShort));
			m_Fight.sFinderShot.clear();
			return;
		}
		int& nMisses = m_Fight.mapFinderWallMisses[fi.sName];
		nMisses++;
		m_Fight.mapFinderWalledFrom[fi.sName] = m_Fight.vFinderShotFrom;
		m_Fight.mapFinderWalledAt[fi.sName] = fi.vPos;
		if (nMisses == kWallMisses)
		{
			m_Fight.fFinderWalledSince = Now();
			Log(m_bCurrent ? m_Current.sId : "-", "info", CoverFormat("the disc hit a wall %.0f short of the Finder %s %d times: no throw at it from here while it stays there (Finder wall rule)",
				fShort, fi.sName.c_str(), nMisses));
		}
		m_Fight.sFinderShot.clear();
		return;
	}
}

bool CTestBot::FinderWalled(const std::string& sId, const Finder& fi, const LTVector& vPos)
{
	std::map<std::string, int>::iterator it = m_Fight.mapFinderWallMisses.find(fi.sName);
	if (it == m_Fight.mapFinderWallMisses.end() || it->second < kWallMisses) return false;
	if (FlatDistance(vPos, m_Fight.mapFinderWalledFrom[fi.sName]) > kWalledReach || fi.vPos.Dist(m_Fight.mapFinderWalledAt[fi.sName]) > kWalledReach)
	{
		// A new stand point or a new place of the Finder: the disc can reach it again.
		it->second = 0;
		Log(sId, "info", CoverFormat("the Finder %s or the player moved: the Finder wall rule for it ends", fi.sName.c_str()));
		return false;
	}
	return true;
}

std::string CTestBot::WalledFinderHits() const
{
	// A walled Finder that hit the player in the last 1.5 s, or empty.
	const float kHitRecent = 1.5f;
	for (std::map<std::string, int>::const_iterator it = m_Fight.mapFinderWallMisses.begin(); it != m_Fight.mapFinderWallMisses.end(); ++it)
	{
		if (it->second < kWallMisses) continue;
		std::map<std::string, float>::const_iterator itHit = m_Fight.mapFinderHit.find(it->first);
		if (itHit != m_Fight.mapFinderHit.end() && Now() - itHit->second < kHitRecent) return it->first;
	}
	return std::string();
}

bool CTestBot::ShooterWalkIntoGroup(const std::string& sId, const ThreatInfo& shooter)
{
	const ThreatInfo* pOther = LTNULL;
	int nOthers = 0;
	bool bShield = IsShieldIC(shooter);
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		if (e.sName == shooter.sName || e.bStuckBlock || e.fHealth <= 0.0f || e.vPos.Dist(shooter.vPos) > kGroupReach) continue;
		if (!e.bCanShoot && !IsShieldIC(e) && e.nClass != kWeaponDisc) continue;
		nOthers++;
		bShield = bShield || IsShieldIC(e);
		if (!pOther) pOther = &e;
	}
	if (!pOther || (!bShield && nOthers < 2)) return false;
	std::string sKey = "group walk " + shooter.sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		Log(sId, "info", CoverFormat("no walk to %s for a line of fire: %d more ICs within %.0f of it (%s at %.0f from it)%s; the walk would go into the fire of all of them",
			shooter.sName.c_str(), nOthers, kGroupReach, pOther->sName.c_str(), pOther->vPos.Dist(shooter.vPos), bShield ? ", with a shield IC" : ""));
	}
	return true;
}

bool CTestBot::HurtOnlyWait(const std::string& sVerb) const
{
	// A wait under the guard, and each wait-for, react only to a hit by an enemy: an enemy that can shoot does not stop a
	// wait for a cinematic or a trigger. m04-02 campaign-b4 a2b: ICs hit the player 7 times in a "wait-for object exitww
	// visible", with no reaction, until the death.
	return sVerb == "wait-for" || (m_bGuard && sVerb == "wait");
}

// A Finder burst: hits that follow each other within kBurstGap. m03-01 p97c: at the stand point Finder08 (2770 away) hit
// 9 times in 6 s (61 health) while the disc hit a wall 120 in front of the player; the server line to the eye was clear.
namespace
{
	const float kBurstGap	= 1.5f;	// a hit this soon after the last one belongs to the same burst
	const int	kBurstHits	= 3;	// this many hits in one burst: the disc does not stop that Finder from here
}

void CTestBot::NoteFinderBurstHit(const std::string& sName)
{
	std::pair<int, float>& burst = m_Fight.mapFinderBurst[sName];
	std::map<std::string, float>::const_iterator itLast = m_Fight.mapFinderBurstLast.find(sName);
	if (itLast == m_Fight.mapFinderBurstLast.end() || Now() - itLast->second > kBurstGap) burst = std::make_pair(0, Now());
	burst.first++;
	m_Fight.mapFinderBurstLast[sName] = Now();
}

bool CTestBot::FinderBursts(const std::string& sName) const
{
	std::map<std::string, std::pair<int, float> >::const_iterator it = m_Fight.mapFinderBurst.find(sName);
	std::map<std::string, float>::const_iterator itLast = m_Fight.mapFinderBurstLast.find(sName);
	return it != m_Fight.mapFinderBurst.end() && itLast != m_Fight.mapFinderBurstLast.end() && it->second.first >= kBurstHits && Now() - itLast->second < kBurstGap;
}
