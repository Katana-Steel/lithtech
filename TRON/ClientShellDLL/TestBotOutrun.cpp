#include "Stdafx.h"
#include "TestBot.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sstream>

namespace
{
	std::string Text(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	// A move of the box faster than this is a jump of the key framer (a key with no time), not its speed.
	const float kOutrunJumpSpeed = 2000.0f;
	const float kOutrunPoll = 0.5f;
}

// outrun <volume> [margin <units>] [ahead <s>] | outrun off | outrun
CTestBot::Status CTestBot::SetOutrun(const std::vector<std::string>& aArgs, std::string& sResult)
{
	if (!aArgs.empty())
	{
		if (aArgs[0] == "off")
		{
			m_Outrun = Outrun();
		}
		else
		{
			Outrun o;
			o.sVolume = aArgs[0];
			for (size_t i = 1; i + 1 < aArgs.size(); i += 2)
			{
				if (aArgs[i] == "margin") o.fMargin = (float)atof(aArgs[i + 1].c_str());
				else if (aArgs[i] == "ahead") o.fAhead = (float)atof(aArgs[i + 1].c_str());
				else
				{
					sResult = "usage: outrun <volume> [margin <units>] [ahead <s>] | outrun off";
					return kFail;
				}
			}
			m_Outrun = o;
		}
	}
	if (m_Outrun.sVolume.empty())
	{
		sResult = "outrun off";
		return kOk;
	}
	sResult = Text("outrun %s: no fight within %.0f of it or %.1f s before it reaches the player", m_Outrun.sVolume.c_str(), m_Outrun.fMargin, m_Outrun.fAhead);
	if (m_Outrun.bHave)
		sResult += Text("; now at %.0f, closing at %.0f a second%s", m_Outrun.fDist, m_Outrun.fClosing, m_Outrun.bDanger ? ", too near" : "");
	return kOk;
}

static float BoxGap(const LTVector& vMin, const LTVector& vMax, const LTVector& vPos, const LTVector& vDims)
{
	LTVector vGap;
	for (int i = 0; i < 3; ++i)
	{
		float fLo = vPos[i] - vDims[i], fHi = vPos[i] + vDims[i];
		vGap[i] = vMin[i] > fHi ? vMin[i] - fHi : (fLo > vMax[i] ? fLo - vMax[i] : 0.0f);
	}
	return vGap.Mag();
}

// Reads the box of the named damage volume from the server twice a second, with its velocity.
// The volume is too near if the player box is within the margin of it, or if it reaches the player within the ahead time.
void CTestBot::UpdateOutrun()
{
	if (m_Outrun.sVolume.empty() || !IsPlaying()) return;
	const Reply* pReply = m_Outrun.nRequest ? GetReply(m_Outrun.nRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		m_Outrun.nRequest = 0;
		std::istringstream in(pReply->sText);
		std::string sLine;
		bool bFound = false;
		while (std::getline(in, sLine))
		{
			char szName[128] = "", szOn[8] = "";
			LTVector vMin, vMax;
			if (sscanf(sLine.c_str(), "%127s %f %f %f %f %f %f %7s", szName, &vMin.x, &vMin.y, &vMin.z, &vMax.x, &vMax.y, &vMax.z, szOn) != 8) continue;
			if (m_Outrun.sVolume != szName || strcmp(szOn, "on") != 0) continue;
			bFound = true;
			float fNow = Now();
			LTVector vCenter = (vMin + vMax) * 0.5f;
			if (m_Outrun.bHave && fNow > m_Outrun.fSeen)
			{
				LTVector vVel = (vCenter - m_Outrun.vCenter) / (fNow - m_Outrun.fSeen);
				if (vVel.Mag() > kOutrunJumpSpeed)
				{
					Log(m_bCurrent ? m_Current.sId : "-", "info", Text("outrun: %s jumps %.0f in %.1f s (a key framer jump, not its speed)",
						szName, (vCenter - m_Outrun.vCenter).Mag(), fNow - m_Outrun.fSeen));
					vVel.Init();
				}
				m_Outrun.vVel = vVel;
			}
			m_Outrun.vCenter = vCenter;
			m_Outrun.vMin = vMin;
			m_Outrun.vMax = vMax;
			m_Outrun.fSeen = fNow;
			m_Outrun.bHave = true;
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			LTVector vNear;
			for (int i = 0; i < 3; ++i) vNear[i] = LTCLAMP(vPos[i], vMin[i], vMax[i]);
			m_Outrun.fDist = BoxGap(vMin, vMax, vPos, vDims);
			LTVector vToPlayer = vPos - vNear;
			m_Outrun.fClosing = vToPlayer.Mag() > 1.0f ? LTMAX(0.0f, m_Outrun.vVel.Dot(vToPlayer / vToPlayer.Mag())) : m_Outrun.vVel.Mag();
			// After "too near", fights come back only at twice the margin and twice the ahead time: else each fight
			// starts at the limit, ends a moment later, and the player never gains ground on the volume.
			float fScale = m_Outrun.bDanger ? 2.0f : 1.0f;
			bool bDanger = m_Outrun.fDist < m_Outrun.fMargin * fScale ||
				(m_Outrun.fClosing > 1.0f && m_Outrun.fDist / m_Outrun.fClosing < m_Outrun.fAhead * fScale);
			if (bDanger != m_Outrun.bDanger)
			{
				Log(m_bCurrent ? m_Current.sId : "-", "info", Text("outrun: %s at %.0f (face z %.0f..%.0f), closing at %.0f a second: %s", szName,
					m_Outrun.fDist, vMin.z, vMax.z, m_Outrun.fClosing, bDanger ? "too near, no fight" : "far enough, fights again"));
			}
			m_Outrun.bDanger = bDanger;
			break;
		}
		if (!bFound && m_Outrun.bHave)
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", "outrun: " + m_Outrun.sVolume + " is not on now");
			m_Outrun.bHave = m_Outrun.bDanger = false;
		}
	}
	if (!m_Outrun.nRequest && (m_Outrun.fPoll < 0.0f || Now() - m_Outrun.fPoll >= kOutrunPoll))
	{
		m_Outrun.nRequest = SendRequest("hazards 0");
		m_Outrun.fPoll = Now();
	}
}

std::string CTestBot::OutrunText() const
{
	return Text("outrun: %s at %.0f, closing at %.0f a second: the fight ends", m_Outrun.sVolume.c_str(), m_Outrun.fDist, m_Outrun.fClosing);
}

// A use walk does not go to an object that is within twice the margin or twice the ahead time of the volume.
bool CTestBot::OutrunRefusesWalk(HOBJECT hTarget, std::string& sResult) const
{
	if (!m_Outrun.bHave || !hTarget) return false;
	LTVector vTarget;
	g_pLTClient->GetObjectPos(hTarget, &vTarget);
	float fGap = BoxGap(m_Outrun.vMin, m_Outrun.vMax, vTarget, LTVector(0.0f, 0.0f, 0.0f));
	if (fGap >= m_Outrun.fMargin * 2.0f && (m_Outrun.fClosing <= 1.0f || fGap / m_Outrun.fClosing >= m_Outrun.fAhead * 2.0f)) return false;
	sResult = Text("outrun: the target is %.0f from %s, closing at %.0f a second: no walk to it", fGap, m_Outrun.sVolume.c_str(), m_Outrun.fClosing);
	return true;
}
