#include "StdAfx.h"
#include "LightCyclePlayer.h"
#include "LightCycleShared.h"
#include "LightCycleButeMgr.h"
#include "TronPlayerObj.h"
#include "ServerUtilities.h"
#include "MsgIDs.h"
#include "GameServerShell.h"
#include "LightCycleSinglePlayerMissionMgr.h"
#include <stdlib.h>

namespace
{
	// CRES.DLL: "Jet", before the names of the AI riders (5620 and up).
	const uint32 kPlayerNameId = 5600;
}

namespace
{
	const char* const s_szTriggerMsg = "TRIGGER";
}

CLightCyclePlayer::CLightCyclePlayer()
{
	m_pPlayer = NULL;
	m_bPendingStart = false;
	m_bPendingSuper = false;
	m_bPendingEnd = false;
	m_bPendingRezIn = false;
	m_bRiding = false;
	m_bSuper = false;
	m_nHeldPowerup = kLCPowerup_None;
}

CLightCyclePlayer::~CLightCyclePlayer()
{
}

bool CLightCyclePlayer::OnTrigger(const CParsedMsg& cMsg)
{
	static CParsedMsg::CToken s_cTok_Start("STARTLIGHTCYCLE");
	static CParsedMsg::CToken s_cTok_Super("STARTSUPERCYCLE");
	static CParsedMsg::CToken s_cTok_End("ENDLIGHTCYCLE");
	static CParsedMsg::CToken s_cTok_RaceTrigger("RACETRIGGER");
	static CParsedMsg::CToken s_cTok_RaceTriggerNo("RACETRIGGERNO");

	static CParsedMsg::CToken s_cTok_WaveComplete("WAVECOMPLETE");
	static CParsedMsg::CToken s_cTok_SpawnAICycles("SPAWNAICYCLES");
	static CParsedMsg::CToken s_cTok_KillAllAI("KILLALLAILC");

	const CParsedMsg::CToken& cCommand = cMsg.GetArg(0);

	if (cCommand == s_cTok_WaveComplete || cCommand == s_cTok_SpawnAICycles)
	{
		CLightCycleSinglePlayerMissionMgr* pMissionMgr = CLightCycleSinglePlayerMissionMgr::Get();
		if (!pMissionMgr)
		{
			// Retail does these in the light cycle game only.
			return true;
		}
		if (cCommand == s_cTok_WaveComplete) pMissionMgr->OnWaveComplete();
		else pMissionMgr->OnSpawnAICycles();
		return true;
	}

	static CParsedMsg::CToken s_cTok_MaxZoom("MAXZOOM");
	static CParsedMsg::CToken s_cTok_ThirdPersonCam("3PCAM");
	static CParsedMsg::CToken s_cTok_FirstPersonCam("1PCAM");
	static CParsedMsg::CToken s_cTok_EnableDialog("ENABLELCDIALOG");
	if (cCommand == s_cTok_MaxZoom)
	{
		if (cMsg.GetArgCount() > 1) SendSubMsg(LCI_MAX_ZOOM, -1, (float)atof(cMsg.GetArg(1)));
		return true;
	}
	if (cCommand == s_cTok_ThirdPersonCam || cCommand == s_cTok_FirstPersonCam)
	{
		SendSubMsg(LCI_CAMERA_VIEW, cCommand == s_cTok_ThirdPersonCam ? 1 : 0, -1.0f);
		return true;
	}
	if (cCommand == s_cTok_EnableDialog)
	{
		// Retail: no argument, or an argument that starts with t, y or 1, turns the dialogue on.
		bool bEnable = true;
		if (cMsg.GetArgCount() > 1)
		{
			char c = cMsg.GetArg(1).c_str()[0];
			bEnable = (c == 't' || c == 'T' || c == 'y' || c == 'Y' || c == '1');
		}
		if (g_pLightCycleMgr) g_pLightCycleMgr->EnableDialog(bEnable);
		return true;
	}

	if (cCommand == s_cTok_KillAllAI)
	{
		if (g_pLightCycleMgr) g_pLightCycleMgr->KillAllAI();
		return true;
	}

	if (cCommand == s_cTok_Start || cCommand == s_cTok_Super || cCommand == s_cTok_End)
	{
		// Retail does the light cycle commands in single player only.
		if (IsMultiplayerGame()) return true;

		if (cCommand == s_cTok_End)
		{
			m_bPendingEnd = true;
		}
		else if (cCommand == s_cTok_Super)
		{
			m_bPendingSuper = true;
			m_bPendingRezIn = true;
		}
		else
		{
			m_bPendingStart = true;
			m_bPendingRezIn = true;
		}
		return true;
	}

	if (cCommand == s_cTok_RaceTrigger)
	{
		if (cMsg.GetArgCount() > 1)
		{
			m_sRaceTrigger = cMsg.GetArg(1).c_str();
		}
		return true;
	}

	// Test hook: "LCGIVEPOWERUP <type>" gives a powerup to the riding player, with LT_DEBUG_LIGHTCYCLE only.
	static CParsedMsg::CToken s_cTok_GivePowerup("LCGIVEPOWERUP");
	if (cCommand == s_cTok_GivePowerup && getenv("LT_DEBUG_LIGHTCYCLE") && m_pPlayer && cMsg.GetArgCount() > 1)
	{
		for (uint8 nType = 0; nType < kLCPowerup_Count; nType++)
		{
			if (stricmp(cMsg.GetArg(1).c_str(), g_aszLCPowerupNames[nType]) != 0) continue;
			GiveLightCyclePowerup(nType);
		}
		return true;
	}

	if (cCommand == s_cTok_RaceTriggerNo)
	{
		m_sRaceTriggerNo = (cMsg.GetArgCount() > 1) ? cMsg.GetArg(1).c_str() : "";
		SendRaceSkip();
		return true;
	}

	return false;
}

