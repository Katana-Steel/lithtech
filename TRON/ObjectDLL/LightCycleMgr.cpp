#include "StdAfx.h"
#include "LightCycleMgr.h"
#include "LightCycleShared.h"
#include "LightCycleButeMgr.h"
#include "MsgIDs.h"
#include "PlayerObj.h"
#include "CharacterMgr.h"
#include "LightCyclePowerup.h"
#include "LightCycleSinglePlayerMissionMgr.h"
#include <stdlib.h>
#include <float.h>
#include <climits>

CLightCycleMgr* g_pLightCycleMgr = NULL;

namespace
{
	const float kAddDelay = 0.2f;
	// A client sends its trail start at once; a longer wait is logged.
	const float kClientStartWarning = 2.0f;
	// The clients end a rez-in after 10 s at most. This limit is only for a client that does not answer.
	const float kServerRezInMax = 12.0f;
	// LT_DEBUG_LIGHTCYCLE: a step longer than this in one frame is a teleport. A cycle that goes this far from its last
	// point of rest rides.
	const float kFirstMoveMaxStep = 500.0f;
	const float kFirstMoveDist = 64.0f;

	const float kMissileHeight = 24.0f;
	const float kSpikeGap = 48.0f;

	struct ObjName
	{
		explicit ObjName(HOBJECT hObj) { szName[0] = '\0'; if (hObj) g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)); }
		char szName[64];
	};
}

CLightCycleMgr::CLightCycleMgr()
{
	m_bDebug = false;
	m_bDialogEnabled = true;
	m_hLastHitOwner = LTNULL;
	m_nNextId = 0;
	m_nNextPiece = 0;
	m_nNextMissileId = 0;
}

bool CLightCycleMgr::Init()
{
	Term();
	g_pLightCycleMgr = this;
	m_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
	// The light cycle game sets the wave settings after this. Other games keep the defaults.
	CLightCycleButeMgr::Instance()->SetGameSettings(1.0f, 0.0f);
	CLightCycleButeMgr::Instance()->SetColorMods(false);
	return true;
}

void CLightCycleMgr::ClearWorld()
{
	if (m_bDebug && (m_LooseWalls.GetNumWalls() || !m_Missiles.empty()))
	{
		g_pLTServer->CPrint("LTCYCLE new world: clear %u loose walls and %u missiles", m_LooseWalls.GetNumWalls(), (uint32)m_Missiles.size());
	}
	m_LooseWalls.Clear();
	m_Missiles.clear();
}

void CLightCycleMgr::KillAllAI()
{
	std::vector<HOBJECT> riders;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pCyclist = m_Cyclists[i];
		if (pCyclist->bTestCrashes && !pCyclist->bCrashed && pCyclist->hObject) riders.push_back(pCyclist->hObject);
	}
	for (uint32 i = 0; i < riders.size(); i++)
	{
		Crash(riders[i], GetFloorPoint(riders[i]));
	}
}

void CLightCycleMgr::Term()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
	m_Missiles.clear();
	m_LooseWalls.Clear();
	m_Dialog.Reset();
	if (g_pLightCycleMgr == this)
	{
		g_pLightCycleMgr = NULL;
	}
}

LTVector CLightCycleMgr::GetFloorPoint(HOBJECT hObj)
{
	LTVector vPos, vDims;
	g_pLTServer->GetObjectPos(hObj, &vPos);
	g_pPhysicsLT->GetObjectDims(hObj, &vDims);
	vPos.y -= vDims.y;
	return vPos;
}

CLightCycleMgr::Cyclist* CLightCycleMgr::FindCyclist(HOBJECT hObj) const
{
	if (!hObj) return NULL;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj)
		{
			return m_Cyclists[i];
		}
	}
	return NULL;
}

void CLightCycleMgr::SendAdd(const Cyclist* pCyclist, HCLIENT hClient)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_ADD_CYCLIST);
	cMsg.Writeuint16(pCyclist->nId);
	cMsg.WriteObject(pCyclist->hObject);
	cMsg.Writeuint8(pCyclist->nColorId);
	cMsg.Writebool(pCyclist->bCrashed);
	const CLightCycleTrail& trail = pCyclist->Trail;
	cMsg.Writeuint16((uint16)trail.GetNumPoints());
	for (uint32 i = 0; i < trail.GetNumPoints(); i++)
	{
		cMsg.WriteLTVector(trail.GetPoint(i));
	}
	cMsg.Writeuint32(pCyclist->nNameId);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void CLightCycleMgr::SendPoint(uint8 nSubMsg, const Cyclist* pCyclist, const LTVector& vPoint)
{
	// Before the add message, the add message carries the points and the crash.
	if (!pCyclist->bSent) return;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(nSubMsg);
	cMsg.Writeuint16(pCyclist->nId);
	cMsg.WriteLTVector(vPoint);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

bool CLightCycleMgr::AddCyclist(HOBJECT hObj, ILightCycleRider* pRider, uint8 nColorId, const LTVector& vStart, bool bTestCrashes,
	uint32 nNameId, float fLength, float fWidth)
{
	if (!hObj) return false;

	RemoveCyclist(hObj);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;

	Cyclist* pCyclist = debug_new(Cyclist);
	pCyclist->hObject = hObj;
	pCyclist->nId = m_nNextId++;
	pCyclist->pRider = pRider;
	pCyclist->nNameId = nNameId;
	pCyclist->nColorId = nColorId;
	pCyclist->bTestCrashes = bTestCrashes;
	pCyclist->bCrashed = false;
	pCyclist->bShield = false;
	pCyclist->fLength = fLength;
	pCyclist->fWidth = fWidth;
	LTRotation rRot;
	g_pLTServer->GetObjectRotation(hObj, &rRot);
	LTVector vF = rRot.Forward();
	pCyclist->vDir = (fabsf(vF.x) > fabsf(vF.z)) ? LTVector(vF.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f)
		: LTVector(0.0f, 0.0f, vF.z >= 0.0f ? 1.0f : -1.0f);
	pCyclist->vLastPoint = vStart;
	pCyclist->vPrevPoint = vStart;
	pCyclist->Trail.SetMaxLength(CLightCycleButeMgr::Instance()->GetMaxTrailLength(pType));
	pCyclist->Trail.Start(vStart);
	pCyclist->nTrailPiece = m_nNextPiece++;
	pCyclist->fSendTime = g_pLTServer->GetTime() + kAddDelay;
	pCyclist->bSent = false;
	pCyclist->bRezInPending = false;
	pCyclist->bRezzing = false;
	pCyclist->fRezInLimit = -1.0f;
	pCyclist->bAwaitClientStart = !bTestCrashes;
	pCyclist->fAddTime = g_pLTServer->GetTime();
	pCyclist->fStartTime = pCyclist->fAddTime;
	pCyclist->bMoveLogged = false;
	pCyclist->vRestPoint = vStart;
	pCyclist->fRestTime = pCyclist->fAddTime;
	pCyclist->fLastCornerTime = pCyclist->fSampleTime = g_pLTServer->GetTime();
	pCyclist->vLastCorner = pCyclist->vSamplePoint = vStart;
	m_Cyclists.push_back(pCyclist);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE add %s color=%s start=(%.0f %.0f %.0f) size=%.1f/%.1f t=%.2f", ObjName(hObj).szName,
			pColor ? pColor->szName : "?", vStart.x, vStart.y, vStart.z, fLength, fWidth, g_pLTServer->GetTime());
	}

	// Retail (OBJECT.LTO 0x100507f2): a new AI rider speaks at once.
	if (hObj != GetPlayerCyclist())
	{
		m_Dialog.PlayNext();
		RequestDialog(hObj, kLCDialog_AIStart);
	}

	return true;
}

