#include "StdAfx.h"
#include "Finder.h"
#include "PropTypeMgr.h"
#include "WeaponMgr.h"
#include "Weapon.h"
#include "Explosion.h"
#include "CommandMgr.h"
#include "ParsedMsg.h"
#include "ServerUtilities.h"
#include "AIStimulusMgr.h"
#include "TestBotServer.h"
#include "TestBotThreats.h"
#include "AIUtils.h"
#include "AISenseRecorderAbstract.h"
#include "WeaponFireInfo.h"
#include "ObjectMsgs.h"
#include <algorithm>

LINKFROM_MODULE( Finder );

// Retail values (OBJECT.LTO, class Finder).
#define FINDER_DEFAULT_TYPE			"IC_Finder"
#define FINDER_EXPLOSION_AMMO		"FinderExplosionAmmo"
#define FINDER_NO_WEAPON			"NoWeapon"
#define FINDER_MAX_LINGER_ANGLE		150.0f
#define FINDER_ALIGNED_ANGLE		1e-11f
#define FINDER_LINGER_RETURN_DOT	0.9f
#define FINDER_AIM_HEIGHT			0.66f
// Retail stores an absolute time as the duration of a 10 s timer, so a target stays known for about 5 s.
#define FINDER_TARGET_MEMORY		5.0f

namespace
{
	struct FinderWeaponType
	{
		const char* pszType;
		const char* pszWeapon;
	};

	const FinderWeaponType s_aWeaponTypes[] =
	{
		{ "IC_Finder",			"FinderWeapon" },
		{ "IC_Finder_Internet",	"FinderWeaponBlue" },
		{ "IC_Finder_AlansPC",	"FinderWeaponGreen" },
		{ "IC_Finder_Fcon",		"FinderWeaponPurple" },
	};

	bool FinderDebug()
	{
		static const bool s_bDebug = getenv("LT_DEBUG_FINDER") != NULL;
		return s_bDebug;
	}

	LTVector Flatten(LTVector vDir)
	{
		vDir.y = 0.0f;
		if (vDir.MagSqr() > 0.0f)
			vDir.Normalize();
		return vDir;
	}

	LTVector RotateYaw(const LTVector &vDir, LTFLOAT fAngle)
	{
		const LTFLOAT fCos = (LTFLOAT)cos(fAngle);
		const LTFLOAT fSin = (LTFLOAT)sin(fAngle);
		return LTVector(vDir.x * fCos + vDir.z * fSin, vDir.y, vDir.z * fCos - vDir.x * fSin);
	}
}

