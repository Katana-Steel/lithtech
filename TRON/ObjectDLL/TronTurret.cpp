#include "StdAfx.h"
#include "TronTurret.h"
#include "PropTypeMgr.h"
#include "WeaponMgr.h"
#include "Weapon.h"
#include "WeaponFireInfo.h"
#include "ParsedMsg.h"
#include "ServerUtilities.h"
#include "ServerSoundMgr.h"
#include "AIStimulusMgr.h"
#include "ObjectRelationMgr.h"
#include "AISenseRecorderAbstract.h"

LINKFROM_MODULE( TronTurret );

// Retail values (OBJECT.LTO, class TronTurret).
#define TURRET_DEFAULT_WEAPON		"TankGun"
#define TURRET_PLAYER_TARGET		"player"
#define TURRET_UPDATE_PERIOD		0.01f
#define TURRET_HOME_YAW				0.01f
#define TURRET_EYE_DISTANCE			228.0f
#define TURRET_FIRE_FX				"Tank_Blast"
#define TURRET_SOUND_LOOP			"chars\\snd\\tanks\\loop_turret.wav"
#define TURRET_SOUND_START			"chars\\snd\\tanks\\start_turret.wav"
#define TURRET_SOUND_STOP			"chars\\snd\\tanks\\stop_turret.wav"
#define TURRET_SOUND_FIRE			"chars\\snd\\tanks\\fire.wav"
#define TURRET_SOUND_RADIUS			3000.0f
#define TURRET_FIRE_SOUND_RADIUS	10000.0f

namespace
{
	bool TurretDebug()
	{
		static const bool s_bDebug = getenv("LT_DEBUG_TURRET") != NULL;
		return s_bDebug;
	}

	LTRotation YawRotation(LTFLOAT fYaw)
	{
		return LTRotation(LTVector(0.0f, 1.0f, 0.0f), fYaw);
	}
}

