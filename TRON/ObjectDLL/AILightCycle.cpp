#include "StdAfx.h"
#include "AILightCycle.h"
#include "LightCycleShared.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "ServerUtilities.h"
#include "GameServerShell.h"
#include "PlayerObj.h"
#include "CharacterMgr.h"
#include "ServerSoundMgr.h"
#include "LightCyclePowerup.h"
#include "AIVolumeMgr.h"
#include "AIVolume.h"
#include <stdlib.h>
#include <float.h>
#include <algorithm>

BEGIN_CLASS(AILightCycle)
	ADD_STRINGPROP(CycleColor, "LightCycleRed")
	ADD_BOOLPROP(Scripted, LTFALSE)
	ADD_BOOLPROP(StartPaused, LTFALSE)
	ADD_STRINGPROP(Behavior, "wander")
	ADD_STRINGPROP(CrashCmd, "")
	ADD_STRINGPROP(RemoveCmd, "")
	ADD_STRINGPROP(RezInFXDoneCommand, "")
	ADD_LONGINTPROP(NameId, 0)
	ADD_BOOLPROP(GoForward, LTFALSE)
END_CLASS_DEFAULT_FLAGS(AILightCycle, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( AILightCycle )
	CMDMGR_ADD_MSG( START,	1,	NULL,	"START" )
	CMDMGR_ADD_MSG( PAUSE,	1,	NULL,	"PAUSE" )
	CMDMGR_ADD_MSG( RESUME,	1,	NULL,	"RESUME" )
CMDMGR_END_REGISTER_CLASS( AILightCycle, GameBase )

namespace
{
	const float kRemoveDelay = 3.0f;
	// If no client ends the IntroFX by then, the rider starts anyway. The longest retail IntroFX lasts about 4 s.
	const float kRezInTimeout = 10.0f;
	// Retail InitialUpdate (OBJECT.LTO 0x100025f0) starts the cycle at the first update, 0.5 s later.
	const float kStartDelay = 0.5f;
	// Retail sets the update interval of the AI to 0.01 s (OBJECT.LTO 0x10001def). The port moves the cycle each frame.
	const float kThinkInterval = 0.01f;

	// Retail constants of the AI update (OBJECT.LTO 0x10004a10).
	const float kDifficultyFactor[4] = { 1.0f, 0.75f, 0.5f, 0.25f };	// 0x1028f2c0
	const float kSensorRayStart = 1.0f;
	const float kForwardRayOffset = 10.0f;		// 0x10002980: the front ray starts 10 units to a side
	const float kFarSensorScale = 10.0f;		// far side sensors: FrontSensorDist * 10
	const float kCloseFraction = 0.2f;			// close: nearer than PlayerNoticeDist * 0.2
	const float kHomingChance = 0.05f;			// state 0: chance per update to turn to the player
	const float kWanderChance = 0.001f;
	const float kAlongsideLengths = 1.5f;		// state 3 rides 1.5 cycle lengths
	const float kShieldMinTrailGap = 228.0f;
	const float kSpikeDelay = 1.5f;
	const float kPowerupOnLine = 23.5f;			// 0x1028f3b0: a powerup this near to my line needs no corner
	const float kPowerupPlayerNear = 300.0f;	// 0x10004137: no powerup run with the player this near
	// Retail hold time of each powerup type before the AI uses it anyway (0x102d279c).
	const float kHoldTime[kLCPowerup_Count] = { 15.0f, 15.0f, FLT_MAX, FLT_MAX, 15.0f, 15.0f, 15.0f, 40.0f, 15.0f, 15.0f };

	// Retail 0x102d27c8: one side switch for all the riders. Each front ray starts on the other side from the last
	// front ray of any rider. The first ray starts on the left.
	bool s_bFrontRayLeft = true;

	float Dist2D(const LTVector& a, const LTVector& b)
	{
		return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
	}

	int HeadingOfDir(const LTVector& vDir)
	{
		if (fabsf(vDir.x) > fabsf(vDir.z)) return vDir.x > 0.0f ? 1 : 3;
		return vDir.z < 0.0f ? 2 : 0;
	}

	// Retail 0x100079f0: p is between the ends of the segment on x, or on z if the segment has no x extent.
	bool BetweenEnds(const LTVector& p, const LTVector& s0, const LTVector& s1)
	{
		if (s0.x != s1.x) return (s0.x <= p.x && p.x <= s1.x) || (s0.x >= p.x && p.x >= s1.x);
		return (s0.z <= p.z && p.z <= s1.z) || (s0.z >= p.z && p.z >= s1.z);
	}

	// Retail 0x100073f0: the crossing of the segments a0-a1 and b0-b1 in the XZ plane, both ends included. If the
	// segments are on one line, vOut is the point of their overlap that is nearest to b0.
	bool SegmentsCross(const LTVector& a0, const LTVector& a1, const LTVector& b0, const LTVector& b1, LTVector& vOut)
	{
		const LTVector vA = a1 - a0, vB = b1 - b0, vC = a0 - b0;
		float fDen = vA.x * vB.z - vA.z * vB.x;
		if (fabsf(fDen) >= 1e-8f)
		{
			float t = (vC.z * vB.x - vC.x * vB.z) / fDen;
			if (t < 0.0f || t > 1.0f) return false;
			float u = (vC.z * vA.x - vC.x * vA.z) / fDen;
			if (u < 0.0f || u > 1.0f) return false;
			vOut = a0 + vA * t;
			return true;
		}
		if (vA.x * vC.z - vA.z * vC.x != 0.0f || vC.z * vB.x - vB.z * vC.x != 0.0f) return false;
		bool bPointA = vA.MagSqr() == 0.0f, bPointB = vB.MagSqr() == 0.0f;
		if (bPointA)
		{
			if (bPointB ? !(a0 == b0) : !BetweenEnds(a0, b0, b1)) return false;
			vOut = a0;
			return true;
		}
		if (bPointB)
		{
			if (!BetweenEnds(b0, a0, a1)) return false;
			vOut = b0;
			return true;
		}
		float t0 = vB.x != 0.0f ? vC.x / vB.x : vC.z / vB.z;
		float t1 = vB.x != 0.0f ? (a1.x - b0.x) / vB.x : (a1.z - b0.z) / vB.z;
		if (t0 > t1) std::swap(t0, t1);
		if (t0 > 1.0f || t1 < 0.0f) return false;
		vOut = b0 + vB * LTMAX(t0, 0.0f);
		return true;
	}

	// Retail 0x1000a590: the AI of the cycles reads every volume of the AI volume manager.
	bool HasVolumes()
	{
		return g_pAIVolumeMgr && g_pAIVolumeMgr->IsInitialized() && g_pAIVolumeMgr->GetNumVolumes() > 0;
	}

	// Retail 0x1000a6d0: the nearest crossing of the ray with the top edges of the enabled AI volumes. In the light
	// cycle levels these boxes are the walls that the AI sees: the sensors do not test the world geometry.
	bool VolumeHit(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist)
	{
		if (!HasVolumes()) return false;
		const float fMinX = LTMIN(vFrom.x, vTo.x), fMaxX = LTMAX(vFrom.x, vTo.x);
		const float fMinZ = LTMIN(vFrom.z, vTo.z), fMaxZ = LTMAX(vFrom.z, vTo.z);
		float fBest = FLT_MAX;
		for (uint32 i = 0; i < g_pAIVolumeMgr->GetNumVolumes(); i++)
		{
			const AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
			if (!pVolume || !pVolume->IsVolumeEnabled()) continue;
			const LTVector& vFL = pVolume->GetFrontTopLeft();
			const LTVector& vFR = pVolume->GetFrontTopRight();
			const LTVector& vBR = pVolume->GetBackTopRight();
			const LTVector& vBL = pVolume->GetBackTopLeft();
			if (vFR.x < fMinX || vFL.x > fMaxX || vFL.z < fMinZ || vBL.z > fMaxZ) continue;
			const LTVector* aEdges[5] = { &vFL, &vFR, &vBR, &vBL, &vFL };
			for (int e = 0; e < 4; e++)
			{
				LTVector vCross;
				if (!SegmentsCross(vFrom, vTo, *aEdges[e], *aEdges[e + 1], vCross)) continue;
				float fDist = (vCross - vFrom).Mag();
				if (fDist < fBest)
				{
					fBest = fDist;
					if (pvHit) *pvHit = vCross;
				}
			}
		}
		if (pfDist) *pfDist = fBest;
		return fBest < FLT_MAX;
	}

	// Retail 0x1000a660: the point is in the XZ box of an enabled AI volume.
	bool InsideVolume(const LTVector& vPoint)
	{
		if (!HasVolumes()) return false;
		for (uint32 i = 0; i < g_pAIVolumeMgr->GetNumVolumes(); i++)
		{
			const AIVolume* pVolume = g_pAIVolumeMgr->GetVolume(i);
			if (!pVolume || !pVolume->IsVolumeEnabled()) continue;
			const LTVector& vFL = pVolume->GetFrontTopLeft();
			if (vFL.x <= vPoint.x && vPoint.x <= pVolume->GetFrontTopRight().x
				&& pVolume->GetBackTopLeft().z <= vPoint.z && vPoint.z <= vFL.z) return true;
		}
		return false;
	}

	bool s_bDebug = false;
}

AILightCycle::AILightCycle() : GameBase(OT_MODEL)
{
	m_nColorId = 0;
	m_bColorValid = false;
	memset(&m_Speeds, 0, sizeof(m_Speeds));
	m_pType = NULL;
	m_nLevelBehavior = 0;
	m_bGoForward = false;
	m_nNameId = 0;
	m_bStartPaused = false;
	m_bRunning = false;
	m_bPaused = false;
	m_bCrashed = false;
	m_vAnimDims.Init();
	m_eZone = kLightCycleZone_None;
	m_nZoneMarks = 0;
	m_nHeading = 0;
	m_fRemoveTime = -1.0f;
	m_bRezIn = false;
	m_fRezInTimeout = 0.0f;
	m_fStartTime = -1.0f;
	m_vLastUpdatePos.Init(FLT_MAX, FLT_MAX, FLT_MAX);
	m_bShield = false;
	m_eState = kState_Ride;
	m_ePrevState = kState_Ride;
	m_bPrevInSight = false;
	m_nSide = -1;
	m_vSavedPos.Init();
	m_vLastSeen.Init();
	m_bSeenOnce = false;
	m_fHalfLength = 1.0f;
	m_fHalfWidth = 1.0f;
	// Retail 0x10001e03: no turn yet.
	memset(m_aHistory, 0xff, sizeof(m_aHistory));
	m_fDelayStart = 0.0f;
	m_fDelay = 0.0f;
	m_nHeldPowerup = kLCPowerup_None;
	m_fHeldTime = 0.0f;
	m_fCurSpeed = 0.0f;
	m_fNextThink = 0.0f;
	m_fLastThink = -1.0f;
	m_fThinkStep = 0.0f;
	m_fFrontDist = -1.0f;
	m_szSense[0] = 0;
	m_fRateStart = -1.0f;
	memset(m_aRateCounts, 0, sizeof(m_aRateCounts));
}

AILightCycle::~AILightCycle()
{
	if (g_pLightCycleMgr && m_hObject)
	{
		g_pLightCycleMgr->RemoveCyclist(m_hObject);
	}
}

uint32 AILightCycle::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
			{
				ReadProp((ObjectCreateStruct*)pData);
			}
			break;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			if (fData != INITIALUPDATE_SAVEGAME)
			{
				InitialUpdate();
			}
			return dwRet;
		}

		case MID_UPDATE:
		{
			Update();
			break;
		}

		case MID_SAVEOBJECT:
		{
			Save((ILTMessage_Write*)pData);
			break;
		}

		case MID_LOADOBJECT:
		{
			Load((ILTMessage_Read*)pData);
			break;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void AILightCycle::ReadProp(ObjectCreateStruct *pStruct)
{
	s_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;

	GenericProp genProp;
	std::string sColor = "LightCycleRed";
	if (g_pLTServer->GetPropGeneric("CycleColor", &genProp) == LT_OK && genProp.m_String[0]) sColor = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("CrashCmd", &genProp) == LT_OK) m_sCrashCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("RemoveCmd", &genProp) == LT_OK) m_sRemoveCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("RezInFXDoneCommand", &genProp) == LT_OK) m_sRezInFXDoneCmd = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("StartPaused", &genProp) == LT_OK) m_bStartPaused = genProp.m_Bool != LTFALSE;
	if (g_pLTServer->GetPropGeneric("GoForward", &genProp) == LT_OK) m_bGoForward = genProp.m_Bool != LTFALSE;
	if (g_pLTServer->GetPropGeneric("NameId", &genProp) == LT_OK) m_nNameId = (uint32)genProp.m_Long;
	// Retail ReadProp (0x10002551) reads Behavior but always starts the cycle in state 0. The value is kept for the save only.
	if (g_pLTServer->GetPropGeneric("Behavior", &genProp) == LT_OK)
	{
		if (stricmp(genProp.m_String, "aggressive") == 0) m_nLevelBehavior = 1;
		else if (stricmp(genProp.m_String, "avoid") == 0) m_nLevelBehavior = 2;
	}

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_COLOR* pColor = pButes->GetColor(sColor.c_str());
	if (!pColor)
	{
		g_pLTServer->CPrint("AILightCycle: Attributes\\LightCycles.txt has no color %s. The cycle uses LightCycleRed.", sColor.c_str());
		pColor = pButes->GetColor("LightCycleRed");
	}
	if (!pColor || !pButes->GetSpeeds(pColor, m_Speeds))
	{
		g_pLTServer->CPrint("AILightCycle: no usable cycle color. The cycle does not ride.");
		return;
	}

	m_bColorValid = true;
	m_nColorId = pColor->nId;
	m_pType = pButes->GetType(pColor->nCycleType);

	SAFE_STRCPY(pStruct->m_Filename, pColor->szModelFile);
	for (uint8 i = 0; i < pColor->nNumSkins && i < MAX_MODEL_TEXTURES; i++)
	{
		SAFE_STRCPY(pStruct->m_SkinNames[i], pColor->szSkins[i]);
	}
	for (uint8 i = 0; i < pColor->nNumRenderStyles && i < MAX_MODEL_RENDERSTYLES; i++)
	{
		SAFE_STRCPY(pStruct->m_RenderStyleNames[i], pColor->szRenderStyles[i]);
	}
	pStruct->m_Flags |= FLAG_VISIBLE;
	pStruct->m_Flags2 |= FLAG2_DYNAMICDIRLIGHT;
}