BEGIN_CLASS(Finder)
	ADD_STRINGPROP_FLAG(Filename, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(Skin, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(DestroyedFilename, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(DestroyedSkin, "", PF_HIDDEN)
	ADD_STRINGPROP_FLAG(Type, FINDER_DEFAULT_TYPE, PF_STATICLIST | PF_DIMS | PF_LOCALDIMS)
	ADD_VECTORPROP_VAL_FLAG(Dims, 24.0f, 53.0f, 24.0f, PF_DIMS | PF_HIDDEN)
	ADD_STRINGPROP_FLAG(KeyframerName, "", PF_OBJECTLINK)
	ADD_REALPROP(TurnRate, 45.0f)
	ADD_REALPROP(SecondsToLock, 5.0f)
	ADD_REALPROP(SecondsToLinger, 5.0f)
	ADD_REALPROP(LingerMaxDegreesToTurn, 45.0f)
	ADD_STRINGPROP_FLAG(ClearAlarmCommand, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP_FLAG(DeathCommand, "", PF_NOTIFYCHANGE)
	ADD_BOOLPROP(FakeDeath, LTTRUE)
	ADD_LONGINTPROP(DisturbanceAlarmLevel, 0)
	ADD_REALPROP(DisturbanceRadius, 0.0f)
	ADD_STRINGPROP_FLAG(DeathFX, "<none>", PF_STATICLIST)
END_CLASS_DEFAULT(Finder, CScanner, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(Finder)
	CMDMGR_ADD_MSG(DRAWSCANVOLUME, -1, NULL, "DRAWSCANVOLUME [0/1]")
	CMDMGR_ADD_MSG(SCANINFINITE, -1, NULL, "SCANINFINITE [0/1]")
CMDMGR_END_REGISTER_CLASS(Finder, CScanner)

Finder::Finder() : CScanner()
{
	m_eState = kState_None;
	m_fTurnRate = 0.0f;
	m_fSecondsToLock = 0.0f;
	m_fSecondsToLinger = 0.0f;
	m_fLingerMaxAngle = 0.0f;
	m_bFakeDeath = false;
	m_bHasWeapon = false;
	m_rHome.Init();
	m_fLastUpdateTime = 0.0f;
	m_fLastFireTime = 0.0f;
	m_nDeaths = 0;
	m_bLastTurnNegative = false;
	m_fLingerEndTime = 0.0f;
	m_vLingerForward.Init();
	m_nLingerPhase = 0;
	m_vEnemyPos.Init();
	m_vTurnToDir.Init();
	m_bScanInfinite = false;
	m_vScanInfiniteDir.Init();
	m_eAlarmStimulus = kStimID_Unset;
	m_dwSenses = kSense_SeeEnemy;
}

Finder::~Finder()
{
	if (m_eAlarmStimulus != kStimID_Unset && g_pAIStimulusMgr)
		g_pAIStimulusMgr->RemoveStimulus(m_eAlarmStimulus);
}

uint32 Finder::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
				ReadFinderProps((ObjectCreateStruct*)pData);
			return dwRet;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			if (fData != INITIALUPDATE_SAVEGAME)
				InitialUpdate();
			return dwRet;
		}

		case MID_ALLOBJECTSCREATED:
		{
			uint32 dwRet = CScanner::EngineMessageFn(messageID, pData, fData);
			AllObjectsCreated();
			return dwRet;
		}

		case MID_UPDATE:
		{
			Update();
			return CScanner::EngineMessageFn(messageID, pData, fData);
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

	return CScanner::EngineMessageFn(messageID, pData, fData);
}

void Finder::ReadFinderProps(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	std::string sType = FINDER_DEFAULT_TYPE;

	if (g_pLTServer->GetPropGeneric("Type", &genProp) == LT_OK && genProp.m_String[0])
		sType = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("TurnRate", &genProp) == LT_OK)
		m_fTurnRate = DEG2RAD(genProp.m_Float);
	if (g_pLTServer->GetPropGeneric("SecondsToLock", &genProp) == LT_OK)
		m_fSecondsToLock = genProp.m_Float;
	if (g_pLTServer->GetPropGeneric("SecondsToLinger", &genProp) == LT_OK)
		m_fSecondsToLinger = genProp.m_Float;
	if (g_pLTServer->GetPropGeneric("LingerMaxDegreesToTurn", &genProp) == LT_OK)
		m_fLingerMaxAngle = DEG2RAD(LTMIN(genProp.m_Float, FINDER_MAX_LINGER_ANGLE));
	if (g_pLTServer->GetPropGeneric("KeyframerName", &genProp) == LT_OK)
		m_sKeyframerName = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("ClearAlarmCommand", &genProp) == LT_OK)
		m_sClearAlarmCommand = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("DeathCommand", &genProp) == LT_OK)
		m_sDeathCommand = genProp.m_String;
	if (g_pLTServer->GetPropGeneric("FakeDeath", &genProp) == LT_OK)
		m_bFakeDeath = !!genProp.m_Bool;
	if (g_pLTServer->GetPropGeneric("DeathFX", &genProp) == LT_OK)
		m_sDeathFX = genProp.m_String;

	PROPTYPE* pPropType = g_pPropTypeMgr->GetPropType(const_cast<char*>(sType.c_str()));
	if (!pPropType || pPropType->sFilename.empty())
	{
		g_pLTServer->CPrint("Finder %s: no prop type %s. The Finder has no model.", pStruct->m_Name, sType.c_str());
		return;
	}
	pPropType->SetupModel(pStruct);
	m_sPropType = sType;

	// Retail Finder derives from PropType: the prop type flags replace the placed flags.
	uint32 dwSet = 0;
	uint32 dwClear = 0;
	(pPropType->bVisible ? dwSet : dwClear) |= FLAG_VISIBLE;
	(pPropType->bSolid ? dwSet : dwClear) |= FLAG_SOLID;
	(pPropType->bGravity ? dwSet : dwClear) |= FLAG_GRAVITY;
	(pPropType->bShadow ? dwSet : dwClear) |= FLAG_SHADOW;
	(pPropType->bRayHit ? dwSet : dwClear) |= FLAG_RAYHIT | FLAG_TOUCH_NOTIFY;
	pStruct->m_Flags = (pStruct->m_Flags & ~dwClear) | dwSet;
	m_dwFlags = (m_dwFlags & ~dwClear) | dwSet;

	m_sWeaponName.clear();
	for (const FinderWeaponType& weaponType : s_aWeaponTypes)
	{
		if (stricmp(weaponType.pszType, sType.c_str()) == 0)
			m_sWeaponName = weaponType.pszWeapon;
	}
	if (m_sWeaponName.empty())
		g_pLTServer->CPrint("Finder %s: type %s has no Finder weapon. The Finder does not fire.", pStruct->m_Name, sType.c_str());
}


bool Finder::Setup()
{
	PROPTYPE* pPropType = g_pPropTypeMgr->GetPropType(const_cast<char*>(m_sPropType.c_str()));
	if (pPropType && pPropType->nHitPoints >= 0)
	{
		m_damage.SetMaxHitPoints((LTFLOAT)pPropType->nHitPoints);
		m_damage.SetHitPoints((LTFLOAT)pPropType->nHitPoints);
	}
	return CScanner::Setup();
}

void Finder::InitialUpdate()
{
	EnableSensing(LTTRUE);
	m_eState = kState_None;
	SetState(kState_Scan);
	PlayAnimation("Scan", true);
	SetLastDetectedEnemy(LTNULL);
	m_hStimulus = LTNULL;
	m_fLastUpdateTime = g_pLTServer->GetTime();
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

void Finder::AllObjectsCreated()
{
	if (!m_sWeaponName.empty())
	{
		const WEAPON* pWeaponData = g_pWeaponMgr->GetWeapon(m_sWeaponName.c_str());
		if (!pWeaponData)
		{
			g_pLTServer->CPrint("Finder %s: no weapon %s. The Finder does not fire.", GetObjectName(m_hObject), m_sWeaponName.c_str());
		}
		else
		{
			m_bHasWeapon = stricmp(pWeaponData->szName, FINDER_NO_WEAPON) != 0;
			m_Weapons.Init(m_hObject);
			m_Weapons.ObtainWeapon(pWeaponData->nId);
			m_Weapons.ChangeWeapon(pWeaponData->nId);
			if (CWeapon* pWeapon = m_Weapons.GetCurWeapon())
				m_Weapons.SetAmmo(pWeapon->GetAmmoId());
		}
	}

	if (m_sKeyframerName.empty())
		return;

	ObjArray<HOBJECT, MAX_OBJECT_ARRAY_SIZE> objArray;
	g_pLTServer->FindNamedObjects(m_sKeyframerName.c_str(), objArray);
	HCLASS hKeyFramer = g_pLTServer->GetClass("KeyFramer");
	for (uint32 i = 0; i < objArray.NumObjects(); ++i)
	{
		if (g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(objArray.GetObject(i)), hKeyFramer))
		{
			m_hKeyframer = objArray.GetObject(i);
			return;
		}
	}
	g_pLTServer->CPrint("Finder %s: no KeyFramer %s.", GetObjectName(m_hObject), m_sKeyframerName.c_str());
}

void Finder::Update()
{
	ExpireKnownTargets();
	UpdateDetect();

	if (m_hLastDetectedEnemy)
		g_pLTServer->GetObjectPos(m_hLastDetectedEnemy, &m_vEnemyPos);
	else
		m_vEnemyPos.Init();

	UpdateState();
	UpdateAnimation();

	m_fLastUpdateTime = g_pLTServer->GetTime();
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

CScanner::DetectState Finder::UpdateDetect()
{
	g_pLTServer->GetObjectPos(m_hObject, &m_vScannerPos);
	UpdateRelations();

	if (m_fStimulusTime + m_fSenseUpdateRate < g_pLTServer->GetTime())
		m_hStimulus = LTNULL;

	if (!m_hStimulus)
	{
		m_FocusTimer.Stop();
		SetLastDetectedEnemy(LTNULL);
		SetCanProcessDetection(LTTRUE);

		switch (m_eState)
		{
			case kState_Focus:
			case kState_Detected:
				if (m_bScanInfinite)
				{
					m_vTurnToDir = m_vScanInfiniteDir;
					SetState(kState_TurnTo);
				}
				else
				{
					SetState(kState_Linger);
				}
				break;

			case kState_None:
				SetState(m_bScanInfinite ? kState_TurnTo : kState_Close);
				break;

			default: break;
		}
		return DS_CLEAR;
	}

	HOBJECT hTarget = m_hStimulus;
	switch (m_eState)
	{
		case kState_Close:
		case kState_Scan:
		case kState_Linger:
		{
			SetLastDetectedEnemy(hTarget);
			SendToKeyframer("PAUSE");
			if (IsKnownTarget(hTarget))
			{
				RememberTarget(hTarget);
				SetState(kState_Detected);
			}
			else
			{
				SetState(kState_Focus);
			}
			break;
		}

		case kState_Focus:
		{
			if (IsKnownTarget(hTarget))
			{
				SetState(kState_Detected);
			}
			else if (hTarget != m_hLastDetectedEnemy)
			{
				SetLastDetectedEnemy(hTarget);
			}
			else if (m_FocusTimer.Stopped())
			{
				RememberTarget(hTarget);
				SetState(kState_Detected);
				SetLastDetectedEnemy(hTarget);
			}
			break;
		}

		case kState_Detected:
		{
			if (IsKnownTarget(hTarget))
				RememberTarget(hTarget);
			if (hTarget != m_hLastDetectedEnemy)
			{
				SetLastDetectedEnemy(hTarget);
				SetState(kState_Focus);
				return DS_CLEAR;
			}
			break;
		}

		default: break;
	}

	return DS_DETECTED;
}

void Finder::SetState(State eState)
{
	if (eState == m_eState)
		return;

	switch (m_eState)
	{
		case kState_Scan:
			g_pLTServer->GetObjectRotation(m_hObject, &m_rHome);
			break;

		case kState_Detected:
			RunCommand(m_sClearAlarmCommand);
			if (m_eAlarmStimulus != kStimID_Unset)
			{
				g_pAIStimulusMgr->RemoveStimulus(m_eAlarmStimulus);
				m_eAlarmStimulus = kStimID_Unset;
			}
			break;

		case kState_Linger:
			m_fLingerEndTime = 0.0f;
			m_vLingerForward.Init();
			break;

		case kState_TurnTo:
			m_vTurnToDir.Init();
			break;

		default: break;
	}

	if (FinderDebug())
		g_pLTServer->CPrint("Finder %s: state %d -> %d", GetObjectName(m_hObject), (int)m_eState, (int)eState);
	m_eState = eState;

	switch (eState)
	{
		case kState_Close:
			PlayAnimation("Close", false);
			break;

		case kState_Focus:
			PlayAnimation("Open", false);
			m_FocusTimer.Start(GetFocusTime());
			break;

		case kState_Detected:
		{
			if (m_hstrSpotCommand)
				RunCommand(g_pLTServer->GetStringData(m_hstrSpotCommand));
			// As retail, the alarm level and radius factors are 0: DisturbanceAlarmLevel and DisturbanceRadius are not read.
			LTVector vPos;
			g_pLTServer->GetObjectPos(m_hObject, &vPos);
			m_eAlarmStimulus = g_pAIStimulusMgr->RegisterStimulus(kStim_EnemyDisturbanceVisible, 0, m_hObject,
				m_hLastDetectedEnemy, vPos, 0.0f);
			break;
		}

		case kState_Linger:
			m_fLingerEndTime = g_pLTServer->GetTime() + m_fSecondsToLinger;
			m_vLingerForward = GetForward();
			m_nLingerPhase = m_bLastTurnNegative ? 3 : 0;
			break;

		case kState_TurnTo:
			SendToKeyframer("PAUSE");
			PlayAnimation("Open", false);
			break;

		default: break;
	}
}

void Finder::UpdateState()
{
	switch (m_eState)
	{
		case kState_Close:
		{
			if (TurnTo(m_rHome.Forward()) < FINDER_ALIGNED_ANGLE)
			{
				SendToKeyframer("RESUME");
				SetState(kState_Scan);
			}
			break;
		}

		case kState_Focus:
		{
			LTVector vPos;
			g_pLTServer->GetObjectPos(m_hObject, &vPos);
			TurnTo(m_vEnemyPos - vPos);
			break;
		}

		case kState_Detected:
		{
			LTVector vPos;
			g_pLTServer->GetObjectPos(m_hObject, &vPos);
			if (TurnTo(m_vEnemyPos - vPos) < FINDER_ALIGNED_ANGLE)
				Fire();
			break;
		}

		case kState_Linger:
		{
			if (!m_bScanInfinite && g_pLTServer->GetTime() >= m_fLingerEndTime)
			{
				SetState(kState_Close);
				break;
			}

			const LTVector vForward = GetForward();
			switch (m_nLingerPhase)
			{
				case 0:
					if (TurnTo(RotateYaw(m_vLingerForward, m_fLingerMaxAngle)) < FINDER_ALIGNED_ANGLE)
						m_nLingerPhase = 2;
					break;
				case 2:
					TurnTo(m_vLingerForward);
					if (vForward.Dot(m_vLingerForward) > FINDER_LINGER_RETURN_DOT)
						m_nLingerPhase = 3;
					break;
				case 3:
					if (TurnTo(RotateYaw(m_vLingerForward, -m_fLingerMaxAngle)) < FINDER_ALIGNED_ANGLE)
						m_nLingerPhase = 1;
					break;
				default:
					TurnTo(m_vLingerForward);
					if (vForward.Dot(m_vLingerForward) > FINDER_LINGER_RETURN_DOT)
						m_nLingerPhase = 0;
					break;
			}
			break;
		}

		case kState_TurnTo:
		{
			if (TurnTo(m_vTurnToDir) < FINDER_ALIGNED_ANGLE)
				SetState(kState_Linger);
			break;
		}

		default: break;
	}
}

const char* Finder::GetStateAnimation() const
{
	switch (m_eState)
	{
		case kState_Close:
		case kState_Scan:		return "Idle";
		case kState_Focus:		return "Scan";
		case kState_Detected:	return m_bHasWeapon ? "Fire_2" : "Alarm";
		case kState_Linger:
		case kState_TurnTo:		return "Seek";
		default:				return LTNULL;
	}
}

void Finder::UpdateAnimation()
{
	const char* pszAnim = GetStateAnimation();
	if (!pszAnim)
		return;

	const bool bOneShotPlaying = !g_pLTServer->GetModelLooping(m_hObject) &&
		!(g_pLTServer->GetModelPlaybackState(m_hObject) & MS_PLAYDONE);
	if (bOneShotPlaying)
		return;

	HMODELANIM hAnim = g_pLTServer->GetAnimIndex(m_hObject, pszAnim);
	if (hAnim != INVALID_ANI && g_pLTServer->GetModelAnimation(m_hObject) != hAnim)
		PlayAnimation(pszAnim, true);
}

void Finder::PlayAnimation(const char* pszAnim, bool bLoop)
{
	HMODELANIM hAnim = g_pLTServer->GetAnimIndex(m_hObject, pszAnim);
	if (hAnim == INVALID_ANI)
	{
		g_pLTServer->CPrint("Finder %s: the model has no animation %s.", GetObjectName(m_hObject), pszAnim);
		return;
	}
	g_pLTServer->SetModelAnimation(m_hObject, hAnim);
	g_pLTServer->SetModelLooping(m_hObject, bLoop);
}

LTVector Finder::GetForward() const
{
	LTRotation rRot;
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	return rRot.Forward();
}

LTFLOAT Finder::TurnTo(const LTVector &vDirection)
{
	const LTVector vDir = Flatten(vDirection);
	if (vDir.MagSqr() == 0.0f)
		return 0.0f;

	const LTFLOAT fMaxStep = (g_pLTServer->GetTime() - m_fLastUpdateTime) * m_fTurnRate;
	const LTVector vForward = GetForward();
	const LTFLOAT fAngle = (LTFLOAT)acos(LTCLAMP(vForward.Dot(vDir), -1.0f, 1.0f));

	if (fAngle <= fMaxStep)
	{
		LTRotation rRot(vDir, LTVector(0.0f, 1.0f, 0.0f));
		g_pLTServer->SetObjectRotation(m_hObject, &rRot);
		return 0.0f;
	}

	// A positive angle about +Y turns +Z toward +X.
	const bool bNegative = vForward.z * vDir.x - vForward.x * vDir.z < 0.0f;
	LTRotation rRot;
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	rRot = LTRotation(LTVector(0.0f, 1.0f, 0.0f), bNegative ? -fMaxStep : fMaxStep) * rRot;
	g_pLTServer->SetObjectRotation(m_hObject, &rRot);
	m_bLastTurnNegative = bNegative;
	return fAngle;
}

void Finder::Fire()
{
	if (!m_bHasWeapon || !m_hLastDetectedEnemy)
		return;
	CWeapon* pWeapon = m_Weapons.GetCurWeapon();
	if (!pWeapon)
		return;

	const LTFLOAT fFireDelay = pWeapon->GetWeaponData()->m_nFireDelay / 1000.0f;
	if (g_pLTServer->GetTime() - m_fLastFireTime <= fFireDelay)
		return;
	m_fLastFireTime = g_pLTServer->GetTime();

	LTVector vPos, vTargetDims;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pPhysicsLT->GetObjectDims(m_hLastDetectedEnemy, &vTargetDims);
	const LTVector vAim = m_vEnemyPos + LTVector(0.0f, FINDER_AIM_HEIGHT * vTargetDims.y, 0.0f);

	WeaponFireInfo fireInfo;
	fireInfo.hFiredFrom = m_hObject;
	fireInfo.hTestObj = m_hLastDetectedEnemy;
	fireInfo.vPath = vAim - vPos;
	fireInfo.vPath.Normalize();
	fireInfo.vFirePos = vPos;
	fireInfo.vFlashPos = vPos;
	fireInfo.nFireTimestamp = static_cast<uint32>(g_pLTServer->GetTime() * 1000.0f);
	pWeapon->Fire(fireInfo);

	if (FinderDebug())
		g_pLTServer->CPrint("Finder %s: fire", GetObjectName(m_hObject));
}

void Finder::SendToKeyframer(const char* pszMsg)
{
	if (m_hKeyframer)
		SendTriggerMsgToObject(this, m_hKeyframer, LTFALSE, pszMsg);
}

void Finder::RunCommand(const std::string &sCmd)
{
	if (sCmd.empty())
		return;
	if (!g_pCmdMgr->IsValidCmd(sCmd.c_str()))
	{
		g_pLTServer->CPrint("Finder %s: invalid command %s", GetObjectName(m_hObject), sCmd.c_str());
		return;
	}
	g_pCmdMgr->Process(sCmd.c_str(), m_hObject, m_hObject);
}

bool Finder::IsKnownTarget(HOBJECT hTarget) const
{
	return std::any_of(m_aKnownTargets.begin(), m_aKnownTargets.end(),
		[hTarget](const KnownTarget& known) { return known.hTarget == hTarget; });
}

void Finder::RememberTarget(HOBJECT hTarget)
{
	const LTFLOAT fExpireTime = g_pLTServer->GetTime() + FINDER_TARGET_MEMORY;
	for (KnownTarget& known : m_aKnownTargets)
	{
		if (known.hTarget == hTarget)
		{
			known.fExpireTime = fExpireTime;
			return;
		}
	}
	KnownTarget known;
	known.hTarget = hTarget;
	known.fExpireTime = fExpireTime;
	m_aKnownTargets.push_back(known);
}

void Finder::ExpireKnownTargets()
{
	const LTFLOAT fTime = g_pLTServer->GetTime();
	m_aKnownTargets.erase(std::remove_if(m_aKnownTargets.begin(), m_aKnownTargets.end(),
		[fTime](const KnownTarget& known) { return !known.hTarget || known.fExpireTime < fTime; }),
		m_aKnownTargets.end());
}

bool Finder::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_DrawScanVolume("DRAWSCANVOLUME");
	static CParsedMsg::CToken s_cTok_ScanInfinite("SCANINFINITE");

	if (cMsg.GetArg(0) == s_cTok_DrawScanVolume)
	{
		g_pLTServer->CPrint("Finder %s: DrawScanVolume is a retail debug view. The port does not draw it.", GetObjectName(m_hObject));
		return true;
	}

	if (cMsg.GetArg(0) == s_cTok_ScanInfinite)
	{
		if (cMsg.GetArgCount() < 2 || atoi(cMsg.GetArg(1)) > 0)
		{
			SendToKeyframer("PAUSE");
			m_vScanInfiniteDir = GetForward();
			m_bScanInfinite = true;
			SetState(kState_Linger);
		}
		else
		{
			m_fLingerEndTime = g_pLTServer->GetTime();
			m_bScanInfinite = false;
			m_vScanInfiniteDir.Init();
		}
		return true;
	}

	return CScanner::OnTrigger(hSender, cMsg);
}

uint32 Finder::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	if (pMsg->Readuint32() != MID_DAMAGE)
	{
		pMsg->SeekTo(0);
		return CScanner::ObjectMessageFn(hSender, pMsg);
	}
	pMsg->SeekTo(0);

	if (m_damage.IsDead())
		return 0;

	const uint32 nDeaths = m_nDeaths;
	uint32 dwRet = CScanner::ObjectMessageFn(hSender, pMsg);

	if (nDeaths == m_nDeaths && !m_damage.IsDead() && m_eState != kState_Focus && m_eState != kState_Detected && !m_bScanInfinite)
	{
		LTVector vDir = Flatten(-m_damage.GetLastDamageDir());
		if (vDir.MagSqr() > 0.0f)
		{
			m_vTurnToDir = vDir;
			SetState(kState_TurnTo);
		}
	}
	return dwRet;
}

