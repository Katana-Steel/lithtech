#include "Stdafx.h"
#include "TestBot.h"
#include <stdio.h>

// A level can give an enemy alignment to an AI that cannot die: m07-04 Thorne (template Vegetable, alignment
// IC_Regular) kneels in the Kernel arena. Its health goes far under 0 and it stays alive, so it takes every disc of the
// fight (campaign-f e4c: 747 hits on Thorne, 25 on the Kernel). The fight drops such an AI as a target.
namespace
{
	const float kUndyingHealth = -100.0f;
}

bool CTestBot::IsUndying(const ThreatInfo& t)
{
	if (t.fHealth >= kUndyingHealth) return false;
	std::string sKey = "undying " + t.sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		char szText[256];
		snprintf(szText, sizeof(szText), "AI %s is alive with health %.0f: it cannot die, the fight drops it as a target", t.sName.c_str(), t.fHealth);
		Log(m_bCurrent ? m_Current.sId : "-", "info", szText);
	}
	return true;
}
