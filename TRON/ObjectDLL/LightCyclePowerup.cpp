#include "StdAfx.h"
#include "LightCyclePowerup.h"
#include "LightCycleShared.h"
#include "LightCycleMgr.h"
#include "AILightCycle.h"
#include "PlayerObj.h"
#include "CharacterMgr.h"
#include "ParsedMsg.h"
#include "ServerUtilities.h"
#include "LightCycleSinglePlayerMissionMgr.h"
#include <stdio.h>
#include <vector>
#include <algorithm>

namespace
{
	std::vector<LightCyclePowerup*> s_Powerups;
}
#include <string>

BEGIN_CLASS(LightCyclePowerup)
	ADD_STRINGPROP(Type, "")
	ADD_REALPROP(RespawnTime, -1.0f)
	ADD_BOOLPROP(AllowInCustom, LTTRUE)
	ADD_VECTORPROP_VAL_FLAG(Dims, 97.0f, 32.0f, 97.0f, PF_HIDDEN | PF_DIMS)
END_CLASS_DEFAULT_FLAGS(LightCyclePowerup, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( LightCyclePowerup )
	CMDMGR_ADD_MSG( ON,		1,	NULL,	"ON" )
	CMDMGR_ADD_MSG( OFF,	1,	NULL,	"OFF" )
CMDMGR_END_REGISTER_CLASS( LightCyclePowerup, GameBase )

namespace
{
	// A new object reaches the clients after this frame.
	const float kSendDelay = 0.2f;
	// Retail OBJECT.LTO 0x1002aef2..0x1002b05b: the touch box, and the gap between the box and the floor. The `Dims`
	// of the world objects (47) only draw a box in the editor.
	const LTVector kTouchDims(97.0f, 32.0f, 97.0f);
	const float kFloorGap = 0.1f;
	const float kFloorSearch = 10000.0f;
}

LightCyclePowerup::LightCyclePowerup() : GameBase(OT_NORMAL)
{
	s_Powerups.push_back(this);
	m_nType = kLCPowerup_Random;
	m_fRespawnTime = -1.0f;
	m_vDims = kTouchDims;
	m_bPlaceOnFloor = false;
	m_bOn = true;
	m_bAllowInCustom = true;
	m_bTaken = false;
	m_bShown = false;
	m_bSent = false;
	m_fSendTime = 0.0f;
	m_fRespawnAt = -1.0f;
}

LightCyclePowerup::~LightCyclePowerup()
{
	s_Powerups.erase(std::remove(s_Powerups.begin(), s_Powerups.end(), this), s_Powerups.end());
}

bool LightCyclePowerup::GiveNearest(HOBJECT hRider)
{
	LTVector vRider;
	g_pLTServer->GetObjectPos(hRider, &vRider);
	LightCyclePowerup* pBest = FindNearestShown(vRider);
	if (!pBest) return false;
	pBest->Give(hRider);
	return true;
}

LightCyclePowerup* LightCyclePowerup::FindNearestShown(const LTVector& vPoint)
{
	LightCyclePowerup* pBest = NULL;
	float fBest = 0.0f;
	for (uint32 i = 0; i < s_Powerups.size(); i++)
	{
		LightCyclePowerup* pPowerup = s_Powerups[i];
		if (!pPowerup->m_hObject || !pPowerup->m_bShown || pPowerup->m_bTaken || pPowerup->m_nType >= kLCPowerup_Count) continue;
		LTVector vPos;
		g_pLTServer->GetObjectPos(pPowerup->m_hObject, &vPos);
		float fDist = vPos.DistSqr(vPoint);
		if (!pBest || fDist < fBest)
		{
			pBest = pPowerup;
			fBest = fDist;
		}
	}
	return pBest;
}

uint32 LightCyclePowerup::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_PRECREATE:
		{
			if (fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP)
			{
				ReadProp();
				m_bPlaceOnFloor = true;
			}
			break;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			if (m_bPlaceOnFloor)
			{
				m_bPlaceOnFloor = false;
				PlaceOnFloor();
			}
			SendObjectToClients();
			m_fSendTime = g_pLTServer->GetTime() + kSendDelay;
			SetNextUpdate(UPDATE_NEXT_FRAME);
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

void LightCyclePowerup::ReadProp()
{
	// Retail OBJECT.LTO 0x1002b1a0 keeps the default of a prop that is empty, 0 or false: an empty or unknown Type
	// is Random, a RespawnTime of 0 is -1 (no respawn), and AllowInCustom stays true.
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("Type", &genProp) == LT_OK && genProp.m_String[0])
	{
		uint8 nType = kLCPowerup_None;
		for (uint8 i = 0; i < kLCPowerup_Count; i++)
		{
			if (stricmp(genProp.m_String, g_aszLCPowerupNames[i]) == 0) nType = i;
		}
		if (nType == kLCPowerup_None)
		{
			g_pLTServer->CPrint("LightCyclePowerup: unknown Type %s. The powerup is Random.", genProp.m_String);
		}
		else
		{
			m_nType = nType;
		}
	}
	if (g_pLTServer->GetPropGeneric("RespawnTime", &genProp) == LT_OK && genProp.m_Float != 0.0f) m_fRespawnTime = genProp.m_Float;
	if (g_pLTServer->GetPropGeneric("AllowInCustom", &genProp) == LT_OK && genProp.m_Bool) m_bAllowInCustom = true;
}

void LightCyclePowerup::PlaceOnFloor()
{
	m_vDims = kTouchDims;
	g_pPhysicsLT->SetObjectDims(m_hObject, &m_vDims, 0);

	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	IntersectQuery IQuery;
	IntersectInfo IInfo;
	IQuery.m_From = vPos;
	IQuery.m_To = vPos - LTVector(0.0f, kFloorSearch, 0.0f);
	IQuery.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	if (!g_pLTServer->IntersectSegment(&IQuery, &IInfo))
	{
		g_pLTServer->CPrint("LightCyclePowerup %s: no floor under the powerup. It stays at its height.", GetObjectName(m_hObject));
		return;
	}
	vPos.y = IInfo.m_Point.y + m_vDims.y + kFloorGap;
	g_pLTServer->SetObjectPos(m_hObject, &vPos);
}

bool LightCyclePowerup::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_On("ON");
	static CParsedMsg::CToken s_cTok_Off("OFF");

	if (cMsg.GetArg(0) == s_cTok_On)
	{
		m_bOn = true;
		m_bTaken = false;
		m_fRespawnAt = -1.0f;
		return true;
	}
	if (cMsg.GetArg(0) == s_cTok_Off)
	{
		m_bOn = false;
		return true;
	}
	return GameBase::OnTrigger(hSender, cMsg);
}

