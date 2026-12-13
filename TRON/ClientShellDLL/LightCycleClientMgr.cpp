#include "Stdafx.h"
#include "LightCycleClientMgr.h"
#include "LightCycleGame.h"
#include "LightCycleArena.h"
#include "CommandIDs.h"
#include "LightCycleShared.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "PlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "ClientFXMgr.h"
#include "MsgIDs.h"
#include "RetailStrings.h"
#include "ClientUtilities.h"
#include "ClientSoundMgr.h"
#include "ProfileMgr.h"
#include <stdlib.h>
#include <climits>
#include <math.h>

namespace
{
	// The retail strings of the question after a crash (CRES.DLL).
	const int kRetryStringId		= 918;	// "Retry light cycles?"
	const int kEndOfLineStringId	= 1011;	// "END OF LINE."
	const int kNothingToGrabStringId	= 8708;	// "No powerups are currently available to grab."

	// Time from the crash to the question. Retail shows the derez first; the delay is not taken from retail.
	const float kRetryDelay = 2.0f;

	// A move this much shorter than the wanted move is a crash into the world.
	const float kWallCrashRatio = 0.5f;

	// A jump of the player larger than this is a teleport: the trail starts again.
	const float kTeleportDist = 512.0f;
	// The retail IntroFX lasts about 4 s. If the FX does not end by this time, the local cycle rides.
	const float kLocalHoldMax = 10.0f;
	// The server sends the add message 0.2 s after the start of the ride.
	const float kLocalAddMax = 2.0f;

	const float kTopEdgeHeight = 4.0f;

	// Retail names (Game.rez): the FX of a missile in flight, its impact FX and the sound of the shot.
	const char* const kMissileFX = "WORLDS_LCPowerup_Missile_Active";
	const char* const kMissileImpactFX = "MISSILE_IMPACT";
	const char* const kMissileFireSound = "LCMissileFire";
	const float kMissileHeight = 24.0f;

	// The [TextIds] kinds of LightCycles.txt for the pickup of each powerup (retail CSHELL 0x100149d2).
	const ELightCycleTextKind kAcquireKinds[kLCPowerup_Count] =
	{
		kLCText_AcquireShieldBreak, kLCText_AcquireTurboBoost, kLCText_AcquireWallSpike, kLCText_AcquireMissileBlaster,
		kLCText_AcquireWallExtender, kLCText_AcquireTurboCurse, kLCText_AcquirePowerupGrab, kLCText_AcquireWallReset,
		kLCText_AcquireForceUse, kLCText_None,
	};
	// The use of each powerup (retail CSHELL 0x10014b45 to 0x10014e45): a voice line, then a text that names the user.
	// The grab has its own lines with the result of the grab.
	const ELightCycleTextKind kActivateVoiceKinds[kLCPowerup_Count] =
	{
		kLCText_ActivateShieldBreak, kLCText_ActivateTurboBoost, kLCText_ActivateWallSpike, kLCText_ActivateMissileBlaster,
		kLCText_ActivateWallExtender, kLCText_AnnounceTurboCurse, kLCText_None, kLCText_AnnounceWallReset,
		kLCText_None, kLCText_None,
	};
	const ELightCycleTextKind kActivateTextKinds[kLCPowerup_Count] =
	{
		kLCText_None, kLCText_None, kLCText_None, kLCText_None, kLCText_None, kLCText_ActivateTurboCurse, kLCText_None,
		kLCText_ActivateTrailReset, kLCText_ActivateForceUse, kLCText_None,
	};

	// Retail orbit camera of the cycle (CSHELL 0x1015a9e8). The keys and defaults are those of the
	// retail profile (Profiles/Default.prf); this port reads them as console variables.
	const float kCamZoomDefault		= 1000.0f;	// LCCamZoom: distance to the player
	const float kCamPitchDefault	= 55.0f;	// LCCamPitch: degrees from the vertical
	const float kCamYawDefault		= 94.0f;	// LCCamYaw: degrees; 90 is behind the cycle
	const float kCamSpeedDefault	= 37.0f;	// LCCamSpeed: the camera turns at LCCamSpeed * 0.2 rad/s
	const float kCamSpeedScale		= 0.2f;
	const float kCamGlideDefault	= 1.0f;		// LCCSpeed: seconds to glide from the old view to the orbit

	// Retail clamps a bad profile value back to these.
	const float kCamPitchReset		= 45.0f;
	// Retail CSHELL 0x10120aa0 and 0x101283d6: the manual camera and the camera lag.
	const float kCamManualPitchRange	= 39.27f;	// degrees around LCCamPitch
	const float kCamZoomSpeed		= 1000.0f;	// LCCZoomSpeed
	const float kCamMinZoom			= 160.0f;	// LCCMinZoom
	const float kCamMaxZoom			= 5000.0f;	// LCCMaxZoom
	const float kCamLagNever		= 11.0f;	// LCCamLag 11: the camera does not come back behind the cycle
	const float kFirstPersonHeight	= 41.0f;	// first person cycle view: 41 units above the player object
	const float kSensorHeight		= 24.0f;	// the height of the AI sensor rays (OBJECT.LTO)
	const float kLowSensorHeight	= 6.0f;
	const float kHighSensorHeight	= 56.0f;	// under the top of the rider (2 x 33.5): the tutorial walls start 34 above the floor
	// Half width of the cycle model (SuperCycle animation dims x is 23.3).
	const float kSensorSide			= 24.0f;
	// The autopilot keeps this margin beyond the crash sizes of the trails and of the rider bodies.
	const float kSenseMargin		= 12.0f;
	const float kCamYawReset		= 94.0f;

	bool CameraClipFilter(HOBJECT hObj, void* pUserData)
	{
		if (hObj == g_pLTClient->GetClientObject()) return false;
		if (hObj == g_pPlayerMgr->GetMoveMgr()->GetObject()) return false;
		if (hObj == g_pPlayerMgr->GetCamera()) return false;
		return hObj != (HOBJECT)pUserData;
	}

	void SetVert(LT_VERTG& v, const LTVector& vPos, uint8 r, uint8 g, uint8 b, uint8 a)
	{
		v.x = vPos.x;
		v.y = vPos.y;
		v.z = vPos.z;
		v.rgba.r = r;
		v.rgba.g = g;
		v.rgba.b = b;
		v.rgba.a = a;
	}
}

CLightCycleClientMgr& CLightCycleClientMgr::Instance()
{
	static CLightCycleClientMgr s_Mgr;
	return s_Mgr;
}

CLightCycleClientMgr::CLightCycleClientMgr()
{
	m_nNextPiece = 0;
	m_hCanvas = LTNULL;
	m_bLocalOn = false;
	m_bLocalTrailStarted = false;
	m_bLocalCrashed = false;
	m_nLocalColorId = 0;
	m_vLastFloorPoint.Init();
	m_nLocalWallGap = -1;
	m_hLocalModel = LTNULL;
	m_fLocalHoldLimit = -1.0f;
	m_fLocalAddLimit = -1.0f;
	m_fCountdownStart = -1.0f;
	m_fRetryTime = -1.0f;
	m_bRaceSkip = false;
	m_nAIBoxStamp = 0;
	m_nAIBoxOn = 0;
	m_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
	m_nLocalPowerup = kLCPowerup_None;
	m_bLocalShield = false;
	m_bLocalNearTrail = false;
	m_fCamYaw = 0.0f;
	m_fCamGlideStart = -1.0f;
	m_vCamPos.Init();
	m_bCamThirdPerson = true;
	m_fCamMaxZoom = kCamMaxZoom;
	m_fCamLookTime = 0.0f;
	m_fCamPitchOffset = 0.0f;
	m_fCamLogTime = 0.0f;
}

CLightCycleClientMgr::~CLightCycleClientMgr()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
}

CLightCycleClientMgr::Cyclist* CLightCycleClientMgr::FindCyclist(HOBJECT hObj)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->hObject == hObj) return m_Cyclists[i];
	}
	return NULL;
}

CLightCycleClientMgr::Cyclist* CLightCycleClientMgr::FindCyclistById(uint16 nId)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->nId == nId) return m_Cyclists[i];
	}
	return NULL;
}

void CLightCycleClientMgr::RemoveCyclist(uint16 nId)
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		if (m_Cyclists[i]->nId == nId)
		{
			if (m_Cyclists[i]->bLocal)
			{
				m_bLocalTrailStarted = false;
				RemoveLocalModel();
				m_fRetryTime = -1.0f;
				// A race reset ends and starts the ride in one server update: the cycle physics stays on.
				if (m_bLocalOn) m_fLocalAddLimit = g_pLTClient->GetTime() + kLocalAddMax;
			}
			if (m_bDebug)
			{
				g_pLTClient->CPrint("LTCYCLE client remove id=%d local=%d", (int)nId, (int)m_Cyclists[i]->bLocal);
			}
			StopActiveFX(*m_Cyclists[i]);
			StopIntroFX(*m_Cyclists[i]);
			debug_delete(m_Cyclists[i]);
			m_Cyclists.erase(m_Cyclists.begin() + i);
			return;
		}
	}
	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE client remove id=%d: no such cyclist", (int)nId);
	}
}

void CLightCycleClientMgr::ClearCyclists()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		StopActiveFX(*m_Cyclists[i]);
		StopIntroFX(*m_Cyclists[i]);
		debug_delete(m_Cyclists[i]);
	}
	m_Cyclists.clear();
	m_LocalSevers.clear();
	m_bLocalTrailStarted = false;
}

void CLightCycleClientMgr::ClearPowerupFX()
{
	for (uint32 i = 0; i < m_PowerupFX.size(); i++)
	{
		if (m_PowerupFX[i]->Link.IsValid()) g_pClientFXMgr->ShutdownClientFX(&m_PowerupFX[i]->Link);
		debug_delete(m_PowerupFX[i]);
	}
	m_PowerupFX.clear();
}

void CLightCycleClientMgr::OnEnterWorld()
{
	ClearCyclists();
	m_aAIBoxes.clear();
	m_nAIBoxOn = 0;
	++m_nAIBoxStamp;
	m_fLocalAddLimit = -1.0f;
	m_fCountdownStart = -1.0f;
	m_LooseWalls.Clear();
	m_Missiles.clear();
	ClearPowerupFX();
	m_nLocalPowerup = kLCPowerup_None;
	m_bLocalShield = false;
	m_bLocalNearTrail = false;
	m_bLocalOn = false;
	m_bLocalCrashed = false;
	m_hCanvas = LTNULL;
	m_hLocalModel = LTNULL;
	m_fRetryTime = -1.0f;
	m_fCamMaxZoom = kCamMaxZoom;
	CLightCycleGame::Instance().OnEnterWorld();
}

void CLightCycleClientMgr::OnExitWorld()
{
	if (m_bLocalOn) SaveCameraToProfile();
	ClearCyclists();
	m_LooseWalls.Clear();
	ClearMissiles();
	ClearPowerupFX();
	if (m_hCanvas)
	{
		g_pLTClient->RemoveObject(m_hCanvas);
		m_hCanvas = LTNULL;
	}
	RemoveLocalModel();
	m_fRetryTime = -1.0f;
}

