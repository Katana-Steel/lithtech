// ----------------------------------------------------------------------- //
//
// MODULE  : LightCycleGame.cpp
//
// PURPOSE : Client side of the single player light cycle game
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "LightCycleGame.h"
#include "CircuitButeMgr.h"
#include "LightCycleButeMgr.h"
#include "LightCycleShared.h"
#include "ClientMultiplayerMgr.h"
#include "ClientSoundMgr.h"
#include "MissionMgr.h"
#include "InterfaceMgr.h"
#include "ProfileMgr.h"
#include "ScreenMgr.h"
#include "RetailStrings.h"
#include "MsgIDs.h"
#include "butemgr.h"
#include "LightCycleCustomConfig.h"

#include <filesystem>

namespace
{
	// Retail CRES string IDs.
	const int kStrRetry = 918;			// "Retry light cycles?"
	const int kStrContinue = 919;		// "Would you like to continue?"
	const int kStrOutOfLives = 1021;	// "OUT OF LIVES"

	const char* const kInfoTag = "LightCycleInfo";
	const char* const kInfoFile = "LightCycleInfo.txt";

	// The retail default cycle of the player.
	const char* const kDefaultPlayerCycle = "LightCycleBlue_1";

	std::string RetailText(int nId, const char* szFallback)
	{
		char szText[256];
		if (!LoadRetailString(nId, szText, sizeof(szText)))
		{
			g_pLTClient->CPrint("LightCycleGame: the retail string %d is missing.", nId);
			return szFallback;
		}
		return szText;
	}

	// Retail keeps a list of names as "a,b,c" in one key of the profile.
	void ReadList(CButeMgr& bute, const char* szKey, std::set<std::string>& out)
	{
		char szValue[2048];
		bute.GetString(kInfoTag, szKey, "", szValue, sizeof(szValue));
		std::string sValue = szValue;
		size_t nStart = 0;
		while (nStart < sValue.size())
		{
			size_t nEnd = sValue.find(',', nStart);
			if (nEnd == std::string::npos) nEnd = sValue.size();
			if (nEnd > nStart) out.insert(sValue.substr(nStart, nEnd - nStart));
			nStart = nEnd + 1;
		}
	}

	std::string JoinList(const std::set<std::string>& items)
	{
		std::string sValue;
		for (std::set<std::string>::const_iterator it = items.begin(); it != items.end(); ++it)
		{
			if (!sValue.empty()) sValue += ",";
			sValue += *it;
		}
		return sValue;
	}

	// The value id of a scalar or a length that the server sent, or -1.
	int FindValueId(float fValue, bool bSpeed)
	{
		CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
		for (int i = 0; i < LIGHTCYCLE_NUM_GAME_VALUES; i++)
		{
			float fTable = bSpeed ? pButes->GetGameSpeedScalar(i) : pButes->GetTrailLengthValue(i);
			if (fabsf(fTable - fValue) < 0.001f * LTMAX(1.0f, fabsf(fValue))) return i;
		}
		return -1;
	}
}

CLightCycleGame& CLightCycleGame::Instance()
{
	static CLightCycleGame s_Game;
	return s_Game;
}

CLightCycleGame::CLightCycleGame()
{
	m_nSelectedCircuit = 0;
	m_nLives = 0;
	m_nWave = 0;
	m_nWaveCount = 0;
	m_nSpeedId = -1;
	m_nTrailId = -1;
	m_fWaveStartTime = -1.0f;
	m_bGameEnded = false;
	m_nVictoryCircuit = -1;
	m_sPlayerCycle = kDefaultPlayerCycle;
	m_sCustomConfig = CLightCycleCustomConfig::kDefaultName;
	m_nCustomMap = 0;
}

std::string CLightCycleGame::GetProfileDataFile() const
{
	std::string sFile = GetProfileDir(m_sProfile.c_str());
#ifdef __LINUX
	sFile += "/";
#else
	sFile += "\\";
#endif
	return sFile + kInfoFile;
}

