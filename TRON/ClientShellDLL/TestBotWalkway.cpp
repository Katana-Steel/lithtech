#include "Stdafx.h"
#include "TestBot.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

// tilewait <tile> targets <t1> <t2> [clear <d>] [cross <s>] [steady <s>]: waits until a floor tile that shots can drop
// is safe to cross. m05-02: the tank turrets fire at two keyframed targets that run along the walkway tiles in
// opposite directions (about 350 units/s). A tile hides 0.8 s after a hit and comes back 10.4 s later. The tile is
// safe when:
// - it is visible, and it did not flicker (a hidden reply) for <steady> s (default 1);
// - neither target comes nearer than <clear> (flat, default 400) to the tile in the next <cross> s (default 2), on a
//   straight line at its last velocity.
// The script then crosses with a straight goto.
// The turrets aim at the targets only after the player enters ltanktrigger. Before that, they aim at the player.
namespace
{
	std::string WalkwayFormat(const char* szFormat, ...)
	{
		char szText[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szText, sizeof(szText), szFormat, args);
		va_end(args);
		return szText;
	}

	bool WalkwayParse(const std::string& s, bool& bVisible, LTVector& vPos)
	{
		if (s.find("\"exists\":true") == std::string::npos) return false;
		bVisible = s.find("\"visible\":true") != std::string::npos;
		size_t nPos = s.find("\"pos\":[");
		if (nPos == std::string::npos) return false;
		return sscanf(s.c_str() + nPos + 7, "%f,%f,%f", &vPos.x, &vPos.y, &vPos.z) == 3;
	}

	float WalkwayFlat(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return sqrtf(dx * dx + dz * dz);
	}
}

CTestBot::Status CTestBot::TileWaitCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	TileWait& w = m_TileWait;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		if (a.size() < 4 || a[1] != "targets")
		{
			sResult = "tilewait <tile> targets <t1> <t2> [clear <d>] [cross <s>] [steady <s>]";
			return kFail;
		}
		w = TileWait();
		w.aNames[0] = a[0];
		w.aNames[1] = a[2];
		w.aNames[2] = a[3];
		for (size_t i = 4; i + 1 < a.size(); i += 2)
		{
			float f = (float)atof(a[i + 1].c_str());
			if (a[i] == "clear") w.fClear = f;
			else if (a[i] == "cross") w.fCross = f;
			else if (a[i] == "steady") w.fSteady = f;
		}
		cmd.nStage = 1;
		cmd.fValue = fNow;
	}
	for (int i = 0; i < 3; ++i)
	{
		const Reply* pReply = w.anRequest[i] ? GetReply(w.anRequest[i]) : LTNULL;
		if (w.anRequest[i] && (!pReply || !pReply->bDone)) continue;
		if (pReply)
		{
			bool bVisible = false;
			LTVector vPos;
			if (!WalkwayParse(pReply->sText, bVisible, vPos))
			{
				sResult = "no object named '" + w.aNames[i] + "'";
				return kFail;
			}
			if (i == 0)
			{
				w.vTile = vPos;
				if (!bVisible) w.fSteadySince = -1.0f;
				else if (w.fSteadySince < 0.0f) w.fSteadySince = fNow;
				w.bTileSeen = true;
			}
			else
			{
				int t = i - 1;
				float fDt = fNow - w.afSeen[t];
				if (w.afSeen[t] >= 0.0f && fDt > 0.05f) w.avVel[t] = (vPos - w.avPos[t]) / fDt;
				if (w.afSeen[t] < 0.0f || fDt > 0.05f)
				{
					w.avPos[t] = vPos;
					if (w.afSeen[t] >= 0.0f) w.abMoving[t] = true;
					w.afSeen[t] = fNow;
				}
			}
		}
		w.anRequest[i] = SendRequest("obj " + w.aNames[i]);
	}
	if (!w.bTileSeen || !w.abMoving[0] || !w.abMoving[1]) return kRunning;

	float afNearest[2];
	for (int t = 0; t < 2; ++t)
	{
		afNearest[t] = 1.0e9f;
		for (float s = 0.0f; s <= w.fCross + 0.001f; s += 0.1f)
			afNearest[t] = LTMIN(afNearest[t], WalkwayFlat(w.avPos[t] + w.avVel[t] * (fNow - w.afSeen[t] + s), w.vTile));
	}
	float fSteady = w.fSteadySince < 0.0f ? 0.0f : fNow - w.fSteadySince;
	std::string sState = WalkwayFormat("tile %s steady %.1f s; %s comes to %.0f, %s to %.0f in %.1f s", w.aNames[0].c_str(), fSteady,
		w.aNames[1].c_str(), afNearest[0], w.aNames[2].c_str(), afNearest[1], w.fCross);
	if (fSteady >= w.fSteady && afNearest[0] >= w.fClear && afNearest[1] >= w.fClear)
	{
		sResult = sState;
		return kOk;
	}
	if (fNow - cmd.fValue >= 2.0f)
	{
		cmd.fValue = fNow;
		Log(cmd.sId, "info", "wait: " + sState);
	}
	return kRunning;
}