void CLightCycleClientMgr::OnMessage(ILTMessage_Read* pMsg)
{
	uint8 nSubMsg = pMsg->Readuint8();
	switch (nSubMsg)
	{
		case LCI_ADD_CYCLIST:		HandleAdd(pMsg);	break;
		case LCI_TRAIL_CORNER:		HandleCorner(pMsg);	break;
		case LCI_DEREZ_CYCLIST:		HandleDerez(pMsg);	break;

		case LCI_REMOVE_CYCLIST:
			RemoveCyclist(pMsg->Readuint16());
			break;

		case LCI_RACE_SKIP:
			m_bRaceSkip = pMsg->Readbool();
			break;

		case LCI_MAX_ZOOM:
		{
			m_fCamMaxZoom = pMsg->Readfloat();
			float fZoom = GetConsoleFloat("LCCamZoom", kCamZoomDefault);
			if (fZoom > m_fCamMaxZoom && m_fCamMaxZoom >= kCamMinZoom) WriteConsoleFloat("LCCamZoom", m_fCamMaxZoom);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE camera max zoom %.0f", m_fCamMaxZoom);
		}
		break;

		case LCI_CAMERA_VIEW:
		{
			bool bThirdPerson = pMsg->Readuint8() != 0;
			WriteConsoleFloat("LCThirdPersonCam", bThirdPerson ? 1.0f : 0.0f);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE camera view %s person", bThirdPerson ? "third" : "first");
		}
		break;

		case LCI_GAME_SETTINGS:
			CLightCycleGame::Instance().OnGameSettings(pMsg);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE game settings: speed x%.2f, trail %.0f", CLightCycleButeMgr::Instance()->GetSpeedScalar(),
				CLightCycleButeMgr::Instance()->GetMaxTrailLength(NULL));
			break;

		case LCI_POWERUP_SHOW:		HandlePowerupShow(pMsg);	break;
		case LCI_POWERUP_GIVE:		HandlePowerupGive(pMsg);	break;
		case LCI_MISSILE_FIRE:		HandleMissileFire(pMsg);	break;
		case LCI_MISSILE_END:		HandleMissileEnd(pMsg);	break;
		case LCI_TRAIL_SEVER:		HandleSever(pMsg);	break;
		case LCI_CYCLE_POWERUP:		HandleCyclePowerup(pMsg);	break;
		case LCI_SHIELD_OFF:		HandleShieldOff(pMsg);	break;
		case LCI_REZ_IN:			HandleRezIn(pMsg);	break;

		case LCI_AI_VOLUMES:
		{
			const uint16 nCount = pMsg->Readuint16();
			std::vector<AIBox> aBoxes(nCount);
			uint32 nOn = 0;
			for (uint16 i = 0; i < nCount; ++i)
			{
				AIBox& box = aBoxes[i];
				box.x0 = pMsg->Readfloat();
				box.z0 = pMsg->Readfloat();
				box.x1 = pMsg->Readfloat();
				box.z1 = pMsg->Readfloat();
				box.bOn = pMsg->Readuint8() != 0;
				if (box.bOn) ++nOn;
			}
			bool bSame = aBoxes.size() == m_aAIBoxes.size();
			for (size_t i = 0; bSame && i < aBoxes.size(); ++i)
			{
				const AIBox& a = aBoxes[i];
				const AIBox& b = m_aAIBoxes[i];
				bSame = a.x0 == b.x0 && a.z0 == b.z0 && a.x1 == b.x1 && a.z1 == b.z1 && a.bOn == b.bOn;
			}
			if (bSame) break;
			if (nOn != m_nAIBoxOn || m_aAIBoxes.empty())
			{
				g_pLTClient->CPrint("LTCYCLE AI volumes: %u, %u enabled%s", (unsigned)nCount, (unsigned)nOn, nOn ? "" : ": the AI riders see no wall");
			}
			m_aAIBoxes.swap(aBoxes);
			m_nAIBoxOn = nOn;
			++m_nAIBoxStamp;
		}
		break;

		case LCI_TURBO_CURSE:
		{
			float fDuration = pMsg->Readfloat();
			if (m_bLocalOn && !m_bLocalCrashed) m_Speed.StartTurboCurse(fDuration);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local turbo curse %.1f s", fDuration);
		}
		break;

		case LCI_TRAIL_EXTEND:
		{
			uint16 nId = pMsg->Readuint16();
			float fMax = pMsg->Readfloat();
			Cyclist* pCyclist = FindCyclistById(nId);
			if (pCyclist) pCyclist->Trail.SetMaxLength(fMax);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE trail %d max length %.0f", (int)nId, fMax);
		}
		break;

		case LCI_POWERUP_FORCE:
			ActivatePowerup();
			break;

		case LCI_POWERUP_TAKEN:
		{
			uint32 nTakerNameId = pMsg->Readuint32();
			m_nLocalPowerup = kLCPowerup_None;
			PlayVoiceLine(kLCText_AnnouncePowerupGrab);
			ShowKindText(kLCText_ActivateGrabFromSelf, nTakerNameId);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local powerup taken");
		}
		break;

		case LCI_GRAB_RESULT:
		{
			uint8 nResult = pMsg->Readuint8();
			uint32 nVictimNameId = pMsg->Readuint32();
			if (nResult != kLCGrab_None) PlayVoiceLine(kLCText_AnnouncePowerupGrab);
			if (nResult == kLCGrab_FromCycle) ShowKindText(kLCText_ActivateGrabFromCyclist, nVictimNameId);
			else if (nResult == kLCGrab_FromGrid) ShowKindText(kLCText_ActivateGrabFromFloor);
			else ShowRetailText(kNothingToGrabStringId);
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local grab result %d", (int)nResult);
		}
		break;

		case LCI_TRAIL_RESET:
			if (m_bLocalOn && !m_bLocalCrashed) StartLocalTrail();
			break;

		case LCI_CYCLE_DIALOG:		HandleDialog(pMsg);	break;

		case LCI_WALL_SPIKE:
		{
			uint8 nColorId = pMsg->Readuint8();
			LTVector vFrom = pMsg->ReadLTVector();
			LTVector vTo = pMsg->ReadLTVector();
			if (pMsg->Readbool()) m_LooseWalls.StopSpikes(nColorId, g_pLTClient->GetTime());
			m_LooseWalls.AddSpike(nColorId, vFrom, vTo);
		}
		break;

		default:
			g_pLTClient->CPrint("LightCycleClientMgr: unknown message %d", nSubMsg);
			break;
	}
}

void CLightCycleClientMgr::HandleAdd(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	HOBJECT hObj = pMsg->ReadObject();
	uint8 nColorId = pMsg->Readuint8();
	bool bCrashed = pMsg->Readbool();
	uint16 nPoints = pMsg->Readuint16();

	if (!hObj)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: a cyclist object is not on the client. Its trail is not shown.");
		return;
	}

	Cyclist* pCyclist = FindCyclistById(nId);
	if (pCyclist && pCyclist->bLocal && m_bLocalTrailStarted)
	{
		// The server answers the start of the local trail. The local trail stays as it is.
		for (uint16 i = 0; i < nPoints; i++) pMsg->ReadLTVector();
		pCyclist->nNameId = pMsg->Readuint32();
		return;
	}
	if (!pCyclist)
	{
		pCyclist = debug_new(Cyclist);
		pCyclist->nId = nId;
		pCyclist->nNameId = 0;
		pCyclist->bRezIn = false;
		pCyclist->bShield = false;
		pCyclist->nTrailPiece = 0;
		m_Cyclists.push_back(pCyclist);
	}
	pCyclist->hObject = hObj;
	pCyclist->nColorId = nColorId;
	pCyclist->bCrashed = bCrashed;
	pCyclist->fSpeed = 0.0f;
	pCyclist->vLastHead.Init();
	pCyclist->bLocal = (hObj == g_pLTClient->GetClientObject());
	pCyclist->Trail.Reset();
	NewTrailPiece(*pCyclist);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.SetMaxLength(CLightCycleButeMgr::Instance()->GetMaxTrailLength(pType));

	for (uint16 i = 0; i < nPoints; i++)
	{
		pCyclist->Trail.AddCorner(pMsg->ReadLTVector());
	}
	pCyclist->nNameId = pMsg->Readuint32();

	if (pCyclist->bLocal)
	{
		// The client makes the trail of its own cycle. StartLocalTrail sends the start point to the server.
		pCyclist->Trail.Reset();
		m_nLocalColorId = nColorId;
		m_bLocalTrailStarted = false;
		m_bLocalCrashed = bCrashed;
		LIGHTCYCLE_SPEEDS speeds;
		memset(&speeds, 0, sizeof(speeds));
		if (pColor)
		{
			CLightCycleButeMgr::Instance()->GetSpeeds(pColor, speeds);
		}
		m_Speed.Init(speeds);
		m_nLocalPowerup = kLCPowerup_None;
		m_bLocalShield = false;
		CreateLocalModel(pColor);
	}

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE client add color=%s local=%d points=%d", pColor ? pColor->szName : "?",
			(int)pCyclist->bLocal, (int)nPoints);
	}
}

void CLightCycleClientMgr::HandleCorner(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	LTVector vPoint = pMsg->ReadLTVector();
	Cyclist* pCyclist = FindCyclistById(nId);
	if (pCyclist && !pCyclist->bLocal)
	{
		pCyclist->Trail.AddCorner(vPoint);
	}
}

void CLightCycleClientMgr::HandleDerez(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	LTVector vPoint = pMsg->ReadLTVector();
	Cyclist* pCyclist = FindCyclistById(nId);
	if (!pCyclist) return;
	HOBJECT hObj = pCyclist->hObject;

	if (!pCyclist->bCrashed)
	{
		// Retail CSHELL 0x100111a3 and 0x100112e4.
		if (pCyclist->bLocal) ShowKindText(kLCText_DerezzLocalCyclist);
		// A rider without a NameId has no name to show: the spawned opponents of custom play.
		else if (pCyclist->nNameId) ShowKindText(kLCText_DerezzGenericCyclist, pCyclist->nNameId);
	}
	pCyclist->bCrashed = true;
	pCyclist->Trail.SetHead(vPoint);
	StopActiveFX(*pCyclist);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	pCyclist->Trail.StartDerez(g_pLTClient->GetTime(), 0.0f, pType ? pType->fDerezTime : 0.0f);

	if (pColor && pColor->nNumDeathFX > 0)
	{
		LTRotation rRot;
		g_pLTClient->GetObjectRotation(pCyclist->bLocal && m_hLocalModel ? m_hLocalModel : hObj, &rRot);
		CLIENTFX_CREATESTRUCT fxInit(pColor->szDeathFX[0], 0, vPoint, rRot);
		g_pClientFXMgr->CreateClientFX(LTNULL, fxInit, LTTRUE);
	}

	if (pCyclist->bLocal)
	{
		if (!m_bLocalCrashed) LightCycleTrace("\"k\":\"crash\",\"what\":\"server\",\"rider\":-1,\"hx\":%.1f,\"hz\":%.1f", vPoint.x, vPoint.z);
		if (!m_bLocalCrashed && m_bDebug)
		{
			g_pLTClient->CPrint("LTCYCLE local crash by the server at (%.0f %.0f %.0f) t=%.2f", vPoint.x, vPoint.y, vPoint.z, g_pLTClient->GetTime());
		}
		m_bLocalCrashed = true;
		RemoveLocalModel();
		m_fRetryTime = g_pLTClient->GetTime() + kRetryDelay;
	}
}