BEGIN_CLASS(TronTurret)
	ADD_STRINGPROP_FLAG(Filename, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(Skin, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(DestroyedFilename, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(DestroyedSkin, "", PF_HIDDEN)
	ADD_REALPROP_FLAG(FOV, 45.0f, PF_HIDDEN)
	ADD_REALPROP_FLAG(VisualRange, 1000.0f, PF_HIDDEN)
	ADD_STRINGPROP_FLAG(PropType, "Turret", PF_STATICLIST)
	ADD_STRINGPROP(Target, TURRET_PLAYER_TARGET)
	ADD_REALPROP(ViewFOV, 180.0f)
	ADD_REALPROP(FireFOV, 5.0f)
	ADD_REALPROP(TurnRate, 10.0f)
	ADD_LONGINTPROP(RateOfFire, 5)
	ADD_STRINGPROP(Alignment, "TronTurret")
	ADD_REALPROP_FLAG(SpotRange, 10000.0f, PF_RADIUS)
	ADD_REALPROP_FLAG(IgnoreDist, 500.0f, PF_RADIUS)
	ADD_STRINGPROP_FLAG(Parent, "", PF_OBJECTLINK)
	ADD_STRINGPROP(ParentSocket, "")
	ADD_STRINGPROP(FireSocket, "FireSocket1")
	ADD_STRINGPROP(SensingSocket, "FireSocket1")
	ADD_BOOLPROP(ON, LTTRUE)
	ADD_STRINGPROP(Weapon, TURRET_DEFAULT_WEAPON)
END_CLASS_DEFAULT(TronTurret, CScanner, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(TronTurret)
	CMDMGR_ADD_MSG(ON, 1, NULL, "ON")
	CMDMGR_ADD_MSG(OFF, 1, NULL, "OFF")
	CMDMGR_ADD_MSG(TARGET, -1, NULL, "TARGET <object|player>")
CMDMGR_END_REGISTER_CLASS(TronTurret, CScanner)

TronTurret::TronTurret() : CScanner()
{
	m_eState = kState_Idle;
	m_eLastState = kState_Idle;
	m_fLastUpdateTime = 0.0f;
	m_fNextShotTime = 0.0f;
	m_hParentSocket = INVALID_MODEL_SOCKET;
	m_bParentSocket = false;
	m_vHomePos.Init();
	m_rHome.Init();
	m_fYaw = 0.0f;
	m_fTurnRate = 1.0f;
	m_nRateOfFire = 1;
	m_bOn = true;
	m_fFireFOV = 0.02f;
	m_hSensingSocket = INVALID_MODEL_SOCKET;
	m_bSensingSocket = false;
	m_hFireSocket = INVALID_MODEL_SOCKET;
	m_bFireSocket = false;
	m_vEyePos.Init();
	m_tFire.m_Pos.Init();
	m_tFire.m_Rot.Init();
	m_tFire.m_Scale.Init(1.0f, 1.0f, 1.0f);
	m_bNamedTarget = false;
	m_sWeapon = TURRET_DEFAULT_WEAPON;
	m_hLoopSound = LTNULL;
	m_hStartSound = LTNULL;
	m_hStopSound = LTNULL;
	m_dwSenses = kSense_SeeEnemy;
	m_fSenseUpdateRate = TURRET_UPDATE_PERIOD;
}

TronTurret::~TronTurret()
{
	KillSound(m_hLoopSound);
	KillSound(m_hStartSound);
	KillSound(m_hStopSound);
}

uint32 TronTurret::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadTurretProps((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			if (fData != INITIALUPDATE_SAVEGAME)
			{
				g_pLTServer->GetObjectPos(m_hObject, &m_vHomePos);
				g_pLTServer->GetObjectRotation(m_hObject, &m_rHome);
				m_vEyePos = m_vHomePos;
				m_fYaw = 0.0f;
				m_fLastUpdateTime = g_pLTServer->GetTime();
				m_fNextShotTime = g_pLTServer->GetTime() + (m_nRateOfFire ? 60.0f / m_nRateOfFire : 0.0f);
				// As retail: sensing starts with an ON message, not with the ON property.
				EnableSensing(LTFALSE);
			}
			SetNextUpdate(TURRET_UPDATE_PERIOD);
			return dwRet;
		}

		case MID_ALLOBJECTSCREATED:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			AllObjectsCreated();
			return dwRet;
		}

		case MID_ACTIVATING:
		case MID_DEACTIVATING:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			if (!m_bOn)
				EnableSensing(LTFALSE);
			return dwRet;
		}

		case MID_UPDATE:
		{
			Update();
			return CScanner::EngineMessageFn(messageID, pData, fData);
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			Save((ILTMessage_Write*)pData);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			Load((ILTMessage_Read*)pData);
			return dwRet;
		}

		default: break;
	}

	return CScanner::EngineMessageFn(messageID, pData, fData);
}

void TronTurret::ReadTurretProps(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	std::string sPropType;

	if (g_pLTServer->GetPropGeneric("PropType", &genProp) == LT_OK)
		sPropType = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("ViewFOV", &genProp) == LT_OK)
		m_fFOV = (LTFLOAT)cos(DEG2RAD(genProp.m_Float) * 0.5f);
	if (g_pLTServer->GetPropGeneric("TurnRate", &genProp) == LT_OK)
		m_fTurnRate = DEG2RAD(genProp.m_Float);
	if (g_pLTServer->GetPropGeneric("SpotRange", &genProp) == LT_OK)
	{
		m_fVisualRange = genProp.m_Float;
		m_fVisualRangeSqr = m_fVisualRange * m_fVisualRange;
	}
	// The worlds store this long property as float bits (1103626240 = 25.0).
	if (g_pLTServer->GetPropGeneric("RateOfFire", &genProp) == LT_OK)
		m_nRateOfFire = (uint8)genProp.m_Long;
	if (g_pLTServer->GetPropGeneric("ON", &genProp) == LT_OK)
		m_bOn = !!genProp.m_Bool;
	if (g_pLTServer->GetPropGeneric("FireFOV", &genProp) == LT_OK)
		m_fFireFOV = (LTFLOAT)cos(DEG2RAD(genProp.m_Float));
	if (g_pLTServer->GetPropGeneric("Parent", &genProp) == LT_OK)
		m_sParent = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("ParentSocket", &genProp) == LT_OK)
		m_sParentSocket = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("SensingSocket", &genProp) == LT_OK)
		m_sSensingSocket = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("FireSocket", &genProp) == LT_OK)
		m_sFireSocket = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("Target", &genProp) == LT_OK)
		m_sTarget = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("Weapon", &genProp) == LT_OK && genProp.m_String[0])
		m_sWeapon = genProp.m_String;

	PROPTYPE* pPropType = g_pPropTypeMgr->GetPropType(const_cast<char*>(sPropType.c_str()));
	if (!pPropType || pPropType->sFilename.empty())
	{
		g_pLTServer->CPrint("TronTurret %s: no prop type %s. The turret has no model.", pStruct->m_Name, sPropType.c_str());
		return;
	}
	pStruct->m_ObjectType = OT_MODEL;
	pPropType->SetupModel(pStruct);
}