// tilelog <s> <tile>... [targets <t1> <t2>] [floor <x> <z>...]: debug. For <s> seconds, logs each change of the
// visible state of the tiles, and the target positions every 0.5 s. At the start, after the first reply of each tile,
// it casts a ray down at each floor point and names the tile that it hits, or "not a tile".
CTestBot::Status CTestBot::TileLogCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	TileLog& w = m_TileLog;
	const float fNow = Now();
	if (cmd.nStage == 0)
	{
		if (a.size() < 2)
		{
			sResult = "tilelog <s> <tile>... [targets <t1> <t2>] [floor <x> <z>...]";
			return kFail;
		}
		w = TileLog();
		w.fUntil = fNow + (float)atof(a[0].c_str());
		int nPart = 0;
		for (size_t i = 1; i < a.size(); ++i)
		{
			if (a[i] == "targets") { nPart = 1; continue; }
			if (a[i] == "floor") { nPart = 2; continue; }
			if (a[i] == "bg") { w.bBackground = true; continue; }
			if (nPart == 2 && i + 1 < a.size())
			{
				w.aFloor.push_back(LTVector((float)atof(a[i].c_str()), 0.0f, (float)atof(a[i + 1].c_str())));
				++i;
				continue;
			}
			w.aNames.push_back(a[i]);
			w.abTarget.push_back(nPart == 1);
		}
		w.anRequest.assign(w.aNames.size(), 0);
		w.anVisible.assign(w.aNames.size(), -1);
		w.ahObject.assign(w.aNames.size(), (HOBJECT)LTNULL);
		cmd.nStage = 1;
		if (w.bBackground)
		{
			w.sId = cmd.sId;
			sResult = WalkwayFormat("tilelog in the background for %s s", a[0].c_str());
			return kOk;
		}
	}
	bool bAllSeen = true;
	std::string sTargets;
	const bool bTargetLine = fNow - w.fLastTargets >= 0.5f;
	for (size_t i = 0; i < w.aNames.size(); ++i)
	{
		const Reply* pReply = w.anRequest[i] ? GetReply(w.anRequest[i]) : LTNULL;
		if (w.anRequest[i] && (!pReply || !pReply->bDone))
		{
			if (w.anVisible[i] < 0) bAllSeen = false;
			continue;
		}
		if (pReply)
		{
			bool bVisible = false;
			LTVector vPos;
			if (!WalkwayParse(pReply->sText, bVisible, vPos))
			{
				sResult = "no object named '" + w.aNames[i] + "'";
				return kFail;
			}
			w.ahObject[i] = pReply->hObject;
			if (w.abTarget[i])
			{
				if (bTargetLine) sTargets += WalkwayFormat(" %s (%.0f %.0f)", w.aNames[i].c_str(), vPos.x, vPos.z);
			}
			else if (w.anVisible[i] != (bVisible ? 1 : 0))
			{
				if (w.anVisible[i] >= 0)
					Log(cmd.sId, "info", WalkwayFormat("tile %.2f %s %s", fNow, w.aNames[i].c_str(), bVisible ? "visible" : "hidden"));
				w.anVisible[i] = bVisible ? 1 : 0;
			}
		}
		else bAllSeen = false;
		w.anRequest[i] = SendRequest("obj " + w.aNames[i]);
	}
	if (!sTargets.empty())
	{
		w.fLastTargets = fNow;
		Log(cmd.sId, "info", WalkwayFormat("targets %.2f", fNow) + sTargets);
	}
	if (bAllSeen && !w.bFloorDone)
	{
		w.bFloorDone = true;
		for (size_t f = 0; f < w.aFloor.size(); ++f)
		{
			IntersectQuery query;
			IntersectInfo info;
			query.m_From = LTVector(w.aFloor[f].x, 200.0f, w.aFloor[f].z);
			query.m_To = LTVector(w.aFloor[f].x, -400.0f, w.aFloor[f].z);
			query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
			std::string sWho = "nothing";
			if (g_pLTClient->IntersectSegment(&query, &info))
			{
				uint32 nType = 0;
				if (info.m_hObject) g_pCommonLT->GetObjectType(info.m_hObject, &nType);
				sWho = WalkwayFormat("not a tile (y %.0f, type %u, object %p)", info.m_Point.y, nType, (void*)info.m_hObject);
				for (size_t i = 0; i < w.aNames.size(); ++i)
					if (info.m_hObject && info.m_hObject == w.ahObject[i]) sWho = WalkwayFormat("%s (y %.0f)", w.aNames[i].c_str(), info.m_Point.y);
			}
			Log(cmd.sId, "info", WalkwayFormat("floor (%.0f %.0f): ", w.aFloor[f].x, w.aFloor[f].z) + sWho);
		}
	}
	if (fNow >= w.fUntil)
	{
		sResult = "tilelog done";
		return kOk;
	}
	return kRunning;
}