LTVector CLightCycleClientMgr::GetLocalFloorPoint() const
{
	LTVector vPos(0, 0, 0), vDims(0, 0, 0);
	HOBJECT hObj = g_pPlayerMgr->GetMoveMgr()->GetObject();
	if (hObj)
	{
		g_pLTClient->GetObjectPos(hObj, &vPos);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
	}
	vPos.y -= vDims.y;
	return vPos;
}

void CLightCycleClientMgr::SendPoint(uint8 nSubMsg, const LTVector& vPoint)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(nSubMsg);
	cMsg.WriteLTVector(vPoint);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

const LIGHTCYCLE_TYPE* CLightCycleClientMgr::GetLocalType() const
{
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nLocalColorId);
	return pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
}

bool CLightCycleClientMgr::GetNearestRider(LTVector& vPoint) const
{
	LTVector vLocal = GetLocalFloorPoint();
	float fBest = -1.0f;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->bLocal || pOther->bCrashed || !pOther->hObject) continue;
		LTVector vPos, vDims;
		g_pLTClient->GetObjectPos(pOther->hObject, &vPos);
		g_pPhysicsLT->GetObjectDims(pOther->hObject, &vDims);
		vPos.y -= vDims.y;
		float fDist = vPos.DistSqr(vLocal);
		if (fBest < 0.0f || fDist < fBest)
		{
			fBest = fDist;
			vPoint = vPos;
		}
	}
	return fBest >= 0.0f;
}

namespace
{
	int PlanHeading(const LTVector& vDir)
	{
		if (fabsf(vDir.x) >= fabsf(vDir.z)) return vDir.x >= 0.0f ? 0 : 2;
		return vDir.z >= 0.0f ? 1 : 3;
	}

	LCPlanPoint PlanPoint(const LTVector& v)
	{
		LCPlanPoint p;
		p.x = v.x;
		p.z = v.z;
		return p;
	}

	void AddPlanWall(std::vector<LCPlanWall>& aWalls, const LTVector& a, const LTVector& b, float fAppear, float fGone)
	{
		LCPlanWall w;
		w.a = PlanPoint(a);
		w.b = PlanPoint(b);
		w.fAppear = fAppear;
		w.fGone = fGone;
		aWalls.push_back(w);
	}

	void GetTrailPoints(const CLightCycleTrail& trail, std::vector<LTVector>& aPoints)
	{
		aPoints.clear();
		for (uint32 i = 0; i < trail.GetNumPoints(); i++) aPoints.push_back(trail.GetPoint(i));
		if (trail.HasHead()) aPoints.push_back(trail.GetHead());
	}
}

void CLightCycleClientMgr::GetPlanWalls(float fRiderTime, float fOwnSkip, std::vector<LCPlanWall>& aWalls, std::vector<LCPlanRider>& aRiders, const CLightCyclePlanner& planner)
{
	aWalls.clear();
	aRiders.clear();
	const float kPiece = 256.0f;
	float fFrameTime = g_pGameClientShell->GetFrameTime();
	float fOwnSpeed = LTMAX(GetLocalSpeed(), 1.0f);
	std::vector<LTVector> aPoints;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		Cyclist* pCyclist = m_Cyclists[i];
		const CLightCycleTrail& trail = pCyclist->Trail;
		if (trail.IsEmpty() || trail.IsDerezzing()) continue;
		GetTrailPoints(trail, aPoints);
		if (pCyclist->bLocal)
		{
			// From the head back: a piece at the distance d from the head is gone after MaxLength - d.
			float fMax = trail.GetMaxLength(), d = 0.0f;
			for (int k = (int)aPoints.size() - 1; k > 0; k--)
			{
				LTVector a = aPoints[k], b = aPoints[k - 1];
				float fLen = a.Dist(b);
				for (float s = LTMAX(0.0f, fOwnSkip - d); s < fLen; s += kPiece)
				{
					float e = LTMIN(fLen, s + kPiece);
					AddPlanWall(aWalls, a + (b - a) * (s / fLen), a + (b - a) * (e / fLen), 0.0f, fMax > 0.0f ? fMax - (d + s) : kLCPlanForever);
				}
				d += fLen;
			}
			continue;
		}
		for (uint32 k = 0; k + 1 < aPoints.size(); k++) AddPlanWall(aWalls, aPoints[k], aPoints[k + 1], 0.0f, kLCPlanForever);
		if (pCyclist->bCrashed || aPoints.size() < 2) continue;

		LTVector vHead = aPoints.back();
		if (fFrameTime > 0.0f && pCyclist->vLastHead.MagSqr() > 0.0f)
		{
			float fSpeed = vHead.Dist(pCyclist->vLastHead) / fFrameTime;
			if (fSpeed < 10000.0f) pCyclist->fSpeed = pCyclist->fSpeed > 0.0f ? 0.9f * pCyclist->fSpeed + 0.1f * fSpeed : fSpeed;
		}
		pCyclist->vLastHead = vHead;
		LTVector vDir = vHead - aPoints[aPoints.size() - 2];
		if (vDir.MagSqr() < 1.0f && aPoints.size() >= 3) vDir = aPoints[aPoints.size() - 2] - aPoints[aPoints.size() - 3];
		if (vDir.MagSqr() < 1.0f) continue;
		int nHeading = PlanHeading(vDir);
		float fSpeed = LTMAX(pCyclist->fSpeed, 1000.0f);
		LCPlanRider rider;
		rider.p = PlanPoint(vHead);
		rider.fSpeed = fSpeed;
		aRiders.push_back(rider);
		// The path ahead of the rider: each piece is there when the rider reaches it. A map obstacle ends it.
		float fRun = planner.MapRun(rider.p, nHeading, fSpeed * fRiderTime);
		LTVector vStep((float)(nHeading == 0) - (float)(nHeading == 2), 0.0f, (float)(nHeading == 1) - (float)(nHeading == 3));
		for (float d = 0.0f; d < fRun; d += kPiece)
		{
			AddPlanWall(aWalls, vHead + vStep * d, vHead + vStep * LTMIN(fRun, d + kPiece), d / fSpeed * fOwnSpeed, kLCPlanForever);
		}
	}
	for (uint32 w = 0; w < m_LooseWalls.GetNumWalls(); w++)
	{
		const CLightCycleTrail& trail = m_LooseWalls.GetWall(w).Trail;
		// A loose wall blocks until it is gone: the crash test sweeps it while it waits and sinks.
		if (trail.IsGone(g_pLTClient->GetTime())) continue;
		GetTrailPoints(trail, aPoints);
		for (uint32 k = 0; k + 1 < aPoints.size(); k++) AddPlanWall(aWalls, aPoints[k], aPoints[k + 1], 0.0f, kLCPlanForever);
	}
}

void CLightCycleClientMgr::GetShownPowerups(std::vector<ArenaPowerup>& aPowerups) const
{
	aPowerups.clear();
	for (uint32 i = 0; i < m_PowerupFX.size(); i++)
	{
		const PowerupFX* pFX = m_PowerupFX[i];
		if (!pFX->bShown || !pFX->hObject) continue;
		ArenaPowerup powerup;
		g_pLTClient->GetObjectPos(pFX->hObject, &powerup.vPos);
		powerup.nType = pFX->nType;
		aPowerups.push_back(powerup);
	}
}

void CLightCycleClientMgr::GetArenaInfo(std::vector<ArenaCycle>& aCycles, std::vector< std::vector<LTVector> >& aWalls, std::vector<int>* paWallOwner,
	std::vector<char>* paWallSensed) const
{
	aCycles.clear();
	aWalls.clear();
	std::vector<int> aOwner;
	std::vector<uint32> aPiece;
	std::vector<LTVector> aPoints;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pCyclist = m_Cyclists[i];
		const CLightCycleTrail& trail = pCyclist->Trail;
		if (!trail.IsEmpty() && !trail.IsDerezzing())
		{
			GetTrailPoints(trail, aPoints);
			aWalls.push_back(aPoints);
			aOwner.push_back((int)pCyclist->nId);
			aPiece.push_back(pCyclist->nTrailPiece);
		}
		if (pCyclist->bCrashed || !pCyclist->hObject) continue;
		ArenaCycle cycle;
		cycle.nId = pCyclist->nId;
		cycle.nColorId = pCyclist->nColorId;
		cycle.bLocal = pCyclist->bLocal;
		cycle.bShield = pCyclist->bShield;
		cycle.fTrailMax = trail.GetMaxLength();
		cycle.nWall = (!trail.IsEmpty() && !trail.IsDerezzing()) ? (int)aWalls.size() - 1 : -1;
		if (pCyclist->bLocal) cycle.vHead = GetLocalFloorPoint();
		else g_pLTClient->GetObjectPos(pCyclist->hObject, &cycle.vHead);
		cycle.vDir = LTVector(0.0f, 0.0f, 0.0f);
		if (aWalls.size() && !trail.IsEmpty() && !trail.IsDerezzing())
		{
			const std::vector<LTVector>& aTrail = aWalls.back();
			for (size_t k = aTrail.size(); k >= 2 && cycle.vDir.MagSqr() < 1.0f; k--) cycle.vDir = aTrail[k - 1] - aTrail[k - 2];
		}
		if (cycle.vDir.MagSqr() < 1.0f)
		{
			LTRotation rRot;
			g_pLTClient->GetObjectRotation(pCyclist->hObject, &rRot);
			cycle.vDir = rRot.Forward();
		}
		cycle.vDir.y = 0.0f;
		aCycles.push_back(cycle);
	}
	for (uint32 w = 0; w < m_LooseWalls.GetNumWalls(); w++)
	{
		const CLightCycleTrail& trail = m_LooseWalls.GetWall(w).Trail;
		if (trail.IsGone(g_pLTClient->GetTime())) continue;
		GetTrailPoints(trail, aPoints);
		aWalls.push_back(aPoints);
		aOwner.push_back(m_LooseWalls.GetWall(w).nOwnerId);
		aPiece.push_back(m_LooseWalls.GetWall(w).nPiece);
	}
	if (paWallOwner) *paWallOwner = aOwner;
	if (paWallSensed)
	{
		// The trail of a cyclist exists only while it does not derez: the server senses no piece of a derezzing cyclist.
		paWallSensed->assign(aWalls.size(), 0);
		for (uint32 i = 0; i < m_Cyclists.size(); i++)
		{
			const Cyclist* pCyclist = m_Cyclists[i];
			if (pCyclist->Trail.IsDerezzing()) continue;
			int nBest = -1;
			for (size_t w = 0; w < aWalls.size(); w++)
			{
				if (aOwner[w] != (int)pCyclist->nId) continue;
				if (nBest < 0 || aPiece[w] < aPiece[nBest]) nBest = (int)w;
			}
			if (nBest >= 0) (*paWallSensed)[nBest] = 1;
		}
	}
}