void CLightCyclePlayer::Update()
{
	if (m_bPendingEnd)
	{
		m_bPendingEnd = false;
		End();
	}

	if (m_bPendingStart)
	{
		Start(false, m_bPendingRezIn);
	}
	else if (m_bPendingSuper)
	{
		Start(true, m_bPendingRezIn);
	}
	m_bPendingStart = false;
	m_bPendingSuper = false;
	m_bPendingRezIn = false;
}

void CLightCyclePlayer::Start(bool bSuper, bool bRezIn)
{
	if (!m_pPlayer || !g_pLightCycleMgr) return;

	const char* szColor = bSuper ? LIGHTCYCLE_PLAYER_SUPER_COLOR : LIGHTCYCLE_PLAYER_COLOR;
	// In the light cycle game, the player rides the cycle of his choice.
	const std::string& sChosen = g_pGameServerShell->GetServerGameOptions().m_LightCycle.sPlayerCycle;
	if (CLightCycleSinglePlayerMissionMgr::Get() && !sChosen.empty())
	{
		if (CLightCycleButeMgr::Instance()->GetColor(sChosen.c_str()))
		{
			szColor = sChosen.c_str();
		}
		else
		{
			g_pLTServer->CPrint("LightCyclePlayer: the chosen cycle %s does not exist. The player rides %s.", sChosen.c_str(), szColor);
		}
	}
	const LIGHTCYCLE_COLOR* pColor = CLightCycleButeMgr::Instance()->GetColor(szColor);
	if (!pColor)
	{
		g_pLTServer->CPrint("LightCyclePlayer: Attributes\\LightCycles.txt has no color %s. The player stays off the cycle.", szColor);
		return;
	}

	m_bRiding = true;
	m_bSuper = bSuper;
	m_pPlayer->SetLightCyclePhysics(true);
	g_pLightCycleMgr->AddCyclist(m_pPlayer->m_hObject, this, pColor->nId, CLightCycleMgr::GetFloorPoint(m_pPlayer->m_hObject), false, kPlayerNameId,
		LIGHTCYCLE_PLAYER_SIZE, LIGHTCYCLE_PLAYER_SIZE);
	// Retail CSHELL 0x1011c3c0: the client plays the IntroFX and holds the cycle until the FX ends.
	if (bRezIn)
	{
		g_pLightCycleMgr->RequestRezIn(m_pPlayer->m_hObject);
	}
}

void CLightCyclePlayer::End()
{
	if (!m_pPlayer) return;

	m_bRiding = false;
	m_pPlayer->SetLightCyclePhysics(false);
	if (g_pLightCycleMgr)
	{
		g_pLightCycleMgr->RemoveCyclist(m_pPlayer->m_hObject);
	}
}

void CLightCyclePlayer::OnLightCycleCrash(const LTVector& /*vPoint*/)
{
	// The client shows the derez and asks the player to retry the race.
}