void CTestBot::UpdateTileLogBackground()
{
	if (!m_TileLog.bBackground) return;
	Command cmd;
	cmd.sId = m_TileLog.sId;
	cmd.nStage = 1;
	std::string sResult;
	if (TileLogCommand(cmd, std::vector<std::string>(), sResult) == kRunning) return;
	m_TileLog.bBackground = false;
	Log(cmd.sId, "info", sResult);
}

// tilegate targets <t1> <t2> chain <x z>... tiles <tile>@<a>-<b>... [tspeed <u>] [margin <u>] [back <s>]: waits until
// the bot can run over the tiles in order. The bot stands on each tile from <a> to <b> s after the gate opens.
// m05-02: the targets go back and forth along the chain line at about 220 units/s, and the turrets shoot the tile
// under each target. A shot tile flickers, hides 0.8 s after the hit and comes back about 10.5 s after the hit.
// The gate opens when each tile:
// - is up at <a>: visible with no flicker for 1 s, or hidden with a return time (first flicker + <back>, default 10.5)
//   before <a>;
// - has no target on its part of the chain (its half length + <margin>, default 150) from now to <b>. The model moves
//   each target along the chain at <tspeed> (default 220) and turns it at the chain ends.
namespace
{
	struct Chain
	{
		std::vector<LTVector> aPoints;
		std::vector<float> aStart;
		float fLength = 0.0f;

		void Build()
		{
			aStart.assign(aPoints.size(), 0.0f);
			for (size_t i = 1; i < aPoints.size(); ++i) aStart[i] = aStart[i - 1] + WalkwayFlat(aPoints[i], aPoints[i - 1]);
			fLength = aStart.empty() ? 0.0f : aStart.back();
		}

		float Project(const LTVector& v) const
		{
			float fBest = 1.0e9f, fArc = 0.0f;
			for (size_t i = 1; i < aPoints.size(); ++i)
			{
				LTVector a = aPoints[i - 1], b = aPoints[i];
				float dx = b.x - a.x, dz = b.z - a.z, fLen2 = dx * dx + dz * dz;
				float u = fLen2 > 0.0f ? ((v.x - a.x) * dx + (v.z - a.z) * dz) / fLen2 : 0.0f;
				u = LTCLAMP(u, 0.0f, 1.0f);
				LTVector p(a.x + dx * u, 0.0f, a.z + dz * u);
				float d = WalkwayFlat(p, v);
				if (d < fBest)
				{
					fBest = d;
					fArc = aStart[i - 1] + u * (aStart[i] - aStart[i - 1]);
				}
			}
			return fArc;
		}
	};

	float ChainAt(float fArc, int nDir, float fSpeed, float t, float fLength)
	{
		if (fLength <= 0.0f) return fArc;
		float f = fArc + nDir * fSpeed * t;
		float fPeriod = 2.0f * fLength;
		f = fmodf(f, fPeriod);
		if (f < 0.0f) f += fPeriod;
		return f > fLength ? fPeriod - f : f;
	}
}