void CLightCycleGame::LoadProfile()
{
	CUserProfile* pProfile = g_pProfileMgr ? g_pProfileMgr->GetCurrentProfile() : LTNULL;
	std::string sName = pProfile ? pProfile->m_sName : std::string();
	if (sName == m_sProfile && !sName.empty()) return;

	m_sProfile = sName;
	m_Completed.clear();
	m_Unlocked.clear();
	m_sPlayerCycle = kDefaultPlayerCycle;
	m_nSelectedCircuit = 0;
	m_sCustomConfig = CLightCycleCustomConfig::kDefaultName;
	if (m_sProfile.empty()) return;

	std::string sFile = GetProfileDataFile();
	std::error_code ec;
	if (!std::filesystem::exists(sFile, ec)) return;

	CButeMgr bute;
	if (!bute.Parse(sFile.c_str()))
	{
		g_pLTClient->CPrint("LightCycleGame: cannot read %s. The light cycle data of the profile starts empty.", sFile.c_str());
		return;
	}

	std::set<std::string> completed;
	ReadList(bute, "CompletedLightCycleCircuits", completed);
	for (std::set<std::string>::const_iterator it = completed.begin(); it != completed.end(); ++it)
	{
		m_Completed.insert(atoi(it->c_str()));
	}
	ReadList(bute, "UnlockedLightCyclePowerUps", m_Unlocked);
	ReadList(bute, "UnlockedLightCycleCustomMaps", m_Unlocked);

	char szValue[128];
	bute.GetString(kInfoTag, "PlayerCycle", kDefaultPlayerCycle, szValue, sizeof(szValue));
	if (CLightCycleButeMgr::Instance()->GetColor(szValue))
	{
		m_sPlayerCycle = szValue;
	}
	else
	{
		g_pLTClient->CPrint("LightCycleGame: the profile names the cycle %s, which does not exist. The player gets %s.", szValue, kDefaultPlayerCycle);
	}
	m_nSelectedCircuit = bute.GetInt(kInfoTag, "SelectedCircuit", 0);
	bute.GetString(kInfoTag, "LightCycleConfig", CLightCycleCustomConfig::kDefaultName, szValue, sizeof(szValue));
	m_sCustomConfig = szValue;
}

void CLightCycleGame::SaveProfile()
{
	if (m_sProfile.empty()) return;

	std::error_code ec;
	std::filesystem::create_directories(GetProfileDir(m_sProfile.c_str()), ec);

	// CButeMgr writes back to a file that it parsed: a new file starts with the tag only.
	std::string sFile = GetProfileDataFile();
	if (!std::filesystem::exists(sFile, ec))
	{
		FILE* pFile = fopen(sFile.c_str(), "w");
		if (!pFile)
		{
			g_pLTClient->CPrint("LightCycleGame: cannot create %s. The light cycle progress is lost.", sFile.c_str());
			return;
		}
		fprintf(pFile, "[%s]\n", kInfoTag);
		fclose(pFile);
	}
	CButeMgr bute;
	if (!bute.Parse(sFile.c_str()))
	{
		g_pLTClient->CPrint("LightCycleGame: cannot read %s. The light cycle progress is lost.", sFile.c_str());
		return;
	}
	std::set<std::string> completed, powerups, maps;
	char szIndex[16];
	for (std::set<int>::const_iterator it = m_Completed.begin(); it != m_Completed.end(); ++it)
	{
		sprintf(szIndex, "%d", *it);
		completed.insert(szIndex);
	}
	for (std::set<std::string>::const_iterator it = m_Unlocked.begin(); it != m_Unlocked.end(); ++it)
	{
		if (strchr(it->c_str(), '.')) maps.insert(*it);
		else powerups.insert(*it);
	}
	bute.SetString(kInfoTag, "CompletedLightCycleCircuits", JoinList(completed).c_str());
	bute.SetString(kInfoTag, "UnlockedLightCyclePowerUps", JoinList(powerups).c_str());
	bute.SetString(kInfoTag, "UnlockedLightCycleCustomMaps", JoinList(maps).c_str());
	bute.SetString(kInfoTag, "PlayerCycle", m_sPlayerCycle.c_str());
	bute.SetInt(kInfoTag, "SelectedCircuit", m_nSelectedCircuit);
	bute.SetString(kInfoTag, "LightCycleConfig", m_sCustomConfig.c_str());

	if (!bute.Save(sFile.c_str()))
	{
		g_pLTClient->CPrint("LightCycleGame: cannot write %s. The light cycle progress is lost.", sFile.c_str());
	}
}

