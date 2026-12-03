#include "StdAfx.h"
#include "LightCycleSinglePlayerMissionMgr.h"
#include "GameServerShell.h"
#include "CircuitButeMgr.h"
#include "LightCycleButeMgr.h"
#include "LightCycleShared.h"
#include "LightCycleGameOptions.h"
#include "MsgIDs.h"
#include "Spawner.h"
#include "CommandMgr.h"
#include <vector>

namespace
{
	const LightCycleGameOptions& GetOptions()
	{
		return g_pGameServerShell->GetServerGameOptions().m_LightCycle;
	}
}

CLightCycleSinglePlayerMissionMgr::CLightCycleSinglePlayerMissionMgr()
{
	m_nMode = kLCGameMode_None;
	m_nWave = 0;
	m_nWaveCount = 0;
}

CLightCycleSinglePlayerMissionMgr* CLightCycleSinglePlayerMissionMgr::Get()
{
	return dynamic_cast<CLightCycleSinglePlayerMissionMgr*>(g_pServerMissionMgr);
}

bool CLightCycleSinglePlayerMissionMgr::StartGame( ILTMessage_Read& msg )
{
	if( !CSinglePlayerMissionMgr::StartGame( msg ))
		return false;

	const LightCycleGameOptions& options = GetOptions();
	m_nMode = options.nMode;
	m_nWaveCount = 0;
	if (m_nMode == kLCGameMode_Circuit)
	{
		const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(options.nCircuit);
		if (!pCircuit)
		{
			g_pLTServer->CPrint("LightCycleGame: circuit %d does not exist. The waves have the default settings.", options.nCircuit);
		}
		else
		{
			m_nWaveCount = (uint8)pCircuit->Waves.size();
		}
	}
	SetWave(0);
	return true;
}

void CLightCycleSinglePlayerMissionMgr::LevelStarted()
{
	CSinglePlayerMissionMgr::LevelStarted();
	SendGameSettings();
}

void CLightCycleSinglePlayerMissionMgr::SetWave(uint8 nWave)
{
	m_nWave = nWave;

	const LightCycleGameOptions& options = GetOptions();
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	int nSpeedId = options.nGameSpeed;
	int nTrailId = options.nTrailLength;
	if (m_nMode == kLCGameMode_Circuit)
	{
		const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(options.nCircuit);
		if (pCircuit && nWave < pCircuit->Waves.size())
		{
			nSpeedId = pCircuit->Waves[nWave].nSpeedScalarId;
			nTrailId = pCircuit->Waves[nWave].nTrailLengthId;
		}
	}
	pButes->SetGameSettings(pButes->GetGameSpeedScalar(nSpeedId), pButes->GetTrailLengthValue(nTrailId));
	pButes->SetColorMods(m_nMode != kLCGameMode_None);
	g_pLTServer->CPrint("LightCycleGame: wave %d of %d, speed %d (x%.2f), trail %d (%.0f)", (int)nWave + 1, (int)m_nWaveCount,
		nSpeedId, pButes->GetSpeedScalar(), nTrailId, pButes->GetTrailLengthValue(nTrailId));
}

void CLightCycleSinglePlayerMissionMgr::SendGameSettings()
{
	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_GAME_SETTINGS);
	cMsg.Writefloat(pButes->GetSpeedScalar());
	cMsg.Writefloat(pButes->GetMaxTrailLength(NULL));
	cMsg.Writeuint8(m_nWave);
	cMsg.Writeuint8(m_nWaveCount);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}

void CLightCycleSinglePlayerMissionMgr::OnWaveComplete()
{
	// Retail: WAVECOMPLETE counts in circuit play only. After the last wave, the wave goes back to the first.
	if (m_nMode != kLCGameMode_Circuit) return;

	uint8 nNext = (uint8)(m_nWave + 1);
	if (nNext >= m_nWaveCount)
	{
		// The circuit ends after its last wave. The client keeps the last wave, so it does not show the intro of wave 1.
		SetWave(0);
		return;
	}
	SetWave(nNext);
	SendGameSettings();
}

uint16 CLightCycleSinglePlayerMissionMgr::GetAllowedPowerups()
{
	if (!IsCustomGame()) return (uint16)((1 << kLCPowerup_Random) - 1);
	return GetOptions().nPowerups;
}

bool CLightCycleSinglePlayerMissionMgr::IsCustomGame()
{
	return g_pGameServerShell && Get() && GetOptions().nMode == kLCGameMode_Custom;
}

