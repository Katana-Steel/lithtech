#include "Stdafx.h"
#include "TestBotPose.h"
#include "TestBotNav.h"
#include "GameClientShell.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "TargetMgr.h"
#include "SFXMgr.h"
#include <algorithm>
#include <math.h>

namespace
{
	const int	kAngles		= 24;
	const float	kHeadRoom	= 4.0f;		// over the top of the player box
	const float	kStep		= 22.0f;	// the floor under the box can be this much higher than under its centre

	bool PoseFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		if (hObj == g_pLTClient->GetClientObject() || hObj == g_pPlayerMgr->GetMoveMgr()->GetObject()) return false;
		CSFXMgr* pSFXMgr = g_pGameClientShell->GetSFXMgr();
		return !pSFXMgr->GetCharacterFromHitBox(hObj) && !pSFXMgr->FindSpecialFX(SFX_CHARACTER_ID, hObj);
	}

	bool IsBlocked(const LTVector& vFrom, const LTVector& vTo)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = PoseFilter;
		return g_pLTClient->IntersectSegment(&query, &info) ? true : false;
	}

	float ConsoleFloat(const char* szName, float fDefault)
	{
		HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar(szName);
		return hVar ? g_pLTClient->GetVarValueFloat(hVar) : fDefault;
	}

	// The distance from the centre of the box to its side along the flat direction (fCos, fSin).
	float EdgeDist(const LTVector& vDims, float fCos, float fSin)
	{
		float fX = fabsf(fCos) > 0.001f ? vDims.x / fabsf(fCos) : 1.0e6f;
		float fZ = fabsf(fSin) > 0.001f ? vDims.z / fabsf(fSin) : 1.0e6f;
		return LTMIN(fX, fZ);
	}

	LTVector ClampToBox(const LTVector& v, const LTVector& vCenter, const LTVector& vDims, float fInset)
	{
		LTVector r;
		for (int i = 0; i < 3; ++i)
		{
			float fHalf = LTMAX(vDims[i] - fInset, 0.0f);
			r[i] = LTCLAMP(v[i], vCenter[i] - fHalf, vCenter[i] + fHalf);
		}
		return r;
	}
}

TestBotPose::RayResult TestBotPose::TestRay(const Target& target, const LTVector& vEye, const LTVector& vAim)
{
	RayResult r;
	r.hHit = LTNULL;
	r.fDist = 10000.0f;
	r.fRange = ConsoleFloat("ActivationDistance", 100.0f);
	r.bOk = false;
	LTVector vDir = vAim - vEye;
	if (vDir.MagSqr() < 1.0f) return r;
	vDir.Normalize();
	CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
	r.hHit = pTargetMgr->ProbeActivation(vEye, LTRotation(vDir, LTVector(0.0f, 1.0f, 0.0f)), r.fDist);
	if (!r.hHit) return r;
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags(r.hHit, OFT_User, dwFlags);
	if ((dwFlags & USRFLG_CAN_ACTIVATE) && (dwFlags & USRFLG_LONG_ACTIVATION)) r.fRange = ConsoleFloat("ActivationDistanceLong", 200.0f);
	bool bOn = r.hHit == target.hObject;
	// The same rule as the aim of the use command: a visible part passes its activation to the object.
	if (!bOn && !target.bOwnHit && !target.bCharacter && (dwFlags & USRFLG_CAN_ACTIVATE)
		&& !g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, r.hHit))
	{
		LTVector vHit;
		g_pLTClient->GetObjectPos(r.hHit, &vHit);
		bOn = vHit.Dist(target.vCenter) <= target.vDims.Mag() + 24.0f;
	}
	r.bOk = bOn && r.fDist <= r.fRange;
	return r;
}

int TestBotPose::FindAim(const Target& target, const LTVector& vEye, LTVector& vAim, RayResult& ray, HOBJECT& hMiss)
{
	LTVector aAims[5];
	aAims[0] = ClampToBox(vEye, target.vCenter, target.vDims, 2.0f);
	aAims[0].x = target.vCenter.x + (aAims[0].x - target.vCenter.x) * 0.5f;
	aAims[0].z = target.vCenter.z + (aAims[0].z - target.vCenter.z) * 0.5f;
	aAims[1] = target.vCenter;
	aAims[2] = target.vCenter + LTVector(0.0f, target.vDims.y * 0.5f, 0.0f);
	aAims[3] = target.vCenter - LTVector(0.0f, target.vDims.y * 0.5f, 0.0f);
	aAims[4] = ClampToBox(vEye, target.vCenter, target.vDims, 2.0f);
	hMiss = LTNULL;
	for (int i = 0; i < 5; ++i)
	{
		RayResult r = TestRay(target, vEye, aAims[i]);
		if (!r.bOk)
		{
			if (!hMiss && r.hHit && r.hHit != target.hObject) hMiss = r.hHit;
			continue;
		}
		vAim = aAims[i];
		ray = r;
		return i;
	}
	// A visible part of the object: a lattice over its box.
	int nAim = 5;
	for (int dy = -1; dy <= 1; ++dy)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			for (int dz = -1; dz <= 1; ++dz, ++nAim)
			{
				if (!dx && !dy && !dz) continue;
				LTVector vPoint = target.vCenter + LTVector(target.vDims.x * 0.6f * dx, target.vDims.y * 0.6f * dy, target.vDims.z * 0.6f * dz);
				RayResult r = TestRay(target, vEye, vPoint);
				if (!r.bOk) continue;
				vAim = vPoint;
				ray = r;
				return nAim;
			}
		}
	}
	return -1;
}