void LightCyclePowerup::SendObjectToClients()
{
	// The client draws the powerup FX at this object. Saves of older builds do not have the flag.
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_Flags, FLAG_FORCECLIENTUPDATE, FLAG_FORCECLIENTUPDATE);
}

bool LightCyclePowerup::IsAllowed() const
{
	// Retail OBJECT.LTO 0x1002ae61: a Random powerup shows if one type is allowed.
	uint16 nAllowed = CLightCycleSinglePlayerMissionMgr::GetAllowedPowerups();
	if (m_nType == kLCPowerup_Random) return nAllowed != 0;
	if (CLightCycleSinglePlayerMissionMgr::IsCustomGame() && !m_bAllowInCustom) return false;
	return m_nType < kLCPowerup_Random && (nAllowed & (1 << m_nType)) != 0;
}

void LightCyclePowerup::SendShown(HCLIENT hClient)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_POWERUP_SHOW);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(m_nType);
	cMsg.Writebool(m_bShown);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

void LightCyclePowerup::SetShown(bool bShown)
{
	if (m_bShown == bShown && m_bSent) return;
	m_bShown = bShown;
	if (m_bSent)
	{
		SendShown(LTNULL);
	}
}

HOBJECT LightCyclePowerup::FindRider() const
{
	if (!g_pLightCycleMgr) return LTNULL;

	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	std::vector<HOBJECT> riders;
	g_pLightCycleMgr->GetRidingObjects(riders);

	// Retail takes the pickup from the engine touch of the cycle box (0x1002ae43). The AI cycles of the port move
	// with SetObjectPos and have no touch flags, so the powerup tests the same boxes itself.
	LTVector vMin = vPos - m_vDims;
	LTVector vMax = vPos + m_vDims;
	for (uint32 i = 0; i < riders.size(); i++)
	{
		LTVector vRiderMin, vRiderMax;
		if (!g_pLightCycleMgr->GetRiderBox(riders[i], vRiderMin, vRiderMax)) continue;
		if (vRiderMin.x < vMax.x && vRiderMax.x > vMin.x &&
			vRiderMin.y < vMax.y && vRiderMax.y > vMin.y &&
			vRiderMin.z < vMax.z && vRiderMax.z > vMin.z)
		{
			return riders[i];
		}
	}
	return LTNULL;
}