float AILightCycle::GetBaseSpeed() const
{
	// Retail AddCyclist (OBJECT.LTO 0x100bb0fa..0x100bb1e3): the base speed of the color mod, plus
	// LCDifficultyModifier x MaxManualSpeedAdd. The mods of LightCycles.txt have no MaxManualSpeedAdd key: its factor is 1.
	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	nDifficulty = LTCLAMP(nDifficulty, 0, 3);
	float fModifier = CLightCycleButeMgr::Instance()->GetGlobals().fDifficultyModifier[nDifficulty];

	float fSpeed = m_Speeds.fBaseSpeed + fModifier * m_Speeds.fMaxManualSpeedAdd;
	return LTCLAMP(fSpeed, m_Speeds.fMinSpeed, LTMAX(m_Speeds.fMinSpeed, m_Speeds.fMaxTurboSpeed));
}

LTVector AILightCycle::GetDir(int nHeading) const
{
	static const LTVector aDirs[4] = { LTVector(0, 0, 1), LTVector(1, 0, 0), LTVector(0, 0, -1), LTVector(-1, 0, 0) };
	return aDirs[nHeading & 3];
}

void AILightCycle::SetHeading(int nHeading)
{
	m_nHeading = nHeading & 3;
	LTRotation rRot(0.0f, m_nHeading * MATH_HALFPI, 0.0f);
	g_pLTServer->SetObjectRotation(m_hObject, &rRot);
	SetBoxDims();
}

// Retail 0x100bcd60: the object box is the animation box of the model, with its length along the heading. Retail
// sets it again in each update of the cyclist (0x100bb640). The model origin is the center of this box.
void AILightCycle::SetBoxDims()
{
	if (m_vAnimDims.x <= 0.0f || m_vAnimDims.z <= 0.0f) return;
	LTVector vDims = (m_nHeading & 1) ? LTVector(m_vAnimDims.z, m_vAnimDims.y, m_vAnimDims.x) : LTVector(m_vAnimDims.x, m_vAnimDims.y, m_vAnimDims.z);
	if (g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0) != LT_OK)
	{
		g_pLTServer->CPrint("AILightCycle %s: the engine refuses the box (%.1f %.1f %.1f).", GetObjectName(m_hObject), vDims.x, vDims.y, vDims.z);
	}
}

// Retail 0x100bc810: the manager sets the velocity of the cycle, and the engine moves its box against the world.
void AILightCycle::SetVelocity(const LTVector& vVelocity)
{
	LTVector vZero(0.0f, 0.0f, 0.0f), vVel = vVelocity;
	g_pPhysicsLT->SetAcceleration(m_hObject, &vZero);
	g_pPhysicsLT->SetVelocity(m_hObject, &vVel);
}