HOBJECT CLightCycleMgr::GetPlayerCyclist() const
{
	CPlayerObj* pPlayer = g_pCharacterMgr ? g_pCharacterMgr->FindPlayer() : NULL;
	if (!pPlayer || !FindCyclist(pPlayer->m_hObject)) return LTNULL;
	return pPlayer->m_hObject;
}

HOBJECT CLightCycleMgr::FindNearestAI(const LTVector& vPoint) const
{
	HOBJECT hPlayer = GetPlayerCyclist();
	HOBJECT hBest = LTNULL;
	float fBest = 0.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pCyclist = m_Cyclists[i];
		if (pCyclist->bCrashed || !pCyclist->hObject || pCyclist->hObject == hPlayer) continue;
		float fDist = GetFloorPoint(pCyclist->hObject).DistSqr(vPoint);
		if (!hBest || fDist < fBest)
		{
			hBest = pCyclist->hObject;
			fBest = fDist;
		}
	}
	return hBest;
}

void CLightCycleMgr::RequestDialog(HOBJECT hSpeaker, int nKind)
{
	if (!m_bDialogEnabled) return;
	const Cyclist* pCyclist = FindCyclist(hSpeaker);
	if (!pCyclist) return;
	HOBJECT hPlayer = GetPlayerCyclist();
	LTVector vPlayer;
	if (hPlayer) vPlayer = GetFloorPoint(hPlayer);
	m_Dialog.Request(hSpeaker, pCyclist->nColorId, nKind, GetFloorPoint(hSpeaker), hPlayer ? &vPlayer : NULL);
}

void CLightCycleMgr::DeleteCyclist(uint32 i)
{
	Cyclist* pCyclist = m_Cyclists[i];
	m_Cyclists.erase(m_Cyclists.begin() + i);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_REMOVE_CYCLIST);
	cMsg.Writeuint16(pCyclist->nId);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);

	debug_delete(pCyclist);
}

bool CLightCycleMgr::RemoveCyclist(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj)
		{
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE remove %s", ObjName(hObj).szName);
			}
			DeleteCyclist(i);
			return true;
		}
	}
	return false;
}

void CLightCycleMgr::RestartTrail(HOBJECT hObj, const LTVector& vStart)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	pCyclist->Trail.Start(vStart);
	pCyclist->nTrailPiece = m_nNextPiece++;
	// Retail 0x100baef0 deletes all the pieces of the old trail.
	m_LooseWalls.Disown(pCyclist->nId);
	pCyclist->vLastPoint = vStart;
	pCyclist->vPrevPoint = vStart;
	pCyclist->bShield = false;
	if (pCyclist->bSent)
	{
		SendAdd(pCyclist, LTNULL);
	}
}

void CLightCycleMgr::AddCorner(HOBJECT hObj, const LTVector& vPoint)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	if (pCyclist->bTestCrashes)
	{
		LTVector vHit;
		if (TestMove(hObj, pCyclist->vLastPoint, vPoint, &vHit, (int)pCyclist->fWidth))
		{
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE %s hits the trail of %s at its corner", ObjName(hObj).szName,
					m_hLastHitOwner ? ObjName(m_hLastHitOwner).szName : "?");
			}
			Crash(hObj, vHit);
			return;
		}
	}

	if (m_bDebug)
	{
		float fNow = g_pLTServer->GetTime();
		LTVector vGap = vPoint - pCyclist->vLastCorner;
		g_pLTServer->CPrint("LTCYCLE corner %s at (%.0f %.0f) t=%.3f gap %.3f s %.0f units", ObjName(hObj).szName, vPoint.x, vPoint.z, fNow,
			fNow - pCyclist->fLastCornerTime, sqrtf(vGap.x * vGap.x + vGap.z * vGap.z));
		pCyclist->fLastCornerTime = fNow;
		pCyclist->vLastCorner = vPoint;
	}
	pCyclist->Trail.AddCorner(vPoint);
	pCyclist->vLastPoint = vPoint;
	SendPoint(LCI_TRAIL_CORNER, pCyclist, vPoint);
}

void CLightCycleMgr::Crash(HOBJECT hObj, const LTVector& vPoint)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || pCyclist->bCrashed) return;

	pCyclist->bCrashed = true;
	pCyclist->Trail.SetHead(vPoint);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.StartDerez(g_pLTServer->GetTime(), 0.0f, pType ? pType->fDerezTime : 0.0f);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE crash %s at (%.0f %.0f %.0f) t=%.2f", ObjName(hObj).szName,
			vPoint.x, vPoint.y, vPoint.z, g_pLTServer->GetTime());
	}

	SendPoint(LCI_DEREZ_CYCLIST, pCyclist, vPoint);

	// Retail 0x10050bd6: an AI rider says a crash line. After a player crash a rider near him speaks at once.
	// Then retail triggers the level objects OnAICrash or OnPlayerCrash (the player one in single player only).
	if (hObj != GetPlayerCyclist())
	{
		RequestDialog(hObj, kLCDialog_AICrash);
		SendTriggerMsgToObjects(LTNULL, "OnAICrash", "TRIGGER");
	}
	else
	{
		HOBJECT hSpeaker = FindNearestAI(vPoint);
		if (hSpeaker)
		{
			m_Dialog.PlayNext();
			RequestDialog(hSpeaker, kLCDialog_PlayerCrash);
		}
		if (!IsMultiplayerGame())
		{
			SendTriggerMsgToObjects(LTNULL, "OnPlayerCrash", "TRIGGER");
		}
	}

	if (pCyclist->pRider)
	{
		pCyclist->pRider->OnLightCycleCrash(vPoint);
	}
}