void TestBotPose::Find(const Target& target, const LTVector& vPlayerFeet, const LTVector& vPlayerDims, float fEyeHeight,
	std::vector<Pose>& aPoses, std::string& sNote)
{
	aPoses.clear();
	const float fRange = ConsoleFloat("ActivationDistance", 100.0f);
	const float fHalf = LTMAX(vPlayerDims.x, vPlayerDims.z);
	const float fHeight = vPlayerDims.y * 2.0f;
	// Rings from the side of the object: the player box touches it, then steps out to the range.
	const float aGaps[] = { fHalf + 2.0f, fHalf + 16.0f, fHalf + 34.0f, fHalf + 54.0f, fHalf + 78.0f };
	int nTested = 0, nNoFloor = 0, nHigh = 0, nNoRoom = 0, nHazard = 0, nNoRay = 0;
	std::string sMiss;
	for (size_t g = 0; g < sizeof(aGaps) / sizeof(aGaps[0]); ++g)
	{
		for (int a = 0; a < kAngles; ++a)
		{
			float fAngle = (float)a * MATH_CIRCLE / (float)kAngles;
			float fCos = cosf(fAngle), fSin = sinf(fAngle);
			float fOut = EdgeDist(target.vDims, fCos, fSin) + aGaps[g];
			float x = target.vCenter.x + fCos * fOut, z = target.vCenter.z + fSin * fOut;
			++nTested;
			// The floor from the top of the object down: a floor over the eye range cannot be a pose.
			float fTop = target.vCenter.y + target.vDims.y + 8.0f;
			float fFloor = 0.0f;
			if (!TestBotNav::BoxFloorUnder(x, z, fTop, fHalf, fFloor))
			{
				++nNoFloor;
				continue;
			}
			float fCentreFloor = 0.0f;
			if (!TestBotNav::FloorUnder(x, z, fTop, fCentreFloor) || fFloor - fCentreFloor > kStep)
			{
				++nNoFloor;
				continue;
			}
			// The eye must come within the range of the object height.
			float fEye = fFloor + fEyeHeight;
			float fBelow = (target.vCenter.y - target.vDims.y) - fEye, fAbove = fEye - (target.vCenter.y + target.vDims.y);
			if (fBelow > fRange || fAbove > fRange)
			{
				++nHigh;
				continue;
			}
			LTVector vFeet(x, fFloor, z);
			// Room for the box: the head room and the four sides at the knee and the chest.
			bool bRoom = !IsBlocked(vFeet + LTVector(0.0f, 8.0f, 0.0f), vFeet + LTVector(0.0f, fHeight + kHeadRoom, 0.0f));
			for (int s = 0; s < 4 && bRoom; ++s)
			{
				LTVector vSide(s == 0 ? fHalf : (s == 1 ? -fHalf : 0.0f), 0.0f, s == 2 ? fHalf : (s == 3 ? -fHalf : 0.0f));
				bRoom = !IsBlocked(vFeet + LTVector(0.0f, 30.0f, 0.0f), vFeet + LTVector(0.0f, 30.0f, 0.0f) + vSide)
					&& !IsBlocked(vFeet + LTVector(0.0f, 72.0f, 0.0f), vFeet + LTVector(0.0f, 72.0f, 0.0f) + vSide);
			}
			if (!bRoom)
			{
				++nNoRoom;
				continue;
			}
			if (TestBotNav::IsHazard(x, fFloor, z, false))
			{
				++nHazard;
				continue;
			}
			LTVector vEye = vFeet + LTVector(0.0f, fEyeHeight, 0.0f);
			LTVector vAim;
			RayResult r;
			HOBJECT hMiss = LTNULL;
			int nAim = FindAim(target, vEye, vAim, r, hMiss);
			if (nAim < 0)
			{
				if (sMiss.empty() && hMiss) sMiss = "another object";
				++nNoRay;
				continue;
			}
			Pose p;
			p.vFeet = vFeet;
			p.vAim = vAim;
			p.fRayDist = r.fDist;
			p.fRange = r.fRange;
			// Near the player and on its floor height; a short ray keeps a margin to the range.
			LTVector vFlat = vFeet - vPlayerFeet;
			float fClimb = fabsf(vFlat.y);
			vFlat.y = 0.0f;
			p.fCost = vFlat.Mag() + fClimb * 3.0f + LTMAX(r.fDist - r.fRange * 0.8f, 0.0f) * 4.0f + (float)nAim * 4.0f;
			aPoses.push_back(p);
		}
	}
	std::sort(aPoses.begin(), aPoses.end(), [](const Pose& a, const Pose& b) { return a.fCost < b.fCost; });
	char szNote[256];
	snprintf(szNote, sizeof(szNote), "%u poses of %d places (no floor %d, out of eye range %d, no room %d, hazard %d, no activation ray %d%s%s), range %.0f",
		(unsigned)aPoses.size(), nTested, nNoFloor, nHigh, nNoRoom, nHazard, nNoRay, sMiss.empty() ? "" : ": the ray hits ", sMiss.c_str(), fRange);
	sNote = szNote;
}