// Retail (OBJECT.LTO 0x100026e7 -> LightCycle 0x10025240) sets the object dims to the animation dims of the
// model before AddCyclist, which reads them as the size. The decisions use this half length (turn gate, lead,
// ride alongside). The size is not saved: a load reads it again from the model.
void AILightCycle::ReadAnimSize()
{
	LTVector vAnimDims(0.0f, 0.0f, 0.0f);
	if (g_pCommonLT->GetModelAnimUserDims(m_hObject, &vAnimDims, g_pLTServer->GetModelAnimation(m_hObject)) != LT_OK || vAnimDims.z <= 0.0f)
	{
		g_pPhysicsLT->GetObjectDims(m_hObject, &vAnimDims);
		g_pLTServer->CPrint("AILightCycle %s: no animation dims. The size comes from the object dims (%.1f %.1f).", GetObjectName(m_hObject), vAnimDims.x, vAnimDims.z);
	}
	m_vAnimDims = vAnimDims;
	m_fHalfLength = vAnimDims.z;
	m_fHalfWidth = vAnimDims.x;

	// Test hook: LT_DEBUG_LC_HALFLENGTH=<units> replaces the half length, to measure its effect on the races.
	const char* szHalfLength = getenv("LT_DEBUG_LC_HALFLENGTH");
	if (szHalfLength && atof(szHalfLength) > 0.0)
	{
		m_fHalfLength = (float)atof(szHalfLength);
		g_pLTServer->CPrint("LTCYCLE ai %s: test half length %.1f", GetObjectName(m_hObject), m_fHalfLength);
	}
}

void AILightCycle::InitialUpdate()
{
	// Retail 0x10025520. FLAG_TOUCH_NOTIFY makes the engine collide the box with the world and link it to its containers.
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_VISIBLE | FLAG_FULLPOSITIONRES | FLAG_TOUCH_NOTIFY | FLAG_FORCECLIENTUPDATE, FLAGMASK_ALL);
	ReadAnimSize();

	if (!m_bColorValid)
	{
		SetNextUpdate(UPDATE_NEVER);
		return;
	}

	LTRotation rRot;
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	LTVector vF = rRot.Forward();
	if (fabsf(vF.x) > fabsf(vF.z)) SetHeading(vF.x > 0.0f ? 1 : 3);
	else SetHeading(vF.z >= 0.0f ? 0 : 2);

	// Retail 0x10025240 -> 0x100ccd20: the box goes down onto the floor or the object under the spawn point. It does not
	// go up, and it stays where it is if it finds nothing.
	if (!MoveObjectToFloor(m_hObject, NULL, NULL) && s_bDebug)
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos(m_hObject, &vPos);
		g_pLTServer->CPrint("LTCYCLE ai %s stays at its spawn point (%.0f %.0f %.0f): no floor more than its half height below",
			GetObjectName(m_hObject), vPos.x, vPos.y, vPos.z);
	}

	m_Speed.Init(m_Speeds);
	m_Speed.SetBaseSpeed(GetBaseSpeed());
	SetNextUpdate(UPDATE_NEXT_FRAME);

	if (!m_bStartPaused)
	{
		m_fStartTime = g_pLTServer->GetTime() + kStartDelay;
	}
}

void AILightCycle::Start(bool bRezIn)
{
	if (m_bRunning || m_bCrashed || !g_pLightCycleMgr) return;
	m_bRunning = true;

	float fNow = g_pLTServer->GetTime();
	SetState(kState_Ride);

	g_pLightCycleMgr->AddCyclist(m_hObject, this, m_nColorId, CLightCycleMgr::GetFloorPoint(m_hObject), true, m_nNameId,
		m_fHalfLength, m_fHalfWidth);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nColorId);
	// Retail (OBJECT.LTO 0x10006ef3, 0x10002086): after the start the rider waits, without updates, for object message
	// 1000 sub id 15. The sender is not decoded; the port takes it as the end of the IntroFX on a client.
	if (bRezIn && pColor && pColor->szIntroFX[0])
	{
		m_bRezIn = true;
		m_fRezInTimeout = fNow + kRezInTimeout;
		g_pLightCycleMgr->RequestRezIn(m_hObject);
	}
	if (pColor && pColor->szRiderFX[0])
	{
		PlayClientFX(const_cast<char*>(pColor->szRiderFX), m_hObject, LTNULL, LTNULL, FXFLAG_LOOP);
	}
	if (bRezIn && !m_bRezIn && !m_sRezInFXDoneCmd.empty())
	{
		g_pCmdMgr->Process(m_sRezInFXDoneCmd.c_str(), m_hObject, m_hObject);
	}
	if (m_pType && m_pType->szIntroSound[0])
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_pType->szIntroSound);
	}

	if (!HasVolumes())
	{
		g_pLTServer->CPrint("AILightCycle %s: the level has no AI volume. The rider sees no wall, as in retail.", GetObjectName(m_hObject));
	}
	if (s_bDebug)
	{
		int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : -1;
		g_pLTServer->CPrint("LTCYCLE ai %s start color=%s level behavior=%d goforward=%d speed=%.0f min=%.0f turn loss=%.2f heading=%d half length=%.1f"
			" difficulty=%d factor=%.2f gate=%.1f box=(%.1f %.1f %.1f)", GetObjectName(m_hObject),
			pColor ? pColor->szName : "?", (int)m_nLevelBehavior, (int)m_bGoForward, m_Speed.GetValues().fBaseSpeed, m_Speed.GetValues().fMinSpeed,
			m_Speed.GetValues().fTurnSpeedLossPercent, m_nHeading, m_fHalfLength, nDifficulty, GetDifficultyFactor(),
			GetDifficultyFactor() * m_fHalfLength, m_vAnimDims.x, m_vAnimDims.y, m_vAnimDims.z);
	}
}

bool AILightCycle::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Start("START");
	static CParsedMsg::CToken s_cTok_Pause("PAUSE");
	static CParsedMsg::CToken s_cTok_Resume("RESUME");
	static CParsedMsg::CToken s_cTok_Remove("REMOVE");

	if (cMsg.GetArg(0) == s_cTok_Start)
	{
		Start(true);
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Pause)
	{
		m_bPaused = true;
		SetVelocity(LTVector(0.0f, 0.0f, 0.0f));
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Resume)
	{
		m_bPaused = false;
		m_vLastUpdatePos.Init(FLT_MAX, FLT_MAX, FLT_MAX);
		return true;
	}
	// Test hook: "LCCRASH" crashes the cycle as a wall would, with LT_DEBUG_LIGHTCYCLE only.
	static CParsedMsg::CToken s_cTok_Crash("LCCRASH");
	if (cMsg.GetArg(0) == s_cTok_Crash && s_bDebug && m_bRunning && !m_bCrashed)
	{
		g_pLightCycleMgr->Crash(m_hObject, CLightCycleMgr::GetFloorPoint(m_hObject));
		return true;
	}
	// Test hook: "LCGIVEPOWERUP <type>" gives a powerup to the cycle, with LT_DEBUG_LIGHTCYCLE only.
	static CParsedMsg::CToken s_cTok_Give("LCGIVEPOWERUP");
	if (cMsg.GetArg(0) == s_cTok_Give && s_bDebug && cMsg.GetArgCount() > 1)
	{
		for (uint8 nType = 0; nType < kLCPowerup_Count; nType++)
		{
			if (stricmp(cMsg.GetArg(1).c_str(), g_aszLCPowerupNames[nType]) == 0) GiveLightCyclePowerup(nType);
		}
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Remove && !m_sRemoveCmd.empty())
	{
		g_pCmdMgr->Process(m_sRemoveCmd.c_str(), m_hObject, m_hObject);
	}

	return GameBase::OnTrigger(hSender, cMsg);
}

LTVector AILightCycle::GetPos() const
{
	return CLightCycleMgr::GetFloorPoint(m_hObject);
}

float AILightCycle::GetDifficultyFactor() const
{
	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	return kDifficultyFactor[LTCLAMP(nDifficulty, 0, 3)];
}

uint8 AILightCycle::ClassifyTrail(HOBJECT hOwner) const
{
	if (hOwner == m_hObject) return kHit_Own;
	CPlayerObj* pPlayer = g_pCharacterMgr ? g_pCharacterMgr->FindPlayer() : NULL;
	if (hOwner && pPlayer && hOwner == pPlayer->m_hObject) return kHit_Player;
	return kHit_Other;
}