float CLightCycleClientMgr::SenseLocal(const LTVector& vDir, float fDist) const
{
	LTVector vFrom = GetLocalFloorPoint();
	LTVector vTo = vFrom + vDir * fDist;
	float fFree = fDist;
	LTVector vHit;
	const int nTrailWidth = (int)(LIGHTCYCLE_PLAYER_SIZE + kSenseMargin);
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		if (pOther->Trail.SweepWide(vFrom, vTo, nTrailWidth, pOther->bLocal, &vHit))
		{
			fFree = LTMIN(fFree, vFrom.Dist(vHit));
		}
	}
	if (m_LooseWalls.Sweep(vFrom, vTo, &vHit))
	{
		fFree = LTMIN(fFree, vFrom.Dist(vHit));
	}

	// The rider bodies: retail crashes a cycle that touches the 32 unit wide box of another one.
	LTVector vSide(vDir.z, 0.0f, -vDir.x);
	const float fBodyGap = LIGHTCYCLE_BODY_HALF_WIDTH + LIGHTCYCLE_PLAYER_SIZE + kSenseMargin;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->bLocal || pOther->bCrashed || !pOther->hObject) continue;
		LTVector vPos;
		g_pLTClient->GetObjectPos(pOther->hObject, &vPos);
		LTVector vRel = vPos - vFrom;
		float fAhead = vRel.x * vDir.x + vRel.z * vDir.z;
		float fSide = vRel.x * vSide.x + vRel.z * vSide.z;
		if (fabsf(fSide) < fBodyGap && fAhead > -fBodyGap && fAhead < fDist)
		{
			fFree = LTMIN(fFree, LTMAX(0.0f, fAhead - fBodyGap));
		}
	}

	// The AI ray height, a ray near the floor for the low walls and a ray near the top of the rider for the
	// walls that start above the floor. Each height has a ray at the center and one at each side of the cycle model.
	const float aHeights[3] = { kSensorHeight, kLowSensorHeight, kHighSensorHeight };
	const float aSides[3] = { 0.0f, kSensorSide, -kSensorSide };
	for (int h = 0; h < 3; h++)
	{
		for (int k = 0; k < 3; k++)
		{
			ClientIntersectQuery iQuery;
			ClientIntersectInfo iInfo;
			iQuery.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
			iQuery.m_From = vFrom + LTVector(0.0f, aHeights[h], 0.0f) + vSide * aSides[k];
			iQuery.m_To = vTo + LTVector(0.0f, aHeights[h], 0.0f) + vSide * aSides[k];
			iQuery.m_FilterFn = CameraClipFilter;
			iQuery.m_pUserData = m_hLocalModel;
			if (g_pLTClient->IntersectSegment(&iQuery, &iInfo))
			{
				fFree = LTMIN(fFree, iQuery.m_From.Dist(iInfo.m_Point));
			}
		}
	}
	return fFree;
}

void CLightCycleClientMgr::StartLocalTrail()
{
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (!pCyclist) return;

	LTVector vStart = GetLocalFloorPoint();
	pCyclist->Trail.Start(vStart);
	NewTrailPiece(*pCyclist);
	m_vLastFloorPoint = vStart;
	m_nLocalWallGap = -1;
	m_bLocalTrailStarted = true;
	m_Autopilot.Reset();
	SendPoint(LCI_TRAIL_START, vStart);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nLocalColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	if (pType && pType->szIntroSound[0])
	{
		g_pClientSoundMgr->PlaySoundLocal(pType->szIntroSound);
	}

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local trail start (%.0f %.0f %.0f) speed=%.0f", vStart.x, vStart.y, vStart.z, m_Speed.GetSpeed());
	}
}

void CLightCycleClientMgr::OnLocalCycleOn(bool bOn)
{
	if (m_bLocalOn == bOn) return;
	m_bLocalOn = bOn;

	if (bOn)
	{
		m_bLocalCrashed = false;
		// Retail CSHELL 0x1011c3c0: the hold starts with the cycle physics, before the add message of the server.
		if (!FindCyclist(g_pLTClient->GetClientObject())) m_fLocalAddLimit = g_pLTClient->GetTime() + kLocalAddMax;
		g_pPlayerMgr->SetExternalCamera(LTTRUE);
		m_fCamYaw = g_pPlayerMgr->GetPlayerYaw();
		m_fCamGlideStart = g_pLTClient->GetTime();
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &m_vCamPos);
	}
	else
	{
		g_pPlayerMgr->SetExternalCamera(LTFALSE);
		RemoveLocalModel();
		g_pPlayerMgr->GetMoveMgr()->SetDimsOverride(LTNULL);
		SendPoint(LCI_RIDER_DIMS, LTVector(0.0f, 0.0f, 0.0f));
		m_fRetryTime = -1.0f;
		m_fLocalAddLimit = -1.0f;
		SaveCameraToProfile();
	}
}

// Retail keeps the in-game camera values in the profile but writes the file only at the next profile save,
// and it does not save at quit. This port writes the file at the end of a ride, so a wheel zoom is not lost.
void CLightCycleClientMgr::SaveCameraToProfile()
{
	CUserProfile* pProfile = g_pProfileMgr ? g_pProfileMgr->GetCurrentProfile() : NULL;
	if (pProfile && pProfile->IsInitted()) pProfile->Save();
}

void CLightCycleClientMgr::UpdateLocalSpeed(float fFrameTime, bool bAccel, bool bBrake)
{
	if (m_bLocalCrashed || !m_bLocalTrailStarted) return;


	LTVector vPos;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vPos);
	LightCycleZone eZone = GetLightCycleZone(g_pLTClient, vPos);
	const float fWallRate = CLightCycleSpeed::WallRate(m_nLocalWallGap, m_Speed.GetValues().fMaxWallDist);
	m_Speed.Update(fFrameTime, bAccel, bBrake, fWallRate, eZone);
	m_bLocalNearTrail = fWallRate > 0.0f;

	static LightCycleZone s_eLastZone = kLightCycleZone_None;
	if (m_bDebug && eZone != s_eLastZone)
	{
		g_pLTClient->CPrint("LTCYCLE local zone %d -> %d at x=%.0f speed=%.0f", (int)s_eLastZone, (int)eZone, vPos.x, m_Speed.GetSpeed());
	}
	s_eLastZone = eZone;
}

void CLightCycleClientMgr::OnLocalTurn(const LTVector& vFloorPoint)
{
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (!pCyclist || !m_bLocalTrailStarted || m_bLocalCrashed) return;

	pCyclist->Trail.AddCorner(vFloorPoint);
	SendPoint(LCI_TRAIL_CORNER, vFloorPoint);

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nLocalColorId);
	const LIGHTCYCLE_TYPE* pType = pColor ? CLightCycleButeMgr::Instance()->GetType(pColor->nCycleType) : NULL;
	if (pType && pType->szTurnSound[0])
	{
		g_pClientSoundMgr->PlaySoundLocal(pType->szTurnSound);
	}

	m_Speed.OnTurn();
}

bool CLightCycleClientMgr::OnLocalMove(const LTVector& vFrom, const LTVector& vTo, const LTVector& vWanted)
{
	if (!m_bLocalTrailStarted || m_bLocalCrashed) return false;

	LTVector vDims(0, 0, 0);
	g_pPhysicsLT->GetObjectDims(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vDims);
	LTVector vFloorFrom(vFrom.x, vFrom.y - vDims.y, vFrom.z);
	LTVector vFloorTo(vTo.x, vTo.y - vDims.y, vTo.z);

	LTVector vHit;
	bool bHit = false;
	float fBest = 0.0f;
	const char* szHitWhat = "";
	int nHitRider = -1;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (pOther->Trail.IsDerezzing()) continue;
		LTVector vTrailHit;
		if (pOther->Trail.SweepWide(vFloorFrom, vFloorTo, (int)LIGHTCYCLE_PLAYER_SIZE, pOther->bLocal, &vTrailHit))
		{
			float fDist = vFloorFrom.DistSqr(vTrailHit);
			if (!bHit || fDist < fBest)
			{
				bHit = true;
				fBest = fDist;
				vHit = vTrailHit;
				szHitWhat = pOther->bLocal ? "own trail" : "rider trail";
				nHitRider = (int)pOther->nId;
			}
		}
	}

	int nGap = INT_MAX;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pOther = m_Cyclists[i];
		if (!pOther->Trail.IsDerezzing()) nGap = pOther->Trail.SideGap(vFloorFrom, vFloorTo, (int)LIGHTCYCLE_PLAYER_SIZE, pOther->bLocal, nGap);
	}
	nGap = m_LooseWalls.SideGap(vFloorFrom, vFloorTo, (int)LIGHTCYCLE_PLAYER_SIZE, nGap);
	m_nLocalWallGap = (nGap == INT_MAX) ? -1 : nGap;

	LTVector vLooseHit;
	if (m_LooseWalls.Sweep(vFloorFrom, vFloorTo, &vLooseHit) && (!bHit || vFloorFrom.DistSqr(vLooseHit) < fBest))
	{
		bHit = true;
		vHit = vLooseHit;
		szHitWhat = "loose wall";
		nHitRider = -1;
	}

	if (bHit && m_bLocalShield)
	{
		// The shield takes one hit into a trail.
		m_bLocalShield = false;
		if (m_ActiveFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&m_ActiveFX);
		if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local shield takes a trail hit at (%.0f %.0f)", vHit.x, vHit.z);
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_SHIELD_GONE);
		cMsg.Writeuint16(nHitRider >= 0 ? (uint16)nHitRider : (uint16)0xffff);
		cMsg.WriteLTVector(vHit);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
		// Break the trail now: the next move must not hit it before the sever message of the server comes.
		Cyclist* pHit = nHitRider >= 0 ? FindCyclistById((uint16)nHitRider) : NULL;
		std::vector<LTVector> cut;
		if (pHit && pHit->Trail.SeverAt(vHit, cut))
		{
			SeverOwned(*pHit, cut);
			LocalSever sever = { pHit->nId, vHit };
			m_LocalSevers.push_back(sever);
		}
		m_vLastFloorPoint = vFloorTo;
		return false;
	}

	if (!bHit)
	{
		float fWanted = sqrtf((vWanted.x - vFrom.x) * (vWanted.x - vFrom.x) + (vWanted.z - vFrom.z) * (vWanted.z - vFrom.z));
		float fMoved = sqrtf((vTo.x - vFrom.x) * (vTo.x - vFrom.x) + (vTo.z - vFrom.z) * (vTo.z - vFrom.z));
		if (fWanted > 1.0f && fMoved < fWanted * kWallCrashRatio)
		{
			bHit = true;
			vHit = vFloorTo;
			szHitWhat = "blocked move";
			if (m_bDebug) g_pLTClient->CPrint("LTCYCLE blocked move from (%.1f %.1f %.1f) to (%.1f %.1f %.1f), wanted (%.1f %.1f %.1f)", vFrom.x, vFrom.y, vFrom.z, vTo.x, vTo.y, vTo.z, vWanted.x, vWanted.y, vWanted.z);
		}
	}

	// Test hook: LT_DEBUG_LIGHTCYCLE=nocrash keeps the local cycle alive, to measure the AI riders.
	const char* szDebug = getenv("LT_DEBUG_LIGHTCYCLE");
	if (bHit && szDebug && stricmp(szDebug, "nocrash") == 0)
	{
		bHit = false;
	}

	if (bHit)
	{
		if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local hit: %s %d", szHitWhat, nHitRider);
		LightCycleTrace("\"k\":\"crash\",\"what\":\"%s\",\"rider\":%d,\"hx\":%.1f,\"hz\":%.1f,\"fx\":%.1f,\"fz\":%.1f,\"tx\":%.1f,\"tz\":%.1f", szHitWhat, nHitRider, vHit.x, vHit.z, vFrom.x, vFrom.z, vWanted.x, vWanted.z);
		LocalCrash(vHit);
		return true;
	}

	m_vLastFloorPoint = vFloorTo;
	return false;
}