bool CLightCycleGame::IsCircuitLocked(int nCircuit) const
{
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(nCircuit);
	if (!pCircuit) return true;
	return pCircuit->bInitiallyLocked && !IsUnlocked(pCircuit->sNameKey.c_str());
}

bool CLightCycleGame::IsUnlocked(const char* szName) const
{
	for (std::set<std::string>::const_iterator it = m_Unlocked.begin(); it != m_Unlocked.end(); ++it)
	{
		if (!stricmp(it->c_str(), szName)) return true;
	}
	return false;
}

uint8 CLightCycleGame::GetMode() const
{
	if (!g_pClientMultiplayerMgr) return kLCGameMode_None;
	return g_pClientMultiplayerMgr->GetServerGameOptions().m_LightCycle.nMode;
}

int CLightCycleGame::GetCircuit() const
{
	if (!g_pClientMultiplayerMgr) return -1;
	return g_pClientMultiplayerMgr->GetServerGameOptions().m_LightCycle.nCircuit;
}

bool CLightCycleGame::StartCircuit(int nCircuit)
{
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(nCircuit);
	if (!pCircuit || pCircuit->sMapName.empty())
	{
		g_pLTClient->CPrint("LightCycleGame: circuit %d has no world. The circuit does not start.", nCircuit);
		return false;
	}

	g_pGameClientShell->SetGameType(eGameTypeSingle);
	if (!g_pClientMultiplayerMgr->SetupServerSinglePlayer())
	{
		g_pLTClient->CPrint("LightCycleGame: cannot set up the server. The circuit does not start.");
		return false;
	}

	LightCycleGameOptions& options = g_pClientMultiplayerMgr->GetServerGameOptions().m_LightCycle;
	options.Clear();
	options.nMode = kLCGameMode_Circuit;
	options.nCircuit = (uint8)nCircuit;
	options.sPlayerCycle = m_sPlayerCycle;

	m_nLives = pCircuit->nInitialLives;
	m_nWave = 0;
	m_nWaveCount = (int)pCircuit->Waves.size();
	m_nSpeedId = -1;
	m_nTrailId = -1;
	m_fWaveStartTime = -1.0f;
	m_bGameEnded = false;
	m_nSelectedCircuit = nCircuit;
	SaveProfile();

	// The world file names of Circuits.txt end with ".dat". The mission manager wants the name without it.
	std::string sWorld = pCircuit->sMapName;
	if (sWorld.size() > 4 && !stricmp(sWorld.c_str() + sWorld.size() - 4, ".dat"))
	{
		sWorld.resize(sWorld.size() - 4);
	}
	g_pLTClient->CPrint("LightCycleGame: circuit %d (%s), world %s, %d lives, %d waves, cycle %s.", nCircuit,
		pCircuit->sNameKey.c_str(), sWorld.c_str(), m_nLives, m_nWaveCount, m_sPlayerCycle.c_str());
	return g_pMissionMgr->StartGameFromLevel(sWorld.c_str());
}

void CLightCycleGame::GetUnlockedMaps(std::vector<std::string>& maps) const
{
	maps.clear();
	for (std::set<std::string>::const_iterator it = m_Unlocked.begin(); it != m_Unlocked.end(); ++it)
	{
		if (strchr(it->c_str(), '.')) maps.push_back(*it);
	}
}

uint16 CLightCycleGame::GetUnlockedPowerups() const
{
	uint16 nMask = 0;
	for (int i = 0; i < kLCPowerup_Random; i++)
	{
		if (IsUnlocked(g_aszLCPowerupNames[i])) nMask |= (uint16)(1 << i);
	}
	return nMask;
}

std::string CLightCycleGame::GetCustomMapWorld(const std::string& sMap)
{
	std::string sWorld = sMap;
	if (sWorld.find('\\') == std::string::npos)
	{
		sWorld = "Worlds\\RetailLightCycle\\" + sWorld;
	}
	if (sWorld.size() > 4 && !stricmp(sWorld.c_str() + sWorld.size() - 4, ".dat"))
	{
		sWorld.resize(sWorld.size() - 4);
	}
	return sWorld;
}