void Finder::HandleDestroy(HOBJECT hDamager)
{
	++m_nDeaths;
	if (TestBotServer::IsEnabled()) TestBotThreats::NoteFinderDeath(m_hObject, m_nDeaths);
	g_pLTServer->CPrint("Finder %s: destroyed%s.", GetObjectName(m_hObject), m_bFakeDeath ? " (fake death)" : "");
	RunCommand(m_sDeathCommand);

	LTVector vPos;
	LTRotation rRot;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);

	if (!m_sDeathFX.empty() && stricmp(m_sDeathFX.c_str(), "<none>") != 0)
		PlayClientFX(const_cast<char*>(m_sDeathFX.c_str()), LTNULL, &vPos, &rRot, 0);

	const AMMO* pAmmo = g_pWeaponMgr->GetAmmo(FINDER_EXPLOSION_AMMO);
	HCLASS hClass = g_pLTServer->GetClass("Explosion");
	if (pAmmo && hClass)
	{
		ObjectCreateStruct theStruct;
		INIT_OBJECTCREATESTRUCT(theStruct);
		theStruct.m_Pos = vPos;
		theStruct.m_Rotation = rRot;
		if (Explosion* pExplosion = (Explosion*)g_pLTServer->CreateObject(hClass, &theStruct))
			pExplosion->SetupWithImpactFX(m_hObject, pAmmo->nId);
	}
	else
	{
		g_pLTServer->CPrint("Finder %s: no ammo %s. The Finder does not explode.", GetObjectName(m_hObject), FINDER_EXPLOSION_AMMO);
	}

	if (m_bFakeDeath)
	{
		m_damage.Reset(m_damage.GetMaxHitPoints(), m_damage.GetMaxArmorPoints(), m_damage.GetMaxEnergy());
		m_damage.ClearProgressiveDamage();
		SendToKeyframer("RESETPATH");
		SendToKeyframer("PAUSE");
		InitialUpdate();
		return;
	}

	EnableSensing(LTFALSE);
	g_pLTServer->RemoveObject(m_hObject);
}