void CLightCycleClientMgr::OnLocalMoved()
{
	if (m_bDebug && m_bLocalTrailStarted)
	{
		static float s_fLastFloorY = 0.0f;
		LTVector vFloor = GetLocalFloorPoint();
		if (fabsf(vFloor.y - s_fLastFloorY) > 8.0f)
		{
			g_pLTClient->CPrint("LTCYCLE local floor y %.0f -> %.0f at (%.0f %.0f)", s_fLastFloorY, vFloor.y, vFloor.x, vFloor.z);
			s_fLastFloorY = vFloor.y;
		}
	}
	Cyclist* pCyclist = FindCyclist(g_pLTClient->GetClientObject());
	if (pCyclist && !pCyclist->bCrashed && m_bLocalTrailStarted)
	{
		pCyclist->Trail.SetHead(GetLocalFloorPoint());
	}
	UpdateLocalModel();
}

void CLightCycleClientMgr::ShowRetailText(int nStringId, uint32 nNameId)
{
	char szText[256];
	if (!nStringId || !LoadRetailString(nStringId, szText, sizeof(szText))) return;

	// Some retail texts name a cycle with "%1!s!": nNameId, else the local cycle.
	const char* szArg = strstr(szText, "%1!s!");
	if (szArg)
	{
		char szName[64] = "";
		if (nNameId)
		{
			LoadRetailString((int)nNameId, szName, sizeof(szName));
		}
		for (uint32 i = 0; i < m_Cyclists.size() && !nNameId; i++)
		{
			if (m_Cyclists[i]->bLocal && m_Cyclists[i]->nNameId) LoadRetailString(m_Cyclists[i]->nNameId, szName, sizeof(szName));
		}
		char szOut[256];
		LTSNPrintF(szOut, sizeof(szOut), "%.*s%s%s", (int)(szArg - szText), szText, szName, szArg + 5);
		g_pGameClientShell->CSPrint(szOut);
		return;
	}
	g_pGameClientShell->CSPrint(szText);
}

void CLightCycleClientMgr::ShowKindText(ELightCycleTextKind eKind, uint32 nNameId)
{
	if (eKind == kLCText_None) return;
	ShowRetailText(CLightCycleButeMgr::Instance()->GetTextId(eKind), nNameId);
}

void CLightCycleClientMgr::PlayVoiceLine(ELightCycleTextKind eKind)
{
	// Retail CSHELL 0x10010730: the Dialogue sound of the string plays on the player, with its text.
	if (eKind == kLCText_None) return;
	int nId = CLightCycleButeMgr::Instance()->GetTextId(eKind);
	if (!nId) return;
	char szFile[128] = "";
	g_pClientSoundMgr->GetSoundFilenameFromId("Dialogue", nId, szFile, sizeof(szFile));
	if (szFile[0])
	{
		g_pClientSoundMgr->PlaySoundLocal(szFile, SOUNDPRIORITY_PLAYER_HIGH, 0, SMGR_DEFAULT_VOLUME, 1.0f, SPEECH_SOUND_CLASS);
	}
	else
	{
		g_pLTClient->CPrint("LightCycleClientMgr: no Dialogue sound for the string %d. Only the text shows.", nId);
	}
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE voice line %d %s", nId, szFile);
	ShowRetailText(nId);
}

void CLightCycleClientMgr::HandlePowerupShow(ILTMessage_Read* pMsg)
{
	HOBJECT hObj = pMsg->ReadObject();
	uint8 nType = pMsg->Readuint8();
	bool bShown = pMsg->Readbool();
	if (!hObj)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the powerup object (type %d) is not on the client. The powerup is not drawn.", (int)nType);
		return;
	}
	if (nType >= kLCPowerup_Count) return;

	PowerupFX* pFX = NULL;
	for (uint32 i = 0; i < m_PowerupFX.size(); i++)
	{
		if (m_PowerupFX[i]->hObject == hObj) pFX = m_PowerupFX[i];
	}
	if (!pFX)
	{
		pFX = debug_new(PowerupFX);
		pFX->hObject = hObj;
		m_PowerupFX.push_back(pFX);
	}

	pFX->nType = nType;
	pFX->bShown = bShown;
	if (pFX->Link.IsValid()) g_pClientFXMgr->ShutdownClientFX(&pFX->Link);
	if (bShown)
	{
		char szFX[64];
		LTSNPrintF(szFX, sizeof(szFX), "WORLDS_LCPowerup_%s_pickup", g_aszLCPowerupNames[nType]);
		LTVector vPos;
		g_pLTClient->GetObjectPos(hObj, &vPos);
		CLIENTFX_CREATESTRUCT fxInit(szFX, FXFLAG_LOOP, vPos);
		g_pClientFXMgr->CreateClientFX(&pFX->Link, fxInit, LTTRUE);
		if (!pFX->Link.IsValid())
		{
			g_pLTClient->CPrint("LightCycleClientMgr: cannot create the powerup FX %s", szFX);
		}
	}
}

void CLightCycleClientMgr::HandlePowerupGive(ILTMessage_Read* pMsg)
{
	uint8 nType = pMsg->Readuint8();
	if (nType >= kLCPowerup_Count) return;

	m_nLocalPowerup = nType;
	PlayVoiceLine(kAcquireKinds[nType]);
	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local powerup %s", g_aszLCPowerupNames[nType]);
	}
}

void CLightCycleClientMgr::ActivatePowerup()
{
	if (!m_bLocalOn || m_bLocalCrashed || m_nLocalPowerup == kLCPowerup_None) return;

	uint8 nType = m_nLocalPowerup;
	if (nType == kLCPowerup_Turbo)
	{
		m_Speed.StartTurbo(CLightCycleButeMgr::Instance()->GetGlobals().fTurboTime);
	}
	else if (nType == kLCPowerup_Shield)
	{
		m_bLocalShield = true;
	}
	else if (nType == kLCPowerup_TurboCurse)
	{
		// Retail OBJECT.LTO 0x100bd0bc: the user of a turbo curse loses its turbo.
		m_Speed.StopTurbo();
	}

	// The server does the powerups that touch other cycles or the trails. For the turbo and the shield,
	// the message only tells the server that the player holds nothing now.
	float fYaw = g_pPlayerMgr->GetPlayerYaw();
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_POWERUP_USE);
	cMsg.Writeuint8(nType);
	cMsg.WriteLTVector(GetLocalFloorPoint());
	cMsg.WriteLTVector(LTVector(sinf(fYaw), 0.0f, cosf(fYaw)));
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	m_nLocalPowerup = kLCPowerup_None;
	PlayVoiceLine(kActivateVoiceKinds[nType]);
	ShowKindText(kActivateTextKinds[nType]);

	if (m_hLocalModel)
	{
		if (m_ActiveFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&m_ActiveFX);
		char szFX[64];
		LTSNPrintF(szFX, sizeof(szFX), "WORLDS_LCPowerup_%s_active", g_aszLCPowerupNames[nType]);
		CLIENTFX_CREATESTRUCT fxInit(szFX, nType == kLCPowerup_Shield ? FXFLAG_LOOP : 0, m_hLocalModel);
		g_pClientFXMgr->CreateClientFX(&m_ActiveFX, fxInit, LTTRUE);
	}

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local uses %s", g_aszLCPowerupNames[nType]);
	}
}

void CLightCycleClientMgr::LocalCrash(const LTVector& vPoint)
{
	m_bLocalCrashed = true;
	SendPoint(LCI_CRASH, vPoint);

	if (m_bDebug)
	{
		g_pLTClient->CPrint("LTCYCLE local crash at (%.0f %.0f %.0f) t=%.2f", vPoint.x, vPoint.y, vPoint.z, g_pLTClient->GetTime());
	}
}

void CLightCycleClientMgr::CreateLocalModel(const LIGHTCYCLE_COLOR* pColor)
{
	RemoveLocalModel();
	if (!pColor) return;

	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	createStruct.m_ObjectType = OT_MODEL;
	createStruct.m_Flags = FLAG_VISIBLE;
	createStruct.m_Flags2 = FLAG2_DYNAMICDIRLIGHT;
	createStruct.m_Pos = GetLocalFloorPoint();
	SAFE_STRCPY(createStruct.m_Filename, pColor->szModelFile);
	for (uint8 i = 0; i < pColor->nNumSkins && i < MAX_MODEL_TEXTURES; i++)
	{
		SAFE_STRCPY(createStruct.m_SkinNames[i], pColor->szSkins[i]);
	}
	for (uint8 i = 0; i < pColor->nNumRenderStyles && i < MAX_MODEL_RENDERSTYLES; i++)
	{
		SAFE_STRCPY(createStruct.m_RenderStyleNames[i], pColor->szRenderStyles[i]);
	}

	m_hLocalModel = g_pLTClient->CreateObject(&createStruct);
	if (!m_hLocalModel)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cannot create the cycle model %s", pColor->szModelFile);
		return;
	}
	UpdateLocalModel();
	SetRiderDims();
	CreateRiderFX();
}

// The super cycle is open: RiderFX shows the rider on it.
void CLightCycleClientMgr::CreateRiderFX()
{
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(m_nLocalColorId);
	if (!pColor || !pColor->szRiderFX[0] || !m_hLocalModel) return;
	if (m_RiderFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&m_RiderFX);

	CLIENTFX_CREATESTRUCT fxInit(pColor->szRiderFX, FXFLAG_LOOP, m_hLocalModel);
	g_pClientFXMgr->CreateClientFX(&m_RiderFX, fxInit, LTTRUE);
	if (!m_RiderFX.IsValid())
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cannot create the rider FX %s", pColor->szRiderFX);
	}
}

void CLightCycleClientMgr::RemoveLocalModel()
{
	if (m_ActiveFX.IsValid())
	{
		g_pClientFXMgr->ShutdownClientFX(&m_ActiveFX);
	}
	if (m_RiderFX.IsValid())
	{
		g_pClientFXMgr->ShutdownClientFX(&m_RiderFX);
	}
	if (m_hLocalModel)
	{
		g_pLTClient->RemoveObject(m_hLocalModel);
		m_hLocalModel = LTNULL;
	}
}

void CLightCycleClientMgr::UpdateLocalModel()
{
	if (!m_hLocalModel) return;

	// Retail CLightCycleFX (CSHELL 0x1012c07c) draws a cycle at the player object point, with no offset.
	// The model origin is the centre of its animation box, so the wheels touch the floor.
	HOBJECT hObj = g_pPlayerMgr->GetMoveMgr()->GetObject();
	if (!hObj) return;
	LTRotation rRot(0.0f, g_pPlayerMgr->GetPlayerYaw(), 0.0f);
	LTVector vPos;
	g_pLTClient->GetObjectPos(hObj, &vPos);
	g_pLTClient->SetObjectPosAndRotation(m_hLocalModel, &vPos, &rRot);
}