void CLightCyclePlayer::OnLightCycleRaceReply(bool bRetry)
{
	const std::string& sTarget = bRetry ? m_sRaceTrigger : m_sRaceTriggerNo;
	if (sTarget.empty())
	{
		g_pLTServer->CPrint("LightCyclePlayer: the player %s the race, but no %s target is set.",
			bRetry ? "retries" : "skips", bRetry ? "RACETRIGGER" : "RACETRIGGERNO");
		return;
	}

	SendTriggerMsgToObjects(m_pPlayer, sTarget.c_str(), s_szTriggerMsg);
}

void CLightCyclePlayer::SendRaceSkip()
{
	if (!m_pPlayer) return;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_RACE_SKIP);
	cMsg.Writebool(!m_sRaceTriggerNo.empty());
	g_pLTServer->SendToClient(cMsg.Read(), m_pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CLightCyclePlayer::SendToClient()
{
	SendRaceSkip();
}

void CLightCyclePlayer::Save(ILTMessage_Write* pMsg)
{
	pMsg->Writebool(m_bRiding);
	pMsg->Writebool(m_bSuper);
	pMsg->WriteString(m_sRaceTrigger.c_str());
	pMsg->WriteString(m_sRaceTriggerNo.c_str());
}

void CLightCyclePlayer::Load(ILTMessage_Read* pMsg, uint32 dwLoadFlags)
{
	m_bRiding = pMsg->Readbool();
	m_bSuper = pMsg->Readbool();

	char szName[256];
	pMsg->ReadString(szName, sizeof(szName));
	m_sRaceTrigger = szName;
	pMsg->ReadString(szName, sizeof(szName));
	m_sRaceTriggerNo = szName;

	// Retail keeps the ride in the physics model of the player. At a level change, Respawn takes the
	// physics model of the start point, so the player arrives on foot (m05-03 exits on the cycle).
	if (m_bRiding && dwLoadFlags != LOAD_RESTORE_GAME)
	{
		g_pLTServer->CPrint("LightCyclePlayer: the player rode a light cycle at the level change (load flags %u). The player arrives on foot.",
			dwLoadFlags);
		m_bRiding = false;
		m_bSuper = false;
		m_sRaceTrigger.clear();
		m_sRaceTriggerNo.clear();
	}

	// The pending start puts the player on a new cycle at the next update, without the IntroFX: the riders also ride at once after a load.
	m_bPendingRezIn = false;
	if (m_bRiding)
	{
		m_bRiding = false;
		if (m_bSuper)
		{
			m_bPendingSuper = true;
		}
		else
		{
			m_bPendingStart = true;
		}
	}
}

void CLightCyclePlayer::SendSubMsg(uint8 nSubMsg, int nByte, float fValue)
{
	if (!m_pPlayer) return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(nSubMsg);
	if (nByte >= 0) cMsg.Writeuint8((uint8)nByte);
	if (fValue >= 0.0f) cMsg.Writefloat(fValue);
	g_pLTServer->SendToClient(cMsg.Read(), m_pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CLightCyclePlayer::GiveLightCyclePowerup(uint8 nType)
{
	if (nType >= kLCPowerup_Count) return;
	m_nHeldPowerup = nType;
	SendSubMsg(LCI_POWERUP_GIVE, nType, -1.0f);
}

void CLightCyclePlayer::TakeLightCyclePowerup(uint32 nTakerNameId)
{
	m_nHeldPowerup = kLCPowerup_None;
	if (!m_pPlayer) return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_POWERUP_TAKEN);
	cMsg.Writeuint32(nTakerNameId);
	g_pLTServer->SendToClient(cMsg.Read(), m_pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CLightCyclePlayer::OnLightCycleGrab(uint8 nResult, uint32 nVictimNameId)
{
	if (!m_pPlayer) return;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_GRAB_RESULT);
	cMsg.Writeuint8(nResult);
	cMsg.Writeuint32(nVictimNameId);
	g_pLTServer->SendToClient(cMsg.Read(), m_pPlayer->GetClient(), MESSAGE_GUARANTEED);
}

void CLightCyclePlayer::ForceLightCyclePowerupUse()
{
	SendSubMsg(LCI_POWERUP_FORCE, -1, -1.0f);
}

void CLightCyclePlayer::StartLightCycleTurboCurse(float fDuration)
{
	SendSubMsg(LCI_TURBO_CURSE, -1, fDuration);
}

void CLightCyclePlayer::ResetLightCycleTrail()
{
	SendSubMsg(LCI_TRAIL_RESET, -1, -1.0f);
}