bool TronTurret::Setup()
{
	// Retail TronTurret is not a destructible object.
	m_damage.SetCanDamage(LTFALSE);
	m_damage.SetNeverDestroy(LTTRUE);
	return CScanner::Setup();
}

void TronTurret::AllObjectsCreated()
{
	const WEAPON* pWeaponData = g_pWeaponMgr->GetWeapon(m_sWeapon.c_str());
	if (pWeaponData)
	{
		m_Weapons.Init(m_hObject);
		m_Weapons.ObtainWeapon(pWeaponData->nId);
		m_Weapons.ChangeWeapon(pWeaponData->nId);
		if (CWeapon* pWeapon = m_Weapons.GetCurWeapon())
			m_Weapons.SetAmmo(pWeapon->GetAmmoId());
	}
	else
	{
		g_pLTServer->CPrint("TronTurret %s: no weapon %s. The turret does not fire.", GetObjectName(m_hObject), m_sWeapon.c_str());
	}

	if (!m_sParent.empty())
	{
		ObjArray<HOBJECT, MAX_OBJECT_ARRAY_SIZE> objArray;
		g_pLTServer->FindNamedObjects(m_sParent.c_str(), objArray);
		if (objArray.NumObjects() == 1)
		{
			m_hParent = objArray.GetObject(0);
			m_bParentSocket = g_pModelLT->GetSocket(m_hParent, m_sParentSocket.c_str(), m_hParentSocket) == LT_OK;
		}
		else
		{
			g_pLTServer->CPrint("TronTurret %s: %d objects named %s. The turret has no parent.",
				GetObjectName(m_hObject), (int)objArray.NumObjects(), m_sParent.c_str());
		}
	}

	m_bSensingSocket = g_pModelLT->GetSocket(m_hObject, m_sSensingSocket.c_str(), m_hSensingSocket) == LT_OK;
	m_bFireSocket = g_pModelLT->GetSocket(m_hObject, m_sFireSocket.c_str(), m_hFireSocket) == LT_OK;

	if (!m_sTarget.empty() && stricmp(m_sTarget.c_str(), TURRET_PLAYER_TARGET) != 0)
	{
		HOBJECT hTarget = LTNULL;
		if (FindNamedObject(m_sTarget.c_str(), hTarget) == LT_OK && hTarget)
		{
			m_hNamedTarget = hTarget;
			m_bNamedTarget = true;
		}
		else
		{
			g_pLTServer->CPrint("TronTurret %s: no target %s. The turret looks for the player.", GetObjectName(m_hObject), m_sTarget.c_str());
		}
	}
}

void TronTurret::GetBasePose(LTVector &vPos, LTRotation &rRot) const
{
	if (m_hParent && m_bParentSocket)
	{
		LTransform tSocket;
		if (g_pModelLT->GetSocketTransform(m_hParent, m_hParentSocket, tSocket, true) == LT_OK)
		{
			vPos = tSocket.m_Pos;
			rRot = tSocket.m_Rot;
			return;
		}
	}
	if (m_hParent)
	{
		LTVector vDims;
		g_pLTServer->GetObjectPos(m_hParent, &vPos);
		g_pLTServer->GetObjectRotation(m_hParent, &rRot);
		g_pPhysicsLT->GetObjectDims(m_hParent, &vDims);
		vPos.y += vDims.y;
		return;
	}
	vPos = m_vHomePos;
	rRot = m_rHome;
}