CTestBot::Status CTestBot::TileGateCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult)
{
	TileGate& w = m_TileGate;
	const float fNow = Now();
	static Chain s_Chain;
	if (cmd.nStage == 0)
	{
		w = TileGate();
		s_Chain = Chain();
		int nPart = 0;
		for (size_t i = 0; i < a.size(); ++i)
		{
			const std::string& s = a[i];
			if (s == "targets" || s == "chain" || s == "tiles") { nPart = s == "targets" ? 1 : s == "chain" ? 2 : 3; continue; }
			if (s == "log") { w.bLogAll = true; continue; }
			if (i + 1 < a.size() && (s == "tspeed" || s == "margin" || s == "back" || s == "lag"))
			{
				float f = (float)atof(a[++i].c_str());
				if (s == "tspeed") w.fSpeed = f;
				else if (s == "margin") w.fMargin = f;
				else if (s == "lag") w.fLag = f;
				else w.fBack = f;
				continue;
			}
			if (nPart == 1 && w.aTargets.size() < 2) w.aTargets.push_back(s);
			else if (nPart == 2 && i + 1 < a.size())
			{
				s_Chain.aPoints.push_back(LTVector((float)atof(s.c_str()), 0.0f, (float)atof(a[i + 1].c_str())));
				++i;
			}
			else if (nPart == 3)
			{
				TileGate::Tile t;
				float fA = 0.0f, fB = 0.0f;
				size_t nAt = s.find('@');
				float fTileMargin = 0.0f;
				int nRead = nAt == std::string::npos ? 0 : sscanf(s.c_str() + nAt + 1, "%f-%f/%f", &fA, &fB, &fTileMargin);
				if (nRead < 2)
				{
					sResult = "tilegate: a tile needs <name>@<a>-<b>: " + s;
					return kFail;
				}
				t.sName = s.substr(0, nAt);
				t.fArrive = fA;
				t.fLeave = fB;
				t.bMargin = nRead == 3;
				t.fMargin = fTileMargin;
				w.aTiles.push_back(t);
			}
		}
		if (w.aTargets.size() != 2 || s_Chain.aPoints.size() < 2 || w.aTiles.empty())
		{
			sResult = "tilegate targets <t1> <t2> chain <x z>... tiles <tile>@<a>-<b>... [tspeed <u>] [margin <u>] [back <s>]";
			return kFail;
		}
		s_Chain.Build();
		cmd.nStage = 1;
		cmd.fValue = fNow;
	}
	const size_t nTiles = w.aTiles.size();
	for (size_t i = 0; i < nTiles + 2; ++i)
	{
		uint32& nRequest = i < nTiles ? w.aTiles[i].nRequest : w.anTargetRequest[i - nTiles];
		const Reply* pReply = nRequest ? GetReply(nRequest) : LTNULL;
		if (nRequest && (!pReply || !pReply->bDone)) continue;
		if (pReply)
		{
			bool bVisible = false;
			LTVector vPos;
			const std::string& sName = i < nTiles ? w.aTiles[i].sName : w.aTargets[i - nTiles];
			if (!WalkwayParse(pReply->sText, bVisible, vPos))
			{
				sResult = "no object named '" + sName + "'";
				return kFail;
			}
			if (i < nTiles)
			{
				TileGate::Tile& t = w.aTiles[i];
				if (!t.bSeen)
				{
					LTVector vDims;
					size_t nDims = pReply->sText.find("\"dims\":[");
					if (nDims != std::string::npos && sscanf(pReply->sText.c_str() + nDims + 8, "%f,%f,%f", &vDims.x, &vDims.y, &vDims.z) == 3)
						t.fHalf = LTMAX(vDims.x, vDims.z);
					t.fArc = s_Chain.Project(vPos);
				}
				t.bSeen = true;
				// A hidden reply after a steady visible time starts a hit: the flicker toggles for 0.8 s, then the tile hides.
				if (!bVisible && (t.fHitAt < 0.0f || fNow - t.fHitAt > 2.0f) && t.bVisible) t.fHitAt = fNow;
				if (w.bLogAll && t.bSeen && t.bVisible != bVisible)
					Log(cmd.sId, "info", WalkwayFormat("tile %.2f %s %s", fNow, t.sName.c_str(), bVisible ? "visible" : "hidden"));
				if (!bVisible) t.fLastHidden = fNow;
				t.bVisible = bVisible;
			}
			else
			{
				int n = (int)(i - nTiles);
				float fArc = s_Chain.Project(vPos);
				if (w.afSeen[n] >= 0.0f && fNow - w.afSeen[n] >= 0.3f)
				{
					float fDelta = fArc - w.afArc[n];
					if (fabsf(fDelta) > 20.0f) w.anDir[n] = fDelta > 0.0f ? 1 : -1;
				}
				if (fArc < 60.0f) w.anDir[n] = 1;
				else if (fArc > s_Chain.fLength - 60.0f) w.anDir[n] = -1;
				if (w.afSeen[n] < 0.0f || fNow - w.afSeen[n] >= 0.3f)
				{
					w.afArc[n] = fArc;
					w.afSeen[n] = fNow;
				}
				w.afArcNow[n] = fArc;
				w.avTargetPos[n] = vPos;
			}
		}
		nRequest = SendRequest("obj " + (i < nTiles ? w.aTiles[i].sName : w.aTargets[i - nTiles]));
	}
	for (size_t i = 0; i < nTiles; ++i)
		if (!w.aTiles[i].bSeen) return kRunning;
	if (w.anDir[0] == 0 || w.anDir[1] == 0) return kRunning;
	if (!w.bLogged)
	{
		w.bLogged = true;
		std::string sTiles;
		for (size_t i = 0; i < nTiles; ++i) sTiles += WalkwayFormat(" %s arc %.0f half %.0f;", w.aTiles[i].sName.c_str(), w.aTiles[i].fArc, w.aTiles[i].fHalf);
		Log(cmd.sId, "info", "tiles on the chain:" + sTiles);
	}

	if (w.bLogAll && fNow - w.fLastLog >= 0.5f)
	{
		w.fLastLog = fNow;
		Log(cmd.sId, "info", WalkwayFormat("targets %.2f %s (%.0f %.0f) %s (%.0f %.0f)", fNow, w.aTargets[0].c_str(), w.avTargetPos[0].x, w.avTargetPos[0].z,
			w.aTargets[1].c_str(), w.avTargetPos[1].x, w.avTargetPos[1].z));
	}
	std::string sWhy;
	for (size_t i = 0; i < nTiles && sWhy.empty(); ++i)
	{
		const TileGate::Tile& t = w.aTiles[i];
		const bool bSteady = t.bVisible && fNow - t.fLastHidden >= 1.0f;
		if (!bSteady)
		{
			if (t.fHitAt < 0.0f) sWhy = WalkwayFormat("%s is down since before the gate", t.sName.c_str());
			else if (t.fHitAt + w.fBack > fNow + t.fArrive)
				sWhy = WalkwayFormat("%s comes back in %.1f s, the bot comes in %.1f s", t.sName.c_str(), t.fHitAt + w.fBack - fNow, t.fArrive);
			if (!sWhy.empty()) break;
		}
		for (int n = 0; n < 2 && sWhy.empty(); ++n)
		{
			for (float s = -w.fLag; s <= t.fLeave - 0.8f + 0.001f; s += 0.1f)
			{
				float fArc = ChainAt(w.afArcNow[n], w.anDir[n], w.fSpeed, s, s_Chain.fLength);
				if (fabsf(fArc - t.fArc) < t.fHalf + (t.bMargin ? t.fMargin : w.fMargin))
				{
					sWhy = WalkwayFormat("%s comes on %s in %.1f s", w.aTargets[n].c_str(), t.sName.c_str(), s);
					break;
				}
			}
		}
	}
	std::string sTargets = WalkwayFormat("%s at %.0f (%+d), %s at %.0f (%+d) of %.0f", w.aTargets[0].c_str(), w.afArcNow[0], w.anDir[0],
		w.aTargets[1].c_str(), w.afArcNow[1], w.anDir[1], s_Chain.fLength);
	if (sWhy.empty())
	{
		sResult = "the tiles are clear; " + sTargets;
		return kOk;
	}
	if (fNow - cmd.fValue >= 2.0f)
	{
		cmd.fValue = fNow;
		Log(cmd.sId, "info", "wait: " + sWhy + "; " + sTargets);
	}
	return kRunning;
}