void CLightCycleSinglePlayerMissionMgr::OnSpawnAICycles()
{
	// Retail (OBJECT.LTO 0x1005ecc0): SPAWNAICYCLES spawns the opponents of custom play only.
	if (m_nMode != kLCGameMode_Custom) return;

	const LightCycleGameOptions& options = GetOptions();
	const uint8 kNumSpawners = 8;
	std::vector<uint8> spawners;
	for (uint8 i = 1; i <= kNumSpawners; i++) spawners.push_back(i);

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	for (uint8 nOpponent = 0; nOpponent < options.nMaxOpponents && !spawners.empty(); nOpponent++)
	{
		uint32 nPick = (uint32)GetRandom(0, (int)spawners.size() - 1);
		uint8 nSpawner = spawners[nPick];
		spawners.erase(spawners.begin() + nPick);

		char szName[32];
		LTSNPrintF(szName, sizeof(szName), "LCSpawner%02d", nSpawner);
		ObjArray<HOBJECT, 2> objArray;
		g_pLTServer->FindNamedObjects(szName, objArray);
		if (objArray.NumObjects() != 1)
		{
			g_pLTServer->CPrint("LightCycleGame: SPAWNAICYCLES finds %d objects %s. The opponent does not come.", (int)objArray.NumObjects(), szName);
			continue;
		}
		HOBJECT hSpawner = objArray.GetObject(0);

		// Mixed type and mixed skill take a random value for each opponent.
		int nType = options.nOpponentType == 2 ? GetRandom(0, 1) : options.nOpponentType;
		int nSkill = options.nOpponentSkill == 5 ? GetRandom(1, 4) : options.nOpponentSkill;
		std::vector<const LIGHTCYCLE_COLOR*> colors;
		for (int i = 0; i < pButes->GetNumColors(); i++)
		{
			const LIGHTCYCLE_COLOR* pColor = pButes->GetColor((uint8)i);
			if (pColor && pColor->bValidAIToSpawn && pColor->nCycleMod == nSkill && pColor->nCycleType == nType)
				colors.push_back(pColor);
		}
		if (colors.empty())
		{
			// Retail stops the spawn here.
			g_pLTServer->CPrint("LightCycleGame: no CycleColor of LightCycles.txt can spawn with type %d and skill %d. No more opponents come.", nType, nSkill);
			return;
		}
		const LIGHTCYCLE_COLOR* pColor = colors[GetRandom(0, (int)colors.size() - 1)];

		char szSpawn[256];
		LTSNPrintF(szSpawn, sizeof(szSpawn), "AILightCycle Name LC%02d;CycleColor %s", nSpawner, pColor->szName);
		LTVector vPos;
		LTRotation rRot;
		g_pLTServer->GetObjectPos(hSpawner, &vPos);
		g_pLTServer->GetObjectRotation(hSpawner, &rRot);
		BaseClass* pAI = SpawnObject(szSpawn, vPos, rRot);
		if (!pAI)
		{
			g_pLTServer->CPrint("LightCycleGame: cannot spawn %s.", szSpawn);
			continue;
		}
		if (getenv("LT_DEBUG_LIGHTCYCLE"))
			g_pLTServer->CPrint("LTCYCLE custom opponent LC%02d %s at %s", nSpawner, pColor->szName, szName);

		Spawner* pSpawner = dynamic_cast<Spawner*>(g_pLTServer->HandleToObject(hSpawner));
		if (pSpawner && !pSpawner->GetInitialCommand().empty() && g_pCmdMgr->IsValidCmd(pSpawner->GetInitialCommand().c_str()))
		{
			g_pCmdMgr->Process(pSpawner->GetInitialCommand().c_str(), hSpawner, pAI->m_hObject);
		}
	}
}

void FilterStartPointsByGameType(GameStartPoint::StartPointList& lstStartPts, uint8 nLightCycleMode)
{
	const char* szWanted = GetLightCycleStartPointType(nLightCycleMode);
	GameStartPoint::StartPointList lstMatch;
	bool bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != NULL;
	for (uint32 i = 0; i < lstStartPts.size(); i++)
	{
		const std::string& sType = lstStartPts[i]->GetGameType();
		if (bDebug) g_pLTServer->CPrint("LTCYCLE start point %s type \"%s\" wanted %s", GetObjectName(lstStartPts[i]->m_hObject), sType.c_str(), szWanted);
		if (sType.empty() || !stricmp(sType.c_str(), szWanted))
		{
			lstMatch.push_back(lstStartPts[i]);
		}
	}

	if (lstMatch.empty())
	{
		g_pLTServer->CPrint("FindStartPoint: no start point has the game type %s. All %d start points stay valid.",
			szWanted, (int)lstStartPts.size());
		return;
	}
	lstStartPts.swap(lstMatch);
}