bool CLightCycleMgr::TestMove(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, int nHalfWidth) const
{
	bool bHit = false;
	float fBest = 0.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;

		LTVector vHit;
		bool bOwn = pOther->hObject == hObj;
		bool bTrailHit = (nHalfWidth >= 0) ? pOther->Trail.SweepWide(vFrom, vTo, nHalfWidth, bOwn, &vHit)
			: pOther->Trail.Sweep(vFrom, vTo, bOwn, &vHit);
		if (bTrailHit)
		{
			float fDist = vFrom.DistSqr(vHit);
			if (!bHit || fDist < fBest)
			{
				bHit = true;
				fBest = fDist;
				m_hLastHitOwner = pOther->hObject;
				if (pvHit) *pvHit = vHit;
			}
		}
	}
	LTVector vLooseHit;
	if (m_LooseWalls.Sweep(vFrom, vTo, &vLooseHit))
	{
		if (!bHit || vFrom.DistSqr(vLooseHit) < fBest)
		{
			bHit = true;
			m_hLastHitOwner = LTNULL;
			if (pvHit) *pvHit = vLooseHit;
		}
	}
	return bHit;
}

const CLightCycleTrail* CLightCycleMgr::GetSensedPiece(const Cyclist* pCyclist, uint32* pnPieces) const
{
	const CLightCycleTrail* pFirst = &pCyclist->Trail;
	uint32 nFirst = pCyclist->nTrailPiece;
	uint32 nPieces = 1;
	for (uint32 i = 0; i < m_LooseWalls.GetNumWalls(); i++)
	{
		const CLightCycleLooseWalls::Wall& wall = m_LooseWalls.GetWall(i);
		if (wall.nOwnerId != (int32)pCyclist->nId) continue;
		nPieces++;
		if (wall.nPiece < nFirst)
		{
			nFirst = wall.nPiece;
			pFirst = &wall.Trail;
		}
	}
	if (pnPieces) *pnPieces = nPieces;
	return pFirst;
}

bool CLightCycleMgr::TestSensorRay(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		const CLightCycleTrail* pPiece = GetSensedPiece(pOther, NULL);
		if (pPiece->Sweep(vFrom, vTo, pPiece == &pOther->Trail && pOther->hObject == hObj, pvHit, pfDist))
		{
			m_hLastHitOwner = pOther->hObject;
			return true;
		}
	}
	return false;
}

uint32 CLightCycleMgr::CollectTrailHits(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* aHits, float* aDists, HOBJECT* aOwners, uint32 nMax) const
{
	uint32 n = 0;
	for (uint32 i = 0; i < m_Cyclists.size() && n < nMax; i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		uint32 nPieces = 1;
		const CLightCycleTrail* pPiece = GetSensedPiece(pOther, &nPieces);
		LTVector vHit;
		float fDist = 0.0f;
		if (!pPiece->Sweep(vFrom, vTo, pPiece == &pOther->Trail && pOther->hObject == hObj, &vHit, &fDist)) continue;
		for (uint32 k = 0; k < nPieces && n < nMax; k++)
		{
			aHits[n] = vHit;
			aDists[n] = fDist;
			aOwners[n] = pOther->hObject;
			n++;
		}
	}
	return n;
}

bool CLightCycleMgr::TestClearLine(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const
{
	float fBest = FLT_MAX;
	LTVector vHit;
	float fDist = 0.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		if (pOther->Trail.Sweep(vFrom, vTo, pOther->hObject == hObj, &vHit, &fDist) && fDist < fBest)
		{
			fBest = fDist;
			if (pvHit) *pvHit = vHit;
		}
	}
	for (uint32 i = 0; i < m_LooseWalls.GetNumWalls(); i++)
	{
		if (m_LooseWalls.GetWall(i).Trail.Sweep(vFrom, vTo, false, &vHit, &fDist) && fDist < fBest)
		{
			fBest = fDist;
			if (pvHit) *pvHit = vHit;
		}
	}
	if (pfDist) *pfDist = fBest;
	return fBest < FLT_MAX;
}

bool CLightCycleMgr::IsInvulnerable(const Cyclist* pCyclist) const
{
	if (pCyclist->hObject != GetPlayerCyclist()) return false;
	const char* szDebug = getenv("LT_DEBUG_LIGHTCYCLE");
	return szDebug && stricmp(szDebug, "nocrash") == 0;
}