bool CLightCycleGame::StartCustom()
{
	const CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	m_CustomMaps.clear();
	for (uint32 i = 0; i < config.m_Maps.size(); i++)
	{
		if (IsUnlocked(config.m_Maps[i].c_str()))
		{
			m_CustomMaps.push_back(config.m_Maps[i]);
		}
		else
		{
			g_pLTClient->CPrint("LightCycleGame: the custom world %s is locked. It is not played.", config.m_Maps[i].c_str());
		}
	}
	if (m_CustomMaps.empty())
	{
		g_pLTClient->CPrint("LightCycleGame: the play list of %s is empty. Custom play does not start.", config.GetName().c_str());
		return false;
	}
	m_nCustomMap = 0;
	return StartCustomMap();
}

bool CLightCycleGame::StartCustomMap()
{
	const CLightCycleCustomConfig& config = GetLightCycleCustomConfig();
	g_pGameClientShell->SetGameType(eGameTypeSingle);
	if (!g_pClientMultiplayerMgr->SetupServerSinglePlayer())
	{
		g_pLTClient->CPrint("LightCycleGame: cannot set up the server. Custom play does not start.");
		return false;
	}

	LightCycleGameOptions& options = g_pClientMultiplayerMgr->GetServerGameOptions().m_LightCycle;
	options.Clear();
	options.nMode = kLCGameMode_Custom;
	options.sPlayerCycle = m_sPlayerCycle;
	options.nGameSpeed = config.m_nGameSpeed;
	options.nTrailLength = config.m_nTrailLength;
	options.nMaxOpponents = config.m_nMaxOpponents;
	options.nOpponentSkill = config.m_nOpponentSkill;
	options.nOpponentType = config.m_nOpponentType;
	options.nPowerups = (uint16)(config.m_nPowerups & GetUnlockedPowerups());

	m_nLives = 0;
	m_nWave = 0;
	m_nWaveCount = 0;
	m_nSpeedId = -1;
	m_nTrailId = -1;
	m_fWaveStartTime = -1.0f;
	m_bGameEnded = false;
	SaveProfile();

	std::string sWorld = GetCustomMapWorld(m_CustomMaps[m_nCustomMap]);
	g_pLTClient->CPrint("LightCycleGame: custom play %s, world %d of %d %s, %d opponents, skill %d, type %d, speed %d, trail %d, powerups 0x%x, cycle %s.",
		config.GetName().c_str(), (int)m_nCustomMap + 1, (int)m_CustomMaps.size(), sWorld.c_str(), options.nMaxOpponents,
		options.nOpponentSkill, options.nOpponentType, options.nGameSpeed, options.nTrailLength, options.nPowerups, m_sPlayerCycle.c_str());
	return g_pMissionMgr->StartGameFromLevel(sWorld.c_str());
}

void CLightCycleGame::OnGameSettings(ILTMessage_Read* pMsg)
{
	float fScalar = pMsg->Readfloat();
	float fTrail = pMsg->Readfloat();
	m_nWave = pMsg->Readuint8();
	m_nWaveCount = pMsg->Readuint8();
	CLightCycleButeMgr::Instance()->SetGameSettings(fScalar, fTrail);
	CLightCycleButeMgr::Instance()->SetColorMods(GetMode() != kLCGameMode_None);
	m_nSpeedId = FindValueId(fScalar, true);
	m_nTrailId = FindValueId(fTrail, false);
	m_fWaveStartTime = g_pLTClient->GetTime();
}

void CLightCycleGame::OnEnterWorld()
{
	CLightCycleButeMgr::Instance()->SetColorMods(GetMode() != kLCGameMode_None);
	if (GetMode() == kLCGameMode_None)
	{
		CLightCycleButeMgr::Instance()->SetGameSettings(1.0f, 0.0f);
	}
	m_fWaveStartTime = -1.0f;
}

void CLightCycleGame::SendRaceReply(bool bRetry)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_RACE_REPLY);
	cMsg.Writebool(bRetry);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