void TronTurret::Update()
{
	if (m_bNamedTarget && !m_hNamedTarget)
		m_bNamedTarget = false;

	LTVector vBasePos;
	LTRotation rBase;
	GetBasePose(vBasePos, rBase);

	if (m_bSensingSocket)
	{
		LTransform tSensing;
		if (g_pModelLT->GetSocketTransform(m_hObject, m_hSensingSocket, tSensing, true) == LT_OK)
			m_vEyePos = tSensing.m_Pos;
	}
	else
	{
		m_vEyePos = vBasePos + rBase.Forward() * TURRET_EYE_DISTANCE;
	}
	m_vScannerPos = m_vEyePos;

	if (m_bFireSocket)
	{
		if (g_pModelLT->GetSocketTransform(m_hObject, m_hFireSocket, m_tFire, true) != LT_OK)
			m_tFire.m_Pos = m_vEyePos;
	}
	else
	{
		m_tFire.m_Pos = m_vEyePos;
		g_pLTServer->GetObjectRotation(m_hObject, &m_tFire.m_Rot);
	}

	if (m_bOn)
	{
		UpdateTarget();
		m_eState = m_hTarget ? kState_Turning : kState_Idle;
	}

	const LTRotation rTurret = YawRotation(m_fYaw) * rBase;
	const LTVector vForward = rTurret.Forward();

	if (m_bOn && m_hTarget)
	{
		LTVector vTargetPos;
		g_pLTServer->GetObjectPos(m_hTarget, &vTargetPos);
		LTVector vDelta = vTargetPos - m_tFire.m_Pos;
		const LTFLOAT fLength = vDelta.Mag();
		// As retail: the direction is flat, but divided by the 3D length.
		const LTVector vDir = fLength > 0.0f ? LTVector(vDelta.x, 0.0f, vDelta.z) / fLength : LTVector(0.0f, 0.0f, 0.0f);

		if (vForward.Dot(vDir) >= m_fFireFOV)
		{
			m_eState = kState_Aligned;
			if (g_pLTServer->GetTime() > m_fNextShotTime && Fire())
				m_fNextShotTime = g_pLTServer->GetTime() + (m_nRateOfFire ? 60.0f / m_nRateOfFire : 0.0f);
		}
		else
		{
			m_fYaw += TurnStep(rTurret, vDir);
		}
	}
	else
	{
		m_eState = kState_Returning;
		m_fYaw += TurnStep(rTurret, rBase.Forward());
		if (fabsf(m_fYaw) < TURRET_HOME_YAW)
			m_eState = kState_Idle;
	}

	const LTRotation rNew = YawRotation(m_fYaw) * rBase;
	g_pLTServer->SetObjectPos(m_hObject, &vBasePos);
	g_pLTServer->SetObjectRotation(m_hObject, &rNew);

	UpdateSounds(vBasePos);

	if (TurretDebug() && m_eState != m_eLastState)
		g_pLTServer->CPrint("TronTurret %s: state %d -> %d", GetObjectName(m_hObject), (int)m_eLastState, (int)m_eState);

	m_eLastState = m_eState;
	m_fLastUpdateTime = g_pLTServer->GetTime();
	SetNextUpdate(TURRET_UPDATE_PERIOD);
}

void TronTurret::UpdateTarget()
{
	if (!m_bNamedTarget)
	{
		m_hTarget = m_hStimulus;
		return;
	}
	m_hTarget = CanSeeObject(DefaultFilterFn, m_hNamedTarget) ? (HOBJECT)m_hNamedTarget : LTNULL;
}

LTBOOL TronTurret::HandleSenseRecord(CAIStimulusRecord* pStimulusRecord, uint32 nCycle)
{
	// As retail: the sensed target stays until a sense test fails. There is no timeout.
	LTBOOL bSeen = CScanner::HandleSenseRecord(pStimulusRecord, nCycle);
	if (bSeen && m_bNamedTarget && m_hStimulus != m_hNamedTarget)
	{
		m_hStimulus = LTNULL;
		return LTFALSE;
	}
	return bSeen;
}

LTFLOAT TronTurret::TurnStep(const LTRotation &rRot, const LTVector &vDir) const
{
	const LTFLOAT fStep = (g_pLTServer->GetTime() - m_fLastUpdateTime) * m_fTurnRate;
	const LTFLOAT fAngle = (LTFLOAT)acos(LTCLAMP(rRot.Forward().Dot(vDir), -1.0f, 1.0f));
	if (fAngle < fStep)
		return 0.0f;
	// A positive yaw turns toward the right vector.
	return rRot.Right().Dot(vDir) >= 0.0f ? fStep : -fStep;
}