bool CLightCycleMgr::TestBodies(Cyclist* pMover, const LTVector& vFrom, const LTVector& vTo)
{
	// The box of the move: the half length of the mover along its heading, the body half width across it.
	bool bMoverAlongZ = pMover->vDir.x == 0.0f;
	float fMoverX = bMoverAlongZ ? LIGHTCYCLE_BODY_HALF_WIDTH : pMover->fLength;
	float fMoverZ = bMoverAlongZ ? pMover->fLength : LIGHTCYCLE_BODY_HALF_WIDTH;
	float fMinX = LTMIN(vFrom.x, vTo.x) - fMoverX, fMaxX = LTMAX(vFrom.x, vTo.x) + fMoverX;
	float fMinZ = LTMIN(vFrom.z, vTo.z) - fMoverZ, fMaxZ = LTMAX(vFrom.z, vTo.z) + fMoverZ;

	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		Cyclist* pOther = m_Cyclists[i];
		if (pOther == pMover || pOther->bCrashed || !pOther->hObject) continue;
		const LTVector& vPos = pOther->vLastPoint;
		if (fabsf(vPos.y - vTo.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;

		bool bOtherAlongZ = pOther->vDir.x == 0.0f;
		float fOtherX = bOtherAlongZ ? LIGHTCYCLE_BODY_HALF_WIDTH : pOther->fLength;
		float fOtherZ = bOtherAlongZ ? pOther->fLength : LIGHTCYCLE_BODY_HALF_WIDTH;
		if (vPos.x + fOtherX < fMinX || vPos.x - fOtherX > fMaxX) continue;
		if (vPos.z + fOtherZ < fMinZ || vPos.z - fOtherZ > fMaxZ) continue;

		// Retail 0x100bbdb5: a shield crashes the other cycle; else the mover crashes, and in a head-on
		// collision (0x10052d40) both cycles crash.
		bool bMoverShield = pMover->bShield || (pMover->pRider && pMover->pRider->HasLightCycleShield());
		bool bOtherShield = pOther->bShield || (pOther->pRider && pOther->pRider->HasLightCycleShield());
		bool bHeadOn = bMoverAlongZ == bOtherAlongZ && pMover->vDir != pOther->vDir;
		bool bOtherCrashes = (bMoverShield && !bOtherShield) || (bMoverShield == bOtherShield && bHeadOn);
		bool bMoverCrashes = !(bMoverShield && !bOtherShield);

		if (m_bDebug)
		{
			g_pLTServer->CPrint("LTCYCLE body of %s touches %s%s", ObjName(pMover->hObject).szName, ObjName(pOther->hObject).szName,
				bHeadOn ? " head-on" : "");
		}
		if (bOtherCrashes)
		{
			if (IsInvulnerable(pOther)) { if (m_bDebug) g_pLTServer->CPrint("LTCYCLE test hook: %s does not crash", ObjName(pOther->hObject).szName); }
			else Crash(pOther->hObject, vPos);
		}
		if (bMoverCrashes)
		{
			if (IsInvulnerable(pMover))
			{
				{ if (m_bDebug) g_pLTServer->CPrint("LTCYCLE test hook: %s does not crash", ObjName(pMover->hObject).szName); }
				return false;
			}
			m_hLastHitOwner = pOther->hObject;
			Crash(pMover->hObject, vTo);
			return true;
		}
	}
	return false;
}

void CLightCycleMgr::LogPlayerTrailCrossing(const Cyclist* pRider, const LTVector& vTo) const
{
	HOBJECT hPlayer = GetPlayerCyclist();
	if (!hPlayer || pRider->hObject == hPlayer) return;
	const Cyclist* pPlayer = FindCyclist(hPlayer);
	if (!pPlayer || pPlayer->Trail.IsDerezzing()) return;
	LTVector vHit;
	if (!pPlayer->Trail.Sweep(pRider->vLastPoint, vTo, false, &vHit)) return;
	bool bShield = pRider->bShield || (pRider->pRider && pRider->pRider->HasLightCycleShield());
	g_pLTServer->CPrint("LTCYCLE cross %s crosses the player trail at (%.0f %.0f) from (%.0f %.0f) to (%.0f %.0f) shield=%d test=%d t=%.2f",
		ObjName(pRider->hObject).szName, vHit.x, vHit.z, pRider->vLastPoint.x, pRider->vLastPoint.z, vTo.x, vTo.z, (int)bShield,
		(int)pRider->bTestCrashes, g_pLTServer->GetTime());
}

uint32 CLightCycleMgr::GetTrailCorners(HOBJECT hObj, LTVector* aCorners, uint32 nMax) const
{
	const Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist) return 0;
	const uint32 nPoints = pCyclist->Trail.GetNumPoints();
	const uint32 n = LTMIN(nPoints, nMax);
	for (uint32 i = 0; i < n; i++) aCorners[i] = pCyclist->Trail.GetPoint(nPoints - n + i);
	return n;
}

int CLightCycleMgr::GetWallGap(HOBJECT hObj, const LTVector& vPoint) const
{
	const Cyclist* pSelf = FindCyclist(hObj);
	if (!pSelf) return -1;
	const int kNone = INT_MAX;
	int nBest = kNone;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		nBest = pOther->Trail.SideGap(pSelf->vLastPoint, vPoint, (int)pSelf->fWidth, pOther == pSelf, nBest);
	}
	nBest = m_LooseWalls.SideGap(pSelf->vLastPoint, vPoint, (int)pSelf->fWidth, nBest);
	return nBest == kNone ? -1 : nBest;
}

void CLightCycleMgr::Update()
{
	float fNow = g_pLTServer->GetTime();
	float fFrameTime = g_pLTServer->GetFrameTime();
	m_LooseWalls.Update(fNow, fFrameTime);
	UpdateMissiles(fFrameTime);
	m_Dialog.Update(GetPlayerCyclist() != LTNULL, [this](HOBJECT hSpeaker) { return FindCyclist(hSpeaker) != NULL; });

	for (uint32 i = 0; i < m_Cyclists.size(); )
	{
		Cyclist* pCyclist = m_Cyclists[i];
		if (!pCyclist->hObject)
		{
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE the object of a cyclist is gone");
			}
			DeleteCyclist(i);
			continue;
		}

		if (!pCyclist->bSent && g_pLTServer->GetTime() >= pCyclist->fSendTime)
		{
			pCyclist->bSent = true;
			SendAdd(pCyclist, LTNULL);
			if (pCyclist->bRezInPending) RequestRezIn(pCyclist->hObject);
		}

		if (m_bDebug && !pCyclist->bMoveLogged && !pCyclist->bCrashed)
		{
			LogFirstMove(pCyclist, fNow);
		}

		if (!pCyclist->bCrashed && pCyclist->bRezzing && fNow >= pCyclist->fRezInLimit)
		{
			g_pLTServer->CPrint("LightCycleMgr: no client ended the rez-in of %s in %.0f s. The server tests this cycle now.",
				ObjName(pCyclist->hObject).szName, kServerRezInMax);
			pCyclist->bRezzing = false;
		}

		if (!pCyclist->bCrashed && (pCyclist->bAwaitClientStart || pCyclist->bRezzing))
		{
			pCyclist->vLastPoint = GetFloorPoint(pCyclist->hObject);
			pCyclist->vPrevPoint = pCyclist->vLastPoint;
			if (pCyclist->bAwaitClientStart && pCyclist->fAddTime >= 0.0f && fNow - pCyclist->fAddTime > kClientStartWarning)
			{
				pCyclist->fAddTime = -1.0f;
				g_pLTServer->CPrint("LightCycleMgr: %s has no trail start from its client after %.0f s. The server does not test this cycle.",
					ObjName(pCyclist->hObject).szName, kClientStartWarning);
			}
		}
		else if (!pCyclist->bCrashed)
		{
			LTVector vPoint = GetFloorPoint(pCyclist->hObject);
			LTVector vMove = vPoint - pCyclist->vLastPoint;
			if (fabsf(vMove.x) > fabsf(vMove.z)) pCyclist->vDir = LTVector(vMove.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f);
			else if (vMove.z != 0.0f) pCyclist->vDir = LTVector(0.0f, 0.0f, vMove.z > 0.0f ? 1.0f : -1.0f);

			// Retail tests the bodies for each cycle, the player too (0x1005009f and 0x100502f7).
			if (m_bDebug) LogPlayerTrailCrossing(pCyclist, vPoint);
			if (m_bDebug && fNow - pCyclist->fSampleTime >= 1.0f)
			{
				LTVector vRun = vPoint - pCyclist->vSamplePoint;
				g_pLTServer->CPrint("LTCYCLE speed %s %.0f t=%.2f", ObjName(pCyclist->hObject).szName,
					sqrtf(vRun.x * vRun.x + vRun.z * vRun.z) / LTMAX(fNow - pCyclist->fSampleTime, 0.001f), fNow);
				pCyclist->fSampleTime = fNow;
				pCyclist->vSamplePoint = vPoint;
			}
			if (TestBodies(pCyclist, pCyclist->vLastPoint, vPoint))
			{
				i++;
				continue;
			}
			if (pCyclist->bTestCrashes)
			{
				LTVector vHit;
				if (TestMove(pCyclist->hObject, pCyclist->vLastPoint, vPoint, &vHit, (int)pCyclist->fWidth))
				{
					if (!pCyclist->pRider || !pCyclist->pRider->AbsorbTrailHit())
					{
						if (m_bDebug)
						{
							g_pLTServer->CPrint("LTCYCLE %s hits the trail of %s", ObjName(pCyclist->hObject).szName,
								m_hLastHitOwner ? ObjName(m_hLastHitOwner).szName : "?");
						}
						Crash(pCyclist->hObject, vHit);
						i++;
						continue;
					}
					BreakTrailWithShield(pCyclist, m_hLastHitOwner ? FindCyclist(m_hLastHitOwner) : NULL, vHit);
				}
			}
			pCyclist->Trail.SetHead(vPoint);
			pCyclist->vPrevPoint = pCyclist->vLastPoint;
			pCyclist->vLastPoint = vPoint;
		}
		i++;
	}
}