void CLightCycleClientMgr::Update()
{
	UpdateRezIn();
	// A load restores the cycle physics without a change of the physics model, and resets the camera.
	bool bCyclePhysics = g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->GetPhysicsModel() == PPM_LIGHTCYCLE;
	if (bCyclePhysics && (!m_bLocalOn || g_pPlayerMgr->IsFirstPerson()))
	{
		m_bLocalOn = false;
		OnLocalCycleOn(true);
	}
	if (!bCyclePhysics) m_fLocalAddLimit = -1.0f;
	// The messages of this frame came before this update: the IntroFX message comes with the add message.
	if (m_fLocalAddLimit >= 0.0f && FindCyclist(g_pLTClient->GetClientObject()))
	{
		m_fLocalAddLimit = -1.0f;
	}
	else if (m_fLocalAddLimit >= 0.0f && g_pLTClient->GetTime() >= m_fLocalAddLimit)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the server added no cycle for the player in %.0f s. The cycle rides now.", kLocalAddMax);
		m_fLocalAddLimit = -1.0f;
	}

	if (m_bLocalOn && !m_bLocalTrailStarted && FindCyclist(g_pLTClient->GetClientObject()))
	{
		StartLocalTrail();
	}

	if (m_bLocalOn && m_bLocalTrailStarted && !m_bLocalCrashed)
	{
		LTVector vPoint = GetLocalFloorPoint();
		if (vPoint.Dist(m_vLastFloorPoint) > kTeleportDist)
		{
			StartLocalTrail();
		}
	}

	float fNow = g_pLTClient->GetTime();
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		Cyclist* pCyclist = m_Cyclists[i];
		if (pCyclist->bCrashed || pCyclist->Trail.IsEmpty()) continue;

		if (pCyclist->bLocal)
		{
			continue;
		}
		else if (pCyclist->hObject)
		{
			LTVector vPos, vDims;
			g_pLTClient->GetObjectPos(pCyclist->hObject, &vPos);
			g_pPhysicsLT->GetObjectDims(pCyclist->hObject, &vDims);
			vPos.y -= vDims.y;
			if (m_bDebug) LogLocalTrailCrossing(*pCyclist, vPos);
			pCyclist->Trail.SetHead(vPos);
		}
	}

	m_LooseWalls.Update(fNow, g_pGameClientShell->GetFrameTime());

	// After the trail heads of the riders moved to their positions of this frame.
	if (m_bLocalOn && m_bLocalTrailStarted && !m_bLocalCrashed && !IsLocalHeld() && CLightCycleAutopilot::IsEnabled())
	{
		m_Autopilot.Update(*this);
	}
	UpdateMissiles(g_pGameClientShell->GetFrameTime());

	if (m_fRetryTime >= 0.0f && fNow >= m_fRetryTime)
	{
		m_fRetryTime = -1.0f;
		ShowRetryQuestion();
	}

	if (!m_Cyclists.empty() && !m_hCanvas)
	{
		CreateCanvas();
	}
	if (m_hCanvas)
	{
		LTVector vCamPos;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vCamPos);
		g_pLTClient->SetObjectPos(m_hCanvas, &vCamPos);
	}
}

void CLightCycleClientMgr::LogLocalTrailCrossing(const Cyclist& rider, const LTVector& vTo) const
{
	if (!rider.Trail.HasHead()) return;
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		const Cyclist* pLocal = m_Cyclists[i];
		if (!pLocal->bLocal || pLocal->bCrashed || pLocal->Trail.IsDerezzing()) continue;
		LTVector vHit;
		if (pLocal->Trail.Sweep(rider.Trail.GetHead(), vTo, false, &vHit))
		{
			g_pLTClient->CPrint("LTCYCLE client: rider %d crosses the local trail at (%.0f %.0f) from (%.0f %.0f) to (%.0f %.0f) t=%.2f",
				(int)rider.nId, vHit.x, vHit.z, rider.Trail.GetHead().x, rider.Trail.GetHead().z, vTo.x, vTo.z, g_pLTClient->GetTime());
		}
	}
}

void CLightCycleClientMgr::UpdateCamera(HOBJECT hCamera)
{
	// A level camera (cinematic) keeps the view.
	if (!m_bLocalOn || !hCamera || g_pPlayerMgr->IsUsingExternalCamera()) return;

	HOBJECT hMoveObj = g_pPlayerMgr->GetMoveMgr()->GetObject();
	if (!hMoveObj) return;

	float fFrameTime = g_pGameClientShell->GetFrameTime();
	float fNow = g_pLTClient->GetTime();
	float fHeading = g_pPlayerMgr->GetPlayerYaw();
	bool bManual = GetConsoleFloat("LCManualCam", 0.0f) != 0.0f;
	float fLag = GetConsoleFloat("LCCamLag", 0.0f);
	bool bThirdPerson = GetConsoleFloat("LCThirdPersonCam", 1.0f) != 0.0f;

	if (bThirdPerson != m_bCamThirdPerson)
	{
		// Retail glides LCCSpeed seconds to the other view.
		m_bCamThirdPerson = bThirdPerson;
		m_fCamGlideStart = fNow;
	}

	// The mouse turns the camera when the camera is manual or has a lag (retail 0x101283d6).
	float aOffsets[3];
	g_pLTClient->GetAxisOffsets(aOffsets);
	if (bThirdPerson && (bManual || fLag > 0.0f) && aOffsets[0] != 0.0f)
	{
		m_fCamYaw += aOffsets[0];
		m_fCamLookTime = fNow;
	}
	if (bThirdPerson && bManual)
	{
		// Retail 0x10128542: on a light cycle, MouseInvertLCY inverts the mouse and MouseInvertY does not.
		float fPitchDelta = RAD2DEG(aOffsets[1]) * (GetConsoleFloat("MouseInvertLCY", 0.0f) != 0.0f ? -1.0f : 1.0f);
		m_fCamPitchOffset = LTCLAMP(m_fCamPitchOffset + fPitchDelta, -kCamManualPitchRange, kCamManualPitchRange);
	}

	// Retail 0x10127bdb: the zoom commands (the mouse wheel) change the zoom on a light cycle in every camera mode.
	float fZoomDir = (g_pLTClient->IsCommandOn(COMMAND_ID_ZOOM_IN) ? -1.0f : 0.0f) + (g_pLTClient->IsCommandOn(COMMAND_ID_ZOOM_OUT) ? 1.0f : 0.0f);
	if (fZoomDir != 0.0f)
	{
		float fZoom = LTCLAMP(GetConsoleFloat("LCCamZoom", kCamZoomDefault) + fZoomDir * kCamZoomSpeed * fFrameTime, kCamMinZoom, LTMAX(kCamMinZoom, m_fCamMaxZoom));
		WriteConsoleFloat("LCCamZoom", fZoom);
		if (m_bDebug) g_pLTClient->CPrint("LTCYCLE camera zoom %.0f", fZoom);
	}

	// The camera comes back behind the cycle at a constant rate, by the shortest way. A manual camera stays.
	// With a lag of 1 to 10, it comes back 1 + (lag - 1) / 9 seconds after the last mouse move; with 11, never.
	bool bFollow = !bThirdPerson || (!bManual && (fLag <= 0.0f ||
		(fLag < kCamLagNever && fNow - m_fCamLookTime >= 1.0f + (fLag - 1.0f) / 9.0f)));
	if (!bThirdPerson)
	{
		m_fCamYaw = fHeading;
	}
	else if (bFollow)
	{
		float fDiff = fHeading - m_fCamYaw;
		while (fDiff > MATH_PI) fDiff -= MATH_CIRCLE;
		while (fDiff < -MATH_PI) fDiff += MATH_CIRCLE;
		float fStep = fFrameTime * GetConsoleFloat("LCCamSpeed", kCamSpeedDefault) * kCamSpeedScale;
		if (fabsf(fDiff) <= fStep)
		{
			m_fCamYaw = fHeading;
		}
		else
		{
			m_fCamYaw += (fDiff > 0.0f) ? fStep : -fStep;
		}
	}

	if (m_bDebug && fNow - m_fCamLogTime >= 0.5f)
	{
		float fOff = m_fCamYaw - fHeading;
		while (fOff > MATH_PI) fOff -= MATH_CIRCLE;
		while (fOff < -MATH_PI) fOff += MATH_CIRCLE;
		if (fabsf(fOff) > 0.01f || m_fCamPitchOffset != 0.0f)
		{
			m_fCamLogTime = fNow;
			g_pLTClient->CPrint("LTCYCLE camera yaw off the heading %.0f deg, pitch offset %.0f deg, manual %d, lag %.0f t=%.2f",
				RAD2DEG(fOff), m_fCamPitchOffset, (int)bManual, fLag, fNow);
		}
	}

	float fZoom = GetConsoleFloat("LCCamZoom", kCamZoomDefault);
	float fPitch = GetConsoleFloat("LCCamPitch", kCamPitchDefault);
	float fYaw = GetConsoleFloat("LCCamYaw", kCamYawDefault);
	if (fPitch < 0.0f || fPitch > 90.0f) fPitch = kCamPitchReset;
	if (fYaw < 0.0f || fYaw > 360.0f) fYaw = kCamYawReset;
	fPitch = LTCLAMP(fPitch + (bManual ? m_fCamPitchOffset : 0.0f), 1.0f, 179.0f);

	float fPhi = DEG2RAD(fPitch);
	float fTheta = 3.0f * MATH_PI - m_fCamYaw + DEG2RAD(fYaw);

	LTVector vTarget;
	g_pLTClient->GetObjectPos(hMoveObj, &vTarget);
	LTVector vWanted(vTarget.x + cosf(fTheta) * sinf(fPhi) * fZoom,
					 vTarget.y + cosf(fPhi) * fZoom,
					 vTarget.z + sinf(fTheta) * sinf(fPhi) * fZoom);
	if (!bThirdPerson)
	{
		vWanted = vTarget + LTVector(0.0f, kFirstPersonHeight, 0.0f);
	}

	ClientIntersectQuery iQuery;
	ClientIntersectInfo iInfo;
	iQuery.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	iQuery.m_From = vTarget;
	iQuery.m_To = vWanted;
	iQuery.m_FilterFn = CameraClipFilter;
	iQuery.m_pUserData = m_hLocalModel;
	if (g_pLTClient->IntersectSegment(&iQuery, &iInfo))
	{
		vWanted = iInfo.m_Point + iInfo.m_Plane.m_Normal;
	}

	LTVector vPos = vWanted;
	if (m_fCamGlideStart >= 0.0f)
	{
		float fLeft = GetConsoleFloat("LCCSpeed", kCamGlideDefault) - (g_pLTClient->GetTime() - m_fCamGlideStart);
		if (fLeft > 0.0f && fFrameTime < fLeft)
		{
			vPos = m_vCamPos + (vWanted - m_vCamPos) * (fFrameTime / fLeft);
		}
		else
		{
			m_fCamGlideStart = -1.0f;
		}
	}

	m_vCamPos = vPos;
	if (m_bDebug && m_fCamGlideStart >= 0.0f)
	{
		g_pLTClient->CPrint("LTCYCLE camera glide dist=%.0f", vPos.Dist(vTarget));
	}

	LTRotation rRot(0.0f, m_fCamYaw, 0.0f);
	if (bThirdPerson)
	{
		LTVector vDir = vTarget - vPos;
		float fHoriz = sqrtf(vDir.x * vDir.x + vDir.z * vDir.z);
		rRot = LTRotation(atan2f(-vDir.y, fHoriz), atan2f(vDir.x, vDir.z), 0.0f);
	}

	g_pLTClient->SetObjectPosAndRotation(hCamera, &vPos, &rRot);
	if (m_hCanvas)
	{
		g_pLTClient->SetObjectPos(m_hCanvas, &vPos);
	}
}

