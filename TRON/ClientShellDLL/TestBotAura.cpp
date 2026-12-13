#include "Stdafx.h"
#include "TestBot.h"
#include "CharacterFX.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>

// aura <model> <radius>: no walk step goes into this flat distance of a character of this model (ModelButes name,
// '*' at the end for a prefix). m05-01: the head of the Seeker carries SeekerMeleeDamage (an AttachedExplosion,
// 300 each server frame to radius 200), also while it hitches down at floor height. A fight walk or a goto that
// passes about 494 from the Seeker centre kills the player in a few frames.
namespace
{
	std::string AuraLower(const std::string& s)
	{
		std::string r = s;
		for (size_t i = 0; i < r.size(); ++i) r[i] = (char)tolower((unsigned char)r[i]);
		return r;
	}

	bool AuraModelMatches(const std::string& sRule, const std::string& sModel)
	{
		if (!sRule.empty() && sRule[sRule.size() - 1] == '*') return sModel.compare(0, sRule.size() - 1, sRule, 0, sRule.size() - 1) == 0;
		return sModel == sRule;
	}

	float AuraFlatDist(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

CTestBot::Status CTestBot::AuraCommand(const std::vector<std::string>& a, std::string& sResult)
{
	if (a.size() == 1 && a[0] == "clear") m_mapAuras.clear();
	else if (a.size() == 2)
	{
		float fRadius = (float)atof(a[1].c_str());
		if (fRadius <= 0.0f)
		{
			sResult = "aura <model> <radius>: the radius must be over 0";
			return kFail;
		}
		m_mapAuras[AuraLower(a[0])] = fRadius;
	}
	else if (!a.empty())
	{
		sResult = "aura <model> <radius> | clear";
		return kFail;
	}
	std::string sList;
	for (std::map<std::string, float>::const_iterator it = m_mapAuras.begin(); it != m_mapAuras.end(); ++it)
	{
		char sz[128];
		snprintf(sz, sizeof(sz), "%s%s %.0f", sList.empty() ? "" : ", ", it->first.c_str(), it->second);
		sList += sz;
	}
	sResult = sList.empty() ? "no aura" : "the walks keep out of: " + sList;
	return kOk;
}

std::string CTestBot::AuraAhead(const LTVector& vPos, const LTVector& vAhead) const
{
	if (m_mapAuras.empty()) return std::string();
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || !pChar->GetServerObj()) continue;
		const char* szModel = g_pModelButeMgr->GetModelName(pChar->GetModelId());
		std::string sModel = AuraLower(szModel ? szModel : "");
		for (std::map<std::string, float>::const_iterator it = m_mapAuras.begin(); it != m_mapAuras.end(); ++it)
		{
			if (!AuraModelMatches(it->first, sModel)) continue;
			LTVector vChar;
			g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vChar);
			float fAhead = AuraFlatDist(vAhead, vChar);
			if (fAhead >= it->second || fAhead >= AuraFlatDist(vPos, vChar)) continue;
			char sz[256];
			snprintf(sz, sizeof(sz), "the aura of %s at (%.0f %.0f %.0f) is ahead: %.0f from the next step, radius %.0f", sModel.c_str(), vChar.x, vChar.y, vChar.z, fAhead, it->second);
			return sz;
		}
	}
	return std::string();
}