bool CLightCycleGame::OnLocalCrash()
{
	uint8 nMode = GetMode();
	if (nMode == kLCGameMode_None) return false;
	if (m_bGameEnded) return true;

	MBCreate mb;
	mb.pData = this;
	if (nMode == kLCGameMode_Circuit)
	{
		m_nLives--;
		if (m_nLives <= 0)
		{
			m_nLives = 0;
			mb.eType = LTMB_OK;
			mb.pFn = OnOutOfLives;
			g_pInterfaceMgr->ShowMessageBox(RetailText(kStrOutOfLives, "OUT OF LIVES").c_str(), &mb, 0, LTTRUE);
			return true;
		}
		mb.eType = LTMB_YESNO;
		mb.pFn = OnContinueAnswer;
		g_pInterfaceMgr->ShowMessageBox(RetailText(kStrContinue, "Would you like to continue?").c_str(), &mb, 0, LTTRUE);
		return true;
	}

	mb.eType = LTMB_YESNO;
	mb.pFn = OnContinueAnswer;
	g_pInterfaceMgr->ShowMessageBox(RetailText(kStrRetry, "Retry light cycles?").c_str(), &mb, 0, LTTRUE);
	return true;
}

void CLightCycleGame::OnContinueAnswer(LTBOOL bReturn, void* pData)
{
	CLightCycleGame* pGame = (CLightCycleGame*)pData;
	if (pGame->m_bGameEnded) return;
	if (bReturn)
	{
		pGame->SendRaceReply(true);
		return;
	}
	pGame->ReturnToMenu();
}

void CLightCycleGame::OnOutOfLives(LTBOOL /*bReturn*/, void* pData)
{
	if (((CLightCycleGame*)pData)->m_bGameEnded) return;
	((CLightCycleGame*)pData)->ReturnToMenu();
}

void CLightCycleGame::ReturnToMenu()
{
	eScreenID eScreen = GetMode() == kLCGameMode_Custom ? SCREEN_ID_LIGHTCYCLE_CUSTOM_MAP : SCREEN_ID_LIGHTCYCLE_CIRCUIT;
	m_bGameEnded = true;
	CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
	pScreenMgr->ClearHistory();
	pScreenMgr->AddScreenToHistory(SCREEN_ID_MAIN);
	pScreenMgr->AddScreenToHistory(SCREEN_ID_SINGLE);
	g_pInterfaceMgr->ChangeState(GS_SCREEN);
	g_pInterfaceMgr->SwitchToScreen(eScreen);
}

bool CLightCycleGame::OnEndGame()
{
	uint8 nMode = GetMode();
	if (nMode == kLCGameMode_None) return false;

	m_bGameEnded = true;
	g_pInterfaceMgr->CloseMessageBox(LTFALSE);

	if (nMode == kLCGameMode_Custom)
	{
		// The custom game plays the worlds of its play list in order, then goes back to the menu.
		if (m_nCustomMap + 1 < m_CustomMaps.size())
		{
			m_nCustomMap++;
			if (StartCustomMap()) return true;
		}
		g_pLTClient->CPrint("LightCycleGame: custom play ends after world %d of %d.", (int)m_nCustomMap + 1, (int)m_CustomMaps.size());
		ReturnToMenu();
		return true;
	}
	if (nMode != kLCGameMode_Circuit)
	{
		ReturnToMenu();
		return true;
	}

	int nCircuit = GetCircuit();
	const CIRCUIT* pCircuit = CCircuitButeMgr::Instance()->GetCircuit(nCircuit);
	m_nVictoryCircuit = nCircuit;
	m_NewUnlocks.clear();
	m_Completed.insert(nCircuit);
	if (pCircuit)
	{
		for (uint32 i = 0; i < pCircuit->Unlocks.size(); i++)
		{
			const char* szUnlock = pCircuit->Unlocks[i].c_str();
			if (!IsUnlocked(szUnlock))
			{
				m_Unlocked.insert(szUnlock);
				m_NewUnlocks.insert(szUnlock);
			}
		}
		if (!pCircuit->sCircuitCompleteSound.empty())
		{
			g_pClientSoundMgr->PlayInterfaceSound(pCircuit->sCircuitCompleteSound.c_str());
		}
	}
	SaveProfile();
	g_pLTClient->CPrint("LightCycleGame: circuit %d complete, %d new unlocks.", nCircuit, (int)m_NewUnlocks.size());

	CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
	pScreenMgr->ClearHistory();
	pScreenMgr->AddScreenToHistory(SCREEN_ID_MAIN);
	pScreenMgr->AddScreenToHistory(SCREEN_ID_SINGLE);
	g_pInterfaceMgr->ChangeState(GS_SCREEN);
	g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_LIGHTCYCLE_VICTORY);
	return true;
}