AILightCycle::SensorHit AILightCycle::Sense(int nHeading, float fDist)
{
	nHeading &= 3;
	LTVector vPos = GetPos();
	LTVector vFrom = vPos;
	if (nHeading == m_nHeading)
	{
		vFrom += GetDir(m_nHeading + (s_bFrontRayLeft ? 3 : 1)) * kForwardRayOffset;
		s_bFrontRayLeft = !s_bFrontRayLeft;
	}
	LTVector vTo = vFrom + GetDir(nHeading) * fDist;
	// Retail 0x10002c80: the ray starts 1 unit ahead, so a trail that touches the rider is not seen.
	vFrom += GetDir(nHeading) * kSensorRayStart;

	SensorHit hit;
	hit.nKind = kHit_None;
	hit.fDist = fDist;
	hit.vPoint = vTo;

	// Retail tests the trails first: a trail hit wins over a nearer world hit. The distance of a trail hit is the one
	// of the last crossing of the piece, from the start of the ray (0x10001740); the point is the nearest crossing.
	LTVector vHit;
	float fTrailDist;
	if (g_pLightCycleMgr->TestSensorRay(m_hObject, vFrom, vTo, &vHit, &fTrailDist))
	{
		hit.nKind = ClassifyTrail(g_pLightCycleMgr->GetLastHitOwner());
		hit.vPoint = vHit;
		hit.fDist = fTrailDist;
		return hit;
	}

	// Retail measures the distance of a wall hit from the start of the ray.
	LTVector vWall;
	float fWallDist;
	if (VolumeHit(vFrom, vTo, &vWall, &fWallDist))
	{
		hit.nKind = kHit_World;
		hit.vPoint = vWall;
		hit.fDist = fWallDist;
	}
	else if (InsideVolume(vFrom))
	{
		// Retail 0x10002fb7: a ray that starts in a box and crosses no edge crashes the rider with the call of the stuck test.
		if (s_bDebug) g_pLTServer->CPrint("LTCYCLE ai %s starts a sensor ray in an AI volume and crashes", GetObjectName(m_hObject));
		hit.nKind = kHit_InVolume;
		g_pLightCycleMgr->Crash(m_hObject, vPos);
	}
	return hit;
}

bool AILightCycle::IsSegmentBlocked(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const
{
	float fBest = FLT_MAX;
	LTVector vHit;
	bool bHit = g_pLightCycleMgr->TestClearLine(m_hObject, vFrom, vTo, &vHit, &fBest);
	if (bHit && pvHit) *pvHit = vHit;
	LTVector vWorld;
	float fDist;
	if (VolumeHit(vFrom, vTo, &vWorld, &fDist))
	{
		if (fDist < fBest)
		{
			bHit = true;
			fBest = fDist;
			if (pvHit) *pvHit = vWorld;
		}
	}
	if (pfDist) *pfDist = fBest;
	return bHit;
}

// Retail 0x100034c0 and 0x10003640: the player is in sight if nothing blocks the segment between the two
// cycles.
void AILightCycle::LookAtPlayer(PlayerView& view)
{
	view.bOnCycle = view.bInSight = view.bLastSeenVisible = view.bClose = false;
	view.vPoint.Init();
	view.vPos.Init();
	view.vDir.Init();
	view.fSpeed = 0.0f;
	view.fDist = FLT_MAX;
	view.nHeading = -1;

	CPlayerObj* pPlayer = g_pCharacterMgr ? g_pCharacterMgr->FindPlayer() : NULL;
	if (!pPlayer || !g_pLightCycleMgr->IsCyclist(pPlayer->m_hObject)) return;

	view.bOnCycle = true;
	view.vPos = CLightCycleMgr::GetFloorPoint(pPlayer->m_hObject);
	LTVector vVel;
	g_pPhysicsLT->GetVelocity(pPlayer->m_hObject, &vVel);
	vVel.y = 0.0f;
	view.fSpeed = vVel.Mag();
	if (view.fSpeed > 1.0f)
	{
		view.vDir = vVel / view.fSpeed;
	}
	else
	{
		LTRotation rRot;
		g_pLTServer->GetObjectRotation(pPlayer->m_hObject, &rRot);
		view.vDir = rRot.Forward();
		view.vDir.y = 0.0f;
		view.vDir.Normalize();
	}
	view.nHeading = HeadingOfDir(view.vDir);

	LTVector vPos = GetPos();
	LTVector vFrom = vPos + GetDir(m_nHeading) * 10.0f;
	LTVector vTo = view.vPos + view.vDir * 10.0f;
	LTVector vHit;
	float fDist;
	if (!m_bSeenOnce)
	{
		// Retail sets the point of the last sighting only at a sighting: before the first one it reads a member that
		// it never set. Use the true player point.
		m_bSeenOnce = true;
		m_vLastSeen = vTo;
		if (s_bDebug)
		{
			g_pLTServer->CPrint("LTCYCLE ai %s: no sighting yet, the player point is the true position", GetObjectName(m_hObject));
		}
	}
	if (IsSegmentBlocked(vFrom, vTo, &vHit, &fDist))
	{
		// Retail 0x10003640 gives the nearest point that blocks the line and its distance; the rules then read them as
		// the player point and distance.
		view.vPoint = vHit;
		view.fDist = fDist;
	}
	else
	{
		view.bInSight = true;
		view.vPoint = vTo;
		view.fDist = Dist2D(vFrom, vTo);
		m_vLastSeen = vTo;
	}

	if (!view.bInSight && m_pType && Dist2D(m_vLastSeen, vPos) < m_pType->fPlayerNoticeDist)
	{
		view.bLastSeenVisible = !IsSegmentBlocked(vPos + GetDir(m_nHeading), m_vLastSeen, NULL, NULL);
	}
	view.bClose = m_pType && view.fDist < m_pType->fPlayerNoticeDist * kCloseFraction;
}

// Retail 0x10003080: the nearest crossing of the ray ahead with the trail of each cyclist, and the world hit. Retail
// sorts them by the distance that 0x10001740 gives: the one of the last crossing of the piece. A trail behind the
// world hit stays in the list.
uint32 AILightCycle::TrailHitsAhead(float fRange, LTVector* aHits, uint8* aKinds, uint32 nMax)
{
	const uint32 kMaxHits = 32;
	LTVector vPos = GetPos();
	LTVector vEnd = vPos + GetDir(m_nHeading) * fRange;
	LTVector vFrom = vPos + GetDir(m_nHeading) * kSensorRayStart;
	LTVector aAll[kMaxHits + 1];
	float aDists[kMaxHits + 1];
	HOBJECT aOwners[kMaxHits];
	uint8 aAllKinds[kMaxHits + 1];
	uint32 n = g_pLightCycleMgr->CollectTrailHits(m_hObject, vFrom, vEnd, aAll, aDists, aOwners, kMaxHits);
	for (uint32 i = 0; i < n; i++) aAllKinds[i] = ClassifyTrail(aOwners[i]);

	if (VolumeHit(vFrom, vEnd, &aAll[n], &aDists[n]))
	{
		aAllKinds[n] = kHit_World;
		n++;
	}

	uint32 nOut = 0;
	bool aUsed[kMaxHits + 1] = { false };
	while (nOut < nMax && nOut < n)
	{
		uint32 nBest = n;
		for (uint32 i = 0; i < n; i++)
		{
			if (!aUsed[i] && (nBest == n || aDists[i] < aDists[nBest])) nBest = i;
		}
		aUsed[nBest] = true;
		aHits[nOut] = aAll[nBest];
		aKinds[nOut] = aAllKinds[nBest];
		nOut++;
	}
	return nOut;
}

bool AILightCycle::IsLeft(const LTVector& vPoint) const
{
	LTVector vTo = vPoint - GetPos();
	return vTo.Dot(GetDir(m_nHeading + 3)) > 0.0f;
}

bool AILightCycle::IsAhead(const LTVector& vPoint) const
{
	LTVector vTo = vPoint - GetPos();
	return vTo.Dot(GetDir(m_nHeading)) > 0.0f;
}

// Retail 0x10002870: the heading of the main axis toward a point.
int AILightCycle::HeadingTo(const LTVector& vPoint) const
{
	LTVector vPos = GetPos();
	float dx = vPoint.x - vPos.x, dz = vPoint.z - vPos.z;
	if (fabsf(dx) < fabsf(dz)) return dz < 0.0f ? 2 : 0;
	return dx > 0.0f ? 1 : 3;
}

// Retail 0x100071e0: the last trail part is shorter than the part two corners before it. Retail reads the points of
// the growing wall, the head included.
bool AILightCycle::IsTrailLoop() const
{
	LTVector aPts[5];
	if (g_pLightCycleMgr->GetTrailCorners(m_hObject, aPts, 4) < 4) return false;
	aPts[4] = GetPos();
	float fLen1 = Dist2D(aPts[1], aPts[2]);
	float fLen2 = Dist2D(aPts[3], aPts[4]);
	return fLen1 <= 15000.0f && fLen2 < fLen1;
}

void AILightCycle::PushHistory(uint8 nValue)
{
	m_aHistory[3] = m_aHistory[2];
	m_aHistory[2] = m_aHistory[1];
	m_aHistory[1] = m_aHistory[0];
	m_aHistory[0] = nValue;
}

void AILightCycle::SetState(State eState)
{
	if (eState != m_eState && s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s state %d -> %d", GetObjectName(m_hObject), (int)m_eState, (int)eState);
	}
	// Retail 0x100072b0: a new state ends a powerup ride.
	if (m_eState == kState_Powerup && eState != kState_Powerup && m_hPowerupTarget)
	{
		LightCyclePowerup* pPowerup = dynamic_cast<LightCyclePowerup*>(g_pLTServer->HandleToObject(m_hPowerupTarget));
		if (pPowerup && pPowerup->GetClaimer() == m_hObject) pPowerup->SetClaimer(LTNULL);
		m_hPowerupTarget = LTNULL;
		m_PowerupPath.clear();
	}
	m_eState = eState;
}

// Retail 0x10004040: start a ride to the nearest shown powerup when the cycle holds none.
void AILightCycle::SeekPowerup(const PlayerView& view)
{
	if (m_nHeldPowerup != kLCPowerup_None || m_hPowerupTarget) return;
	LTVector vPos = GetPos();
	LightCyclePowerup* pPowerup = LightCyclePowerup::FindNearestShown(vPos);
	if (!pPowerup || (pPowerup->GetClaimer() && pPowerup->GetClaimer() != m_hObject)) return;

	LTVector vTarget;
	g_pLTServer->GetObjectPos(pPowerup->m_hObject, &vTarget);
	vTarget.y = vPos.y;
	if (!IsAhead(vTarget)) return;
	if (IsSegmentBlocked(vPos + GetDir(m_nHeading), vTarget, NULL, NULL)) return;
	if (view.bInSight)
	{
		if (view.fDist < kPowerupPlayerNear) return;
		// The player rides across my path toward the side of the turn: leave the powerup.
		bool bLeft = IsLeft(view.vPoint);
		int nRight = (m_nHeading + 1) & 3, nLeft = (m_nHeading + 3) & 3;
		if (IsAhead(view.vPoint) && ((bLeft && view.nHeading == nRight) || (!bLeft && view.nHeading == nLeft))) return;
	}

	m_hPowerupTarget = pPowerup->m_hObject;
	pPowerup->SetClaimer(m_hObject);
	if (BuildPowerupPath(vTarget) && s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s rides to a powerup at (%.0f %.0f), %d points", GetObjectName(m_hObject),
			vTarget.x, vTarget.z, (int)m_PowerupPath.size());
	}
}