void CLightCycleClientMgr::ShowRetryQuestion()
{
	if (CLightCycleGame::Instance().OnLocalCrash()) return;

	char szText[256];
	if (!LoadRetailString(kRetryStringId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the retail string %d is missing", kRetryStringId);
		SAFE_STRCPY(szText, "Retry light cycles?");
	}

	MBCreate mb;
	mb.eType = LTMB_YESNO;
	mb.pFn = OnRetryAnswer;
	mb.pData = this;
	g_pInterfaceMgr->ShowMessageBox(szText, &mb, 0, LTTRUE);
}

void CLightCycleClientMgr::OnRetryAnswer(LTBOOL bReturn, void* pData)
{
	CLightCycleClientMgr* pMgr = (CLightCycleClientMgr*)pData;
	if (bReturn || pMgr->m_bRaceSkip)
	{
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_RACE_REPLY);
		cMsg.Writebool(bReturn ? true : false);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
		return;
	}

	// Retail: without a RACETRIGGERNO target, "no" ends the game with "END OF LINE.".
	char szText[256];
	if (!LoadRetailString(kEndOfLineStringId, szText, sizeof(szText)))
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the retail string %d is missing", kEndOfLineStringId);
		SAFE_STRCPY(szText, "END OF LINE.");
	}
	MBCreate mb;
	mb.eType = LTMB_OK;
	mb.pFn = OnEndOfLine;
	mb.pData = pMgr;
	g_pInterfaceMgr->ShowMessageBox(szText, &mb, 0, LTTRUE);
}

void CLightCycleClientMgr::OnEndOfLine(LTBOOL /*bReturn*/, void* /*pData*/)
{
	g_pInterfaceMgr->MissionFailed(kEndOfLineStringId);
}

void CLightCycleClientMgr::CreateCanvas()
{
	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	createStruct.m_ObjectType = OT_CANVAS;
	createStruct.m_Flags = FLAG_VISIBLE | FLAG_FOGDISABLE;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &createStruct.m_Pos);

	m_hCanvas = g_pLTClient->CreateObject(&createStruct);
	if (!m_hCanvas)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cannot create the trail canvas. The trails are not drawn.");
		return;
	}
	g_pLTClient->SetCanvasFn(m_hCanvas, DrawCanvas, this);
	g_pLTClient->SetCanvasRadius(m_hCanvas, 1000000.0f);
}

void CLightCycleClientMgr::DrawCanvas(HLOCALOBJ /*hObj*/, void* pUser)
{
	((CLightCycleClientMgr*)pUser)->Draw(g_pLTClient->GetDrawPrim());
}

void CLightCycleClientMgr::Draw(ILTDrawPrim* pDraw)
{
	HLOCALOBJ hCamera = g_pPlayerMgr->GetCamera();
	if (!pDraw || !hCamera) return;

	pDraw->SetCamera(hCamera);
	pDraw->SetTransformType(DRAWPRIM_TRANSFORM_WORLD);
	pDraw->SetTexture(LTNULL);
	pDraw->SetColorOp(DRAWPRIM_NOCOLOROP);
	pDraw->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
	pDraw->SetZBufferMode(DRAWPRIM_ZRO);
	pDraw->SetAlphaTestMode(DRAWPRIM_NOALPHATEST);
	pDraw->SetCullMode(DRAWPRIM_CULL_NONE);
	pDraw->SetFogEnable(false);

	float fNow = g_pLTClient->GetTime();
	for (uint32 c = 0; c < m_Cyclists.size(); c++)
	{
		DrawTrail(pDraw, m_Cyclists[c]->Trail, m_Cyclists[c]->nColorId, fNow);
	}
	for (uint32 w = 0; w < m_LooseWalls.GetNumWalls(); w++)
	{
		DrawTrail(pDraw, m_LooseWalls.GetWall(w).Trail, m_LooseWalls.GetWall(w).nColorId, fNow);
	}
}

void CLightCycleClientMgr::DrawTrail(ILTDrawPrim* pDraw, const CLightCycleTrail& trail, uint8 nColorId, float fNow)
{
	if (trail.IsEmpty() || trail.IsGone(fNow)) return;

	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(nColorId);
	uint8 r = pColor ? pColor->nRed : 255, g = pColor ? pColor->nGreen : 255, b = pColor ? pColor->nBlue : 255;
	float fHeight = LIGHTCYCLE_WALL_HEIGHT * trail.GetHeightScale(fNow);
	LTVector vUp(0.0f, fHeight, 0.0f);
	LTVector vEdge(0.0f, LTMIN(kTopEdgeHeight, fHeight), 0.0f);

	uint32 nPoints = trail.GetNumPoints();
	for (uint32 i = 0; i < nPoints; i++)
	{
		const LTVector& vA = trail.GetPoint(i);
		const LTVector& vB = (i + 1 < nPoints) ? trail.GetPoint(i + 1) : trail.GetHead();
		if (i + 1 >= nPoints && !trail.HasHead()) break;

		LT_POLYG4 wall;
		SetVert(wall.verts[0], vA, r, g, b, 200);
		SetVert(wall.verts[1], vB, r, g, b, 200);
		SetVert(wall.verts[2], vB + vUp, r, g, b, 110);
		SetVert(wall.verts[3], vA + vUp, r, g, b, 110);
		pDraw->DrawPrim(&wall, 1);

		LT_POLYG4 edge;
		uint8 er = (uint8)LTMIN(255, r + 100), eg = (uint8)LTMIN(255, g + 100), eb = (uint8)LTMIN(255, b + 100);
		SetVert(edge.verts[0], vA + vUp - vEdge, er, eg, eb, 255);
		SetVert(edge.verts[1], vB + vUp - vEdge, er, eg, eb, 255);
		SetVert(edge.verts[2], vB + vUp, er, eg, eb, 255);
		SetVert(edge.verts[3], vA + vUp, er, eg, eb, 255);
		pDraw->DrawPrim(&edge, 1);
	}
}

void CLightCycleClientMgr::HandleMissileFire(ILTMessage_Read* pMsg)
{
	ClientMissile* pMissile = debug_new(ClientMissile);
	pMissile->nId = pMsg->Readuint16();
	pMissile->vPos = pMsg->ReadLTVector() + LTVector(0.0f, kMissileHeight, 0.0f);
	pMissile->vDir = pMsg->ReadLTVector();

	ObjectCreateStruct createStruct;
	INIT_OBJECTCREATESTRUCT(createStruct);
	createStruct.m_ObjectType = OT_NORMAL;
	createStruct.m_Pos = pMissile->vPos;
	createStruct.m_Rotation = LTRotation(pMissile->vDir, LTVector(0.0f, 1.0f, 0.0f));
	pMissile->hObject = g_pLTClient->CreateObject(&createStruct);
	if (pMissile->hObject)
	{
		CLIENTFX_CREATESTRUCT fxInit(kMissileFX, FXFLAG_LOOP, pMissile->hObject);
		g_pClientFXMgr->CreateClientFX(&pMissile->FX, fxInit, LTTRUE);
	}
	g_pClientSoundMgr->PlaySoundFromPos(pMissile->vPos, kMissileFireSound);
	m_Missiles.push_back(pMissile);
}

void CLightCycleClientMgr::RemoveMissile(uint32 i)
{
	ClientMissile* pMissile = m_Missiles[i];
	if (pMissile->FX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&pMissile->FX);
	if (pMissile->hObject) g_pLTClient->RemoveObject(pMissile->hObject);
	debug_delete(pMissile);
	m_Missiles.erase(m_Missiles.begin() + i);
}

void CLightCycleClientMgr::ClearMissiles()
{
	while (!m_Missiles.empty())
	{
		RemoveMissile((uint32)m_Missiles.size() - 1);
	}
}

void CLightCycleClientMgr::HandleMissileEnd(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	LTVector vPoint = pMsg->ReadLTVector() + LTVector(0.0f, kMissileHeight, 0.0f);
	for (uint32 i = 0; i < m_Missiles.size(); i++)
	{
		if (m_Missiles[i]->nId != nId) continue;
		LTRotation rRot(m_Missiles[i]->vDir, LTVector(0.0f, 1.0f, 0.0f));
		CLIENTFX_CREATESTRUCT fxInit(kMissileImpactFX, 0, vPoint, rRot);
		g_pClientFXMgr->CreateClientFX(LTNULL, fxInit, LTTRUE);
		RemoveMissile(i);
		return;
	}
}

void CLightCycleClientMgr::HandleDialog(ILTMessage_Read* pMsg)
{
	uint32 nSound = pMsg->Readuint32();
	bool bLocal = pMsg->Readbool();
	LTVector vPos = pMsg->ReadLTVector();
	float fRadius = pMsg->Readfloat();

	// Retail 0x100131b0: the LCDialog option of the profile stops the light cycle voice lines.
	if (GetConsoleFloat("LCDialog", 1.0f) == 0.0f)
	{
		if (m_bDebug) g_pLTClient->CPrint("LTCYCLE dialog: LCDialog is off, sound %u not played", nSound);
		return;
	}

	char szFile[128] = "";
	g_pClientSoundMgr->GetSoundFilenameFromId("Dialogue", nSound, szFile, sizeof(szFile));
	if (!szFile[0])
	{
		g_pLTClient->CPrint("LTCYCLE dialog: no file for dialogue sound %u", nSound);
		return;
	}
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE dialog: play %s", szFile);
	if (bLocal)
	{
		g_pClientSoundMgr->PlaySoundLocal(szFile, SOUNDPRIORITY_PLAYER_HIGH, 0, SMGR_DEFAULT_VOLUME, 1.0f, SPEECH_SOUND_CLASS);
	}
	else
	{
		g_pClientSoundMgr->PlaySoundFromPos(vPos, szFile, fRadius, SOUNDPRIORITY_PLAYER_HIGH, 0, SMGR_DEFAULT_VOLUME, 1.0f, -1.0f,
			SPEECH_SOUND_CLASS);
	}
}

void CLightCycleClientMgr::StopActiveFX(Cyclist& cyclist)
{
	cyclist.bShield = false;
	if (cyclist.ActiveFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&cyclist.ActiveFX);
}

void CLightCycleClientMgr::StopIntroFX(Cyclist& cyclist)
{
	if (cyclist.IntroFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&cyclist.IntroFX);
	if (cyclist.bRezIn && !cyclist.bLocal && cyclist.hObject)
	{
		g_pCommonLT->SetObjectFlags(cyclist.hObject, OFT_Flags, FLAG_VISIBLE, FLAG_VISIBLE);
	}
	cyclist.bRezIn = false;
	// The callers remove the local model or make a new IntroFX. The local model stays as it is.
	if (cyclist.bLocal)
	{
		m_fLocalHoldLimit = -1.0f;
		m_fCountdownStart = -1.0f;
	}
}