bool TronTurret::Fire()
{
	CWeapon* pWeapon = m_Weapons.GetCurWeapon();
	if (!pWeapon || !m_hTarget)
		return false;

	LTVector vTargetPos;
	g_pLTServer->GetObjectPos(m_hTarget, &vTargetPos);

	WeaponFireInfo fireInfo;
	fireInfo.hFiredFrom = m_hObject;
	fireInfo.hTestObj = m_hTarget;
	fireInfo.vPath = vTargetPos - m_tFire.m_Pos;
	fireInfo.vPath.Normalize();
	fireInfo.vFirePos = m_tFire.m_Pos;
	fireInfo.vFlashPos = m_tFire.m_Pos;
	fireInfo.nFireTimestamp = static_cast<uint32>(g_pLTServer->GetTime() * 1000.0f);
	const WeaponState eState = pWeapon->Fire(fireInfo);

	if (TurretDebug())
		g_pLTServer->CPrint("TronTurret %s: fire at %s, result %d", GetObjectName(m_hObject), m_bNamedTarget ? "named target" : "sensed target", (int)eState);
	if (eState != W_FIRED)
		return false;

	PlayClientFX(const_cast<char*>(TURRET_FIRE_FX), LTNULL, &m_tFire.m_Pos, &m_tFire.m_Rot, 0);
	g_pServerSoundMgr->PlaySoundFromObject(m_hObject, TURRET_SOUND_FIRE, TURRET_FIRE_SOUND_RADIUS, SOUNDPRIORITY_MISC_MEDIUM);
	return true;
}

bool TronTurret::IsSoundDone(HLTSOUND hSound) const
{
	bool bDone = true;
	if (hSound && g_pLTServer->SoundMgr()->IsSoundDone(hSound, bDone) != LT_OK)
		bDone = true;
	return bDone;
}

void TronTurret::KillSound(HLTSOUND &hSound)
{
	if (hSound)
		g_pLTServer->SoundMgr()->KillSound(hSound);
	hSound = LTNULL;
}

void TronTurret::UpdateSounds(const LTVector &vBasePos)
{
	if (m_eState == kState_Turning && m_eLastState != kState_Turning)
	{
		KillSound(m_hLoopSound);
		if (m_hStartSound && IsSoundDone(m_hStartSound))
			KillSound(m_hStartSound);
		if (!m_hStartSound)
			m_hStartSound = g_pServerSoundMgr->PlaySoundFromPos(vBasePos, TURRET_SOUND_START, TURRET_SOUND_RADIUS,
				SOUNDPRIORITY_MISC_LOW, PLAYSOUND_GETHANDLE | PLAYSOUND_TIME);
	}
	else if (m_eState != kState_Turning && m_eState != m_eLastState)
	{
		KillSound(m_hStartSound);
		KillSound(m_hLoopSound);
		if (m_hStopSound && IsSoundDone(m_hStopSound))
			KillSound(m_hStopSound);
		if (!m_hStopSound)
			m_hStopSound = g_pServerSoundMgr->PlaySoundFromPos(vBasePos, TURRET_SOUND_STOP, TURRET_SOUND_RADIUS,
				SOUNDPRIORITY_MISC_LOW, PLAYSOUND_GETHANDLE | PLAYSOUND_TIME);
	}
	else if (m_eState == m_eLastState && (m_eState == kState_Turning || m_eState == kState_Returning) && !m_hLoopSound &&
		IsSoundDone(m_hStartSound))
	{
		KillSound(m_hStartSound);
		m_hLoopSound = g_pServerSoundMgr->PlaySoundFromObject(m_hObject, TURRET_SOUND_LOOP, TURRET_SOUND_RADIUS,
			SOUNDPRIORITY_MISC_LOW, PLAYSOUND_GETHANDLE | PLAYSOUND_LOOP);
	}
}

void TronTurret::SetSensing(bool bOn)
{
	EnableSensing(bOn ? LTTRUE : LTFALSE);
	if (bOn)
		SetNextSenseUpdate(g_pLTServer->GetTime() + TURRET_UPDATE_PERIOD);
}