// Retail 0x10004240: the path is the powerup, or the point of my line level with it and then the powerup.
bool AILightCycle::BuildPowerupPath(const LTVector& vTarget)
{
	m_PowerupPath.clear();
	LTVector vStart = GetPos() + GetDir(m_nHeading);
	LTVector vLevel = GetPos();
	if (GetDir(m_nHeading).x != 0.0f) vLevel.x = vTarget.x;
	else vLevel.z = vTarget.z;

	if (Dist2D(vTarget, vLevel) < kPowerupOnLine)
	{
		m_PowerupPath.push_back(vTarget);
	}
	else if (!IsSegmentBlocked(vStart, vLevel, NULL, NULL) && !IsSegmentBlocked(vLevel, vTarget, NULL, NULL))
	{
		m_PowerupPath.push_back(vLevel);
		m_PowerupPath.push_back(vTarget);
	}
	else
	{
		LightCyclePowerup* pPowerup = dynamic_cast<LightCyclePowerup*>(g_pLTServer->HandleToObject(m_hPowerupTarget));
		if (pPowerup) pPowerup->SetClaimer(LTNULL);
		m_hPowerupTarget = LTNULL;
		return false;
	}
	SetState(kState_Powerup);
	return true;
}

// Retail 0x10004570
bool AILightCycle::IsPowerupPathClear() const
{
	if (m_PowerupPath.empty()) return false;
	LTVector vFrom = GetPos() + GetDir(m_nHeading);
	for (uint32 i = 0; i < m_PowerupPath.size(); i++)
	{
		if (IsSegmentBlocked(vFrom, m_PowerupPath[i], NULL, NULL)) return false;
		vFrom = m_PowerupPath[i];
	}
	return true;
}

// Retail 0x10004500
void AILightCycle::AbandonPowerup()
{
	if (!m_hPowerupTarget) return;
	LightCyclePowerup* pPowerup = dynamic_cast<LightCyclePowerup*>(g_pLTServer->HandleToObject(m_hPowerupTarget));
	if (pPowerup && pPowerup->GetClaimer() == m_hObject) pPowerup->SetClaimer(LTNULL);
	m_hPowerupTarget = LTNULL;
	m_PowerupPath.clear();
	SetState(kState_Ride);
}

// Retail state 4 (0x10006b5a): ride to each point, and turn toward the next one there.
void AILightCycle::FollowPowerupPath(float fMove)
{
	if (!IsPowerupPathClear())
	{
		if (s_bDebug)
		{
			LTVector vHit;
			bool bBlocked = !m_PowerupPath.empty() && IsSegmentBlocked(GetPos() + GetDir(m_nHeading), m_PowerupPath.front(), &vHit, NULL);
			g_pLTServer->CPrint("LTCYCLE ai %s leaves the powerup ride: %s at (%.0f %.0f)", GetObjectName(m_hObject),
				m_PowerupPath.empty() ? "path done" : (bBlocked ? "blocked" : "later leg blocked"), vHit.x, vHit.z);
		}
		AbandonPowerup();
		return;
	}
	if (Dist2D(m_PowerupPath.front(), GetPos()) > fMove) return;
	m_PowerupPath.erase(m_PowerupPath.begin());
	if (!m_PowerupPath.empty()) Turn(!IsLeft(m_PowerupPath.front()), "powerup path");
}

// The retail ids of the AI update (OBJECT.LTO 0x10004a10) are the ELightCycleDialog kinds.
void AILightCycle::Say(int nKind)
{
	g_pLightCycleMgr->RequestDialog(m_hObject, nKind);
}

void AILightCycle::Turn(bool bRight, const char* szWhy)
{
	LTVector vCorner = GetPos();
	// Retail 0x10005b68: a crashed rider turns too (rotation and velocity). Its trail gets no corner.
	g_pLightCycleMgr->AddCorner(m_hObject, vCorner);

	int nNewHeading = (m_nHeading + (bRight ? 1 : 3)) & 3;
	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s turn %s %d -> %d at (%.0f %.0f) state %d (%s) speed %.0f front %.0f step %.4f t=%.3f hist %d%d%d%d %s", GetObjectName(m_hObject),
			bRight ? "right" : "left", m_nHeading, nNewHeading, vCorner.x, vCorner.z, (int)m_eState, szWhy, m_fCurSpeed, m_fFrontDist, m_fThinkStep,
			g_pLTServer->GetTime(), (int)(int8)m_aHistory[0], (int)(int8)m_aHistory[1], (int)(int8)m_aHistory[2], (int)(int8)m_aHistory[3], m_szSense);
	}
	m_aRateCounts[3]++;
	SetHeading(nNewHeading);
	m_Speed.OnTurn();
	if (m_pType && m_pType->szTurnSound[0] && !m_bCrashed)
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_pType->szTurnSound);
	}

	m_nSide = -1;
	PushHistory(bRight ? 1 : 0);
}