void Finder::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint8((uint8)m_eState);
	pMsg->Writefloat(m_fTurnRate);
	pMsg->Writefloat(m_fSecondsToLock);
	pMsg->Writefloat(m_fSecondsToLinger);
	pMsg->Writefloat(m_fLingerMaxAngle);
	pMsg->Writebool(m_bFakeDeath);
	pMsg->WriteString(m_sPropType.c_str());
	pMsg->WriteString(m_sKeyframerName.c_str());
	pMsg->WriteString(m_sClearAlarmCommand.c_str());
	pMsg->WriteString(m_sDeathCommand.c_str());
	pMsg->WriteString(m_sDeathFX.c_str());
	pMsg->WriteString(m_sWeaponName.c_str());
	pMsg->Writebool(m_bHasWeapon);
	pMsg->WriteObject(m_hKeyframer);
	pMsg->WriteLTRotation(m_rHome);
	pMsg->Writebool(m_bLastTurnNegative);
	SAVE_TIME(m_fLastFireTime);
	SAVE_TIME(m_fLingerEndTime);
	pMsg->WriteLTVector(m_vLingerForward);
	pMsg->Writeuint8(m_nLingerPhase);
	pMsg->WriteLTVector(m_vTurnToDir);
	pMsg->Writebool(m_bScanInfinite);
	pMsg->WriteLTVector(m_vScanInfiniteDir);

	pMsg->Writeuint32((uint32)m_aKnownTargets.size());
	for (const KnownTarget& known : m_aKnownTargets)
	{
		pMsg->WriteObject(known.hTarget);
		SAVE_TIME(known.fExpireTime);
	}
}