void LightCyclePowerup::Give(HOBJECT hRider)
{
	m_bTaken = true;
	m_fRespawnAt = (m_fRespawnTime > 0.0f) ? g_pLTServer->GetTime() + m_fRespawnTime : -1.0f;

	char szFX[64];
	LTSNPrintF(szFX, sizeof(szFX), "WORLDS_LCPowerup_%s_touch", g_aszLCPowerupNames[m_nType]);
	LTVector vPos;
	LTRotation rRot;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);
	g_pLTServer->GetObjectRotation(m_hObject, &rRot);
	PlayClientFX(szFX, LTNULL, &vPos, &rRot);

	if (g_pLightCycleMgr)
	{
		g_pLightCycleMgr->GivePowerup(hRider, m_nType);
	}

	if (getenv("LT_DEBUG_LIGHTCYCLE"))
	{
		std::string sName = GetObjectName(m_hObject);
		LTVector vRider;
		g_pLTServer->GetObjectPos(hRider, &vRider);
		LTVector vOffset = vRider - vPos;
		g_pLTServer->CPrint("LTCYCLE powerup %s %s taken by %s offset (%.1f %.1f %.1f)", sName.c_str(), g_aszLCPowerupNames[m_nType],
			GetObjectName(hRider), vOffset.x, vOffset.y, vOffset.z);
	}
}

void LightCyclePowerup::Update()
{
	SetNextUpdate(UPDATE_NEXT_FRAME);
	float fNow = g_pLTServer->GetTime();

	if (!m_bSent && fNow >= m_fSendTime)
	{
		m_bSent = true;
		SendShown(LTNULL);
	}

	if (m_bTaken && m_fRespawnAt >= 0.0f && fNow >= m_fRespawnAt)
	{
		m_bTaken = false;
		m_fRespawnAt = -1.0f;
	}

	bool bActive = m_bOn && !m_bTaken && IsAllowed();
	SetShown(bActive);
	if (!bActive) return;

	HOBJECT hRider = FindRider();
	if (hRider)
	{
		Give(hRider);
		SetShown(false);
	}
}

void LightCyclePowerup::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint8(m_nType);
	pMsg->Writefloat(m_fRespawnTime);
	pMsg->WriteLTVector(m_vDims);
	pMsg->Writebool(m_bOn);
	pMsg->Writebool(m_bTaken);
	pMsg->Writefloat(m_fRespawnAt >= 0.0f ? m_fRespawnAt - g_pLTServer->GetTime() : -1.0f);
}

void LightCyclePowerup::Load(ILTMessage_Read *pMsg)
{
	m_nType = pMsg->Readuint8();
	m_fRespawnTime = pMsg->Readfloat();
	m_vDims = pMsg->ReadLTVector();
	m_bOn = pMsg->Readbool();
	m_bTaken = pMsg->Readbool();
	float fLeft = pMsg->Readfloat();
	m_fRespawnAt = (fLeft >= 0.0f) ? g_pLTServer->GetTime() + fLeft : -1.0f;
	if (m_vDims != kTouchDims)
	{
		// A save of an older build: the powerup floats at its world height with the editor dims.
		g_pLTServer->CPrint("LightCyclePowerup %s: a save of an older build. The powerup goes on the floor with the retail box.", GetObjectName(m_hObject));
		PlaceOnFloor();
	}
	m_bShown = false;
	m_bSent = false;
	m_fSendTime = g_pLTServer->GetTime() + kSendDelay;
	SendObjectToClients();
	SetNextUpdate(UPDATE_NEXT_FRAME);
}