// Retail powerup use of the AI (0x10004f2f..0x100055e7). Returns true if a powerup use blocks the turn.
bool AILightCycle::UsePowerupRules(float fNow, float fMove, const SensorHit& R, const SensorHit& L, const SensorHit& F,
	const PlayerView& view, bool bLoop)
{
	bool bBlockTurn = false;
	float fMySpeed = LTMAX(m_fCurSpeed, 1.0f);
	LTVector vPos = GetPos();
	float fPlayerTime = (view.bOnCycle && view.fSpeed > 0.0f) ? Dist2D(vPos, view.vPos) / view.fSpeed : FLT_MAX;
	int nBack = (m_nHeading + 2) & 3, nRight = (m_nHeading + 1) & 3, nLeft = (m_nHeading + 3) & 3;

	if (m_nHeldPowerup == kLCPowerup_Shield || m_bShield)
	{
		if (!m_bShield) UsePowerup();
		// A shielded cycle rides through one trail ahead: it waits until it is past it to turn.
		if (F.nKind != kHit_None && F.nKind != kHit_World)
		{
			LTVector aHits[2];
			uint8 aKinds[2];
			uint32 n = TrailHitsAhead(1000.0f, aHits, aKinds, 2);
			// Retail 0x1000541c: the time to the point of the front hit (0x100016c0), not the distance of the sensor.
			float fDelay = (F.vPoint - vPos).Mag() / fMySpeed;
			bBlockTurn = n > 0;
			if (n >= 2)
			{
				if (Dist2D(aHits[0], aHits[1]) < kShieldMinTrailGap || aKinds[1] == kHit_World) bBlockTurn = false;
				fDelay = Dist2D(vPos, aHits[0]) / fMySpeed;
			}
			if (bBlockTurn)
			{
				PushHistory(0xff);
				m_fDelay = fDelay;
				m_fDelayStart = fNow;
			}
		}
	}
	else if (m_nHeldPowerup != kLCPowerup_None)
	{
		switch (m_nHeldPowerup)
		{
			case kLCPowerup_Missile:
			{
				LTVector aHits[16];
				uint8 aKinds[16];
				uint32 n = TrailHitsAhead(10000.0f, aHits, aKinds, 16);
				if (n > 0 && aKinds[0] != kHit_World)
				{
					bool bLeft = IsLeft(view.vPoint);
					bool bUse = bLoop || (view.bOnCycle && !view.bInSight && view.bClose && IsAhead(view.vPoint) &&
						(view.nHeading == nBack || (view.nHeading == nRight && bLeft) || (view.nHeading == nLeft && !bLeft)));
					if (bUse)
					{
						UsePowerup();
						PushHistory(0xff);
						m_fDelay = Dist2D(vPos, aHits[n - 1]) / fMySpeed;
						m_fDelayStart = fNow;
					}
				}
				break;
			}
			case kLCPowerup_Turbo:
			case kLCPowerup_TurboCurse:
			{
				if ((m_eState == kState_TurnToSide || m_eState == kState_Alongside) && fPlayerTime < 5.0f && view.bClose) UsePowerup();
				else if (m_eState == kState_Chase && view.bInSight && view.bClose) UsePowerup();
				break;
			}
			case kLCPowerup_TrailSpike:
			{
				bool bBehind = view.bOnCycle && !IsAhead(view.vPoint) && view.nHeading == m_nHeading;
				// Retail drops the chase while it holds a spike (direct write of state 0 at 0x10005206).
				if (m_eState == kState_Chase) m_eState = kState_Ride;
				if ((!(fPlayerTime < 0.3f) && view.bClose && bBehind) || (L.nKind != kHit_None && R.nKind != kHit_None))
				{
					bBlockTurn = true;
					UsePowerup();
					m_fDelay = kSpikeDelay;
					m_fDelayStart = fNow;
				}
				break;
			}
			case kLCPowerup_WallExtender:
				UsePowerup();
				break;
			case kLCPowerup_Grab:
			case kLCPowerup_ForceUse:
			{
				CPlayerObj* pPlayer = g_pCharacterMgr ? g_pCharacterMgr->FindPlayer() : NULL;
				bool bPlayerHolds = pPlayer && g_pLightCycleMgr->GetHeldPowerup(pPlayer->m_hObject) < kLCPowerup_Count;
				if (view.bClose && view.bInSight && bPlayerHolds) UsePowerup();
				break;
			}
			case kLCPowerup_TrailReset:
				if (bLoop && view.bClose) UsePowerup();
				break;
			default:
				break;
		}
	}

	// Retail 0x10005270: the hold time runs out in each branch, also while a shield is on.
	if (m_nHeldPowerup != kLCPowerup_None && m_nHeldPowerup < kLCPowerup_Count && fNow - m_fHeldTime >= kHoldTime[m_nHeldPowerup])
	{
		UsePowerup();
	}
	return bBlockTurn;
}

void AILightCycle::Decide(float fNow, float fMove, const SensorHit& R, const SensorHit& L, const SensorHit& F,
	const SensorHit& LFar, const SensorHit& RFar, const PlayerView& view, bool bUsedPowerup)
{
	float fHalfLength = m_fHalfLength;
	int nRight = (m_nHeading + 1) & 3, nLeft = (m_nHeading + 3) & 3, nBack = (m_nHeading + 2) & 3;

	// Front blocked: turn to the free side without a check of the other side.
	if (L.nKind && F.nKind) { Turn(true, "front+left blocked"); SetState(kState_Ride); return; }
	if (R.nKind && F.nKind) { Turn(false, "front+right blocked"); SetState(kState_Ride); return; }

	if (F.nKind)
	{
		// Both sides free: a score for each side (0x100057e9).
		int nLeftScore = 0, nRightScore = 0;
		if (m_eState == kState_Chase)
		{
			if (view.bInSight)
			{
				if (IsAhead(view.vPoint) && 4.0f * 2.0f * fHalfLength > view.fDist) Say(kLCDialog_PlayerCloseInFront);
				if (IsLeft(view.vPoint))
				{
					nLeftScore = (view.nHeading == nRight) ? 5 : 10;
					if (view.nHeading == nRight) nRightScore += 5;
				}
				else
				{
					nRightScore = (view.nHeading == nRight) ? 10 : 5;
				}
			}
			else if (view.bLastSeenVisible && view.bOnCycle && IsAhead(m_vLastSeen))
			{
				if (IsLeft(m_vLastSeen)) nLeftScore = 10;
				else nRightScore = 10;
			}
			Say(kLCDialog_StartWallFollow);
		}
		// Retail 0x10005921: the score reads the distance from the cycle to the hit point, not the distance of the sensor.
		const LTVector vPos = GetPos();
		float fFar = (m_pType ? m_pType->fFrontSensorDist : 160.0f) * kFarSensorScale;
		float fRFar = (RFar.vPoint - vPos).Mag() / fFar, fLFar = (LFar.vPoint - vPos).Mag() / fFar;
		if (RFar.nKind) nLeftScore += (int)((1.0f - fRFar * fRFar) * 20.0f);
		if (LFar.nKind) nRightScore += (int)((1.0f - fLFar * fLFar) * 20.0f);
		if (!RFar.nKind && m_aHistory[0] == 0) nRightScore += 10;
		if (!LFar.nKind && m_aHistory[0] == 1) nLeftScore += 10;
		if (bUsedPowerup) return;
		Turn(nRightScore > nLeftScore, "front blocked, score");
		return;
	}

	// Front free (0x10005ab6). A player trail beside the cycle starts the manoeuvre of states 3 and 2.
	if ((R.nKind & kHit_Player) && (L.nKind & kHit_Player)) { SetState(kState_Ride); return; }
	if ((R.nKind & kHit_Player) || (L.nKind & kHit_Player))
	{
		bool bRightSide = (R.nKind & kHit_Player) != 0;
		m_nSide = bRightSide ? 1 : 3;
		m_vSavedPos = GetPos();
		SetState(kState_Alongside);
		if (view.bInSight && IsLeft(view.vPoint) == bRightSide)
		{
			SetState(kState_Chase);
			Turn(!bRightSide, "player trail beside, chase");
		}
		if (view.bInSight) Say(kLCDialog_WallFollowingPlayerInSight);
		// Retail asks for this line on the right side only (0x10005be6).
		if (bRightSide && m_bPrevInSight) Say(kLCDialog_PlayerTurnsAway);
		return;
	}

	switch (m_eState)
	{
		case kState_Chase:
		{
			if (view.bInSight)
			{
				LTVector vTarget = view.vPoint + view.vDir * (fHalfLength + view.fSpeed * m_fThinkStep);
				int nDirT = HeadingTo(vTarget);
				bool bAheadT = IsAhead(vTarget);
				bool bLeftT = IsLeft(vTarget);
				LTVector vPos = GetPos();
				float fDist = Dist2D(view.vPoint, vPos);
				if (4.0f * 2.0f * fHalfLength > view.fDist)
				{
					if (bAheadT) Say(kLCDialog_PlayerCloseInFront);
					else if (nDirT == nBack) Say(kLCDialog_PlayerCloseBehind);
				}
				// The player crosses my path: if I reach the crossing first, I ride on to cut him off.
				if (bAheadT && (nDirT == nRight || nDirT == nLeft) && (view.nHeading == nRight || view.nHeading == nLeft))
				{
					LTVector vCross;
					if (SegmentsCross(vPos, vPos + GetDir(m_nHeading) * fDist, view.vPoint, view.vPoint + view.vDir * fDist, vCross))
					{
						float fMyTime = Dist2D(vCross, vPos) / LTMAX(m_fCurSpeed, 1.0f);
						float fPlayerTime = Dist2D(vCross, view.vPoint) / LTMAX(view.fSpeed, 1.0f);
						if (fPlayerTime > fMyTime) return;
					}
				}
				if (bUsedPowerup) return;
				float fNear = 2.0f * fMove + fHalfLength;
				bool bRightNear = RFar.nKind && RFar.fDist < fNear;
				bool bLeftNear = LFar.nKind && LFar.fDist < fNear;
				if (nDirT == nRight && !bRightNear) Turn(true, "chase");
				else if (nDirT == nLeft && !bLeftNear) Turn(false, "chase");
				else if (nDirT == nBack)
				{
					if (bLeftT) { if (!L.nKind) Turn(false, "chase"); }
					else if (!R.nKind) Turn(true, "chase");
				}
				return;
			}
			if (!view.bOnCycle || !m_pType || view.fDist > m_pType->fPlayerNoticeDist)
			{
				Say(kLCDialog_LostPlayer);
				SetState(kState_Ride);
				return;
			}
			if (!view.bLastSeenVisible)
			{
				SetState(kState_Ride);
				return;
			}
			Say(kLCDialog_LostPlayerStillChasing);
			float fNear = (GetDifficultyFactor() + 1.0f) * fMove + fHalfLength;
			bool bRightNear = RFar.nKind && RFar.fDist < fNear;
			bool bLeftNear = LFar.nKind && LFar.fDist < fNear;
			LTVector vSeek = m_vLastSeen;
			if (IsAhead(vSeek))
			{
				// While the point is ahead, aim at my own line level with it: the cycle rides on.
				LTVector vLevel = GetPos();
				if (GetDir(m_nHeading).x != 0.0f) vLevel.x = vSeek.x;
				else vLevel.z = vSeek.z;
				if (vLevel.x != vSeek.x || vLevel.z != vSeek.z) vSeek = vLevel + GetDir(m_nHeading) * fMove;
			}
			int nDirS = HeadingTo(vSeek);
			if (nDirS == nRight && !bRightNear) Turn(true, "chase last seen");
			else if (nDirS == nLeft && !bLeftNear) Turn(false, "chase last seen");
			return;
		}

		case kState_TurnToSide:
		{
			// The state stays 2 after the turn, as retail (no SetState at 0x10006527).
			if (m_nSide == 3) Turn(false, "turn to side");
			else if (m_nSide == 1) Turn(true, "turn to side");
			return;
		}

		case kState_Powerup:
		{
			FollowPowerupPath(fMove);
			return;
		}

		case kState_Alongside:
		{
			if (Dist2D(GetPos(), m_vSavedPos) > kAlongsideLengths * 2.0f * fHalfLength)
			{
				SetState(kState_TurnToSide);
				if (view.bInSight)
				{
					bool bLeft = IsLeft(view.vPoint);
					if ((m_nSide == 3 && bLeft) || (m_nSide == 1 && !bLeft))
					{
						m_nSide = -1;
						SetState(kState_Chase);
					}
				}
			}
			return;
		}

		case kState_Ride:
		default:
		{
			if (view.bInSight && m_pType && view.fDist < m_pType->fPlayerNoticeDist)
			{
				Say(kLCDialog_HuntingPlayer);
				SetState(kState_Chase);
				return;
			}
			if (view.bOnCycle)
			{
				if (!(GetRandom(0.0f, 1.0f) < kHomingChance)) return;
				LTVector vTarget = (!view.bInSight && view.bLastSeenVisible) ? m_vLastSeen : view.vPoint;
				int nDir = HeadingTo(vTarget);
				if (nDir == nRight && !R.nKind)
				{
					if (m_aHistory[0] != 1) Turn(true, "homing");
				}
				else if (nDir == nLeft && !L.nKind && m_aHistory[0] != 0)
				{
					Turn(false, "homing");
				}
				return;
			}
			float fRand = GetRandom(0.0f, 1.0f);
			if (fRand < kWanderChance) Turn(L.nKind != kHit_None, "wander");
			else if (fRand > 1.0f - kWanderChance) Turn(R.nKind == kHit_None, "wander");
			return;
		}
	}
}