void CLightCycleMgr::LogFirstMove(Cyclist* pCyclist, float fNow)
{
	LTVector vPoint = GetFloorPoint(pCyclist->hObject);
	LTVector vStep = vPoint - pCyclist->vLastPoint;
	float fStep = sqrtf(vStep.x * vStep.x + vStep.z * vStep.z);
	if (fStep < 0.5f || fStep > kFirstMoveMaxStep)
	{
		pCyclist->vRestPoint = vPoint;
		pCyclist->fRestTime = fNow;
		return;
	}
	LTVector vRun = vPoint - pCyclist->vRestPoint;
	if (vRun.x * vRun.x + vRun.z * vRun.z < kFirstMoveDist * kFirstMoveDist) return;
	pCyclist->bMoveLogged = true;
	g_pLTServer->CPrint("LTCYCLE first move %s t=%.2f, %.2f s after its add, from (%.0f %.0f) to (%.0f %.0f) at t=%.2f", ObjName(pCyclist->hObject).szName, pCyclist->fRestTime,
		pCyclist->fRestTime - pCyclist->fStartTime, pCyclist->vRestPoint.x, pCyclist->vRestPoint.z, vPoint.x, vPoint.z, fNow);
}

void CLightCycleMgr::RequestRezIn(HOBJECT hObj)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist) return;
	pCyclist->bRezzing = true;
	pCyclist->fRezInLimit = g_pLTServer->GetTime() + kServerRezInMax;
	if (!pCyclist->bSent)
	{
		pCyclist->bRezInPending = true;
		return;
	}
	pCyclist->bRezInPending = false;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_REZ_IN);
	cMsg.Writeuint16(pCyclist->nId);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	if (m_bDebug) g_pLTServer->CPrint("LTCYCLE %s rezzes in t=%.2f", ObjName(hObj).szName, g_pLTServer->GetTime());
}

void CLightCycleMgr::EndRezIn(HOBJECT hObj)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || !pCyclist->bRezzing) return;
	pCyclist->bRezzing = false;
	if (m_bDebug) g_pLTServer->CPrint("LTCYCLE %s rez-in done, the server tests it t=%.2f", ObjName(hObj).szName, g_pLTServer->GetTime());
}

void CLightCycleMgr::GetRidingObjects(std::vector<HOBJECT>& objects) const
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject && !m_Cyclists[i]->bCrashed)
		{
			objects.push_back(m_Cyclists[i]->hObject);
		}
	}
}

bool CLightCycleMgr::GetRiderBox(HOBJECT hObj, LTVector& vMin, LTVector& vMax) const
{
	const Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist) return false;
	LTVector vPos, vDims;
	g_pLTServer->GetObjectPos(hObj, &vPos);
	g_pPhysicsLT->GetObjectDims(hObj, &vDims);
	bool bAlongZ = pCyclist->vDir.x == 0.0f;
	LTVector vHalf(bAlongZ ? pCyclist->fWidth : pCyclist->fLength, vDims.y, bAlongZ ? pCyclist->fLength : pCyclist->fWidth);
	vMin = vPos - vHalf;
	vMax = vPos + vHalf;

	// A jump (a restart, a teleport) is not a move.
	const float kMaxSweep = 600.0f;
	const LTVector aPoints[2] = { pCyclist->vPrevPoint, pCyclist->vLastPoint };
	for (int i = 0; i < 2; i++)
	{
		float fDX = aPoints[i].x - vPos.x;
		float fDZ = aPoints[i].z - vPos.z;
		if (fDX * fDX + fDZ * fDZ > kMaxSweep * kMaxSweep) continue;
		vMin.x = LTMIN(vMin.x, aPoints[i].x - vHalf.x);
		vMin.z = LTMIN(vMin.z, aPoints[i].z - vHalf.z);
		vMax.x = LTMAX(vMax.x, aPoints[i].x + vHalf.x);
		vMax.z = LTMAX(vMax.z, aPoints[i].z + vHalf.z);
	}
	return true;
}

void CLightCycleMgr::SendAll(HCLIENT hClient)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->bSent)
		{
			SendAdd(m_Cyclists[i], hClient);
		}
	}
}