// Retail CSHELL 0x1011c3c0 and 0x1011cb50: the cycle model is hidden and the RiderFX waits for the end of the IntroFX.
void CLightCycleClientMgr::HoldLocalForRezIn()
{
	m_fLocalHoldLimit = g_pLTClient->GetTime() + kLocalHoldMax;
	if (m_RiderFX.IsValid()) g_pClientFXMgr->ShutdownClientFX(&m_RiderFX);
	if (m_hLocalModel) g_pCommonLT->SetObjectFlags(m_hLocalModel, OFT_Flags, 0, FLAG_VISIBLE);

	// Retail CSHELL 0x1011c50e..0x1011c55a: the HUD countdown starts with the IntroFX, if the console variable
	// LCCountdown is absent or 1, and the game is not a circuit.
	HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar("LCCountdown");
	bool bCountdown = !hVar || g_pLTClient->GetVarValueFloat(hVar) == 1.0f;
	if (bCountdown && CLightCycleGame::Instance().GetMode() != kLCGameMode_Circuit)
	{
		m_fCountdownStart = g_pLTClient->GetTime();
	}
}

// Retail CSHELL 0x1011cbc9..0x1011cdd3: at the end of the IntroFX the cycle shows, its RiderFX starts and it may move.
void CLightCycleClientMgr::ReleaseLocalAfterRezIn()
{
	m_fLocalHoldLimit = -1.0f;
	m_fCountdownStart = -1.0f;
	if (m_hLocalModel) g_pCommonLT->SetObjectFlags(m_hLocalModel, OFT_Flags, FLAG_VISIBLE, FLAG_VISIBLE);
	CreateRiderFX();
}

void CLightCycleClientMgr::HandleRezIn(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	Cyclist* pCyclist = FindCyclistById(nId);
	if (!pCyclist)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: rez-in of an unknown cyclist %d", (int)nId);
		return;
	}
	StopIntroFX(*pCyclist);
	pCyclist->bRezIn = true;
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(pCyclist->nColorId);
	// Retail puts the IntroFX of the player on the object of the move manager (CSHELL 0x1011c4a2).
	HOBJECT hParent = pCyclist->bLocal ? g_pPlayerMgr->GetMoveMgr()->GetObject() : pCyclist->hObject;
	if (pColor && pColor->szIntroFX[0] && hParent)
	{
		CLIENTFX_CREATESTRUCT fxInit(pColor->szIntroFX, 0, hParent);
		g_pClientFXMgr->CreateClientFX(&pCyclist->IntroFX, fxInit, LTTRUE);
	}
	if (!pCyclist->IntroFX.IsValid())
	{
		g_pLTClient->CPrint("LightCycleClientMgr: cyclist %d has no IntroFX to play. It rides at once.", (int)nId);
	}
	else if (pCyclist->bLocal)
	{
		HoldLocalForRezIn();
	}
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE client: %s %d rezzes in, FX %s t=%.2f", pCyclist->bLocal ? "player" : "rider", (int)nId,
		pColor ? pColor->szIntroFX : "?", g_pLTClient->GetTime());
}

// Retail clients send MID_LIGHT_CYCLE_INFO sub id 15 at the end of the IntroFX: CSHELL 0x1012c26a for a rider,
// 0x1011cbf0 for the player. The retail rider rides after it (OBJECT.LTO 0x10002086).
void CLightCycleClientMgr::UpdateRezIn()
{
	for (uint32 i = 0; i < m_Cyclists.size(); i++)
	{
		Cyclist* pCyclist = m_Cyclists[i];
		if (pCyclist->bLocal && pCyclist->bRezIn && IsLocalHeld() && g_pLTClient->GetTime() >= m_fLocalHoldLimit)
		{
			g_pLTClient->CPrint("LightCycleClientMgr: the IntroFX of the player lasts more than %.0f s. The player rides now.", kLocalHoldMax);
			g_pClientFXMgr->ShutdownClientFX(&pCyclist->IntroFX);
		}
		if (!pCyclist->bRezIn) continue;
		// Retail CSHELL 0x1012c1ed hides the rider object in each frame of its IntroFX.
		if (pCyclist->IntroFX.IsValid())
		{
			if (!pCyclist->bLocal && pCyclist->hObject) g_pCommonLT->SetObjectFlags(pCyclist->hObject, OFT_Flags, 0, FLAG_VISIBLE);
			continue;
		}
		pCyclist->bRezIn = false;
		uint32 nHiddenFlags = 0;
		if (pCyclist->bLocal)
		{
			ReleaseLocalAfterRezIn();
		}
		else if (pCyclist->hObject)
		{
			g_pCommonLT->GetObjectFlags(pCyclist->hObject, OFT_Flags, nHiddenFlags);
			g_pCommonLT->SetObjectFlags(pCyclist->hObject, OFT_Flags, FLAG_VISIBLE, FLAG_VISIBLE);
		}
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
		cMsg.Writeuint8(LCI_REZ_IN_DONE);
		cMsg.Writeuint16(pCyclist->nId);
		g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
		if (m_bDebug) g_pLTClient->CPrint("LTCYCLE client: %s %d rez-in done t=%.2f, visible before the end %d", pCyclist->bLocal ? "player" : "rider",
			(int)pCyclist->nId, g_pLTClient->GetTime(), pCyclist->bLocal ? -1 : ((nHiddenFlags & FLAG_VISIBLE) ? 1 : 0));
	}
}

// Retail CSHELL 0x10014a40 plays WORLDS_lcpowerup_<name>_active on the cycle that uses a powerup.
void CLightCycleClientMgr::HandleCyclePowerup(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	uint8 nType = pMsg->Readuint8();
	Cyclist* pCyclist = FindCyclistById(nId);
	// The local cycle plays its FX when the player uses the powerup.
	if (!pCyclist || pCyclist->bLocal || pCyclist->bCrashed || !pCyclist->hObject || nType >= kLCPowerup_Count) return;

	StopActiveFX(*pCyclist);
	pCyclist->bShield = nType == kLCPowerup_Shield;
	char szFX[64];
	LTSNPrintF(szFX, sizeof(szFX), "WORLDS_LCPowerup_%s_active", g_aszLCPowerupNames[nType]);
	CLIENTFX_CREATESTRUCT fxInit(szFX, nType == kLCPowerup_Shield ? FXFLAG_LOOP : 0, pCyclist->hObject);
	g_pClientFXMgr->CreateClientFX(&pCyclist->ActiveFX, fxInit, LTTRUE);
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE client: rider %d uses %s, FX %s", (int)nId, g_aszLCPowerupNames[nType], szFX);
}

void CLightCycleClientMgr::HandleShieldOff(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	Cyclist* pCyclist = FindCyclistById(nId);
	if (!pCyclist || pCyclist->bLocal) return;
	StopActiveFX(*pCyclist);
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE client: the shield of rider %d is gone", (int)nId);
}

void CLightCycleClientMgr::NewTrailPiece(Cyclist& cyclist)
{
	cyclist.nTrailPiece = m_nNextPiece++;
	m_LooseWalls.Disown((int32)cyclist.nId);
}

void CLightCycleClientMgr::SeverOwned(Cyclist& cyclist, const std::vector<LTVector>& cut)
{
	m_LooseWalls.AddSevered(cyclist.nColorId, cut, g_pLTClient->GetTime(), (int32)cyclist.nId, cyclist.nTrailPiece);
	cyclist.nTrailPiece = m_nNextPiece++;
}

void CLightCycleClientMgr::HandleSever(ILTMessage_Read* pMsg)
{
	uint16 nId = pMsg->Readuint16();
	LTVector vPoint = pMsg->ReadLTVector();
	for (uint32 i = 0; i < m_LocalSevers.size(); i++)
	{
		if (m_LocalSevers[i].nId == nId && m_LocalSevers[i].vPoint.DistSqr(vPoint) < 1.0f)
		{
			m_LocalSevers.erase(m_LocalSevers.begin() + i);
			return;
		}
	}
	Cyclist* pCyclist = FindCyclistById(nId);
	if (!pCyclist) return;

	std::vector<LTVector> cut;
	if (pCyclist->Trail.SeverAt(vPoint, cut)) SeverOwned(*pCyclist, cut);
}

void CLightCycleClientMgr::UpdateMissiles(float fFrameTime)
{
	float fSpeed = CLightCycleButeMgr::Instance()->GetGlobals().fMissileSpeed;
	for (uint32 i = 0; i < m_Missiles.size(); i++)
	{
		ClientMissile* pMissile = m_Missiles[i];
		pMissile->vPos += pMissile->vDir * (fSpeed * fFrameTime);
		if (pMissile->hObject) g_pLTClient->SetObjectPos(pMissile->hObject, &pMissile->vPos);
	}
}

void CLightCycleClientMgr::ToggleManualCamera()
{
	bool bManual = GetConsoleFloat("LCManualCam", 0.0f) == 0.0f;
	WriteConsoleFloat("LCManualCam", bManual ? 1.0f : 0.0f);
	m_fCamPitchOffset = 0.0f;
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE camera manual %d", (int)bManual);

	// Retail 0x1009cbb7 keeps this toggle in the profile too.
	SaveCameraToProfile();
}

void CLightCycleClientMgr::ToggleCameraView()
{
	bool bThirdPerson = GetConsoleFloat("LCThirdPersonCam", 1.0f) == 0.0f;
	WriteConsoleFloat("LCThirdPersonCam", bThirdPerson ? 1.0f : 0.0f);
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE camera third person %d", (int)bThirdPerson);

	// Retail 0x1009cb8e keeps this toggle in the profile.
	SaveCameraToProfile();
}

// Retail (OBJECT.LTO 0x10066f31, 0x100bb26f, 0x100bcd60): the rider gets the dims (4, h, 4), with h the
// animation height of the cycle model. The cycle passes under the low planes of the levels (m06-03).
void CLightCycleClientMgr::SetRiderDims()
{
	LTVector vAnimDims(0.0f, 0.0f, 0.0f);
	if (g_pCommonLT->GetModelAnimUserDims(m_hLocalModel, &vAnimDims, g_pLTClient->GetModelAnimation(m_hLocalModel)) != LT_OK || vAnimDims.y <= 0.0f)
	{
		g_pLTClient->CPrint("LightCycleClientMgr: the cycle model has no animation dims. The rider keeps the dims of the player.");
		return;
	}

	LTVector vDims(LIGHTCYCLE_PLAYER_SIZE, vAnimDims.y, LIGHTCYCLE_PLAYER_SIZE);
	g_pPlayerMgr->GetMoveMgr()->SetDimsOverride(&vDims);
	// The server object must match: a taller server box sinks into the floor, its moves fail and it touches no trigger.
	SendPoint(LCI_RIDER_DIMS, vDims);
	if (m_bDebug) g_pLTClient->CPrint("LTCYCLE local rider dims (%.1f %.1f %.1f)", vDims.x, vDims.y, vDims.z);
}