void AILightCycle::Update()
{
	SetNextUpdate(UPDATE_NEXT_FRAME);
	float fNow = g_pLTServer->GetTime();
	// Retail 0x10006f28: the update reads the zone marks of the last physics update, then clears them.
	const LightCycleZone eZone = (m_nZoneMarks & kZoneMark_Speed) ? kLightCycleZone_Speed
		: (m_nZoneMarks & kZoneMark_Slow) ? kLightCycleZone_Slow : kLightCycleZone_None;
	m_nZoneMarks = 0;

	if (m_fRemoveTime >= 0.0f)
	{
		if (fNow >= m_fRemoveTime)
		{
			m_fRemoveTime = -1.0f;
			g_pLTServer->RemoveObject(m_hObject);
		}
		return;
	}

	if (m_fStartTime >= 0.0f && fNow >= m_fStartTime)
	{
		m_fStartTime = -1.0f;
		Start(true);
	}

	if (m_bRezIn && fNow >= m_fRezInTimeout)
	{
		g_pLTServer->CPrint("AILightCycle %s: no client ended the IntroFX in %.0f s. The rider starts.", GetObjectName(m_hObject), kRezInTimeout);
		OnLightCycleRezInDone();
	}

	if (!m_bRunning || m_bPaused || m_bCrashed || m_bRezIn || !g_pLightCycleMgr)
	{
		m_fRateStart = -1.0f;
		m_fLastThink = -1.0f;
		return;
	}

	float fFrameTime = g_pLTServer->GetFrameTime();
	LTVector vCurPos;
	g_pLTServer->GetObjectPos(m_hObject, &vCurPos);
	m_Speed.SetBaseSpeed(GetBaseSpeed());
	const int nWallGap = g_pLightCycleMgr->GetWallGap(m_hObject, GetPos());
	if (eZone != m_eZone && s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s zone %d -> %d at (%.0f %.0f)", GetObjectName(m_hObject), (int)m_eZone, (int)eZone, vCurPos.x, vCurPos.z);
	}
	m_eZone = eZone;
	float fSpeed = m_Speed.Update(fFrameTime, false, false, CLightCycleSpeed::WallRate(nWallGap, m_Speed.GetValues().fMaxWallDist), eZone);
	m_fCurSpeed = fSpeed;

	// Retail GoForward (OBJECT.LTO 0x100046b0) only rides ahead: the cycle never turns.
	bool bThink = fNow >= m_fNextThink;
	if (bThink) m_fNextThink = fNow + kThinkInterval;
	if (s_bDebug) CountRates(fNow, bThink);
	if (!m_bGoForward && m_pType && bThink)
	{
		// Retail 0x10004c04: a cycle that did not move since the last update is stuck and crashes.
		// A frame without time (the first frame after a load) does not count.
		if (fFrameTime > 0.0f && vCurPos == m_vLastUpdatePos)
		{
			if (s_bDebug) g_pLTServer->CPrint("LTCYCLE ai %s is stuck in state %d at (%.0f %.0f)", GetObjectName(m_hObject), (int)m_eState, vCurPos.x, vCurPos.z);
			g_pLightCycleMgr->Crash(m_hObject, GetPos());
		}
		m_vLastUpdatePos = vCurPos;

		// Retail decides once per server frame up to 100 fps (OBJECT.LTO 0x10001def, SetNextUpdate 0.01): its move is the distance between two decisions.
		m_fThinkStep = m_fLastThink >= 0.0f ? fNow - m_fLastThink : fFrameTime;
		m_fLastThink = fNow;
		float fMove = fSpeed * m_fThinkStep;
		SensorHit R = Sense(m_nHeading + 1, m_pType->fRightSensorDist);
		SensorHit L = Sense(m_nHeading + 3, m_pType->fLeftSensorDist);
		SensorHit F = Sense(m_nHeading, 2.0f * fMove);
		if (!F.nKind) F = Sense(m_nHeading, 2.0f * fMove);
		m_fFrontDist = F.nKind ? F.fDist : -1.0f;
		SensorHit LFar = Sense(m_nHeading + 3, m_pType->fFrontSensorDist * kFarSensorScale);
		SensorHit RFar = Sense(m_nHeading + 1, m_pType->fFrontSensorDist * kFarSensorScale);

		PlayerView view;
		LookAtPlayer(view);
		if (s_bDebug)
		{
			LTSNPrintF(m_szSense, sizeof(m_szSense), "L %d/%.0f R %d/%.0f F %d/%.0f LF %d/%.0f RF %d/%.0f player %d%d%d %.0f",
				(int)L.nKind, L.fDist, (int)R.nKind, R.fDist, (int)F.nKind, F.fDist, (int)LFar.nKind, LFar.fDist, (int)RFar.nKind, RFar.fDist,
				(int)view.bOnCycle, (int)view.bInSight, (int)view.bLastSeenVisible, view.fDist < FLT_MAX ? view.fDist : -1.0f);
		}

		if (L.nKind && R.nKind) Say(kLCDialog_GoingBetweenWalls);
		bool bSameHistory = (m_aHistory[0] == m_aHistory[1] && m_aHistory[1] == m_aHistory[2] && m_aHistory[2] == m_aHistory[3]
			&& m_aHistory[0] <= 1);
		bool bLoop = bSameHistory && IsTrailLoop();
		if (bLoop) Say(kLCDialog_Stuck);
		if (m_ePrevState != kState_Chase && m_eState == kState_Chase && view.bInSight) Say(kLCDialog_HuntingPlayer);

		bool bUsedPowerup = UsePowerupRules(fNow, fMove, R, L, F, view, bLoop);

		// A turn needs a part of a cycle length since the last corner and the end of the delay, except with the front blocked.
		// Retail 0x10004700: the distance from the last corner of the growing wall.
		LTVector vLastCorner;
		float fSinceCorner = g_pLightCycleMgr->GetTrailCorners(m_hObject, &vLastCorner, 1) ? Dist2D(GetPos(), vLastCorner) : 0.0f;
		bool bMayTurn = fSinceCorner >= GetDifficultyFactor() * m_fHalfLength && fNow - m_fDelayStart >= m_fDelay;
		if (bMayTurn || F.nKind)
		{
			m_aRateCounts[2]++;
			Decide(fNow, fMove, R, L, F, LFar, RFar, view, bUsedPowerup);
			// Retail end of the decision (0x10006dbf): a held powerup ends a powerup ride, else look for one.
			if (m_nHeldPowerup != kLCPowerup_None) AbandonPowerup();
			else SeekPowerup(view);
			m_ePrevState = m_eState;
			m_bPrevInSight = view.bInSight;
		}
	}

	// Retail 0x100bc810: a world wall stops the box, and the stuck test of the next think crashes the cycle.
	SetVelocity(GetDir(m_nHeading) * fSpeed);
}