void CLightCycleMgr::HandleClientMessage(HCLIENT hSender, ILTMessage_Read* pMsg)
{
	HOBJECT hPlayer = LTNULL;
	CPlayerObj* pPlayer = (CPlayerObj*)g_pLTServer->GetClientUserData(hSender);
	if (pPlayer)
	{
		hPlayer = pPlayer->m_hObject;
	}

	uint8 nSubMsg = pMsg->Readuint8();
	if (nSubMsg == LCI_REZ_IN_DONE)
	{
		uint16 nId = pMsg->Readuint16();
		for (uint32 i = 0; i < m_Cyclists.size(); i++)
		{
			Cyclist* pDone = m_Cyclists[i];
			if (pDone->nId != nId || pDone->bCrashed) continue;
			EndRezIn(pDone->hObject);
			if (pDone->pRider) pDone->pRider->OnLightCycleRezInDone();
			break;
		}
		return;
	}
	if (nSubMsg == LCI_RIDER_DIMS)
	{
		// The end of the ride can come after the remove of the cyclist.
		SetRiderDims(pPlayer, pMsg->ReadLTVector());
		return;
	}
	Cyclist* pCyclist = FindCyclist(hPlayer);
	if (!pCyclist)
	{
		if (m_bDebug)
		{
			g_pLTServer->CPrint("LTCYCLE client message %d for a player that is not on a cycle: ignored", nSubMsg);
		}
		return;
	}

	switch (nSubMsg)
	{
		case LCI_TRAIL_START:
		{
			LTVector vStart = pMsg->ReadLTVector();
			if (m_bDebug && pCyclist->bAwaitClientStart && pCyclist->vLastPoint.DistSqr(vStart) > 100.0f * 100.0f)
			{
				g_pLTServer->CPrint("LTCYCLE the server point of %s was (%.0f %.0f), the client starts at (%.0f %.0f)", ObjName(hPlayer).szName,
					pCyclist->vLastPoint.x, pCyclist->vLastPoint.z, vStart.x, vStart.z);
			}
			pCyclist->bAwaitClientStart = false;
			RestartTrail(hPlayer, vStart);
		}
		break;

		case LCI_TRAIL_CORNER:
			AddCorner(hPlayer, pMsg->ReadLTVector());
			break;

		case LCI_CRASH:
			Crash(hPlayer, pMsg->ReadLTVector());
			break;

		case LCI_POWERUP_USE:
		{
			uint8 nType = pMsg->Readuint8();
			LTVector vPoint = pMsg->ReadLTVector();
			LTVector vDir = pMsg->ReadLTVector();
			// The player holds nothing now. Grab and random can give a new powerup after this.
			if (pCyclist->pRider) pCyclist->pRider->OnLightCyclePowerupUsed();
			SendPowerupUsed(hPlayer, nType);
			// The client applies the turbo and the shield itself. The server keeps the shield for the body test.
			if (nType == kLCPowerup_Missile) FireMissile(hPlayer, vPoint, vDir);
			else if (nType == kLCPowerup_TrailSpike) UseTrailSpike(hPlayer, vPoint, vDir);
			else if (nType == kLCPowerup_Shield) pCyclist->bShield = true;
			else if (nType != kLCPowerup_Turbo) UsePowerup(hPlayer, nType);
		}
		break;

		case LCI_SHIELD_GONE:
		{
			uint16 nHitId = pMsg->Readuint16();
			LTVector vPoint = pMsg->ReadLTVector();
			Cyclist* pHit = NULL;
			for (uint32 i = 0; i < m_Cyclists.size(); i++)
			{
				if (m_Cyclists[i]->nId == nHitId) pHit = m_Cyclists[i];
			}
			BreakTrailWithShield(pCyclist, pHit, vPoint);
		}
		break;

		case LCI_RACE_REPLY:
			if (pCyclist->pRider)
			{
				pCyclist->pRider->OnLightCycleRaceReply(pMsg->Readbool());
			}
			break;

		default:
			g_pLTServer->CPrint("LightCycleMgr: unknown client message %d", nSubMsg);
			break;
	}
}

void CLightCycleMgr::FireMissile(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir)
{
	Missile missile;
	missile.nId = m_nNextMissileId++;
	missile.hOwner = hOwner;
	missile.vPos = vFloorPoint;
	missile.vStart = vFloorPoint;
	missile.vDir = LTVector(vDir.x, 0.0f, vDir.z);
	if (missile.vDir.MagSqr() < 0.01f) return;
	missile.vDir.Normalize();
	m_Missiles.push_back(missile);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_MISSILE_FIRE);
	cMsg.Writeuint16(missile.nId);
	cMsg.WriteLTVector(missile.vPos);
	cMsg.WriteLTVector(missile.vDir);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE %s fires missile %d at (%.0f %.0f)", ObjName(hOwner).szName, (int)missile.nId, vFloorPoint.x, vFloorPoint.z);
	}
}

void CLightCycleMgr::UseTrailSpike(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir)
{
	Cyclist* pOwner = FindCyclist(hOwner);
	if (!pOwner) return;

	LTVector vRight(vDir.z, 0.0f, -vDir.x);
	if (vRight.MagSqr() < 0.01f) return;
	vRight.Normalize();
	float fDist = CLightCycleButeMgr::Instance()->GetGlobals().fTrailSpikeDist;
	m_LooseWalls.StopSpikes(pOwner->nColorId, g_pLTServer->GetTime());

	// Retail (OBJECT.LTO 0x100bdac0): each wall starts 48 units to a side of the cycle point, so the cycle rides
	// on through the gap, and grows outward.
	for (int nSide = -1; nSide <= 1; nSide += 2)
	{
		LTVector vFrom = vFloorPoint + vRight * (kSpikeGap * (float)nSide);
		LTVector vTo = vFloorPoint + vRight * (LTMAX(fDist, kSpikeGap) * (float)nSide);
		m_LooseWalls.AddSpike(pOwner->nColorId, vFrom, vTo, pOwner->nId, m_nNextPiece++);

		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_WALL_SPIKE);
		cMsg.Writeuint8(pOwner->nColorId);
		cMsg.WriteLTVector(vFrom);
		cMsg.WriteLTVector(vTo);
		cMsg.Writebool(nSide < 0);
		g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	}

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE %s uses a trail spike at (%.0f %.0f)", ObjName(hOwner).szName, vFloorPoint.x, vFloorPoint.z);
	}
}