void Finder::Load(ILTMessage_Read *pMsg)
{
	char szBuf[1024];

	m_eState = (State)pMsg->Readuint8();
	m_fTurnRate = pMsg->Readfloat();
	m_fSecondsToLock = pMsg->Readfloat();
	m_fSecondsToLinger = pMsg->Readfloat();
	m_fLingerMaxAngle = pMsg->Readfloat();
	m_bFakeDeath = pMsg->Readbool();
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sPropType = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sKeyframerName = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sClearAlarmCommand = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sDeathCommand = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sDeathFX = szBuf;
	pMsg->ReadString(szBuf, sizeof(szBuf));
	m_sWeaponName = szBuf;
	m_bHasWeapon = pMsg->Readbool();
	m_hKeyframer = pMsg->ReadObject();
	m_rHome = pMsg->ReadLTRotation();
	m_bLastTurnNegative = pMsg->Readbool();
	LOAD_TIME(m_fLastFireTime);
	LOAD_TIME(m_fLingerEndTime);
	m_vLingerForward = pMsg->ReadLTVector();
	m_nLingerPhase = pMsg->Readuint8();
	m_vTurnToDir = pMsg->ReadLTVector();
	m_bScanInfinite = pMsg->Readbool();
	m_vScanInfiniteDir = pMsg->ReadLTVector();

	m_aKnownTargets.clear();
	const uint32 nTargets = pMsg->Readuint32();
	for (uint32 i = 0; i < nTargets; ++i)
	{
		KnownTarget known;
		known.hTarget = pMsg->ReadObject();
		LOAD_TIME(known.fExpireTime);
		m_aKnownTargets.push_back(known);
	}

	// The alarm stimulus is not saved. A load during an alarm registers no new stimulus.
	m_eAlarmStimulus = kStimID_Unset;
	m_fLastUpdateTime = g_pLTServer->GetTime();

	if (const WEAPON* pWeaponData = m_sWeaponName.empty() ? LTNULL : g_pWeaponMgr->GetWeapon(m_sWeaponName.c_str()))
	{
		m_Weapons.Init(m_hObject);
		m_Weapons.ObtainWeapon(pWeaponData->nId);
		m_Weapons.ChangeWeapon(pWeaponData->nId);
		if (CWeapon* pWeapon = m_Weapons.GetCurWeapon())
			m_Weapons.SetAmmo(pWeapon->GetAmmoId());
	}
}