// The engine updates the server once per client frame: the updates per second are the server frame rate.
void AILightCycle::CountRates(float fNow, bool bThink)
{
	const float kRatePeriod = 5.0f;
	if (m_fRateStart < 0.0f || fNow < m_fRateStart) m_fRateStart = fNow;
	m_aRateCounts[0]++;
	if (bThink) m_aRateCounts[1]++;
	float fSpan = fNow - m_fRateStart;
	if (fSpan < kRatePeriod) return;
	g_pLTServer->CPrint("LTCYCLE ai %s rates per s: updates %.1f thinks %.1f decisions %.1f turns %.2f over %.1f s t=%.2f", GetObjectName(m_hObject),
		m_aRateCounts[0] / fSpan, m_aRateCounts[1] / fSpan, m_aRateCounts[2] / fSpan, m_aRateCounts[3] / fSpan, fSpan, fNow);
	m_fRateStart = fNow;
	memset(m_aRateCounts, 0, sizeof(m_aRateCounts));
}

void AILightCycle::OnLightCycleRezInDone()
{
	if (!m_bRezIn) return;
	m_bRezIn = false;
	if (g_pLightCycleMgr) g_pLightCycleMgr->EndRezIn(m_hObject);
	m_vLastUpdatePos.Init(FLT_MAX, FLT_MAX, FLT_MAX);
	if (s_bDebug) g_pLTServer->CPrint("LTCYCLE ai %s rides after its rez-in t=%.2f", GetObjectName(m_hObject), g_pLTServer->GetTime());
	if (!m_sRezInFXDoneCmd.empty())
	{
		g_pCmdMgr->Process(m_sRezInFXDoneCmd.c_str(), m_hObject, m_hObject);
	}
}

void AILightCycle::ResetLightCycleTrail()
{
	LTVector vPos = GetPos();
	g_pLightCycleMgr->RestartTrail(m_hObject, vPos);
}

void AILightCycle::GiveLightCyclePowerup(uint8 nType)
{
	// Retail: the AI holds the powerup and its rules choose the moment of use.
	m_nHeldPowerup = nType;
	m_fHeldTime = g_pLTServer->GetTime();
	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s holds %s", GetObjectName(m_hObject), nType < kLCPowerup_Count ? g_aszLCPowerupNames[nType] : "?");
	}
}

void AILightCycle::UsePowerup()
{
	uint8 nType = m_nHeldPowerup;
	m_nHeldPowerup = kLCPowerup_None;
	if (nType >= kLCPowerup_Count) return;
	g_pLightCycleMgr->SendPowerupUsed(m_hObject, nType);
	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s uses %s in state %d", GetObjectName(m_hObject), g_aszLCPowerupNames[nType], (int)m_eState);
	}

	if (nType == kLCPowerup_Turbo)
	{
		m_Speed.StartTurbo(CLightCycleButeMgr::Instance()->GetGlobals().fTurboTime);
	}
	else if (nType == kLCPowerup_Shield)
	{
		m_bShield = true;
	}
	else if (nType == kLCPowerup_Missile)
	{
		g_pLightCycleMgr->FireMissile(m_hObject, GetPos(), GetDir(m_nHeading));
	}
	else if (nType == kLCPowerup_TrailSpike)
	{
		g_pLightCycleMgr->UseTrailSpike(m_hObject, GetPos(), GetDir(m_nHeading));
	}
	else
	{
		g_pLightCycleMgr->UsePowerup(m_hObject, nType);
	}
}

bool AILightCycle::HasLightCycleShield() const
{
	return m_bShield;
}

bool AILightCycle::AbsorbTrailHit()
{
	if (!m_bShield) return false;
	m_bShield = false;
	return true;
}

void AILightCycle::OnLightCycleCrash(const LTVector& vPoint)
{
	DoCrash(vPoint);
}

void AILightCycle::DoCrash(const LTVector& vPoint)
{
	if (m_bCrashed) return;
	m_bCrashed = true;

	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, 0, FLAG_VISIBLE);
	m_fRemoveTime = g_pLTServer->GetTime() + kRemoveDelay;

	if (s_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE ai %s crash at (%.0f %.0f %.0f), CrashCmd \"%s\"", GetObjectName(m_hObject),
			vPoint.x, vPoint.y, vPoint.z, m_sCrashCmd.c_str());
	}

	if (!m_sCrashCmd.empty())
	{
		g_pCmdMgr->Process(m_sCrashCmd.c_str(), m_hObject, m_hObject);
	}
}

void AILightCycle::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writebool(m_bColorValid);
	pMsg->Writeuint8(m_nColorId);
	// Bit 7 holds GoForward, so the saves of version 15 stay readable.
	pMsg->Writeuint8(m_nLevelBehavior | (m_bGoForward ? 0x80 : 0));
	pMsg->WriteString(m_sCrashCmd.c_str());
	pMsg->WriteString(m_sRemoveCmd.c_str());
	pMsg->WriteString(m_sRezInFXDoneCmd.c_str());
	pMsg->Writebool(m_bRunning);
	pMsg->Writebool(m_bPaused);
	pMsg->Writebool(m_bCrashed);
	pMsg->Writeuint8((uint8)m_nHeading);
	// Added after the first saves of version 15: the load reads it only if it is there.
	pMsg->Writeuint32(m_nNameId);
	pMsg->Writeuint8(m_nHeldPowerup);
}

void AILightCycle::Load(ILTMessage_Read *pMsg)
{
	char szCmd[1024];
	m_bColorValid = pMsg->Readbool();
	m_nColorId = pMsg->Readuint8();
	uint8 nBehavior = pMsg->Readuint8();
	m_nLevelBehavior = nBehavior & 0x7f;
	m_bGoForward = (nBehavior & 0x80) != 0;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sCrashCmd = szCmd;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sRemoveCmd = szCmd;
	pMsg->ReadString(szCmd, sizeof(szCmd));
	m_sRezInFXDoneCmd = szCmd;
	bool bRunning = pMsg->Readbool();
	m_bPaused = pMsg->Readbool();
	m_bCrashed = pMsg->Readbool();
	m_nHeading = pMsg->Readuint8() & 3;
	m_nNameId = pMsg->EOM() ? 0 : pMsg->Readuint32();
	m_nHeldPowerup = pMsg->EOM() ? (uint8)kLCPowerup_None : pMsg->Readuint8();

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nColorId);
	if (!m_bColorValid || !pColor || !CLightCycleButeMgr::Instance()->GetSpeeds(pColor, m_Speeds))
	{
		m_bColorValid = false;
		return;
	}
	m_pType = CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType);
	m_Speed.Init(m_Speeds);
	m_Speed.SetBaseSpeed(GetBaseSpeed());
	ReadAnimSize();

	SetNextUpdate(UPDATE_NEXT_FRAME);

	// The trails are not saved: a riding cycle starts a new trail where it is.
	if (m_bCrashed)
	{
		g_pLTServer->RemoveObject(m_hObject);
	}
	else if (bRunning)
	{
		Start(false);
	}
}