void CLightCycleMgr::SeverTrail(Cyclist* pCyclist, const LTVector& vPoint)
{
	std::vector<LTVector> cut;
	if (!pCyclist->Trail.SeverAt(vPoint, cut)) return;
	m_LooseWalls.AddSevered(pCyclist->nColorId, cut, g_pLTServer->GetTime(), pCyclist->nId, pCyclist->nTrailPiece);
	pCyclist->nTrailPiece = m_nNextPiece++;
	SendPoint(LCI_TRAIL_SEVER, pCyclist, vPoint);

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE sever the trail of %s at (%.0f %.0f)", ObjName(pCyclist->hObject).szName, vPoint.x, vPoint.z);
	}
}

void CLightCycleMgr::BreakTrailWithShield(Cyclist* pMover, Cyclist* pHit, const LTVector& vPoint)
{
	pMover->bShield = false;
	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE the shield of %s breaks the trail of %s at (%.0f %.0f)", ObjName(pMover->hObject).szName,
			pHit ? ObjName(pHit->hObject).szName : "a loose wall", vPoint.x, vPoint.z);
	}
	if (pHit) SeverTrail(pHit, vPoint);

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_SHIELD_OFF);
	cMsg.Writeuint16(pMover->nId);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

void CLightCycleMgr::SendPowerupUsed(HOBJECT hUser, uint8 nType)
{
	const Cyclist* pUser = FindCyclist(hUser);
	if (!pUser || !pUser->bSent || nType >= kLCPowerup_Count) return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_CYCLE_POWERUP);
	cMsg.Writeuint16(pUser->nId);
	cMsg.Writeuint8(nType);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

void CLightCycleMgr::EndMissile(uint32 i, const LTVector& vPoint)
{
	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE missile %d ends at (%.0f %.0f), %.0f from its start", (int)m_Missiles[i].nId, vPoint.x, vPoint.z,
			(vPoint - m_Missiles[i].vStart).Mag());
	}
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_MISSILE_END);
	cMsg.Writeuint16(m_Missiles[i].nId);
	cMsg.WriteLTVector(vPoint);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
	m_Missiles.erase(m_Missiles.begin() + i);
}