bool TronTurret::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_On("ON");
	static CParsedMsg::CToken s_cTok_Off("OFF");
	static CParsedMsg::CToken s_cTok_Target("TARGET");

	// As retail: the turret handles only these messages, and never passes a message to its base class.
	if (cMsg.GetArg(0) == s_cTok_On)
	{
		m_bOn = true;
		SetSensing(true);
		SetNextUpdate(TURRET_UPDATE_PERIOD);
	}
	else if (cMsg.GetArg(0) == s_cTok_Off)
	{
		m_bOn = false;
		m_eState = kState_Idle;
		SetSensing(false);
		SetNextUpdate(TURRET_UPDATE_PERIOD);
	}
	else if (cMsg.GetArg(0) == s_cTok_Target)
	{
		if (cMsg.GetArgCount() < 2)
		{
			g_pLTServer->CPrint("TronTurret %s: TARGET needs an object name.", GetObjectName(m_hObject));
		}
		else if (stricmp(cMsg.GetArg(1), TURRET_PLAYER_TARGET) == 0)
		{
			m_bNamedTarget = false;
		}
		else
		{
			HOBJECT hTarget = LTNULL;
			if (FindNamedObject(cMsg.GetArg(1), hTarget) == LT_OK && hTarget)
			{
				m_hNamedTarget = hTarget;
				m_bNamedTarget = true;
			}
			else
			{
				g_pLTServer->CPrint("TronTurret %s: no target %s.", GetObjectName(m_hObject), cMsg.GetArg(1).c_str());
			}
		}
	}
	else
	{
		return false;
	}
	return true;
}

void TronTurret::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint8((uint8)m_eState);
	pMsg->Writeuint8((uint8)m_eLastState);
	SAVE_TIME(m_fLastUpdateTime);
	SAVE_TIME(m_fNextShotTime);
	pMsg->WriteObject(m_hParent);
	pMsg->WriteString(m_sParentSocket.c_str());
	pMsg->WriteString(m_sSensingSocket.c_str());
	pMsg->WriteString(m_sFireSocket.c_str());
	pMsg->WriteString(m_sWeapon.c_str());
	pMsg->WriteLTVector(m_vHomePos);
	pMsg->WriteLTRotation(m_rHome);
	pMsg->Writefloat(m_fYaw);
	pMsg->Writefloat(m_fTurnRate);
	pMsg->Writeuint8(m_nRateOfFire);
	pMsg->Writebool(m_bOn);
	pMsg->Writefloat(m_fFireFOV);
	pMsg->Writebool(m_bNamedTarget);
	pMsg->WriteObject(m_hNamedTarget);
	pMsg->WriteObject(m_hTarget);
}

void TronTurret::Load(ILTMessage_Read *pMsg)
{
	char szBuf[256];

	m_eState = (State)pMsg->Readuint8();
	m_eLastState = (State)pMsg->Readuint8();
	LOAD_TIME(m_fLastUpdateTime);
	LOAD_TIME(m_fNextShotTime);
	m_hParent = pMsg->ReadObject();
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sParentSocket = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sSensingSocket = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sFireSocket = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sWeapon = szBuf;
	m_vHomePos = pMsg->ReadLTVector();
	m_rHome = pMsg->ReadLTRotation();
	m_fYaw = pMsg->Readfloat();
	m_fTurnRate = pMsg->Readfloat();
	m_nRateOfFire = pMsg->Readuint8();
	m_bOn = pMsg->Readbool();
	m_fFireFOV = pMsg->Readfloat();
	m_bNamedTarget = pMsg->Readbool();
	m_hNamedTarget = pMsg->ReadObject();
	m_hTarget = pMsg->ReadObject();

	m_hLoopSound = LTNULL;
	m_hStartSound = LTNULL;
	m_hStopSound = LTNULL;

	// Sockets are handles of the model: get them again.
	m_bParentSocket = m_hParent && g_pModelLT->GetSocket(m_hParent, m_sParentSocket.c_str(), m_hParentSocket) == LT_OK;
	m_bSensingSocket = g_pModelLT->GetSocket(m_hObject, m_sSensingSocket.c_str(), m_hSensingSocket) == LT_OK;
	m_bFireSocket = g_pModelLT->GetSocket(m_hObject, m_sFireSocket.c_str(), m_hFireSocket) == LT_OK;

	if (const WEAPON* pWeaponData = g_pWeaponMgr->GetWeapon(m_sWeapon.c_str()))
	{
		m_Weapons.Init(m_hObject);
		m_Weapons.ObtainWeapon(pWeaponData->nId);
		m_Weapons.ChangeWeapon(pWeaponData->nId);
		if (CWeapon* pWeapon = m_Weapons.GetCurWeapon())
			m_Weapons.SetAmmo(pWeapon->GetAmmoId());
	}
}