void CLightCycleMgr::UpdateMissiles(float fFrameTime)
{
	float fSpeed = CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed;
	for (uint32 i = 0; i < m_Missiles.size(); )
	{
		Missile& missile = m_Missiles[i];
		LTVector vFrom = missile.vPos;
		LTVector vTo = vFrom + missile.vDir * (fSpeed * fFrameTime);

		IntersectQuery IQuery;
		IntersectInfo IInfo;
		IQuery.m_From = vFrom + LTVector(0.0f, kMissileHeight, 0.0f);
		IQuery.m_To = vTo + LTVector(0.0f, kMissileHeight, 0.0f);
		IQuery.m_Flags = INTERSECT_HPOLY | IGNORE_NONSOLID;
		bool bWorld = g_pLTServer->IntersectSegment(&IQuery, &IInfo) != LTFALSE;
		if (bWorld)
		{
			vTo = LTVector(IInfo.m_Point.x, vFrom.y, IInfo.m_Point.z);
		}

		Cyclist* pVictim = NULL;
		for (uint32 c = 0; c < m_Cyclists.size() && !pVictim; c++)
		{
			Cyclist* pCyclist = m_Cyclists[c];
			if (pCyclist->bCrashed || pCyclist->hObject == missile.hOwner || !pCyclist->hObject) continue;
			// Retail (OBJECT.LTO 0x1002a360, filter 0x1002a780) tests the move of the missile against the boxes of
			// the objects and skips its owner. The port uses the body box of the cycle, as the body test does.
			const LTVector& vCycle = pCyclist->vLastPoint;
			if (fabsf(vCycle.y - vFrom.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;
			bool bAlongZ = pCyclist->vDir.x == 0.0f;
			float fHalfX = bAlongZ ? LIGHTCYCLE_BODY_HALF_WIDTH : pCyclist->fLength;
			float fHalfZ = bAlongZ ? pCyclist->fLength : LIGHTCYCLE_BODY_HALF_WIDTH;
			if (vCycle.x + fHalfX < LTMIN(vFrom.x, vTo.x) || vCycle.x - fHalfX > LTMAX(vFrom.x, vTo.x)) continue;
			if (vCycle.z + fHalfZ < LTMIN(vFrom.z, vTo.z) || vCycle.z - fHalfZ > LTMAX(vFrom.z, vTo.z)) continue;
			pVictim = pCyclist;
		}
		if (pVictim)
		{
			LTVector vHit = GetFloorPoint(pVictim->hObject);
			if (m_bDebug)
			{
				g_pLTServer->CPrint("LTCYCLE missile %d hits the cycle of %s", (int)missile.nId, ObjName(pVictim->hObject).szName);
			}
			EndMissile(i, vHit);
			Crash(pVictim->hObject, vHit);
			continue;
		}

		for (uint32 c = 0; c < m_Cyclists.size(); c++)
		{
			Cyclist* pCyclist = m_Cyclists[c];
			if (pCyclist->Trail.IsDerezzing()) continue;
			LTVector vHit;
			if (pCyclist->Trail.Sweep(vFrom, vTo, pCyclist->hObject == missile.hOwner, &vHit))
			{
				SeverTrail(pCyclist, vHit);
			}
		}

		// Retail has no life time: the missile ends when it hits the world or a cycle.
		if (bWorld)
		{
			EndMissile(i, vTo);
			continue;
		}
		missile.vPos = vTo;
		i++;
	}
}

void CLightCycleMgr::GivePowerup(HOBJECT hObj, uint8 nType)
{
	Cyclist* pCyclist = FindCyclist(hObj);
	if (!pCyclist || !pCyclist->pRider || nType >= kLCPowerup_Count) return;
	if (nType == kLCPowerup_Random)
	{
		nType = PickRandomPowerup();
		if (nType >= kLCPowerup_Count) return;
	}
	pCyclist->pRider->GiveLightCyclePowerup(nType);
}

uint8 CLightCycleMgr::PickRandomPowerup()
{
	// Retail OBJECT.LTO 0x1002b810: one of the allowed types.
	uint16 nAllowed = CLightCycleSinglePlayerMissionMgr::GetAllowedPowerups();
	std::vector<uint8> types;
	for (uint8 i = 0; i < kLCPowerup_Random; i++)
	{
		if (nAllowed & (1 << i)) types.push_back(i);
	}
	if (types.empty())
	{
		g_pLTServer->CPrint("LightCycleMgr: no powerup type is allowed. The random powerup gives nothing.");
		return kLCPowerup_None;
	}
	return types[GetRandom(0, (int)types.size() - 1)];
}

uint8 CLightCycleMgr::GetHeldPowerup(HOBJECT hObj) const
{
	Cyclist* pCyclist = FindCyclist(hObj);
	return (pCyclist && pCyclist->pRider) ? pCyclist->pRider->GetHeldLightCyclePowerup() : (uint8)kLCPowerup_None;
}

void CLightCycleMgr::UsePowerup(HOBJECT hUser, uint8 nType)
{
	Cyclist* pUser = FindCyclist(hUser);
	if (!pUser || pUser->bCrashed) return;
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();

	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE %s uses %s", ObjName(hUser).szName, nType < kLCPowerup_Count ? g_aszLCPowerupNames[nType] : "?");
	}

	switch (nType)
	{
		case kLCPowerup_WallExtender:
		{
			// Retail adds WallExtenderAdd to the maximum trail length. A trail without a limit stays without a limit.
			float fMax = pUser->Trail.GetMaxLength();
			if (fMax <= 0.0f) break;
			fMax += globals.fWallExtenderAdd;
			pUser->Trail.SetMaxLength(fMax);
			CAutoMessage cMsg;
			cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
			cMsg.Writeuint8(LCI_TRAIL_EXTEND);
			cMsg.Writeuint16(pUser->nId);
			cMsg.Writefloat(fMax);
			g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
		}
		break;

		case kLCPowerup_TurboCurse:
		{
			// Retail stops the turbo of the user (0x100bd0bc), then gives the curse to every cycle, the user too
			// (0x100bd0d3; CRES help text "you and all other opponents").
			if (pUser->pRider) pUser->pRider->StopLightCycleTurbo();
			for (uint32 i = 0; i < m_Cyclists.size(); i++)
			{
				Cyclist* pOther = m_Cyclists[i];
				if (pOther->bCrashed || !pOther->pRider) continue;
				pOther->pRider->StartLightCycleTurboCurse(globals.fTurboCurseTime);
			}
		}
		break;

		case kLCPowerup_Grab:
		{
			// The nearest opponent that holds a powerup, else the nearest powerup of the grid (0x10051a41).
			LTVector vUser = GetFloorPoint(hUser);
			Cyclist* pBest = NULL;
			float fBest = 0.0f;
			for (uint32 i = 0; i < m_Cyclists.size(); i++)
			{
				Cyclist* pOther = m_Cyclists[i];
				if (pOther == pUser || pOther->bCrashed || !pOther->pRider || !pOther->hObject) continue;
				if (pOther->pRider->GetHeldLightCyclePowerup() >= kLCPowerup_Count) continue;
				float fDist = vUser.DistSqr(GetFloorPoint(pOther->hObject));
				if (!pBest || fDist < fBest)
				{
					pBest = pOther;
					fBest = fDist;
				}
			}
			if (pBest)
			{
				uint8 nTaken = pBest->pRider->GetHeldLightCyclePowerup();
				pBest->pRider->TakeLightCyclePowerup(pUser->nNameId);
				if (pUser->pRider)
				{
					pUser->pRider->GiveLightCyclePowerup(nTaken);
					pUser->pRider->OnLightCycleGrab(kLCGrab_FromCycle, pBest->nNameId);
				}
				if (m_bDebug) g_pLTServer->CPrint("LTCYCLE %s grabs %s from %s", ObjName(hUser).szName, g_aszLCPowerupNames[nTaken], ObjName(pBest->hObject).szName);
			}
			else if (LightCyclePowerup::GiveNearest(hUser))
			{
				if (pUser->pRider) pUser->pRider->OnLightCycleGrab(kLCGrab_FromGrid, 0);
			}
			else
			{
				if (m_bDebug) g_pLTServer->CPrint("LTCYCLE %s finds no powerup to grab", ObjName(hUser).szName);
				if (pUser->pRider) pUser->pRider->OnLightCycleGrab(kLCGrab_None, 0);
			}
		}
		break;

		case kLCPowerup_TrailReset:
		{
			// Retail removes all the trails (0x100521b0).
			for (uint32 i = 0; i < m_Cyclists.size(); i++)
			{
				Cyclist* pCyclist = m_Cyclists[i];
				if (pCyclist->bCrashed || !pCyclist->pRider) continue;
				pCyclist->pRider->ResetLightCycleTrail();
			}
		}
		break;

		case kLCPowerup_ForceUse:
		{
			for (uint32 i = 0; i < m_Cyclists.size(); i++)
			{
				Cyclist* pOther = m_Cyclists[i];
				if (pOther == pUser || pOther->bCrashed || !pOther->pRider) continue;
				if (pOther->pRider->GetHeldLightCyclePowerup() < kLCPowerup_Count) pOther->pRider->ForceLightCyclePowerupUse();
			}
		}
		break;

		case kLCPowerup_Random:
		{
			// Only a save of an older build holds a Random powerup: retail resolves it at the pickup.
			uint8 nRandom = PickRandomPowerup();
			if (nRandom < kLCPowerup_Count && pUser->pRider) pUser->pRider->GiveLightCyclePowerup(nRandom);
		}
		break;

		default:
			g_pLTServer->CPrint("LightCycleMgr: UsePowerup does not handle the powerup %d.", (int)nType);
			break;
	}
}

void CLightCycleMgr::SetRiderDims(CPlayerObj* pPlayer, const LTVector& vDims)
{
	if (!pPlayer) return;
	LTVector vNewDims = vDims;
	if (vNewDims.x <= 0.0f || vNewDims.y <= 0.0f)
	{
		HMODELANIM hAnim = g_pLTServer->GetModelAnimation(pPlayer->m_hObject);
		if (g_pCommonLT->GetModelAnimUserDims(pPlayer->m_hObject, &vNewDims, hAnim) != LT_OK)
		{
			g_pLTServer->CPrint("LightCycleMgr: the player model has no animation dims; the player keeps the rider dims");
			return;
		}
	}
	pPlayer->SetDims(&vNewDims);
	if (m_bDebug) g_pLTServer->CPrint("LTCYCLE server rider dims (%.1f %.1f %.1f)", vNewDims.x, vNewDims.y, vNewDims.z);
}
