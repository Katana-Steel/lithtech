#include "Stdafx.h"
#include "TestBot.h"
#include "TestBotShared.h"
#include "TestBotPercept.h"
#include "MsgIDs.h"
#include "CommandIDs.h"
#include "GameClientShell.h"
#include "InterfaceMgr.h"
#include "TronInterfaceMgr.h"
#include "ScreenMgr.h"
#include "PlayerMgr.h"
#include "TronPlayerMgr.h"
#include "CMoveMgr.h"
#include "VehicleMgr.h"
#include "TargetMgr.h"
#include "PlayerStats.h"
#include "TRONPlayerStats.h"
#include "HUDMgr.h"
#include "HUDDecision.h"
#include "MissionMgr.h"
#include "ClientSaveLoadMgr.h"
#include "ClientWeaponMgr.h"
#include "ClientWeapon.h"
#include "ClientWeaponDisc.h"
#include "WeaponMgr.h"
#include "CharacterFX.h"
#include "SFXMgr.h"
#include "LightCycleAutopilot.h"
#include "LightCycleClientMgr.h"
#include "ScreenSubroutines.h"
#include "SubroutineMgr.h"
#include "TRONScreenMgr.h"
#include "TronHUDMgr.h"
#include "ScreenCommands.h"
#include "TestBotSubs.h"
#include "DuplicateSubDialog.h"
#include "ActivateObjectFX.h"
#include <algorithm>
#include <set>
#include <map>
#include <chrono>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sstream>

namespace
{
	const float kDefaultTimeout		= 60.0f;	// game seconds
	const double kRequestTimeout	= 15.0;		// real seconds
	const float kStuckCheck			= 0.6f;		// game seconds between two progress checks
	const float kStuckProgress		= 12.0f;	// the progress of a check under this is no progress
	const float kDoorOpenWait		= 1.2f;		// game seconds after the activate key at a door before the next check
	const float kWaypointRadius		= 24.0f;
	const float kFightDistance		= 320.0f;	// the fight backs off from a nearer enemy
	const float kShieldShotHold		= 0.3f;	// the fire key of a shot of the shield rule
	const float kOffAim				= 0.44f;	// 25 degrees in radians: out of the 18 degree cone of CAIBrain::CharacterIsAimingAtMe
	const float kRetreatReach		= 900.0f;	// the fight retreats only to a core dump this near: a far one leaves the enemies at the back
	const float kMinItemHealth		= 5.0f;		// the fight retreats only to a core dump that gives this much health or more
	const float kPatchPause			= 0.5f;		// a patch routine gives 40 each second: a pause this long means that it is empty or the player is full
	const float kTransferStart		= 1.5f;		// the server starts the energy transfer of a bit some frames after the press
	const float kBitStateWait		= 2.0f;		// the time after the press for the new state of a binary bit
	const int kBitPressesMax		= 3;
	const int kAIWeaponMelee		= 2;		// kAIWeap_Melee of the server
	const float kAreaKeepMax		= 600.0f;	// the most that the fight backs off from an area damage projectile
	const float kObstacleGap		= 64.0f;	// a dry run that stops farther than this from the goal of the last walk meets an obstacle
	const float kLeash				= 500.0f;	// the fight backs off and strafes only this far from its start: a pad or a ledge can be behind
	const float kEdgeMargin			= 80.0f;	// in a fight, a drop nearer than this makes the player step away from the edge
	const float kStepUp				= 40.0f;	// a waypoint higher than the feet by this is a climb: the bot jumps
	const float kGapDrop			= 160.0f;	// no floor this far under the next step is a gap: the bot jumps
	const int kUseStands			= 4;		// use: the faces of the object that it tries to aim from

	bool (*s_pfnIsCommandOn)(int) = LTNULL;

	bool BotIsCommandOn(int nCommand)
	{
		return s_pfnIsCommandOn(nCommand) || CTestBot::Instance().IsHeld(nCommand);
	}

	double RealTime()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}
	const float kDamageWait			= 8.0f;		// game seconds to wait for a damage volume ahead to turn off
	const float kSneakAhead			= 320.0f;	// sneak: the length of the way ahead that no AI must see
	const float kSneakStep			= 64.0f;
	const float kSneakEvery			= 0.2f;
	const int kMaxAIPlans			= 6;		// the AI volume paths for one goal: each new one excludes a link that the player box cannot pass
	const int kMaxOffPlan			= 8;		// the replans for one goal after the player left the plan
	const float kFallHeight			= 40.0f;	// a landing this far under the last ground and under the leg is a fall
	const float kLandReach			= 48.0f;	// a jump that lands this near its point, at its height or over it, reaches it
	const float kLedgeMax			= 200.0f;	// a dry run that ends under its point by more than a step and less than this ends at a ledge
	const float kPushDist			= 160.0f;	// the player this far from the line of the leg, on the ground, left the plan
	const float kDropSlow			= 40.0f;	// the walk does not run with a drop this near
	const float kTurnSlow			= 96.0f;	// and a turn this near
	const float kPerceptLogEvery	= 60.0f;	// game seconds between two perception log lines
	const float kMapCheckEvery		= 0.25f;	// game seconds between two checks of the grid path ahead against the map
	const float kMapCheckAhead		= 384.0f;
	const int kMaxMapReplans		= 2;		// the replans for one goal because the map senses a closed passage ahead
	const float kCoverReach			= 500.0f;	// the fight takes cover only at a node this near
	const float kMaxThrowWait		= 2.5f;		// the longest wait for the disc of an IC to fly before the next throw
	const float kMaxClipHold		= 5.0f;		// the longest wait for a target IC to throw its disc: with it in the clip, it blocks
	const float kPlayerDiscSpeed	= 3000.0f;	// the projectile speed of DiscEnergy
	const float kStuckBlockTime		= 6.0f;
	const float kPressMax			= 1.0f;		// the longest hold of the fire key for one throw
	const float kTakeMax			= 10.0f;	// the longest time in the item window of a used object: a permission set downloads in about 8 s
	const float kTakeHurtLoss		= 30.0f;	// in the item window, a larger loss of health closes it
	const float kTakeHurtFloor		= 40.0f;	// in the item window, health under this closes it after any loss
	const float kBlockArc			= 2.8f;		// 160 degrees: the shooters must stay in the front half that the held block covers
	const float kConeDodgeCos		= 0.766f;	// cos 40 degrees: a margin out of the 30 degree fire cone of a locked AI throw
	const float kRestingSpeed		= 100.0f;	// a ball slower than this lies on the floor and waits for its explosion
	const float kAreaMargin		= 48.0f;	// the distance that the bot keeps out of the area radius of a ball
	const float kPlayerRadius		= 24.0f;	// the half width of the player box
	const float kEscapeWalk		= 240.0f;	// the walk that the escape from a ball tests for walls
	const float kRezzerReach		= 1200.0f;	// the fight goes to disable a security rezzer this near
	const float kLineStep			= 80.0f;	// the side step that the fight tests for a clear line of the disc
	const float kLineHoldMax		= 2.0f;		// the longest hold of the throws for a line that the server sees as not clear
	const float kGuardQuiet		= 3.0f;		// a fight without chase ends after this time with nothing that can shoot the player
	const float kGuardNoTarget		= 10.0f;	// a fight without chase ends after this time without a target
	const int kExploreOffTries		= 8;	// explore: the most walks to volumes that the graph does not reach
	const float kExploreWalkTime	= 60.0f;	// explore: a walk to one volume fails after this time
	const float kShooterChaseTime	= 12.0f;	// a fight without chase walks this long to a shooter that it cannot target
	const int kShooterChases		= 2;
	const float kShooterWalkHealth	= 0.5f;		// under this part of the health, a fight does not walk to a shooter: it retreats
	const float kFloorRetreatReach	= 3000.0f;	// the retreat under that floor goes to a health item this near
	// The time limit of a retreat walk: 10 s plus the way at this speed. The default "speed walk" moves the player at
	// about 137 units a second (the health-floor sandbox), "speed run" faster.
	const float kRetreatSpeed		= 120.0f;
	const float kSafeQuiet			= 3.0f;		// a spot where the player took no hit for this time is safe
	const float kSafeRetreatHealth	= 0.5f;		// under this part of the health, a hit sends the player back to the last safe spot
	const float kRetreatEvery		= 20.0f;
	const float kRetreatMin			= 300.0f;	// the safe spot of a retreat is at least this far from the hits	// at most one such retreat in this time: the walk goes on after it
	const float kGuardHurtRadius	= 5000.0f;	// the guard looks this far for the AI that hurt the player
	const float kNoLineCover		= 4.0f;		// an enemy that can shoot the player this long without a line of fire back: take cover
	const float kNoLineFinderCover	= 1.5f;		// the same for a Finder that hits the player
	const float kFinderMoving		= 20.0f;		// a Finder faster than this moves on its path
	const float kFinderStill		= 0.5f;		// a Finder counts as still only this long after its last move
	const float kRetreatStraight	= 400.0f;	// a retreat item this near on the same floor gets a straight walk when the planner fails
	const char* const kWeaponClassNames[] = { "none", "disc: block", "area: no block, keep moving", "hitscan: break the line of sight", "melee: keep away", "projectile: dodge" };

	std::string Format(const char* szFormat, ...)
	{
		char szBuf[2048];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		return szBuf;
	}

	std::string JsonString(const char* sz)
	{
		std::string s = "\"";
		for (; sz && *sz; ++sz)
		{
			unsigned char c = (unsigned char)*sz;
			if (c == '"' || c == '\\') { s += '\\'; s += (char)c; }
			else if (c < 0x20 || c >= 0x80) s += Format("\\u%04x", c);
			else s += (char)c;
		}
		return s + "\"";
	}

	std::string Lower(std::string s)
	{
		for (size_t i = 0; i < s.size(); ++i) s[i] = (char)tolower((unsigned char)s[i]);
		return s;
	}

	bool Contains(const std::string& sText, const std::string& sPart)
	{
		return Lower(sText).find(Lower(sPart)) != std::string::npos;
	}

	// True if the way turns by more than 30 degrees at the point w.
	bool IsTurn(const LTVector& vFrom, const LTVector& w, const LTVector& vNext)
	{
		LTVector vIn = w - vFrom, vOut = vNext - w;
		vIn.y = vOut.y = 0.0f;
		float fIn = vIn.Mag(), fOut = vOut.Mag();
		if (fIn < 1.0f || fOut < 1.0f) return false;
		return vIn.Dot(vOut) < 0.866f * fIn * fOut;
	}

	bool IsNumber(const std::string& s)
	{
		char* pEnd = LTNULL;
		if (s.empty()) return false;
		strtod(s.c_str(), &pEnd);
		return pEnd && *pEnd == 0;
	}

	float FlatDist(const LTVector& a, const LTVector& b)
	{
		float dx = a.x - b.x, dz = a.z - b.z;
		return (float)sqrt(dx * dx + dz * dz);
	}

	float Yaw(const LTVector& vDir)
	{
		return (float)atan2(vDir.x, vDir.z);
	}

	float Pitch(const LTVector& vDir)
	{
		float fFlat = (float)sqrt(vDir.x * vDir.x + vDir.z * vDir.z);
		return (float)-atan2(vDir.y, fFlat);
	}

	double FileTime(const char* szFile)
	{
		struct stat st;
		if (!szFile || stat(szFile, &st) != 0) return -1.0;
		return (double)st.st_mtime;
	}

	bool IsStartupState(GameState eState)
	{
		return eState == GS_UNDEFINED || eState == GS_SPLASHSCREEN || eState == GS_MOVIE || eState == GS_DEMOSCREEN;
	}

	const char* GameStateName(GameState eState)
	{
		switch (eState)
		{
			case GS_PLAYING: return "playing";
			case GS_EXITINGLEVEL: return "exiting";
			case GS_LOADINGLEVEL: return "loading";
			case GS_SPLASHSCREEN: return "splash";
			case GS_MENU: return "menu";
			case GS_POPUP: return "popup";
			case GS_SCREEN: return "screen";
			case GS_PAUSED: return "paused";
			case GS_DEMOSCREEN: return "demo";
			case GS_MOVIE: return "movie";
			default: return "undefined";
		}
	}

	struct NamedCommand
	{
		const char*	szName;
		int			nCommand;
	};

	const NamedCommand s_aCommandNames[] =
	{
		{ "forward", COMMAND_ID_FORWARD }, { "back", COMMAND_ID_REVERSE }, { "left", COMMAND_ID_STRAFE_LEFT },
		{ "right", COMMAND_ID_STRAFE_RIGHT }, { "jump", COMMAND_ID_JUMP }, { "crouch", COMMAND_ID_DUCK },
		{ "run", COMMAND_ID_RUN }, { "activate", COMMAND_ID_ACTIVATE }, { "fire", COMMAND_ID_FIRING },
		{ "altfire", COMMAND_ID_ALT_FIRING }, { "defend", COMMAND_ID_DEFEND }, { "turnleft", COMMAND_ID_LEFT },
		{ "turnright", COMMAND_ID_RIGHT }, { "quicksave", COMMAND_ID_QUICKSAVE }, { "quickload", COMMAND_ID_QUICKLOAD },
		{ "nextweapon", COMMAND_ID_NEXT_WEAPON }, { "prevweapon", COMMAND_ID_PREV_WEAPON },
	};

	int FindCommand(const std::string& sName)
	{
		for (size_t i = 0; i < sizeof(s_aCommandNames) / sizeof(s_aCommandNames[0]); ++i)
		{
			if (Lower(sName) == s_aCommandNames[i].szName) return s_aCommandNames[i].nCommand;
		}
		return IsNumber(sName) ? atoi(sName.c_str()) : -1;
	}

	bool IgnorePlayerFilter(HOBJECT hObj, void* /*pUserData*/)
	{
		return hObj != g_pLTClient->GetClientObject() && hObj != g_pPlayerMgr->GetMoveMgr()->GetObject();
	}

	// The engine calls these on the client shell interface, where they are public.
	void SendCommandOn(int nCommand) { static_cast<IClientShell*>(g_pGameClientShell)->OnCommandOn(nCommand); }
	void SendCommandOff(int nCommand) { static_cast<IClientShell*>(g_pGameClientShell)->OnCommandOff(nCommand); }

	CClientWeapon* GetCurrentWeapon()
	{
		CClientWeaponMgr* pWeaponMgr = g_pPlayerMgr->GetClientWeaponMgr();
		return pWeaponMgr ? (CClientWeapon*)pWeaponMgr->GetCurrentClientWeapon() : LTNULL;
	}

	// IsDiscAway and m_bFire are protected: a pointer to member through a derived class reads them.
	struct DiscState : public CClientWeaponDisc
	{
		static bool IsAway(const CClientWeaponDisc* pDisc) { return (pDisc->*(&DiscState::IsDiscAway))(); }
		// The fire key of the animation came: the weapon sends the throw in its next update.
		static bool IsLeaving(const CClientWeaponDisc* pDisc) { return pDisc->*(&DiscState::m_bFire); }
	};

	std::string WeaponName(int nWeapon)
	{
		const WEAPON* pWeapon = g_pWeaponMgr->GetWeapon(nWeapon);
		return pWeapon && pWeapon->szName ? pWeapon->szName : "";
	}
}

CTestBot& CTestBot::Instance()
{
	static CTestBot s_Bot;
	return s_Bot;
}

bool CTestBot::IsEnabled()
{
	static const char* s_szFile = getenv("LT_TESTBOT");
	return s_szFile && s_szFile[0];
}

CTestBot::CTestBot()
{
	m_bInit = false;
	m_bCurrent = false;
	m_nNextId = 1;
	m_fNextStatus = 0.0;
	m_nNextRequest = 1;
	m_nWorldEntries = 0;
	m_nFixedWMRequest = 0;
	m_nFixedWMEntry = -1;
	m_nLastStartMsgs = 0;
	m_nMsgTotal = 0;
	m_nLastActionTotal = 0;
	memset(m_abHeld, 0, sizeof(m_abHeld));
	memset(m_abWasHeld, 0, sizeof(m_abWasHeld));
	m_bFireLatched = false;
	m_bSetView = false;
	m_fYaw = m_fPitch = 0.0f;
	m_fMaxClimb = 70.0f;
	m_fAreaKeepMax = kAreaKeepMax;
	m_bLeadRelease = true;
	m_bAimChest = false;
	m_fMaxGap = 64.0f;
	m_bClimbAuto = m_bGapAuto = true;
	m_nEdgeStops = 0;
	m_fEdgeLog = -100.0f;
	m_nAIPaths = 0;
	m_nFallbacks = 0;
	m_nPathFails = 0;
	m_nReplans = 0;
	m_bPercept = true;
	m_fPerceptLog = 0.0f;
	m_nDeaths = 0;
	m_bWasDead = false;
	m_bRun = false;
	m_bCrouch = false;
	m_bSneak = false;
	m_bGuard = false;
	m_bReact = true;
	m_bReactRetreat = false;
	m_fLastHurt = m_fLastRetreat = -100.0f;
	m_fMoveStepTime = -100.0f;
	m_nSafeHealth = 0;
	m_fGuardRadius = 1500.0f;
	m_bGuardNoRezzer = false;
	m_bGuardHold = false;
	m_sGuardFriendGap.clear();
	m_nGuardRequest = 0;
	m_fGuardPoll = m_fGuardQuietUntil = -100.0f;
	m_nGuardHealth = 0;
	m_nHurtHealth = m_nHurtLost = 0;
	m_nHurtRequest = 0;
	m_bGuardFight = false;
	m_bNotes = false;
	m_fNotesRadius = 300.0f;
	m_nNotesRequest = 0;
	m_fNotesPoll = 0.0f;
	m_bNoteDetour = false;
	m_nNotesTaken = 0;
	m_nNotesFailed = 0;
	m_fEnergyReserve = 0.0f;
	m_bSkipCinematics = true;
	m_nCameraRequest = 0;
	m_fCameraPoll = -100.0f;
	m_fCinematicStart = -1.0f;
	m_fPopupSince = -1.0f;
}

bool CTestBot::IsHeld(int nCommand) const
{
	return nCommand >= 0 && nCommand < kMaxCommands && m_abWasHeld[nCommand];
}

float CTestBot::Now() const
{
	return g_pLTClient->GetTime();
}

void CTestBot::Log(const std::string& sId, const char* szStatus, const std::string& sText)
{
	std::string sFlat = sText;
	for (size_t i = 0; i < sFlat.size(); ++i)
	{
		if (sFlat[i] == '\n' || sFlat[i] == '\r') sFlat[i] = ' ';
	}
	std::string sLine = Format("LTBOT %s %s %s", sId.c_str(), szStatus, sFlat.c_str());
	// The engine console line holds 512 characters. The log file gets the whole line.
	g_pLTClient->CPrint("%.400s", sLine.c_str());
	FILE* pFile = fopen(m_sLogFile.c_str(), "a");
	if (!pFile) return;
	fprintf(pFile, "%.2f %s\n", Now(), sLine.c_str());
	fclose(pFile);
}

void CTestBot::Update()
{
	if (!IsEnabled()) return;
	if (!m_bInit)
	{
		m_bInit = true;
		m_sFile = getenv("LT_TESTBOT");
		m_sLogFile = m_sFile + ".log";
		m_sStatusFile = m_sFile + ".status.json";
		m_sStateFile = m_sFile + ".state.json";
		s_pfnIsCommandOn = g_pLTClient->IsCommandOn;
		g_pLTClient->IsCommandOn = BotIsCommandOn;
		Log("-", "info", "test bot on, commands from " + m_sFile);
	}

	const char* szWorld = g_pMissionMgr->GetCurrentWorldName();
	if (szWorld && m_sWorld != szWorld)
	{
		m_sWorld = szWorld;
		m_Talkers.clear();
	}
	bool bDead = IsPlaying() && g_pPlayerMgr->IsPlayerDead();
	if (bDead && !m_bWasDead)
	{
		m_nDeaths++;
		Log(m_bCurrent ? m_Current.sId : "-", "info", Format("death %d", m_nDeaths));
	}
	m_bWasDead = bDead;
	UpdateFixedWorldModels();
	UpdatePercept();
	ReadCommandFile();
	memset(m_abHeld, 0, sizeof(m_abHeld));
	m_bSetView = false;
	UpdateCinematic();
	UpdatePostload();
	UpdateTileLogBackground();

	if (!m_bCurrent && !m_Queue.empty())
	{
		m_Current = m_Queue.front();
		m_Queue.pop_front();
		m_bCurrent = true;
		Log(m_Current.sId, "start", m_Current.sLine);
		StartCommand(m_Current);
	}
	if (m_bCurrent)
	{
		std::string sResult;
		UpdatePopup();
		UpdateDuplicateDialog();
		UpdateOutrun();
		UpdateSafeSpot();
		if (!m_bReactRetreat) UpdateGuard();
		if (!m_bGuardFight && !m_bAlarmDetour && !m_bReactRetreat && !OutrunStopsFight()) UpdateNotes();
		UpdateAlarms();
		UpdateEnergyKeep();
		UpdateHurtLog();
		Status eStatus = kRunning;
		if (m_bGuardFight)
		{
			std::string sFight;
			Status eFight = kOk;
			if (OutrunStopsFight()) sFight = OutrunText();
			else eFight = UpdateFight(m_GuardCmd, sFight);
			if (eFight == kRunning && GuardFightUseless(sFight)) eFight = kOk;
			// A fight that lands no hit while the damager still hurts the player ends in a retreat, before the low health limit.
			if (eFight == kRunning && !m_sGuardDamager.empty() && m_Fight.nHits == 0 && Now() - m_GuardCmd.fStart > 4.0f && Now() - m_fLastHurt < 1.0f)
			{
				m_bGuardFight = false;
				if (StartReactRetreat(m_sGuardDamager))
				{
					ReleaseAll();
					Log(m_GuardCmd.sId, "ok", Format("stopped without a hit, health %u, hurt by %s", g_pPlayerStats->GetHealth(), m_sGuardDamager.c_str()));
				}
				else m_bGuardFight = true;
			}
			// A Finder that the disc cannot reach and that still hits the player, with no cover taken: leave its sight.
			std::string sWalled = m_bGuardFight && eFight == kRunning && Now() >= m_Fight.fCoverUntil && m_Fight.fFinderWalledSince > 0.0f && Now() - m_Fight.fFinderWalledSince > 2.0f ? WalledFinderHits() : std::string();
			if (!sWalled.empty())
			{
				m_bGuardFight = false;
				if (StartReactRetreat(sWalled, true))
				{
					ReleaseAll();
					Log(m_GuardCmd.sId, "ok", Format("no line of fire to the Finder %s and no cover, health %u: leave its sight (Finder wall rule)", sWalled.c_str(), g_pPlayerStats->GetHealth()));
				}
				else m_bGuardFight = true;
			}
			if (eFight == kRunning && Now() - m_GuardCmd.fStart > m_GuardCmd.fTimeout)
			{
				eFight = kFail;
				sFight = "timeout: " + sFight;
			}
			if (eFight != kRunning)
			{
				Log(m_GuardCmd.sId, eFight == kOk ? "ok" : "fail", sFight);
				m_bGuardFight = false;
				m_fGuardQuietUntil = Now() + (sFight.compare(0, 9, "no target") == 0 ? 12.0f : 4.0f);
				if (eFight == kFail)
				{
					eStatus = kFail;
					sResult = "guard fight: " + sFight;
				}
				else if (sFight.compare(0, 17, "the world changed") == 0)
				{
					eStatus = kOk;
					sResult = "guard fight: " + sFight;
				}
				else if (!StartDumpDetour())
				{
					RestartWalk(m_GuardCmd.fStart);
				}
			}
		}
		else if (m_bReactRetreat)
		{
			std::string sRetreat;
			Status eRetreat = UpdateCommand(m_ReactCmd, sRetreat);
			if (eRetreat == kRunning && Now() - m_ReactCmd.fStart > m_ReactCmd.fTimeout)
			{
				eRetreat = kFail;
				sRetreat = "timeout: " + sRetreat;
			}
			if (eRetreat != kRunning)
			{
				ReleaseAll();
				Log(m_ReactCmd.sId, eRetreat == kOk ? "ok" : "fail", "out of the line of fire: " + sRetreat);
				m_bReactRetreat = false;
				RestartWalk(m_ReactCmd.fStart);
			}
		}
		else if (m_bNoteDetour)
		{
			std::string sNote;
			Status eNote = UpdateCommand(m_NoteCmd, sNote);
			if (eNote == kRunning && Now() - m_NoteCmd.fStart > m_NoteCmd.fTimeout)
			{
				eNote = kFail;
				sNote = "timeout: " + sNote;
			}
			if (eNote != kRunning)
			{
				ReleaseAll();
				if (eNote == kOk) m_nNotesTaken++;
				else m_nNotesFailed++;
				Log(m_NoteCmd.sId, eNote == kOk ? "ok" : "fail", "build note " + m_NoteCmd.sTarget + ": " + sNote);
				m_bNoteDetour = false;
				RestartWalk(m_NoteCmd.fStart);
			}
		}
		else if (m_bDumpDetour)
		{
			UpdateDumpDetour();
		}
		else if (m_bAlarmDetour)
		{
			eStatus = UpdateAlarmDetour(sResult);
		}
		else if (m_bEnergyDetour)
		{
			eStatus = UpdateEnergyDetour(sResult);
		}
		else
		{
			eStatus = UpdateCommand(m_Current, sResult);
		}
		const std::string& v = m_Current.sVerb;
		bool bDeathOk = v == "load" || v == "quickload" || v == "reset" || v == "state" || v == "log" || v == "wait";
		if (eStatus == kRunning && !bDeathOk && g_pPlayerMgr->IsPlayerDead())
		{
			eStatus = kFail;
			sResult = "the player is dead";
		}
		if (eStatus == kRunning && !m_bGuardFight && !m_bAlarmDetour && Now() - m_Current.fStart > m_Current.fTimeout)
		{
			eStatus = kFail;
			sResult = Format("timeout after %.0f s%s%s", m_Current.fTimeout, sResult.empty() ? "" : ": ", sResult.c_str());
		}
		if (eStatus != kRunning) FinishCommand(eStatus, sResult);
	}
	// The disc of a fight throw leaves along the view of this frame. A walk can turn the view after the aim: a walk of
	// the fight (a retreat, a cover, a chase), or the walk of a holdout or of the next command after the fight ends.
	CClientWeaponDisc* pDisc = dynamic_cast<CClientWeaponDisc*>(GetCurrentWeapon());
	if (pDisc && ThrowPending(pDisc) && DiscState::IsLeaving(pDisc) && !m_Fight.bBlockNow) SetView(m_Fight.fThrowYaw, m_Fight.fThrowPitch);
	if (m_bFireLatched) Hold(COMMAND_ID_FIRING);
	if (m_bGuardFight || (m_bCurrent && m_Current.sVerb == "fight") || SweepFighting()) GuardFightEdge();
	UpdateStall();
	ApplyControls();
	WriteStatus(false);
}

// A loss of health outside a fight and outside a guard poll: the log names the last damager on the server.
void CTestBot::UpdateHurtLog()
{
	const std::string& v = m_Current.sVerb;
	if (v == "fight" || m_bGuardFight || ((m_bGuard || m_bReact) && m_nGuardHealth > 0) || !IsPlaying() || g_pPlayerMgr->IsPlayerDead())
	{
		m_nHurtHealth = 0;
		return;
	}
	uint32 nHealth = g_pPlayerStats->GetHealth();
	if (m_nHurtHealth > nHealth && !m_nHurtRequest)
	{
		m_nHurtLost = m_nHurtHealth - nHealth;
		m_nHurtRequest = SendRequest("threats 100");
	}
	m_nHurtHealth = nHealth;
	const Reply* pReply = m_nHurtRequest ? GetReply(m_nHurtRequest) : LTNULL;
	if (!pReply || !pReply->bDone) return;
	m_nHurtRequest = 0;
	std::istringstream in(pReply->sText);
	std::string sLine;
	while (std::getline(in, sLine))
	{
		char szName[128] = "";
		int nType = 0;
		if (sscanf(sLine.c_str(), "L %127s %d", szName, &nType) == 2) Log(m_Current.sId, "info", Format("%u health lost, last damager %s, damage type %d", m_nHurtLost, szName, nType));
	}
}

void CTestBot::UpdateSafeSpot()
{
	if (!IsPlaying() || g_pPlayerMgr->IsPlayerDead())
	{
		m_nSafeHealth = 0;
		return;
	}
	uint32 nHealth = g_pPlayerStats->GetHealth();
	if (m_nSafeHealth > nHealth) m_fLastHurt = Now();
	m_nSafeHealth = nHealth;
	if (Now() - m_fLastHurt < kSafeQuiet || m_bGuardFight || m_bReactRetreat || !g_pPlayerMgr->GetMoveMgr()->IsOnGround()) return;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);
	if (!m_aSafe.empty() && FlatDist(m_aSafe.back(), vFeet) < 48.0f) return;
	m_aSafe.push_back(vFeet);
	if (m_aSafe.size() > 64) m_aSafe.erase(m_aSafe.begin());
}

bool CTestBot::StartReactRetreat(const std::string& sDamager, bool bAnyHealth)
{
	if (!m_bReact || m_aSafe.empty() || Now() - m_fLastRetreat < kRetreatEvery || OutrunStopsFight()) return false;
	float fMax = (float)g_pPlayerStats->GetMaxHealth();
	if (fMax <= 0.0f || (!bAnyHealth && (float)g_pPlayerStats->GetHealth() > fMax * kSafeRetreatHealth)) return false;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	// The spot where the hits came was quiet for a time too, before the damager saw the player: go back to the newest safe
	// spot that is far enough from it.
	// A spot above the climb is often the ledge that the player dropped from: the walk cannot go back up.
	float fFeet = vPos.y - vDims.y;
	int nSafe = (int)m_aSafe.size() - 1;
	while (nSafe >= 0 && (FlatDist(vPos, m_aSafe[nSafe]) < kRetreatMin || m_aSafe[nSafe].y > fFeet + m_fMaxClimb)) --nSafe;
	if (nSafe < 0 || FlatDist(vPos, m_aSafe[nSafe]) > 1500.0f) return false;
	m_vSafe = m_aSafe[nSafe];
	float fDist = FlatDist(vPos, m_vSafe);
	m_fLastRetreat = Now();
	m_ReactCmd = Command();
	m_ReactCmd.sId = m_Current.sId + "r";
	m_ReactCmd.sVerb = "goto";
	m_ReactCmd.aArgs.push_back(Format("%.0f", m_vSafe.x));
	m_ReactCmd.aArgs.push_back(Format("%.0f", m_vSafe.y));
	m_ReactCmd.aArgs.push_back(Format("%.0f", m_vSafe.z));
	m_ReactCmd.aArgs.push_back("32");
	// The walk under fire must not stand still: 3 s more than the way at the walk speed.
	float fTimeout = LTMIN(15.0f, 3.0f + fDist / 120.0f);
	m_ReactCmd.aArgs.push_back("timeout");
	m_ReactCmd.aArgs.push_back(Format("%.0f", fTimeout));
	m_ReactCmd.sLine = Format("goto %.0f %.0f %.0f 32 timeout %.0f", m_vSafe.x, m_vSafe.y, m_vSafe.z, fTimeout);
	uint32 nLastActionTotal = m_nLastActionTotal;
	size_t nLastStartMsgs = m_nLastStartMsgs;
	StartCommand(m_ReactCmd);
	m_nLastActionTotal = nLastActionTotal;
	m_nLastStartMsgs = nLastStartMsgs;
	m_bReactRetreat = true;
	Log(m_ReactCmd.sId, "start", Format("%s (out of the line of fire of %s: health %u of %.0f, the last spot without a hit is %.0f away)", m_ReactCmd.sLine.c_str(),
		sDamager.c_str(), g_pPlayerStats->GetHealth(), fMax, fDist));
	return true;
}

void CTestBot::UpdateGuard()
{
	const std::string& v = m_Current.sVerb;
	bool bWalk = v == "goto" || v == "enter" || v == "use" || v == "talk" || v == "download" || v == "explore";
	// A guard fight starts the walk again: a take of items in an open window must end first.
	if (v == "use" && m_Current.nStage == 7) bWalk = false;
	if (v == "explore" && m_Explore.bSub && m_ExploreSub.nStage == 7) bWalk = false;
	// Without "guard on", the walks and the waits still react to a hit: the fight goes to the AI or the Finder that hurt the player.
	if (!m_bGuard && v == "wait") bWalk = true;
	const bool bHurtOnly = !bWalk && HurtOnlyWait(v);
	if (bHurtOnly) bWalk = true;
	if ((!m_bGuard && !m_bReact) || m_bGuardFight || !bWalk || !IsPlaying() || g_pPlayerMgr->IsPlayerDead())
	{
		m_nGuardRequest = 0;
		m_nGuardHealth = 0;
		return;
	}
	const Reply* pReply = m_nGuardRequest ? GetReply(m_nGuardRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		m_nGuardRequest = 0;
		m_sEnergyThreats = pReply->sText;
		m_fEnergyThreatsTime = Now();
		std::istringstream in(pReply->sText);
		std::string sLine, sShooter;
		uint32 nHealth = g_pPlayerStats->GetHealth();
		bool bHurt = m_nGuardHealth > 0 && nHealth < m_nGuardHealth;
		uint32 nLost = bHurt ? m_nGuardHealth - nHealth : 0;
		m_nGuardHealth = nHealth;
		std::string sDamager;
		std::map<std::string, float> mapEnemyDist;
		while (std::getline(in, sLine))
		{
			char szName[128] = "";
			int nType = 0;
			if (bHurt && sscanf(sLine.c_str(), "L %127s %d", szName, &nType) == 2)
			{
				Log(m_Current.sId, "info", Format("%u health lost on the walk, last damager %s, damage type %d", nLost, szName, nType));
				sDamager = szName;
				bHurt = false;
			}
			LTVector vPos, vVel;
			float fHalf = 0.0f, fDist = 0.0f;
			int nLos = 0, nTargets = 0, nShoot = 0;
			if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d", szName, &vPos.x, &vPos.y, &vPos.z, &vVel.x, &vVel.y, &vVel.z,
				&fHalf, &fDist, &nLos, &nTargets, &nShoot) == 12)
			{
				mapEnemyDist[szName] = fDist;
				if (m_bGuard && sShooter.empty() && nShoot && fDist < m_fGuardRadius) sShooter = Format("%s at %.0f can shoot the player", szName, fDist);
			}
			float fHealth = 0.0f;
			int nSees = 0;
			// Only the disc destroys a Finder: without it, a stop under its fire only adds hits.
			if (sscanf(sLine.c_str(), "F %127s %f %f %f %d %f", szName, &vPos.x, &vPos.y, &vPos.z, &nSees, &fHealth) == 6 && fHealth > 0.0f && HasDisc())
			{
				LTVector vPlayer, vPlayerDims;
				GetPlayerPos(vPlayer, vPlayerDims);
				mapEnemyDist[szName] = vPos.Dist(vPlayer);
				if (m_bGuard && sShooter.empty() && nSees && vPos.Dist(vPlayer) < m_fGuardRadius) sShooter = Format("the Finder %s at %.0f sees the player", szName, vPos.Dist(vPlayer));
			}
		}
		// An enemy that hurts the player ends the quiet time after a guard fight, also if the server says that it cannot shoot,
		// and also from beyond the guard radius (an IC disc flies 5000): the fight radius then takes it in.
		float fFightRadius = m_fGuardRadius;
		if (!sDamager.empty() && mapEnemyDist.count(sDamager))
		{
			float fDamagerDist = mapEnemyDist[sDamager];
			if (sShooter.empty()) sShooter = Format("%s at %.0f hurt the player%s", sDamager.c_str(), fDamagerDist, m_bGuard ? "" : ", react");
			if (fDamagerDist + 200.0f > fFightRadius) fFightRadius = fDamagerDist + 200.0f;
			m_fGuardQuietUntil = Now();
		}
		// A fall reports the player as the damager: no line of fire to leave.
		if (!sDamager.empty() && mapEnemyDist.count(sDamager) && !UnarmedNearGoal() && StartReactRetreat(sDamager)) return;
		if (bHurtOnly && (sDamager.empty() || !mapEnemyDist.count(sDamager))) sShooter.clear();
		if (!sShooter.empty() && Now() >= m_fGuardQuietUntil && NoFightUnarmed(sShooter, sDamager)) sShooter.clear();
		if (!sShooter.empty() && Now() >= m_fGuardQuietUntil && !OutrunStopsFight())
		{
			m_GuardCmd = Command();
			m_GuardCmd.sId = m_Current.sId + "g";
			m_sGuardDamager = sDamager;
			m_GuardCmd.sVerb = "fight";
			m_GuardCmd.aArgs.push_back(Format("%.0f", fFightRadius));
			m_GuardCmd.aArgs.push_back("nochase");
			m_GuardCmd.aArgs.push_back("minhealth");
			m_GuardCmd.aArgs.push_back("10");
			if (m_bGuardNoRezzer) m_GuardCmd.aArgs.push_back("norezzer");
			if (m_bGuardHold) { m_GuardCmd.aArgs.push_back("noretreat"); m_GuardCmd.aArgs.push_back("nocover"); }
			if (!m_sGuardFriendGap.empty()) { m_GuardCmd.aArgs.push_back("friendgap"); m_GuardCmd.aArgs.push_back(m_sGuardFriendGap); }
			m_GuardCmd.sLine = "fight " + m_GuardCmd.aArgs[0] + " nochase minhealth 10" + (m_bGuardNoRezzer ? " norezzer" : "") + (m_bGuardHold ? " noretreat nocover" : "") + (m_sGuardFriendGap.empty() ? "" : " friendgap " + m_sGuardFriendGap);
			m_GuardCmd.fStart = Now();
			m_GuardCmd.fTimeout = 120.0f;
			m_GuardCmd.fStageTime = m_GuardCmd.fStart;
			m_bGuardFight = true;
			Log(m_GuardCmd.sId, "start", m_GuardCmd.sLine + (m_bGuard ? " (guard: " : " (") + sShooter + ")");
		}
	}
	if (!m_nGuardRequest && Now() - m_fGuardPoll >= 0.25f)
	{
		m_nGuardRequest = SendRequest(Format("threats %.0f", LTMAX(m_fGuardRadius, kGuardHurtRadius)));
		m_fGuardPoll = Now();
	}
}

bool CTestBot::IsWalkStage(const Command& cmd) const
{
	const std::string& v = cmd.sVerb;
	if (v == "goto") return true;
	if (v == "enter" || v == "use" || v == "talk" || v == "download") return cmd.nStage == 1 && cmd.nPose < 0;
	return false;
}

void CTestBot::RestartWalk(float fPausedSince)
{
	// The walk starts again from where the break left the player. The time of the break does not count.
	m_Current.fStart += Now() - fPausedSince;
	m_Current.nStage = 0;
	m_Current.nTries = m_Current.nPresses = 0;
	m_Current.nPose = -2;
	m_Current.aTriedPoses.clear();
	m_Current.nApproach = 0;
	m_Current.fStageTime = Now();
	m_Current.fValue = 0.0f;
	m_Current.nValue = 0;
	if (m_Current.bTarget) m_Current.nRequest = 0;
	m_Current.move = Mover();
}

void CTestBot::UpdateNotes()
{
	if (!m_bNotes || m_bNoteDetour || !IsWalkStage(m_Current) || !IsPlaying() || g_pPlayerMgr->IsPlayerDead())
	{
		m_nNotesRequest = 0;
		return;
	}
	const Reply* pReply = m_nNotesRequest ? GetReply(m_nNotesRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		m_nNotesRequest = 0;
		std::istringstream in(pReply->sText);
		std::string sLine;
		LTVector vPlayer, vDims;
		GetPlayerPos(vPlayer, vDims);
		while (std::getline(in, sLine))
		{
			char szName[128] = "";
			LTVector vPos;
			float fDist = 0.0f;
			int nLos = 0;
			if (sscanf(sLine.c_str(), "N %127s %f %f %f %f %d", szName, &vPos.x, &vPos.y, &vPos.z, &fDist, &nLos) != 6) continue;
			std::string sKey = m_sWorld + "/" + szName;
			if (m_NotesTried.count(sKey) || Lower(szName) == Lower(m_Current.sTarget)) continue;
			// A note on another floor or behind a wall needs a long way: the route does not leave for it.
			if (!nLos || fabsf(vPos.y - (vPlayer.y - vDims.y)) > 120.0f) continue;
			m_NotesTried.insert(sKey);
			m_NoteCmd = Command();
			m_NoteCmd.sId = m_Current.sId + "n";
			m_NoteCmd.sVerb = "use";
			m_NoteCmd.aArgs.push_back(szName);
			m_NoteCmd.aArgs.push_back("timeout");
			m_NoteCmd.aArgs.push_back("15");
			m_NoteCmd.sLine = Format("use %s timeout 15", szName);
			// The detour is not an action of the script: a wait-for after the walk sees the messages since the walk started.
			uint32 nLastActionTotal = m_nLastActionTotal;
			size_t nLastStartMsgs = m_nLastStartMsgs;
			StartCommand(m_NoteCmd);
			m_nLastActionTotal = nLastActionTotal;
			m_nLastStartMsgs = nLastStartMsgs;
			m_bNoteDetour = true;
			Log(m_NoteCmd.sId, "start", Format("%s (build note at %.0f from the player, on the walk of %s)", m_NoteCmd.sLine.c_str(), fDist, m_Current.sId.c_str()));
			return;
		}
	}
	if (!m_nNotesRequest && Now() - m_fNotesPoll >= 0.5f)
	{
		m_nNotesRequest = SendRequest(Format("notes %.0f", m_fNotesRadius));
		m_fNotesPoll = Now();
	}
}

// A popup text that opens after the script closed the last one (a note, a late dialogue text) stops every walk.
// A player closes it with any key (CInterfaceMgr::OnKeyDown, GS_POPUP): the bot does the same after 1.5 s.
void CTestBot::UpdatePopup()
{
	const bool bPopup = g_pInterfaceMgr->GetGameState() == GS_POPUP && g_pInterfaceMgr->IsPopupVisible();
	const std::string& v = m_Current.sVerb;
	const bool bWaits = v == "escape" || v == "wait" || v == "wait-for" || v == "state" || v == "shot" || v == "log";
	if (!bPopup || !m_bCurrent || bWaits)
	{
		m_fPopupSince = -1.0f;
		return;
	}
	if (m_fPopupSince < 0.0f) m_fPopupSince = Now();
	if (Now() - m_fPopupSince < 1.5f) return;
	g_pInterfaceMgr->ClosePopup();
	m_fPopupSince = -1.0f;
	Log(m_Current.sId, "info", "a popup text stops the command: close it, as a key press does");
}

static const float kCinematicSkipDelay = 1.0f;

void CTestBot::UpdateCinematic()
{
	const std::string sId = m_bCurrent ? m_Current.sId : "-";
	if (!IsPlaying() || !g_pPlayerMgr->IsUsingExternalCamera())
	{
		if (m_fCinematicStart >= 0.0f)
			Log(sId, "info", Format("cinematic end after %.1f s", Now() - m_fCinematicStart));
		m_fCinematicStart = -1.0f;
		m_nCameraRequest = 0;
		m_sCinematicLogged.clear();
		return;
	}
	if (m_fCinematicStart < 0.0f) m_fCinematicStart = Now();
	if (!m_nCameraRequest)
	{
		if (Now() >= m_fCameraPoll) m_nCameraRequest = SendRequest("cameras");
		return;
	}
	const Reply* pReply = GetReply(m_nCameraRequest);
	if (pReply && !pReply->bDone) return;
	m_nCameraRequest = 0;
	m_fCameraPoll = Now() + 1.0f;
	if (!pReply || !pReply->bOk) return;
	// One line for each Camera that is on: <name> <can skip 0|1>.
	std::istringstream in(pReply->sText);
	std::string sName, sCanSkip, sFixed;
	int nCanSkip = 0;
	while (in >> sName >> nCanSkip)
	{
		std::string& sList = nCanSkip ? sCanSkip : sFixed;
		sList += (sList.empty() ? "" : " ") + sName;
	}
	const bool bRiding = CLightCycleClientMgr::Instance().IsLocalRiding();
	if (m_bSkipCinematics && !bRiding && !sCanSkip.empty())
	{
		// A skip in the first frames runs the cleanup command before the first update of the AIs. Their
		// initial commands then undo it (m01-02: IntroClean shows Byte, then the Initial "Hidden 1" of Byte hides it).
		if (Now() - m_fCinematicStart < kCinematicSkipDelay) return;
		if (m_sCinematicLogged != sCanSkip) Log(sId, "info", "skip cinematic " + sCanSkip);
		m_sCinematicLogged = sCanSkip;
		// Retail: Space in a cinematic sends an activation, and the server sends SKIP to each Camera that is on.
		// If the last Camera stops, the same activation goes on and takes the player off a vehicle: a light cycle too.
		if (!g_pInterfaceMgr->OnKeyDown(SDLK_SPACE, 0)) g_pPlayerMgr->OnKeyDown(SDLK_SPACE, 0);
		return;
	}
	std::string sAll = sCanSkip + (sCanSkip.empty() || sFixed.empty() ? "" : " ") + sFixed;
	if (!sAll.empty() && m_sCinematicLogged != sAll)
	{
		Log(sId, "info", "cinematic " + sAll + (m_bSkipCinematics ? (bRiding ? " plays: the player rides a light cycle" : " cannot be skipped") : " plays"));
		m_sCinematicLogged = sAll;
	}
}

void CTestBot::FinishCommand(Status eStatus, const std::string& sResult)
{
	Log(m_Current.sId, eStatus == kOk ? "ok" : "fail", sResult);
	if (m_Current.sVerb == "ride")
	{
		CLightCycleAutopilot::SetBotRide(false);
		CLightCycleAutopilot::SetBotFight(false);
	}
	m_sLastResult = "{\"id\":" + JsonString(m_Current.sId.c_str()) + ",\"ok\":" + (eStatus == kOk ? "true" : "false") +
		",\"text\":" + JsonString(sResult.c_str()) + "}";
	m_bCurrent = false;
	// A failed command stops the queue: the next commands expect its result.
	if (eStatus == kFail && !m_Queue.empty())
	{
		Log("-", "info", Format("%u queued commands dropped after the failure", (unsigned)m_Queue.size()));
		for (size_t i = 0; i < m_Queue.size(); ++i) Log(m_Queue[i].sId, "fail", "dropped: an earlier command failed");
		m_Queue.clear();
	}
	WriteStatus(true);
}

void CTestBot::ReleaseAll()
{
	memset(m_abHeld, 0, sizeof(m_abHeld));
	m_bFireLatched = false;
}

void CTestBot::GuardFightEdge()
{
	if (!IsPlaying() || g_pPlayerMgr->IsPlayerDead() || !g_pPlayerMgr->GetMoveMgr()->IsOnGround()) return;
	// A walk of the fight (a chase, a walk to an item) follows a path that the planner checked, with its jumps and drops.
	if (m_fMoveStepTime == Now()) return;
	LTVector vFwd(sinf(m_fYaw), 0.0f, cosf(m_fYaw)), vRight(cosf(m_fYaw), 0.0f, -sinf(m_fYaw));
	LTVector vKeys(0.0f, 0.0f, 0.0f);
	if (m_abHeld[COMMAND_ID_FORWARD]) vKeys += vFwd;
	if (m_abHeld[COMMAND_ID_REVERSE]) vKeys -= vFwd;
	if (m_abHeld[COMMAND_ID_STRAFE_RIGHT]) vKeys += vRight;
	if (m_abHeld[COMMAND_ID_STRAFE_LEFT]) vKeys -= vRight;
	LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
	vVel.y = 0.0f;
	float fSpeed = vVel.Mag();
	// The keys set the way; without keys, the speed carries the player on.
	LTVector vDir = vKeys.MagSqr() > 0.01f ? vKeys : (fSpeed > 60.0f ? vVel : LTVector(0.0f, 0.0f, 0.0f));
	if (vDir.MagSqr() < 0.01f) return;
	vDir.Normalize();
	// A fall deeper than the longest drop of a walk, into a void or into a damage volume: no plan of the walks takes it.
	const float kVoidDrop = 320.0f;
	float fAhead = 40.0f + fSpeed * 0.2f;
	if (HasFloorAhead(vDir, kVoidDrop, 40.0f) && HasFloorAhead(vDir, kVoidDrop, fAhead)) return;
	static const int s_anMoves[4] = { COMMAND_ID_FORWARD, COMMAND_ID_REVERSE, COMMAND_ID_STRAFE_LEFT, COMMAND_ID_STRAFE_RIGHT };
	for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
	// The opposite keys brake the player before the edge.
	HoldDirection(-vDir);
	m_nEdgeStops++;
	if (Now() - m_fEdgeLog > 1.0f)
	{
		m_fEdgeLog = Now();
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		Log(m_bGuardFight ? m_GuardCmd.sId : m_Current.sId, "info", Format("edge guard: no floor within %.0f under the way %.0f ahead of (%.0f %.0f %.0f), or a damage volume: the fight move stops (%d stops)",
			kVoidDrop, fAhead, vPos.x, vPos.y - vDims.y, vPos.z, m_nEdgeStops));
	}
}

void CTestBot::ApplyControls()
{
	// The engine sends OnCommandOn and OnCommandOff on each change of a key state. The bot does the same,
	// because some code reads these events and not IsCommandOn.
	for (int i = 0; i < kMaxCommands; ++i)
	{
		if (m_abHeld[i] == m_abWasHeld[i]) continue;
		m_abWasHeld[i] = m_abHeld[i];
		if (m_abHeld[i]) SendCommandOn(i);
		else SendCommandOff(i);
	}
	if (m_bSetView && IsPlaying())
	{
		g_pPlayerMgr->SetPitch(m_fPitch);
		g_pPlayerMgr->SetYaw(m_fYaw);
		g_pPlayerMgr->SetPlayerPitch(m_fPitch);
		g_pPlayerMgr->SetPlayerYaw(m_fYaw);
	}
}

void CTestBot::SetView(float fYaw, float fPitch)
{
	m_bSetView = true;
	m_fYaw = fYaw;
	m_fPitch = LTCLAMP(fPitch, -1.4f, 1.4f);
}

void CTestBot::AimAt(const LTVector& vPoint)
{
	LTVector vDir = vPoint - GetEyePos();
	SetView(Yaw(vDir), Pitch(vDir));
}

void CTestBot::ReadCommandFile()
{
	std::string sReading = m_sFile + ".reading";
	if (rename(m_sFile.c_str(), sReading.c_str()) != 0) return;
	FILE* pFile = fopen(sReading.c_str(), "r");
	if (!pFile) return;
	char szLine[4096];
	while (fgets(szLine, sizeof(szLine), pFile))
	{
		std::string sLine = szLine;
		while (!sLine.empty() && (sLine[sLine.size() - 1] == '\n' || sLine[sLine.size() - 1] == '\r' || sLine[sLine.size() - 1] == ' ')) sLine.erase(sLine.size() - 1);
		size_t nStart = sLine.find_first_not_of(" \t");
		if (nStart == std::string::npos || sLine[nStart] == '#') continue;
		AddCommand(sLine.substr(nStart));
	}
	fclose(pFile);
	remove(sReading.c_str());
}

void CTestBot::AddCommand(const std::string& sText)
{
	Command cmd;
	std::string sLine = sText;
	if (sLine[0] == '@')
	{
		size_t nSpace = sLine.find(' ');
		cmd.sId = sLine.substr(1, nSpace == std::string::npos ? std::string::npos : nSpace - 1);
		sLine = nSpace == std::string::npos ? "" : sLine.substr(nSpace + 1);
	}
	else
	{
		cmd.sId = Format("b%d", m_nNextId++);
	}
	cmd.sLine = sLine;
	size_t nPos = 0;
	while (nPos < sLine.size())
	{
		size_t nStart = sLine.find_first_not_of(' ', nPos);
		if (nStart == std::string::npos) break;
		size_t nEnd = sLine.find(' ', nStart);
		cmd.aArgs.push_back(sLine.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart));
		nPos = nEnd == std::string::npos ? sLine.size() : nEnd;
	}
	if (cmd.aArgs.empty()) return;
	cmd.sVerb = Lower(cmd.aArgs[0]);
	cmd.aArgs.erase(cmd.aArgs.begin());
	size_t nRest = sLine.find(' ');
	cmd.sRest = nRest == std::string::npos ? "" : sLine.substr(sLine.find_first_not_of(' ', nRest) == std::string::npos ? sLine.size() : sLine.find_first_not_of(' ', nRest));

	// "abort" acts at once: it stops the running command and empties the queue.
	if (cmd.sVerb == "abort")
	{
		if (m_bCurrent) FinishCommand(kFail, "aborted");
		for (size_t i = 0; i < m_Queue.size(); ++i) Log(m_Queue[i].sId, "fail", "aborted");
		m_Queue.clear();
		ReleaseAll();
		Log(cmd.sId, "ok", "aborted");
		return;
	}
	m_Queue.push_back(cmd);
}

uint32 CTestBot::SendRequest(const std::string& sRequest)
{
	uint32 nId = m_nNextRequest++;
	Reply reply;
	reply.bDone = false;
	reply.bOk = false;
	reply.hObject = LTNULL;
	reply.fSent = RealTime();
	m_Replies[nId] = reply;
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_TESTBOT);
	cMsg.Writeuint8(kTestBotMsg_Request);
	cMsg.Writeuint32(nId);
	cMsg.WriteString(sRequest.substr(0, kTestBotMaxText - 1).c_str());
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
	return nId;
}

const CTestBot::Reply* CTestBot::GetReply(uint32 nId)
{
	std::map<uint32, Reply>::iterator it = m_Replies.find(nId);
	if (it == m_Replies.end()) return LTNULL;
	if (!it->second.bDone && RealTime() - it->second.fSent > kRequestTimeout)
	{
		it->second.bDone = true;
		it->second.bOk = false;
		it->second.sText = "the server did not answer";
	}
	return &it->second;
}

void CTestBot::OnMessage(ILTMessage_Read* pMsg)
{
	if (!IsEnabled()) return;
	static char s_szText[kTestBotMaxText];
	uint8 nType = pMsg->Readuint8();
	if (nType == kTestBotMsg_Reply)
	{
		uint32 nId = pMsg->Readuint32();
		std::map<uint32, Reply>::iterator it = m_Replies.find(nId);
		bool bOk = pMsg->Readuint8() != 0;
		HOBJECT hObj = pMsg->ReadObject();
		pMsg->ReadString(s_szText, sizeof(s_szText));
		if (it == m_Replies.end()) return;
		it->second.bDone = true;
		it->second.bOk = bOk;
		it->second.hObject = hObj;
		it->second.sText = s_szText;
	}
	else if (nType == kTestBotMsg_LevelMsg)
	{
		LevelMsg msg;
		pMsg->ReadString(s_szText, sizeof(s_szText));
		msg.sSender = s_szText;
		pMsg->ReadString(s_szText, sizeof(s_szText));
		msg.sOwner = s_szText;
		pMsg->ReadString(s_szText, sizeof(s_szText));
		msg.sTargets = s_szText;
		pMsg->ReadString(s_szText, sizeof(s_szText));
		msg.sMsg = s_szText;
		msg.nFlags = pMsg->Readuint8();
		m_LevelMsgs.push_back(msg);
		m_nMsgTotal++;
		TrackTalkIcon(msg);
		TrackWalkIn(msg);
		if (m_LevelMsgs.size() > 4000)
		{
			const size_t nDrop = 2000;
			m_LevelMsgs.erase(m_LevelMsgs.begin(), m_LevelMsgs.begin() + nDrop);
			m_nLastStartMsgs = m_nLastStartMsgs > nDrop ? m_nLastStartMsgs - nDrop : 0;
			m_Current.nMsgSeen = m_Current.nMsgSeen > nDrop ? m_Current.nMsgSeen - nDrop : 0;
		}
	}
}

bool CTestBot::IsPlaying() const
{
	return g_pInterfaceMgr->GetGameState() == GS_PLAYING && g_pPlayerMgr->IsPlayerInWorld();
}

bool CTestBot::GetPlayerPos(LTVector& vPos, LTVector& vDims) const
{
	HOBJECT hPlayer = g_pPlayerMgr->GetMoveMgr()->GetObject();
	if (!hPlayer) return false;
	g_pLTClient->GetObjectPos(hPlayer, &vPos);
	g_pPhysicsLT->GetObjectDims(hPlayer, &vDims);
	return true;
}

LTVector CTestBot::GetEyePos() const
{
	LTVector vPos(0.0f, 0.0f, 0.0f);
	HOBJECT hCamera = g_pPlayerMgr->GetCamera();
	if (hCamera) g_pLTClient->GetObjectPos(hCamera, &vPos);
	return vPos;
}

bool CTestBot::HasLineOfSight(const LTVector& vFrom, const LTVector& vTo, HOBJECT hTarget) const
{
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = vFrom;
	query.m_To = vTo;
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = IgnorePlayerFilter;
	if (!g_pLTClient->IntersectSegment(&query, &info)) return true;
	if (hTarget && info.m_hObject == hTarget) return true;
	// A character model is not solid on the client: its hit box is a separate object.
	CCharacterFX* pChar = g_pGameClientShell->GetSFXMgr()->GetCharacterFromHitBox(info.m_hObject);
	return pChar && pChar->GetServerObj() == hTarget;
}

// The nearest character that the crosshair shows as an enemy, with a line of sight from the eye.
HOBJECT CTestBot::FindEnemy(float fRadius, int& nHidden, LTVector& vAim) const
{
	nHidden = 0;
	HOBJECT hBest = LTNULL;
	float fBest = 0.0f;
	LTVector vEye = GetEyePos();
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	if (!pList) return LTNULL;
	for (int i = 0; i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD) continue;
		HOBJECT hObj = pChar->GetServerObj();
		if (!hObj) continue;
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		if (!(dwFlags & FLAG_VISIBLE)) continue;
		LTVector vPos, vDims;
		g_pLTClient->GetObjectPos(hObj, &vPos);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
		float fDist = vPos.Dist(vEye);
		if (fDist > fRadius) continue;
		LTVector vChest = vPos + LTVector(0.0f, vDims.y * 0.3f, 0.0f);
		if (!HasLineOfSight(vEye, vChest, hObj) && !HasLineOfSight(vEye, vPos, hObj))
		{
			nHidden++;
			continue;
		}
		if (!hBest || fDist < fBest)
		{
			hBest = hObj;
			fBest = fDist;
			vAim = vChest;
		}
	}
	return hBest;
}

void CTestBot::UpdateJumpLimits()
{
	if (!IsPlaying() || (!m_bClimbAuto && !m_bGapAuto)) return;
	TestBotNav::JumpModel model = TestBotNav::GetJumpModel();
	// The jump speed comes from the server some frames after a load.
	if (model.fJumpSpeed < 100.0f) return;
	float fClimb = m_fMaxClimb, fGap = m_fMaxGap;
	// The box must pass over the ledge near the top of the rise: keep a margin.
	if (m_bClimbAuto) fClimb = floorf(TestBotNav::JumpRise(model) - 8.0f);
	// The walk comes to a gap at the speed of its mode. A gap is from cell centre to cell centre; the box (48 wide) can take off
	// and land over the edges, so 0.9 of the flight keeps a margin.
	if (m_bGapAuto) fGap = floorf(LTMAX(64.0f, 0.9f * TestBotNav::JumpLength(model, m_bRun ? model.fRunSpeed : model.fWalkSpeed, 0.0f, m_bRun ? model.fRunSpeed : model.fWalkSpeed)));
	if (fClimb == m_fMaxClimb && fGap == m_fMaxGap) return;
	m_fMaxClimb = fClimb;
	m_fMaxGap = fGap;
	float fStair = -1.0f;
	g_pPhysicsLT->GetStairHeight(fStair);
	Log(m_bCurrent ? m_Current.sId : "-", "info", Format("jump model: speed %.0f, gravity %.0f, rise %.0f, run %.0f, walk %.0f, stair step %.1f: the planner climbs %.0f and jumps gaps of %.0f",
		model.fJumpSpeed, model.fGravity, TestBotNav::JumpRise(model), model.fRunSpeed, model.fWalkSpeed, fStair, m_fMaxClimb, m_fMaxGap));
}

bool CTestBot::StraightGapJump(const LTVector& vPos, float fFeet, const LTVector& vDims, LTVector vDir, float fDist, float fSpeed) const
{
	vDir.y = 0.0f;
	if (vDir.MagSqr() < 1.0f) return false;
	vDir.Normalize();
	// A slow player jumps nearer the edge: a jump from a stop flies short.
	LTVector vAhead = vPos + vDir * LTCLAMP(fSpeed * 0.15f, 24.0f, 64.0f);
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = vAhead;
	query.m_To = vAhead - LTVector(0.0f, vDims.y + kGapDrop, 0.0f);
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = IgnorePlayerFilter;
	if (g_pLTClient->IntersectSegment(&query, &info)) return false;
	// Jump over the gap only if the floor on the far side is in the reach of the jump model at this speed: never into a void.
	TestBotNav::JumpModel model = TestBotNav::GetJumpModel();
	float fCap = m_bRun ? model.fRunSpeed : model.fWalkSpeed;
	float fLength = LTMAX(64.0f, TestBotNav::JumpLength(model, fSpeed, 0.0f, fCap));
	float fFar = 0.0f, fLand = 0.0f;
	// The box lands with a part over the floor: the box test at 0.9 of the length keeps a margin.
	LTVector vFar = vPos + vDir * LTMIN(fLength * 0.9f, fDist), vLand = vPos + vDir * LTMIN(fLength, fDist);
	return TestBotNav::BoxFloorUnder(vFar.x, vFar.z, fFeet + 40.0f, vDims.x, fFar) && fFar > fFeet - 48.0f
		&& TestBotNav::FloorUnder(vLand.x, vLand.z, fFeet + 40.0f, fLand) && fLand > fFeet - 48.0f;
}

std::string CTestBot::JumpTooShort(const LTVector& vPos, float fFeet, const LTVector& vLanding, float fSpeed) const
{
	TestBotNav::JumpModel model = TestBotNav::GetJumpModel();
	float fCap = m_bRun ? model.fRunSpeed : model.fWalkSpeed;
	float fRise = vLanding.y - fFeet;
	// The box lands with its front half on the floor: the centre can come down short of the landing point by a half width.
	float fNeed = FlatDist(vPos, vLanding) - kPlayerRadius;
	float fCan = TestBotNav::JumpLength(model, fSpeed, fRise, fCap);
	// A slow jump up starts against the face of the ledge: only the way over the top counts, and the box must come down a
	// step onto the top (the edge of a bar or a pipe is round: m02-04, the bar at z 3450).
	if (fRise > kStepUp && fSpeed < 40.0f && FaceAhead(vPos, fFeet, vLanding, kPlayerRadius + 12.0f))
	{
		fCan = TestBotNav::JumpLengthOverTop(model, fRise, fCap);
		fNeed += 16.0f;
	}
	if (fCan < 0.0f || fCan >= fNeed) return std::string();
	if (RunUpRoom(vPos, vLanding) <= 0.0f)
	{
		return Format("the jump to (%.0f %.0f %.0f) needs %.0f and the speed %.0f gives %.0f, but no floor for a run-up: jump", vLanding.x, vLanding.y, vLanding.z, fNeed, fSpeed, fCan);
	}
	return Format("the jump to (%.0f %.0f %.0f) needs %.0f, the speed %.0f gives %.0f (%.0f at full speed): a run-up first", vLanding.x, vLanding.y, vLanding.z,
		fNeed, fSpeed, fCan, TestBotNav::JumpLength(model, fCap, fRise, fCap));
}

float CTestBot::RunUpRoom(const LTVector& vPos, const LTVector& vLanding) const
{
	LTVector vBack = vPos - vLanding;
	vBack.y = 0.0f;
	if (vBack.MagSqr() < 1.0f) return 0.0f;
	vBack.Normalize();
	// The centre of the box must stay over the floor: a box test passes with the centre over a void.
	LTVector vDims;
	LTVector vEye;
	GetPlayerPos(vEye, vDims);
	float fFeet = vEye.y - vDims.y;
	float aRoom[3] = { 40.0f, 72.0f, 104.0f };
	int nRoom = 0;
	for (; nRoom < 3; ++nRoom)
	{
		LTVector v = vPos + vBack * aRoom[nRoom];
		float fFloor = 0.0f;
		if (!TestBotNav::FloorUnder(v.x, v.z, fFeet + 24.0f, fFloor) || fFloor < fFeet - kFallHeight) break;
	}
	return nRoom == 3 ? 96.0f : (nRoom >= 1 ? 32.0f : 0.0f);
}

bool CTestBot::FaceAhead(const LTVector& vPos, float fFeet, const LTVector& vLanding, float fWithin) const
{
	LTVector vDir = vLanding - vPos;
	vDir.y = 0.0f;
	if (vDir.MagSqr() < 1.0f) return false;
	vDir.Normalize();
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = LTVector(vPos.x, fFeet + LTMIN(kStepUp, vLanding.y - fFeet - 4.0f), vPos.z);
	query.m_To = query.m_From + vDir * fWithin;
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = IgnorePlayerFilter;
	return !!g_pLTClient->IntersectSegment(&query, &info);
}

bool CTestBot::RunUpAtTakeOff(const Mover& move, const LTVector& vPos, float fSpeed) const
{
	LTVector vTake = move.nNext ? move.aPoints[move.nNext - 1].vPos : move.vFrom;
	LTVector vDir = move.aPoints[move.nNext].vPos - vTake, vRel = vPos - vTake;
	vDir.y = vRel.y = 0.0f;
	if (vDir.MagSqr() < 1.0f) return true;
	vDir.Normalize();
	// The player must run forward again: the back-up also passes the take-off point.
	LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
	vVel.y = 0.0f;
	if (vVel.Dot(vDir) < fSpeed * 0.5f) return false;
	float fLead = LTCLAMP(fSpeed * g_pGameClientShell->GetFrameTime() * 2.0f + 4.0f, 14.0f, 40.0f);
	return vRel.Dot(vDir) >= -fLead;
}

void CTestBot::StartMove(Mover& move, const LTVector& vGoal, float fRadius, Mover::Mode eMode, bool bWalk, bool bFloorGoal)
{
	UpdateJumpLimits();
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	if (move.vGoal.Dist(vGoal) > 32.0f || move.eState == Mover::kIdle)
	{
		move.aExclude.clear();
		move.aFixedExcluded.clear();
		move.bFixedAsDoor = false;
		move.nAIPlans = 0;
		move.bDoorStop = false;
		move.nOffPlan = 0;
		move.aMapClosed.clear();
	}
	move.bVolumes = eMode == Mover::kVolumes;
	move.bGround = false;
	move.bDropWalk = false;
	move.eMode = eMode;
	move.bFloorGoal = bFloorGoal;
	move.vGoal = vGoal;
	move.vFrom = vPos;
	move.fRadius = fRadius;
	move.bWalk = bWalk;
	move.aPoints.clear();
	move.nDropReplans = 0;
	move.bLegReplanned = false;
	move.nNext = 0;
	move.sSeenHere.clear();
	move.sSeenAhead.clear();
	move.fSneakWait = -1.0f;
	move.nStuck = 0;
	move.fActionUntil = 0.0f;
	move.nAction = 0;
	move.sNote.clear();
	move.nDoorTried = -1;
	move.nCharStops = 0;
	std::vector<TestBotNav::PathPoint> aPath;
	if (eMode == Mover::kStraight || (eMode == Mover::kGrid && !PlanGrid(move, vGoal, bFloorGoal, aPath)))
	{
		if (eMode == Mover::kGrid && move.bNoStraight)
		{
			move.eState = Mover::kFailed;
			return;
		}
		TestBotNav::PathPoint p;
		p.vPos = vGoal;
		p.bJump = false;
		aPath.assign(1, p);
		move.sNote = eMode == Mover::kStraight ? "straight line" : "straight line: " + move.sNote;
	}
	if (eMode == Mover::kVolumes)
	{
		move.nHazardRequest = SendRequest("hazards 4000");
		move.fHazardTime = Now();
		RequestAIPath(move);
		return;
	}
	if (eMode == Mover::kGrid) Log(m_bCurrent ? m_Current.sId : "-", "info", "grid path asked by the script: " + move.sNote);
	SetPath(move, aPath);
}

extern VarTrack g_vtFallDamageMinHeight;
extern VarTrack g_vtFallDamageMaxHeight;
extern VarTrack g_vtFallDamageMin;
extern VarTrack g_vtFallDamageMax;

// The deepest fall that leaves the player more than 10 health, on the fall damage curve of CMoveMgr::HandleFallLand.
static float SafeDropHeight(uint32 nHealth)
{
	float fMinHeight = g_vtFallDamageMinHeight.GetFloat(), fMaxHeight = g_vtFallDamageMaxHeight.GetFloat();
	float fMinDamage = g_vtFallDamageMin.GetFloat(), fMaxDamage = g_vtFallDamageMax.GetFloat();
	float fAllowed = (float)nHealth - 10.0f;
	if (fAllowed <= fMinDamage || fMaxDamage <= fMinDamage) return fMinHeight;
	if (fAllowed >= fMaxDamage) return fMaxHeight;
	return fMinHeight + (fAllowed - fMinDamage) / (fMaxDamage - fMinDamage) * (fMaxHeight - fMinHeight);
}

void CTestBot::RequestAIPath(Mover& move)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	std::string sRequest = Format("aipath %.1f %.1f %.1f %.1f %.1f %.1f %d %.0f %.0f %.0f", vPos.x, vPos.y - vDims.y, vPos.z,
		move.vGoal.x, move.vGoal.y, move.vGoal.z, move.bFloorGoal ? 1 : 0, m_fMaxClimb, m_fMaxGap, SafeDropHeight(g_pPlayerStats->GetHealth()));
	for (size_t i = 0; i < move.aExclude.size(); ++i) sRequest += " " + move.aExclude[i];
	for (size_t i = 0; i < m_aFailedLinks.size(); ++i)
	{
		if (std::find(move.aExclude.begin(), move.aExclude.end(), m_aFailedLinks[i]) == move.aExclude.end()) sRequest += " " + m_aFailedLinks[i];
	}
	move.nRequest = SendRequest(sRequest);
	move.nAIPlans++;
	move.eMode = Mover::kVolumes;
	move.eState = Mover::kWaitPath;
}

bool CTestBot::FallBackToGrid(Mover& move, const std::string& sWhy, std::vector<TestBotNav::PathPoint>& aPath)
{
	m_nFallbacks++;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	bool bOk = PlanGrid(move, move.vGoal, move.bFloorGoal, aPath);
	Log(m_bCurrent ? m_Current.sId : "-", "info", Format("fallback to the grid from (%.0f %.0f %.0f): ", vPos.x, vPos.y - vDims.y, vPos.z) + sWhy + "; " + move.sNote);
	if (bOk) move.eMode = Mover::kGrid;
	return bOk;
}

std::string CTestBot::LegFallback(Mover& move, const std::string& sWhy)
{
	if (move.eMode != Mover::kVolumes) return sWhy + ": ";
	m_nFallbacks++;
	return "fallback to the grid for one leg: " + sWhy + ": ";
}

bool CTestBot::CharacterInWay(const LTVector& vPos, const LTVector& vTo, LTVector& vChar) const
{
	LTVector vDir = vTo - vPos;
	vDir.y = 0.0f;
	if (vDir.MagSqr() < 1.0f) return false;
	vDir.Normalize();
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || !pChar->GetServerObj()) continue;
		LTVector vOther;
		g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vOther);
		LTVector vRel = vOther - vPos;
		if (fabsf(vRel.y) > 96.0f) continue;
		vRel.y = 0.0f;
		float fAhead = vRel.Dot(vDir);
		if (fAhead <= 0.0f || fAhead > 80.0f || (vRel - vDir * fAhead).Mag() > 40.0f) continue;
		vChar = vOther;
		return true;
	}
	return false;
}

int CTestBot::DoorAhead(const Mover& move, const LTVector& vPos) const
{
	for (size_t i = move.nNext; i < move.aPoints.size() && i <= move.nNext + 1; ++i)
	{
		if (move.aPoints[i].cKind == 'r' && FlatDist(vPos, move.aPoints[i].vPos) < 96.0f) return (int)i;
	}
	return -1;
}

bool CTestBot::AvoidLink(Mover& move, const std::string& sWhy)
{
	if (move.eMode != Mover::kVolumes || move.nNext >= move.aPoints.size() || move.nAIPlans >= kMaxAIPlans) return false;
	const std::string& sLink = move.aPoints[move.nNext].sLink;
	if (sLink.empty() || sLink == "-") return false;
	move.aExclude.push_back(sLink);
	Log(m_bCurrent ? m_Current.sId : "-", "info", "AI volume link " + sLink + " excluded: " + sWhy);
	move.nStuck = 0;
	move.bLegReplanned = false;
	RequestAIPath(move);
	return true;
}

void CTestBot::AddFailedLink(const std::string& sLink)
{
	if (sLink.empty() || sLink == "-" || std::find(m_aFailedLinks.begin(), m_aFailedLinks.end(), sLink) != m_aFailedLinks.end()) return;
	m_aFailedLinks.push_back(sLink);
}

bool CTestBot::Replan(Mover& move, const std::string& sWhy)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);
	const std::string& sId = m_bCurrent ? m_Current.sId : "-";
	if (++move.nOffPlan > kMaxOffPlan)
	{
		move.sNote = Format("%s; %d replans for this goal already", sWhy.c_str(), kMaxOffPlan);
		move.eState = Mover::kFailed;
		return false;
	}
	m_nReplans++;
	TestBotPercept::MarkDirty(vFeet, 256.0f);
	move.nStuck = 0;
	move.nJumps = 0;
	move.bJumpDone = false;
	move.bRunUp = false;
	move.bLegReplanned = false;
	move.fActionUntil = 0.0f;
	move.bGround = false;
	if (move.bVolumes && move.nAIPlans < kMaxAIPlans + kMaxOffPlan)
	{
		Log(sId, "info", Format("replan %d from (%.0f %.0f %.0f): %s; ask the AI volume path again", move.nOffPlan, vFeet.x, vFeet.y, vFeet.z, sWhy.c_str()));
		RequestAIPath(move);
		return true;
	}
	std::vector<TestBotNav::PathPoint> aPath;
	move.nReplans = LTMAX(move.nReplans, 1);
	if (!PlanGrid(move, move.vGoal, move.bFloorGoal, aPath))
	{
		move.sNote = sWhy + "; replan on the grid: " + move.sNote;
		move.eState = Mover::kFailed;
		return false;
	}
	Log(sId, "info", Format("replan %d from (%.0f %.0f %.0f): %s; the grid plans the walk again, ", move.nOffPlan, vFeet.x, vFeet.y, vFeet.z, sWhy.c_str()) + move.sNote);
	move.eMode = Mover::kGrid;
	SetPath(move, aPath);
	return true;
}

std::string CTestBot::ClosedPassageAhead(const Mover& move, Mover::CellLine& passage) const
{
	const float kCell = TestBotPercept::kCell;
	float fAhead = 0.0f;
	for (size_t i = LTMAX(move.nNext, (size_t)1); i < move.aPoints.size() && fAhead < kMapCheckAhead; ++i)
	{
		const TestBotNav::PathPoint& a = move.aPoints[i - 1];
		const TestBotNav::PathPoint& b = move.aPoints[i];
		float dx = b.vPos.x - a.vPos.x, dz = b.vPos.z - a.vPos.z;
		fAhead += sqrtf(dx * dx + dz * dz);
		if (b.bJump) continue;
		// The grid path walks from cell centre to cell centre, on the axes and the diagonals.
		float fx = a.vPos.x / kCell, fz = a.vPos.z / kCell;
		if (fabsf(fx - floorf(fx + 0.5f)) > 0.01f || fabsf(fz - floorf(fz + 0.5f)) > 0.01f) continue;
		int nx = (int)floorf(dx / kCell + 0.5f), nz = (int)floorf(dz / kCell + 0.5f);
		int n = LTMAX(abs(nx), abs(nz));
		if (n == 0 || (nx && nz && abs(nx) != abs(nz)) || fabsf(nx * kCell - dx) > 0.5f || fabsf(nz * kCell - dz) > 0.5f) continue;
		int sx = nx / n, sz = nz / n;
		for (int k = 0; k < n; ++k)
		{
			float y0 = a.vPos.y + (b.vPos.y - a.vPos.y) * (float)k / (float)n;
			float y1 = a.vPos.y + (b.vPos.y - a.vPos.y) * (float)(k + 1) / (float)n;
			float x0 = a.vPos.x + sx * kCell * k, z0 = a.vPos.z + sz * kCell * k;
			Mover::CellLine line = { x0, z0, x0 + sx * kCell, z0 + sz * kCell };
			bool bKnown = false;
			for (size_t j = 0; j < move.aMapClosed.size() && !bKnown; ++j)
			{
				const Mover::CellLine& c = move.aMapClosed[j];
				bKnown = c.x0 == line.x0 && c.z0 == line.z0 && c.x1 == line.x1 && c.z1 == line.z1;
			}
			// The search keys a passage by the floors of its two cells. A height between two path points can lie between two
			// floors of a cell, or read the passage of the other floor.
			TestBotPercept::KnownFloorNear(x0, z0, y0, kStepUp, y0);
			TestBotPercept::KnownFloorNear(x0 + sx * kCell, z0 + sz * kCell, y1, kStepUp, y1);
			if (!bKnown && TestBotPercept::PeekClosed(x0, z0, x0 + sx * kCell, z0 + sz * kCell, LTMAX(y0, y1)))
			{
				passage = line;
				return Format("the passage from (%.0f %.0f %.0f) to (%.0f %.0f) is closed: ", x0, y0, z0, x0 + sx * kCell, z0 + sz * kCell)
					+ TestBotPercept::DescribeAt(x0, z0);
			}
		}
	}
	return std::string();
}

void CTestBot::UpdatePercept()
{
	LTVector vPos, vDims;
	if (!m_bPercept || !IsPlaying() || g_pPlayerMgr->IsPlayerDead() || CLightCycleClientMgr::Instance().IsLocalRiding() || !GetPlayerPos(vPos, vDims)) return;
	std::vector<LTVector> aRoute;
	const Mover* pMove = m_bCurrent ? &m_Current.move : LTNULL;
	if (m_bNoteDetour) pMove = &m_NoteCmd.move;
	if (pMove && pMove->eState == Mover::kMoving)
	{
		for (size_t i = pMove->nNext; i < pMove->aPoints.size(); ++i) aRoute.push_back(pMove->aPoints[i].vPos);
	}
	TestBotPercept::Update(LTVector(vPos.x, vPos.y - vDims.y, vPos.z), vDims, aRoute);
	if (Now() - m_fPerceptLog > kPerceptLogEvery || Now() < m_fPerceptLog)
	{
		m_fPerceptLog = Now();
		int nQueries = 0;
		float fLongest = TestBotPercept::TakeLongestFrame(&nQueries);
		Log(m_bCurrent ? m_Current.sId : "-", "info", Format("perception: longest frame of sensing %.2f ms (%d queries) in the last %.0f s; ", fLongest, nQueries, kPerceptLogEvery)
			+ TestBotPercept::FrameCost() + "; " + TestBotPercept::Describe());
	}
}

void CTestBot::SetPath(Mover& move, const std::vector<TestBotNav::PathPoint>& aPath)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	move.vFrom = vPos;
	move.aPoints = aPath;
	move.vLast = vPos;
	move.nNext = 0;
	move.bRunUp = false;
	move.nJumps = 0;
	move.bJumpDone = false;
	move.fCheckTime = Now();
	move.fCheckDist = -1.0f;
	move.eState = Mover::kMoving;
	std::string sPoints;
	for (size_t i = 0; i < aPath.size() && i < 40; ++i)
	{
		sPoints += Format(" %s%s(%.0f %.0f %.0f)", aPath[i].bJump ? "jump " : "", aPath[i].cKind == 'd' ? "drop " : (aPath[i].cKind == 'r' ? "door " : (aPath[i].cKind == 'l' ? "ladder " : "")), aPath[i].vPos.x, aPath[i].vPos.y, aPath[i].vPos.z);
	}
	Log(m_bCurrent ? m_Current.sId : "-", "info", Format("path of %u points:%s%s", (unsigned)aPath.size(), sPoints.c_str(), aPath.size() > 40 ? " ..." : ""));
}

// A grid path from the feet of the player. The note of the move tells the result.
bool CTestBot::PlanGrid(Mover& move, const LTVector& vGoal, bool bFloorGoal, std::vector<TestBotNav::PathPoint>& aPath)
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	std::string sNote;
	double fStart = RealTime();
	bool bOk = TestBotNav::Plan(LTVector(vPos.x, vPos.y - vDims.y, vPos.z), vGoal, vDims, LTMAX(move.fRadius * 0.5f, 24.0f), bFloorGoal, m_fMaxClimb, m_fMaxGap,
		move.nStuck > 0 || move.nReplans > 0, aPath, sNote);
	move.sNote = sNote + Format(" in %.0f ms", (RealTime() - fStart) * 1000.0);
	return bOk;
}

bool CTestBot::UpdateDamageVolumes(Mover& move, float fEvery)
{
	float fNow = Now();
	const Reply* pReply = move.nHazardRequest ? GetReply(move.nHazardRequest) : LTNULL;
	bool bAnswer = false;
	if (pReply && pReply->bDone)
	{
		std::vector<TestBotNav::DamageVolume> aVolumes;
		const char* sz = pReply->sText.c_str();
		char szName[128], szOn[8];
		TestBotNav::DamageVolume v;
		int nUsed = 0;
		while (sscanf(sz, "%127s %f %f %f %f %f %f %7s%n", szName, &v.vMin.x, &v.vMin.y, &v.vMin.z, &v.vMax.x, &v.vMax.y, &v.vMax.z, szOn, &nUsed) == 8)
		{
			v.sName = szName;
			v.bOn = strcmp(szOn, "on") == 0;
			v.bPad = strcmp(szOn, "pad") == 0;
			aVolumes.push_back(v);
			sz += nUsed;
		}
		TestBotNav::SetDamageVolumes(aVolumes);
		move.nHazardRequest = 0;
		bAnswer = true;
	}
	if (!move.nHazardRequest && (move.fHazardTime <= 0.0f || fNow - move.fHazardTime >= fEvery))
	{
		move.nHazardRequest = SendRequest("hazards 4000");
		move.fHazardTime = fNow;
	}
	return bAnswer;
}

namespace
{
	// The activate state of an object on the client (ACTIVATETYPE::eOn or eOff), or -1 if it has no activate type.
	int ClientActivateState(HOBJECT hObject)
	{
		if (!hObject) return -1;
		const CActivateObjectHandler::ActivateObjList& lst = CActivateObjectHandler::GetActivateObjectList();
		for (CActivateObjectHandler::ActivateObjList::const_iterator it = lst.begin(); it != lst.end(); ++it)
		{
			if ((*it)->GetHOBJECT() == hObject) return (int)(*it)->m_eState;
		}
		return -1;
	}

	const char* ActivateStateName(int nState)
	{
		return nState == ACTIVATETYPE::eOn ? "on" : nState == ACTIVATETYPE::eOff ? "off" : "none";
	}

	// The names of a "seen" reply line that block a sneak walk.
	std::string SneakBlockers(const std::string& sLine)
	{
		std::string sOut, sWord;
		std::istringstream in(sLine);
		while (in >> sWord)
		{
			if (sWord == "-") continue;
			sOut += (sOut.empty() ? "" : " ") + sWord;
		}
		return sOut;
	}
}

// A sneak walk waits while an AI or a Finder would see the player on the next part of the path. It does not wait while
// an AI sees the player already: a stop does not help then. True while the walk waits.
bool CTestBot::UpdateSneak(Mover& move, const LTVector& vPos, float fFeet)
{
	if (!m_bSneak || m_bGuardFight || !m_bCurrent || m_Current.sVerb == "fight") return false;
	float fNow = Now();
	if (move.nSeenRequest)
	{
		const Reply* pReply = GetReply(move.nSeenRequest);
		if (pReply && pReply->bDone)
		{
			move.nSeenRequest = 0;
			std::istringstream in(pReply->sText);
			std::string sLine;
			std::getline(in, sLine);
			std::string sHere = SneakBlockers(sLine);
			if (!sHere.empty() && sHere != move.sSeenHere) Log(m_Current.sId, "info", Format("sneak: seen at (%.0f %.0f %.0f) by %s", vPos.x, fFeet, vPos.z, sHere.c_str()));
			move.sSeenHere = sHere;
			move.sSeenAhead.clear();
			while (move.sSeenAhead.empty() && std::getline(in, sLine)) move.sSeenAhead = SneakBlockers(sLine);
		}
	}
	if (!move.nSeenRequest && fNow - move.fSeenTime >= kSneakEvery)
	{
		move.fSeenTime = fNow;
		std::string sRequest = Format("seen %.0f %.0f %.0f", vPos.x, fFeet, vPos.z);
		LTVector vAt(vPos.x, fFeet, vPos.z);
		float fWalked = 0.0f, fSample = kSneakStep;
		for (size_t n = move.nNext; n < move.aPoints.size() && fSample <= kSneakAhead; ++n)
		{
			const LTVector& w = move.aPoints[n].vPos;
			float fLeg = FlatDist(vAt, w);
			for (; fSample <= fWalked + fLeg && fSample <= kSneakAhead; fSample += kSneakStep)
			{
				LTVector v = vAt + (w - vAt) * ((fSample - fWalked) / fLeg);
				sRequest += Format(" %.0f %.0f %.0f", v.x, v.y, v.z);
			}
			fWalked += fLeg;
			vAt = w;
		}
		move.nSeenRequest = SendRequest(sRequest);
	}
	bool bWait = move.sSeenHere.empty() && !move.sSeenAhead.empty();
	if (bWait && move.fSneakWait < 0.0f)
	{
		move.fSneakWait = fNow;
		Log(m_Current.sId, "info", Format("sneak: wait at (%.0f %.0f %.0f), the way ahead is in the view of %s", vPos.x, fFeet, vPos.z, move.sSeenAhead.c_str()));
	}
	else if (!bWait && move.fSneakWait >= 0.0f)
	{
		Log(m_Current.sId, "info", Format("sneak: go after %.1f s", fNow - move.fSneakWait));
		move.fSneakWait = -1.0f;
	}
	return bWait;
}

CTestBot::Mover::State CTestBot::UpdateMove(Mover& move)
{
	Mover::State eBefore = move.eState;
	Mover::State eState = UpdateMoveStep(move);
	if (eState == Mover::kFailed && eBefore != Mover::kFailed)
	{
		m_nPathFails++;
		Log(m_bCurrent ? m_Current.sId : "-", "info", "path failure: " + move.sNote);
	}
	return eState;
}

CTestBot::Mover::State CTestBot::UpdateMoveStep(Mover& move)
{
	m_fMoveStepTime = Now();
	if (move.eState == Mover::kWaitPath)
	{
		if (move.nHazardRequest && !UpdateDamageVolumes(move, 1.0f)) return move.eState;
		const Reply* pReply = GetReply(move.nRequest);
		if (!pReply || !pReply->bDone) return move.eState;
		std::vector<TestBotNav::PathPoint> aPath;
		std::string sWhyNot = pReply->bOk ? "" : pReply->sText;
		std::string sServerNote;
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		if (pReply->bOk)
		{
			const char* szNote = strchr(pReply->sText.c_str(), ';');
			sServerNote = szNote ? szNote + 1 : "";
			std::string sPoints = pReply->sText.substr(0, pReply->sText.find(';'));
			const char* sz = sPoints.c_str();
			int nPoints = 0, nUsed = 0;
			sscanf(sz, "%d%n", &nPoints, &nUsed);
			sz += nUsed;
			for (int i = 0; i < nPoints; ++i)
			{
				TestBotNav::PathPoint p;
				char cKind = 'm', szLink[256];
				if (sscanf(sz, " %c %f %f %f %255s%n", &cKind, &p.vPos.x, &p.vPos.y, &p.vPos.z, szLink, &nUsed) != 5) break;
				sz += nUsed;
				p.cKind = cKind;
				p.bJump = cKind == 'u' || cKind == 'o';
				p.sLink = szLink;
				aPath.push_back(p);
			}
			// The AIs pass where the player cannot: a player blocker, a glass case, a gap that the AIs do not see,
			// a damage volume that the level turns on for the player. A dry run of the player mover tests each walk.
			// A ledge or a gap that the player can jump adds jump points to the walk.
			LTVector vPrev(vPos.x, vPos.y - vDims.y, vPos.z);
			move.bLastBlocked = false;
			std::vector<TestBotNav::PathPoint> aChecked;
			int nAddedJumps = 0;
			for (size_t i = 0; i < aPath.size() && sWhyNot.empty(); ++i)
			{
				TestBotNav::PathPoint p = aPath[i];
				bool bLast = i + 1 == aPath.size();
				std::string sBlocked;
				std::vector<TestBotNav::PathPoint> aJumps;
				LTVector vEnd = p.vPos;
				if ((p.cKind == 'm' || p.cKind == 'r') && !(bLast && !move.bFloorGoal))
				{
					sBlocked = TestBotNav::CheckLeg(vPrev, p.vPos, vDims, p.cKind == 'r', m_fMaxClimb, m_fMaxGap, aJumps, vEnd, LTNULL, move.bFixedAsDoor);
					// The dry run ends near a point that is higher than the box: a ledge beside the point. A jump climbs it, if it can.
					// A box far under the point fell through a floor that the dry run does not see (a bridge that the level moves): the
					// real walk tests that leg.
					float fUnder = p.vPos.y - vEnd.y;
					if (sBlocked.empty() && fUnder > kStepUp && fUnder < kLedgeMax && FlatDist(vEnd, p.vPos) < 64.0f && aJumps.empty())
					{
						if (p.vPos.y - vEnd.y <= m_fMaxClimb)
						{
							TestBotNav::PathPoint take;
							take.vPos = vEnd;
							aJumps.push_back(take);
							p.bJump = true;
							nAddedJumps++;
						}
						else
						{
							sBlocked = Format("the player box ends %.0f under the point, higher than the climb", p.vPos.y - vEnd.y);
						}
					}
					// The point of a stairs volume is at the bottom of the volume: the dry run finds the floor of the stairs.
					else if (sBlocked.empty() && FlatDist(vEnd, p.vPos) < 48.0f) p.vPos.y = vEnd.y;
					int nSteps = LTMAX(1, (int)(FlatDist(vPrev, p.vPos) / 32.0f));
					for (int n = 0; n <= nSteps && sBlocked.empty(); ++n)
					{
						LTVector v = vPrev + (p.vPos - vPrev) * ((float)n / (float)nSteps);
						std::string sDamage = TestBotNav::DamageVolumeAt(v.x, v.y, v.z);
						if (!sDamage.empty()) sBlocked = "the damage volume " + sDamage;
					}
				}
				if (!sBlocked.empty())
				{
					std::string sLeg = Format("the walk from (%.0f %.0f %.0f) to (%.0f %.0f %.0f): %s", vPrev.x, vPrev.y, vPrev.z, p.vPos.x, p.vPos.y, p.vPos.z, sBlocked.c_str());
					if (p.sLink != "-" && move.nAIPlans < kMaxAIPlans)
					{
						move.aExclude.push_back(p.sLink);
						if (sBlocked.find(" at the fixed world model ") != std::string::npos) move.aFixedExcluded.push_back(p.sLink);
						Log(m_bCurrent ? m_Current.sId : "-", "info", "AI volume link " + p.sLink + " excluded: " + sLeg);
						RequestAIPath(move);
						return move.eState;
					}
					// The last walk to a floor goal: the goal can stand against a wall. The walk tries it. If the box stops
					// far from the goal, an obstacle stands on the way: the walk plans this leg on the grid when it starts.
					bool bObstacle = FlatDist(vEnd, p.vPos) > kObstacleGap;
					if (p.sLink == "-" && bObstacle) p.cKind = 'g';
					if (p.sLink == "-")
					{
						move.bLastBlocked = true;
						move.vLastLegFrom = vPrev;
					}
					if (p.sLink == "-") Log(m_bCurrent ? m_Current.sId : "-", "info", "the last walk is not clear: " + sLeg + (bObstacle ? "; the walk plans it on the grid" : ""));
					else sWhyNot = sLeg;
				}
				else
				{
					for (size_t j = 0; j < aJumps.size(); ++j)
					{
						aJumps[j].sLink = p.sLink;
						aChecked.push_back(aJumps[j]);
					}
					if (!p.bJump) nAddedJumps += (int)aJumps.size() / 2;
				}
				aChecked.push_back(p);
				vPrev = sBlocked.empty() ? vEnd : p.vPos;
			}
			// A jump that failed twice in this world, or a jump up higher than the climb from its take-off (the plan can start
			// on a volume over the feet): the link goes out, and the server plans again.
			for (size_t i = 0; i < aChecked.size() && sWhyNot.empty(); ++i)
			{
				const TestBotNav::PathPoint& p = aChecked[i];
				if (!p.bJump) continue;
				LTVector vTake = i ? aChecked[i - 1].vPos : LTVector(vPos.x, vPos.y - vDims.y, vPos.z);
				std::string sJump;
				if (TestBotPercept::FailedJumps(vTake, p.vPos) >= 2) sJump = "the jump failed twice";
				else if (p.vPos.y - vTake.y > m_fMaxClimb + 12.0f) sJump = Format("the jump up is %.0f, higher than the climb", p.vPos.y - vTake.y);
				if (sJump.empty()) continue;
				std::string sLeg = Format("the jump from (%.0f %.0f %.0f) to (%.0f %.0f %.0f): %s", vTake.x, vTake.y, vTake.z, p.vPos.x, p.vPos.y, p.vPos.z, sJump.c_str());
				if (p.sLink != "-" && move.nAIPlans < kMaxAIPlans + kMaxOffPlan)
				{
					move.aExclude.push_back(p.sLink);
					if (TestBotPercept::FailedJumps(vTake, p.vPos) >= 2) AddFailedLink(p.sLink);
					Log(m_bCurrent ? m_Current.sId : "-", "info", "AI volume link " + p.sLink + " excluded: " + sLeg);
					RequestAIPath(move);
					return move.eState;
				}
				sWhyNot = sLeg;
			}
			if (sWhyNot.empty())
			{
				aPath.swap(aChecked);
				if (nAddedJumps) sServerNote += Format("; %d jumps added by the dry run", nAddedJumps);
			}
		}
		// The player can pass a world model that never moves: in m01-01, the player walks through FF10. With no other
		// AI path, the walk tries the links at these world models, as it tries a door.
		if (!pReply->bOk && !move.aFixedExcluded.empty() && !move.bFixedAsDoor)
		{
			std::string sLinks;
			for (const std::string& sLink : move.aFixedExcluded)
			{
				move.aExclude.erase(std::remove(move.aExclude.begin(), move.aExclude.end(), sLink), move.aExclude.end());
				sLinks += (sLinks.empty() ? "" : " ") + sLink;
			}
			move.aFixedExcluded.clear();
			move.bFixedAsDoor = true;
			Log(m_bCurrent ? m_Current.sId : "-", "info", "no AI volume path without the links at fixed world models (" + sLinks + "): " + sWhyNot + "; the walk tries these world models as doors");
			RequestAIPath(move);
			return move.eState;
		}
		if (!sWhyNot.empty())
		{
			aPath.clear();
			if (!FallBackToGrid(move, sWhyNot, aPath))
			{
				if (move.bNoStraight)
				{
					move.sNote = sWhyNot + "; " + move.sNote;
					move.eState = Mover::kFailed;
					return move.eState;
				}
				sServerNote = sWhyNot + "; " + move.sNote + "; straight line";
				move.eMode = Mover::kStraight;
			}
			else
			{
				sServerNote = "grid path (" + sWhyNot + "), " + move.sNote;
			}
		}
		else
		{
			m_nAIPaths++;
		}
		if (aPath.empty())
		{
			TestBotNav::PathPoint p;
			p.vPos = move.vGoal;
			aPath.push_back(p);
		}
		move.sNote = sServerNote;
		SetPath(move, aPath);
	}
	if (move.eState != Mover::kMoving) return move.eState;
	if (!IsPlaying()) return move.eState;

	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	float fFeet = vPos.y - vDims.y;
	float fStep = LTMAX(kWaypointRadius, 400.0f * g_pGameClientShell->GetFrameTime() * 1.5f);
	// A teleport (a data stream pad, a level script) ends the walk. At the goal, it is the arrival.
	LTVector vLast = move.vLast;
	move.vLast = vPos;
	if (vLast.Dist(vPos) > 400.0f && FlatDist(vLast, move.vGoal) < LTMAX(move.fRadius, 100.0f) + 60.0f)
	{
		move.sNote = Format("teleported to (%.0f %.0f %.0f)", vPos.x, fFeet, vPos.z);
		move.eState = Mover::kArrived;
		return move.eState;
	}
	// A lure moves the player for some seconds. Its step in one frame depends on the frame time, so the 400 test can miss it.
	if (g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->GetPhysicsModel() == PPM_LURE)
	{
		move.sNote = Format("a lure carries the player from (%.0f %.0f %.0f)", vPos.x, fFeet, vPos.z);
		move.eState = Mover::kFailed;
		return move.eState;
	}
	if (vLast.Dist(vPos) > 400.0f)
	{
		move.sNote = Format("teleported from (%.0f %.0f %.0f) to (%.0f %.0f %.0f)", vLast.x, vLast.y, vLast.z, vPos.x, fFeet, vPos.z);
		move.eState = Mover::kFailed;
		return move.eState;
	}
	float fNow = Now();
	bool bOnGround = !!g_pPlayerMgr->GetMoveMgr()->IsOnGround();
	LTVector vGroundVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
	vGroundVel.y = 0.0f;
	float fGroundSpeed = vGroundVel.Mag();

	// Skip the reached points: near, or past the plane of the point on the line from the last one.
	// Before a jump, the player must stand on the point, at the edge.
	while (move.nNext + 1 < move.aPoints.size())
	{
		const LTVector& w = move.aPoints[move.nNext].vPos;
		LTVector vPrev = move.nNext ? move.aPoints[move.nNext - 1].vPos : move.vFrom;
		LTVector vSeg = w - vPrev;
		vSeg.y = 0.0f;
		LTVector vPast = vPos - w;
		vPast.y = 0.0f;
		bool bEdge = move.aPoints[move.nNext + 1].bJump;
		// The jump key acts in the next frame: a fast player reaches the edge earlier, by two frames of its speed.
		float fReach = bEdge ? LTCLAMP(fGroundSpeed * g_pGameClientShell->GetFrameTime() * 2.0f + 4.0f, 14.0f, 40.0f) : fStep;
		// A higher point is reached only with the feet up there: a failed jump must not skip it.
		// A point over a step is reached only on the ground: a jump in the air does not reach it.
		bool bAbove = fFeet > w.y - kStepUp && ((!move.aPoints[move.nNext].bJump && w.y <= fFeet + kStepUp * 0.5f) || bOnGround);
		// A much lower point is reached only after the drop: the next points can be under the ledge.
		bool bDown = fFeet < w.y + 100.0f;
		// "Past the point" counts only near it: far to the side, a straight line to the next point can cut a corner.
		bool bPast = vSeg.MagSqr() > 1.0f && vSeg.Dot(vPast) > 0.0f && FlatDist(vPos, w) < 64.0f;
		// A jump lands near its point, not on it: on the ground at its height or over it, near it, the jump is done.
		bool bLanded = move.aPoints[move.nNext].bJump && bOnGround && fFeet > w.y - 8.0f && FlatDist(vPos, w) < kLandReach;
		if (bAbove && bDown && (FlatDist(vPos, w) < fReach || bPast || bLanded))
		{
			move.nNext++;
			move.bJumpDone = false;
			move.nJumps = 0;
			move.bLegReplanned = false;
			move.fCheckDist = -1.0f;
			continue;
		}
		break;
	}

	// The player left the plan: a fall under the leg, a push away from it, or the feet under the take-off of a jump up
	// that the climb does not reach. The walk plans again from the feet.
	{
		const TestBotNav::PathPoint& p = move.aPoints[move.nNext];
		LTVector vPrev = move.nNext ? move.aPoints[move.nNext - 1].vPos : move.vFrom;
		LTVector vFeet(vPos.x, fFeet, vPos.z);
		std::string sOff;
		if (bOnGround && move.bGround && p.cKind != 'd' && move.vGround.y - fFeet > kFallHeight && fFeet < LTMIN(vPrev.y, p.vPos.y) - kFallHeight)
		{
			TestBotPercept::RecordFall(move.vGround, vFeet);
			sOff = Format("a fall of %.0f from (%.0f %.0f %.0f)", move.vGround.y - fFeet, move.vGround.x, move.vGround.y, move.vGround.z);
		}
		else if (bOnGround && p.bJump && p.vPos.y - fFeet > m_fMaxClimb + 12.0f && FlatDist(vPos, p.vPos) < 160.0f)
		{
			sOff = Format("the feet are %.0f under the jump to (%.0f %.0f %.0f), higher than the climb", p.vPos.y - fFeet, p.vPos.x, p.vPos.y, p.vPos.z);
		}
		else if (bOnGround && move.eMode != Mover::kStraight)
		{
			LTVector vSeg = p.vPos - vPrev, vRel = vPos - vPrev;
			vSeg.y = vRel.y = 0.0f;
			float fLen = vSeg.Mag();
			float t = fLen > 1.0f ? LTCLAMP(vRel.Dot(vSeg) / (fLen * fLen), 0.0f, 1.0f) : 0.0f;
			LTVector vOff = vRel - vSeg * t;
			if (vOff.Mag() > kPushDist && FlatDist(vPos, p.vPos) > kPushDist) sOff = Format("%.0f from the line of the walk", vOff.Mag());
		}
		if (bOnGround)
		{
			move.vGround = vFeet;
			move.bGround = true;
		}
		if (!sOff.empty())
		{
			Replan(move, "the player left the plan: " + sOff);
			return move.eState;
		}
	}
	// The world differs from the plan: the map sensed a passage of the grid path ahead, and it is closed.
	if (move.eMode == Mover::kGrid && move.aMapClosed.size() < (size_t)kMaxMapReplans && (fNow - move.fMapCheck > kMapCheckEvery || fNow < move.fMapCheck))
	{
		move.fMapCheck = fNow;
		Mover::CellLine passage;
		std::string sBlock = ClosedPassageAhead(move, passage);
		if (!sBlock.empty())
		{
			move.aMapClosed.push_back(passage);
			Replan(move, "the world differs from the plan: " + sBlock);
			return move.eState;
		}
	}

	if (move.aPoints[move.nNext].cKind == 'g' && !move.bLegReplanned)
	{
		std::vector<TestBotNav::PathPoint> aLeg;
		bool bLegLast = move.nNext + 1 == move.aPoints.size();
		move.bLegReplanned = true;
		if (PlanGrid(move, move.aPoints[move.nNext].vPos, !bLegLast || move.bFloorGoal, aLeg))
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", LegFallback(move, "an obstacle on the leg") + "the grid plans the leg, " + move.sNote);
			aLeg.insert(aLeg.end(), move.aPoints.begin() + move.nNext + 1, move.aPoints.end());
			SetPath(move, aLeg);
			return move.eState;
		}
		Log(m_bCurrent ? m_Current.sId : "-", "info", "an obstacle on the leg, no grid path: " + move.sNote);
		if (!bLegLast && PlanGridToNearGoal(move)) return move.eState;
	}
	const TestBotNav::PathPoint& point = move.aPoints[move.nNext];
	const LTVector& w = point.vPos;
	bool bLast = move.nNext + 1 == move.aPoints.size();
	float fDist = FlatDist(vPos, w);
	// An object far under the feet is out of reach: the walk goes on down to it. A floor point is reached on the ground.
	// A player in the air has not arrived: a fall past the goal or a jump can still end far from it.
	bool bHeightOk = bOnGround && (move.bFloorGoal ? fabsf(fFeet - w.y) < 48.0f : fFeet - w.y < 200.0f);
	if (bLast && fDist <= LTMAX(move.fRadius, fStep * 0.5f) && bHeightOk)
	{
		move.eState = Mover::kArrived;
		return move.eState;
	}

	LTVector vDir = w - vPos;
	vDir.y = 0.0f;
	// On a ladder, the view pitch sets the climb direction.
	SetView(Yaw(vDir), point.cKind == 'l' ? (w.y > fFeet ? -1.0f : 1.0f) : 0.0f);

	// Never walk off a ledge into a pit: a drop deeper than the grid allows, or under the next point, needs a planned jump.
	LTVector vAheadDir = vDir;
	vAheadDir.Normalize();
	// A damage volume that is on ahead (a power stream that cycles): wait for it to turn off, then plan around it.
	UpdateDamageVolumes(move, 0.5f);
	LTVector vStepAhead = vPos + vAheadDir * 48.0f;
	std::string sDamageAhead = TestBotNav::DamageVolumeAt(vStepAhead.x, fFeet, vStepAhead.z);
	if (bOnGround && !sDamageAhead.empty() && TestBotNav::DamageVolumeAt(vPos.x, fFeet, vPos.z).empty())
	{
		if (move.fHazardWait < 0.0f)
		{
			move.fHazardWait = fNow;
			Log(m_bCurrent ? m_Current.sId : "-", "info", "the damage volume " + sDamageAhead + " is on ahead: wait");
		}
		if (fNow - move.fHazardWait < kDamageWait)
		{
			move.fCheckTime = fNow;
			return move.eState;
		}
		if (AvoidLink(move, "the damage volume " + sDamageAhead + " stays on")) return move.eState;
		std::vector<TestBotNav::PathPoint> aLeg;
		if (!move.bLegReplanned && PlanGrid(move, bLast ? move.vGoal : w, !bLast || move.bFloorGoal, aLeg))
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", LegFallback(move, "the damage volume " + sDamageAhead + " stays on") + "the grid plans the leg again, " + move.sNote);
			aLeg.insert(aLeg.end(), move.aPoints.begin() + move.nNext + 1, move.aPoints.end());
			SetPath(move, aLeg);
			move.eMode = Mover::kGrid;
			move.bLegReplanned = true;
			move.fHazardWait = -1.0f;
			return move.eState;
		}
		move.sNote = Format("the damage volume %s is on ahead at (%.0f %.0f %.0f)", sDamageAhead.c_str(), vPos.x, fFeet, vPos.z);
		move.eState = Mover::kFailed;
		return move.eState;
	}
	move.fHazardWait = -1.0f;
	std::string sAura = AuraAhead(vPos, vPos + vAheadDir * 96.0f);
	if (!sAura.empty())
	{
		move.sNote = sAura;
		move.eState = Mover::kFailed;
		return move.eState;
	}
	if (bOnGround && !point.bJump && !move.bNoDrop && UpdateSneak(move, vPos, fFeet))
	{
		move.fCheckDist = -1.0f;
		return move.eState;
	}
	bool bEdgeOfJump = move.nNext + 1 < move.aPoints.size() && move.aPoints[move.nNext + 1].bJump && fDist < 48.0f;
	// A straight walk has no plan of its drops: it steps down only as far as a jump climbs back, or down to its goal.
	float fDropOk = LTMAX(move.eMode == Mover::kStraight ? m_fMaxClimb : 320.0f, fFeet - (bLast ? w.y : LTMIN(w.y, move.aPoints[move.nNext + 1].vPos.y)) + 32.0f);
	bool bDropAhead = !move.bNoDrop && bOnGround && !point.bJump && point.cKind != 'd' && !bEdgeOfJump && fDist > 24.0f && !HasFloorAhead(vAheadDir, fDropOk)
		&& !(move.eMode == Mover::kStraight && fDist > 96.0f && w.y > fFeet - 100.0f && StraightGapJump(vPos, fFeet, vDims, vAheadDir, fDist, fGroundSpeed));
	if (bDropAhead)
	{
		// Near the goal of a use or a talk, the edge is close enough: the target can stand lower.
		if (bLast && !move.bFloorGoal && fDist <= move.fRadius * 1.6f && bHeightOk)
		{
			move.eState = Mover::kArrived;
			return move.eState;
		}
		if (AvoidLink(move, Format("a drop ahead at (%.0f %.0f %.0f)", vPos.x, fFeet, vPos.z))) return move.eState;
		std::vector<TestBotNav::PathPoint> aLeg;
		if (move.nDropReplans++ < 3 && PlanGrid(move, bLast ? move.vGoal : w, !bLast || move.bFloorGoal, aLeg))
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", LegFallback(move, "a drop ahead") + "the grid plans the leg again, " + move.sNote);
			aLeg.insert(aLeg.end(), move.aPoints.begin() + move.nNext + 1, move.aPoints.end());
			SetPath(move, aLeg);
			move.eMode = Mover::kGrid;
			move.bLegReplanned = true;
			return move.eState;
		}
		move.sNote = Format("a drop ahead at (%.0f %.0f %.0f) on the way to (%.0f %.0f %.0f)%s%s", vPos.x, fFeet, vPos.z, w.x, w.y, w.z,
			move.sNote.empty() ? "" : "; ", move.sNote.c_str());
		move.eState = Mover::kFailed;
		return move.eState;
	}
	bool bBackingUp = fNow < move.fActionUntil && move.nAction == 5;
	// A running jump flies far: near the landing point, brake in the air so as not to fly past a small ledge.
	LTVector vJumpFrom = move.nNext ? move.aPoints[move.nNext - 1].vPos : move.vFrom;
	LTVector vToLanding = w - vJumpFrom, vFromLanding = vPos - w;
	vToLanding.y = vFromLanding.y = 0.0f;
	bool bPastLanding = vToLanding.Dot(vFromLanding) > 0.0f;
	bool bAirBrake = !bOnGround && point.bJump && move.bJumpDone && fDist < 80.0f && !bPastLanding;
	// A short jump to a small block: stop at the edge, jump, and steer in the air to the landing point.
	bool bShortJump = point.bJump && vToLanding.Mag() < 112.0f;
	LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
	vVel.y = 0.0f;
	bool bStopAtEdge = bShortJump && bOnGround && fDist <= vToLanding.Mag() + 8.0f && vVel.Mag() > 40.0f;
	if (bShortJump && !bOnGround) bAirBrake = fDist < 40.0f && !bPastLanding;
	// Under the top of a jump up, a brake keeps the box against the face of the ledge: brake only with the feet over the top.
	if (bAirBrake && fFeet < w.y - 4.0f) bAirBrake = false;
	if (bAirBrake) Hold(COMMAND_ID_REVERSE);
	else if (!bBackingUp && !bStopAtEdge) Hold(COMMAND_ID_FORWARD);
	// The run key inverts the "Always run" option of the profile. With "speed walk" (the default), the bot
	// holds it as the first scripts were made: with "Always run" on, the player walks.
	// Before a turn beside a drop (a narrow ledge), the bot walks: a run carries the player past the turn and off the ledge.
	// A jump keeps the run. A straight way keeps it too: a walk makes the player an easy target.
	bool bDropWalk = false;
	if (m_bRun && bOnGround && !point.bJump && move.nNext + 1 < move.aPoints.size() && !move.aPoints[move.nNext + 1].bJump
		&& fDist < kTurnSlow && IsTurn(vPos, w, move.aPoints[move.nNext + 1].vPos))
	{
		float fLanding = 0.0f;
		float fDrop = TestBotPercept::DropNear(LTVector(vPos.x, fFeet, vPos.z), kDropSlow, &fLanding);
		bDropWalk = fDrop > kFallHeight;
		if (bDropWalk && !move.bDropWalk)
		{
			Log(m_bCurrent ? m_Current.sId : "-", "info", Format("walk, not run, at (%.0f %.0f %.0f): a drop of %.0f beside the way%s", vPos.x, fFeet, vPos.z, fDrop,
				fLanding < -1.0e8f ? " into a void" : ""));
		}
		move.bDropWalk = move.bDropWalk || bDropWalk;
	}
	bool bHoldRun = m_bRun ? (move.bWalk || bDropWalk) == !!g_pPlayerMgr->GetMoveMgr()->RunLock() : !move.bWalk;
	if (bHoldRun) Hold(COMMAND_ID_RUN);
	if (m_bCrouch && !point.bJump) Hold(COMMAND_ID_DUCK);

	if (bOnGround && fNow >= move.fActionUntil)
	{
		bool bJump = false;
		// Jump at the edge: when the player stands at the last point. Jump again after a failed jump.
		LTVector vEdge = move.nNext ? move.aPoints[move.nNext - 1].vPos : move.vFrom;
		bool bAtEdge = fDist <= FlatDist(vEdge, w) + 8.0f;
		// A high climb needs a run-up: back up, run, then jump, as a player does. After two failed tries the walk plans again.
		bool bHighClimb = w.y - fFeet > LTMAX(60.0f, m_fMaxClimb - 30.0f);
		if (point.bJump && bAtEdge && !bStopAtEdge && !move.bRunUp && (!move.bJumpDone || fNow - move.fJumpTime > 1.0f))
		{
			// The last jump did not reach the point: the map learns it. The same jump is never tried more than twice.
			LTVector vFeet(vPos.x, fFeet, vPos.z);
			// The feet are still under the point: the last jump failed.
			if (move.bJumpDone && fFeet < w.y - kStepUp * 0.5f) TestBotPercept::RecordFailedJump(move.vJumpFrom, w);
			++move.nJumps;
			if (TestBotPercept::FailedJumps(vFeet, w) >= 2 || (move.bJumpDone && TestBotPercept::FailedJumps(move.vJumpFrom, w) >= 2))
			{
				std::string sJump = Format("the jump from (%.0f %.0f %.0f) to (%.0f %.0f %.0f) failed twice", move.vJumpFrom.x, move.vJumpFrom.y, move.vJumpFrom.z, w.x, w.y, w.z);
				if (move.eMode == Mover::kVolumes) AddFailedLink(point.sLink);
				if (!Replan(move, sJump) && move.sNote.find("the jump") == std::string::npos) move.sNote = sJump + "; " + move.sNote;
				return move.eState;
			}
			move.vJumpFrom = vFeet;
			Log(m_bCurrent ? m_Current.sId : "-", "info", Format("jump try %d to (%.0f %.0f %.0f) from (%.0f %.0f %.0f), %d failed tries of this jump before%s", move.nJumps, w.x, w.y, w.z,
				vFeet.x, vFeet.y, vFeet.z, TestBotPercept::FailedJumps(vFeet, w), bHighClimb || move.bJumpDone ? ", with a run-up" : ""));
			std::string sShort = JumpTooShort(vPos, fFeet, w, fGroundSpeed);
			if (!sShort.empty()) Log(m_bCurrent ? m_Current.sId : "-", "info", sShort);
			bool bRunUp = !sShort.empty() && sShort.find("a run-up first") != std::string::npos;
			// A run-up backs up: on a narrow block or at the edge of a void, it walks off the floor.
			float fRoom = RunUpRoom(vPos, w);
			if ((bHighClimb || move.bJumpDone) && !bRunUp && fRoom <= 0.0f)
			{
				Log(m_bCurrent ? m_Current.sId : "-", "info", Format("no floor behind (%.0f %.0f %.0f) for a run-up: jump from here", vPos.x, fFeet, vPos.z));
				bHighClimb = false;
				move.bJumpDone = false;
			}
			if (bHighClimb || move.bJumpDone || bRunUp)
			{
				move.bRunUp = true;
				move.nAction = 5;
				move.fActionUntil = fNow + (fRoom >= 96.0f ? 0.5f : 0.15f);
			}
			else
			{
				bJump = true;
			}
			move.bJumpDone = true;
			move.fJumpTime = fNow;
		}
		else if (move.bRunUp && (fNow - move.fJumpTime > 2.0f || RunUpAtTakeOff(move, vPos, fGroundSpeed)))
		{
			bJump = true;
			move.bRunUp = false;
			move.fJumpTime = fNow;
		}
		else if (move.eMode == Mover::kStraight)
		{
			// Without a planned path, guess: a higher point or a gap on the line needs a jump.
			bool bFloorPoint = !bLast || move.bFloorGoal;
			if (bFloorPoint && w.y - fFeet > kStepUp && fDist < 200.0f) bJump = true;
			if (!bJump && fDist > 96.0f && w.y > fFeet - 100.0f)
			{
				bJump = StraightGapJump(vPos, fFeet, vDims, vDir, fDist, fGroundSpeed);
			}
		}
		if (bJump)
		{
			move.nAction = 1;
			move.fActionUntil = fNow + 0.25f;
			Log(m_bCurrent ? m_Current.sId : "-", "info", Format("jump at (%.0f %.0f %.0f) to (%.0f %.0f %.0f), speed %.0f, frame %.0f ms", vPos.x, fFeet, vPos.z, w.x, w.y, w.z, vVel.Mag(),
				g_pGameClientShell->GetFrameTime() * 1000.0f));
		}
	}

	// Progress check. Without progress: plan the leg again on the grid, then try a jump, the activate key
	// (a door), and a side step each way. Then plan the whole path again, then fail.
	if (move.fCheckDist < 0.0f)
	{
		move.fCheckDist = fDist;
		move.fBestDist = fDist;
		move.fCheckTime = fNow;
		move.fCheckY = vPos.y;
	}
	else if (move.bRunUp || (move.bJumpDone && fNow - move.fJumpTime < 1.2f))
	{
		// A run-up goes back, and a jump stops on the ledge: neither is a stop.
		move.fCheckDist = fDist;
		move.fCheckTime = fNow;
		move.fCheckY = vPos.y;
	}
	else if (fNow - move.fCheckTime > kStuckCheck)
	{
		// In the air, the player can hang on an edge: no progress and no fall is a stop too.
		bool bFalling = fabsf(vPos.y - move.fCheckY) > 8.0f;
		float fBase = LTMIN(move.fCheckDist, move.fBestDist);
		move.fBestDist = LTMIN(move.fBestDist, fDist);
		if (fBase - fDist < kStuckProgress && (bOnGround || !bFalling))
		{
			move.nStuck++;
			move.nStops++;
			LTVector vChar;
			bool bChar = move.nCharStops < 3 && CharacterInWay(vPos, w, vChar);
			int nDoor = bChar ? -1 : DoorAhead(move, vPos);
			if (!bChar) TestBotPercept::RecordBlocked(LTVector(vPos.x, fFeet, vPos.z), w);
			if (nDoor >= 0) move.bDoorStop = true;
			if (bChar)
			{
				// A character moves: the link and the map stay open. Step aside and walk on.
				move.nCharStops++;
				move.nStuck = 0;
				move.nAction = (move.nCharStops & 1) ? 3 : 4;
				move.fActionUntil = fNow + 0.5f;
				Log(m_bCurrent ? m_Current.sId : "-", "info", Format("no progress: a character blocks the way at (%.0f %.0f %.0f), %.0f ahead: a side step",
					vChar.x, vChar.y, vChar.z, FlatDist(vPos, vChar)));
			}
			else if (nDoor >= 0 && move.nDoorTried != nDoor)
			{
				move.nDoorTried = nDoor;
				move.nStuck = 0;
				move.nAction = 2;
				move.fActionUntil = fNow + 0.25f;
				const LTVector& d = move.aPoints[nDoor].vPos;
				Log(m_bCurrent ? m_Current.sId : "-", "info", Format("no progress at the door (%.0f %.0f %.0f): the activate key", d.x, d.y, d.z));
			}
			else
			{
				if (!move.bLegReplanned)
				{
					if (AvoidLink(move, Format("no progress at (%.0f %.0f %.0f)", vPos.x, fFeet, vPos.z))) return move.eState;
					std::vector<TestBotNav::PathPoint> aLeg;
					bool bLegFloor = !bLast || move.bFloorGoal;
					Mover::Mode eMode = move.eMode;
					if (PlanGrid(move, bLast ? move.vGoal : w, bLegFloor, aLeg))
					{
						Log(m_bCurrent ? m_Current.sId : "-", "info", LegFallback(move, "no progress") + "the grid plans the leg again, " + move.sNote);
						aLeg.insert(aLeg.end(), move.aPoints.begin() + move.nNext + 1, move.aPoints.end());
						SetPath(move, aLeg);
						move.eMode = eMode == Mover::kStraight ? Mover::kGrid : eMode;
						move.bLegReplanned = true;
						move.nStuck = 0;
						return move.eState;
					}
					Log(m_bCurrent ? m_Current.sId : "-", "info", "no progress: " + move.sNote);
					move.bLegReplanned = true;
				}
				static const int s_aActions[] = { 1, 2, 3, 1, 4, 1 };
				const int nActions = (int)(sizeof(s_aActions) / sizeof(s_aActions[0]));
				if (move.nStuck > nActions)
				{
					if (move.eMode != Mover::kStraight && move.nReplans < 2)
					{
						move.nReplans++;
						int nReplans = move.nReplans;
						StartMove(move, move.vGoal, move.fRadius, Mover::kVolumes, move.bWalk, move.bFloorGoal);
						move.nReplans = nReplans;
						return move.eState;
					}
					move.sNote = Format("stuck at (%.0f %.0f %.0f), %.0f from the point %u (%.0f %.0f %.0f)", vPos.x, fFeet, vPos.z, fDist,
						(unsigned)move.nNext, w.x, w.y, w.z);
					move.eState = Mover::kFailed;
					return move.eState;
				}
				move.nAction = s_aActions[move.nStuck - 1];
				move.fActionUntil = fNow + (move.nAction >= 3 ? 0.5f : 0.25f);
			}
		}
		else if (fBase - fDist >= kStuckProgress)
		{
			move.nStuck = 0;
		}
		move.fCheckY = vPos.y;
		move.fCheckDist = fDist;
		// A sliding door opens in about 1 s: a check before that excludes a door that the key opens.
		move.fCheckTime = (move.nAction == 2 && move.nStuck == 0 && move.nDoorTried >= 0 && fNow < move.fActionUntil) ? fNow + kDoorOpenWait : fNow;
	}
	if (fNow < move.fActionUntil)
	{
		switch (move.nAction)
		{
			case 1: Hold(COMMAND_ID_JUMP); break;
			case 2: Hold(COMMAND_ID_ACTIVATE); break;
			case 3: Hold(COMMAND_ID_STRAFE_LEFT); break;
			case 4: Hold(COMMAND_ID_STRAFE_RIGHT); break;
			case 5: Hold(COMMAND_ID_REVERSE); break;
			default: break;
		}
	}
	return move.eState;
}

// Reads "<x> <y> <z>" or "<object name>" at the argument. A name needs a request to the server.
bool CTestBot::ParseTarget(Command& cmd, size_t nArg)
{
	cmd.bTarget = false;
	cmd.hTarget = LTNULL;
	cmd.vDims = LTVector(0.0f, 0.0f, 0.0f);
	cmd.nRequest = 0;
	if (nArg >= cmd.aArgs.size()) return false;
	if (nArg + 2 < cmd.aArgs.size() + 0 && IsNumber(cmd.aArgs[nArg]) && IsNumber(cmd.aArgs[nArg + 1]) && IsNumber(cmd.aArgs[nArg + 2]))
	{
		cmd.vTarget = LTVector((float)atof(cmd.aArgs[nArg].c_str()), (float)atof(cmd.aArgs[nArg + 1].c_str()), (float)atof(cmd.aArgs[nArg + 2].c_str()));
		cmd.sTarget = Format("(%.0f %.0f %.0f)", cmd.vTarget.x, cmd.vTarget.y, cmd.vTarget.z);
		cmd.bTarget = true;
		return true;
	}
	cmd.sTarget = cmd.aArgs[nArg];
	cmd.nRequest = SendRequest("find " + cmd.sTarget);
	return true;
}

CTestBot::Status CTestBot::ResolveTarget(Command& cmd, std::string& sResult)
{
	if (cmd.bTarget) return kOk;
	if (!cmd.nRequest)
	{
		sResult = "needs an object name or <x> <y> <z>";
		return kFail;
	}
	const Reply* pReply = GetReply(cmd.nRequest);
	if (!pReply || !pReply->bDone) return kRunning;
	if (!pReply->bOk)
	{
		sResult = pReply->sText;
		return kFail;
	}
	char szClass[64] = "";
	sscanf(pReply->sText.c_str(), "%63s %f %f %f %f %f %f", szClass, &cmd.vTarget.x, &cmd.vTarget.y, &cmd.vTarget.z, &cmd.vDims.x, &cmd.vDims.y, &cmd.vDims.z);
	size_t nRefused = pReply->sText.find(" refused: ");
	if (cmd.sVerb == "use" && nRefused != std::string::npos)
	{
		sResult = cmd.sTarget + pReply->sText.substr(nRefused);
		return kFail;
	}
	cmd.aSlotPSets.clear();
	size_t nPSets = pReply->sText.find(" psets ");
	if (nPSets != std::string::npos)
	{
		const char* p = pReply->sText.c_str() + nPSets + 7;
		while (*p >= '0' && *p <= '9')
		{
			cmd.aSlotPSets.push_back(atoi(p));
			while (*p >= '0' && *p <= '9') ++p;
			if (*p == ',') ++p;
		}
	}
	cmd.hTarget = pReply->hObject;
	cmd.sValue = szClass;
	cmd.sClass = szClass;
	cmd.bTarget = true;
	return kOk;
}

void CTestBot::StartCommand(Command& cmd)
{
	cmd.fStart = Now();
	cmd.fTimeout = kDefaultTimeout;
	cmd.nStage = 0;
	cmd.fStageTime = cmd.fStart;
	cmd.nRequest = 0;
	cmd.hTarget = LTNULL;
	cmd.hPress = LTNULL;
	cmd.sClass.clear();
	cmd.bTarget = false;
	cmd.nTries = 0;
	cmd.fValue = 0.0f;
	cmd.nValue = 0;
	// wait-for msg sees the messages since the start of the last action: an action can cause its event before the wait starts.
	bool bAction = cmd.sVerb != "wait" && cmd.sVerb != "wait-for" && cmd.sVerb != "state" && cmd.sVerb != "log";
	cmd.nMsgSeen = LTMIN(m_nLastStartMsgs, m_LevelMsgs.size());
	if (bAction) m_nLastActionTotal = m_nMsgTotal;
	if (bAction) m_nLastStartMsgs = m_LevelMsgs.size();
	cmd.move.eState = Mover::kIdle;
	cmd.move.nReplans = 0;
	cmd.move.nStops = 0;
	// "timeout <s>" at the end of any command sets its timeout in game seconds.
	float fExplicitTimeout = -1.0f;
	if (cmd.aArgs.size() >= 2 && Lower(cmd.aArgs[cmd.aArgs.size() - 2]) == "timeout" && IsNumber(cmd.aArgs.back()))
	{
		fExplicitTimeout = (float)atof(cmd.aArgs.back().c_str());
		cmd.aArgs.resize(cmd.aArgs.size() - 2);
	}
	const std::string& v = cmd.sVerb;
	if (v == "goto" || v == "enter" || v == "face" || v == "use" || v == "talk" || v == "download" || v == "throw-disc")
	{
		size_t nArg = (v == "throw-disc" && !cmd.aArgs.empty() && Lower(cmd.aArgs[0]) == "at") ? 1 : 0;
		ParseTarget(cmd, nArg);
		if (v == "goto" || v == "enter") cmd.fTimeout = LTMAX(cmd.fTimeout, 120.0f);
	}
	else if (v == "fire" && cmd.aArgs.size() >= 2 && Lower(cmd.aArgs[0]) == "at")
	{
		ParseTarget(cmd, 1);
	}
	else if (v == "fight")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 180.0f);
	}
	else if (v == "defend")
	{
		for (size_t i = 0; i + 1 < cmd.aArgs.size(); ++i)
			if (Lower(cmd.aArgs[i]) == "for") cmd.fTimeout = LTMAX(cmd.fTimeout, (float)atof(cmd.aArgs[i + 1].c_str()) + 30.0f);
	}
	else if (v == "explore")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 900.0f);
	}
	else if (v == "holdout")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 180.0f);
	}
	else if (v == "sweep")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 600.0f);
	}
	else if (v == "jumps")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 60.0f);
	}
	else if (v == "snipe" || v == "stalk")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 60.0f);
	}
	else if (v == "newgame" || v == "continue")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 300.0f);
	}
	else if (v == "load" || v == "quickload" || v == "reset")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 120.0f);
	}
	else if (v == "ride-route" || v == "ride")
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, 600.0f);
		for (size_t i = 0; v == "ride" && i + 1 < cmd.aArgs.size(); ++i)
			if (Lower(cmd.aArgs[i]) == "for") cmd.fTimeout = LTMAX(cmd.fTimeout, (float)atof(cmd.aArgs[i + 1].c_str()) + 120.0f);
	}
	else if (v == "wait" && !cmd.aArgs.empty())
	{
		cmd.fTimeout = LTMAX(cmd.fTimeout, (float)atof(cmd.aArgs[0].c_str()) + 10.0f);
	}
	if (fExplicitTimeout > 0.0f) cmd.fTimeout = fExplicitTimeout;
}

CTestBot::Status CTestBot::UpdateCommand(Command& cmd, std::string& sResult)
{
	const std::string& v = cmd.sVerb;
	const std::vector<std::string>& a = cmd.aArgs;
	float fNow = Now();
	float fElapsed = fNow - cmd.fStart;

	if (v == "wait")
	{
		float fWait = a.empty() ? 1.0f : (float)atof(a[0].c_str());
		return fElapsed >= fWait ? kOk : kRunning;
	}
	if (v == "log")
	{
		sResult = cmd.sRest;
		return kOk;
	}
	if (v == "crash")
	{
		// A test of the crash handler of the test runs (InstallTestRunCrashHandler in the engine).
		g_pLTClient->CPrint("LTBOT crash test: %s", a.empty() ? "segv" : a[0].c_str());
		if (!a.empty() && Lower(a[0]) == "abort") abort();
		volatile int* pNull = LTNULL;
		*pNull = 1;
		return kFail;
	}
	if (v == "state")
	{
		if (!cmd.nRequest) cmd.nRequest = SendRequest("state " + (a.empty() ? std::string("1500") : a[0]));
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		std::string sJson = "{\"client\":" + DescribeClient() + ",\"server\":" + (pReply->bOk ? pReply->sText : std::string("null")) + "}\n";
		std::string sTemp = m_sStateFile + ".tmp";
		FILE* pFile = fopen(sTemp.c_str(), "w");
		if (!pFile)
		{
			sResult = "cannot write " + m_sStateFile;
			return kFail;
		}
		fputs(sJson.c_str(), pFile);
		fclose(pFile);
		rename(sTemp.c_str(), m_sStateFile.c_str());
		sResult = m_sStateFile;
		return kOk;
	}
	if (v == "cmd" || v == "asplayer" || v == "setpos" || v == "spawn" || v == "give" || v == "god" || v == "health" || v == "energy" || v == "remove" || v == "push")
	{
		if (!cmd.nRequest) cmd.nRequest = SendRequest(v + " " + cmd.sRest);
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		sResult = pReply->sText;
		return pReply->bOk ? kOk : kFail;
	}
	if (v == "checkleg")
	{
		// checkleg <x0 y0 z0> <x1 y1 z1>: the dry run of one walk, with each step in the log.
		if (a.size() < 6)
		{
			sResult = "checkleg needs <x0 y0 z0> <x1 y1 z1>";
			return kFail;
		}
		LTVector vPos, vDims, vEnd;
		GetPlayerPos(vPos, vDims);
		LTVector vFrom((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
		LTVector vTo((float)atof(a[3].c_str()), (float)atof(a[4].c_str()), (float)atof(a[5].c_str()));
		std::vector<TestBotNav::PathPoint> aJumps;
		std::string sTrace;
		std::string sWhy = TestBotNav::CheckLeg(vFrom, vTo, vDims, false, m_fMaxClimb, m_fMaxGap, aJumps, vEnd, &sTrace);
		Log(cmd.sId, "info", "steps:" + sTrace);
		sResult = Format("%s; end (%.0f %.0f %.0f), %u extra points", sWhy.empty() ? "open" : sWhy.c_str(), vEnd.x, vEnd.y, vEnd.z, (unsigned)aJumps.size());
		return kOk;
	}
	if (v == "aidata")
	{
		if (!cmd.nRequest) cmd.nRequest = SendRequest("aidata " + (a.empty() ? std::string("3000") : a[0]));
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		sResult = pReply->sText;
		CClientWeapon* pWeapon = GetCurrentWeapon();
		const WEAPON* w = pWeapon ? pWeapon->GetWeapon() : LTNULL;
		const AMMO* pAmmo = pWeapon ? pWeapon->GetAmmo() : LTNULL;
		if (w)
		{
			sResult += Format("PLAYER weapon=%s range=%d fireDelay=%u energy=%.1f-%.1f", w->szName, w->nRange, w->m_nFireDelay, pAmmo ? pAmmo->fEnergyRequiredMin : 0.0f,
				pAmmo ? pAmmo->fEnergyRequiredMax : 0.0f);
			if (pAmmo) sResult += Format(" ammo=%s damage=%d speed=%d", pAmmo->szName, pAmmo->nInstDamage, pAmmo->pProjectileFX ? pAmmo->pProjectileFX->nVelocity : 0);
			if (w->Defense.bValid)
			{
				sResult += Format(" defend=%.2f-%.2f max=%.2f ramp=%.2f/%.2f orient=%.2f-%.2f dead=%.2f maxzone=%.2f", w->Defense.fStartDefendPercentage,
					w->Defense.fEndDefendPercentage, w->Defense.fMaxDefendPercentage, w->Defense.fRampUpTimePercent, w->Defense.fRampDownTimePercent,
					w->Defense.fOrientationMinDefense, w->Defense.fOrientationMaxDefense, w->Defense.fOrientationDeadZone, w->Defense.fOrientationMaxZone);
			}
		}
		std::replace(sResult.begin(), sResult.end(), '\n', ';');
		return pReply->bOk ? kOk : kFail;
	}
	if (v == "hazards" || v == "aivolumes")
	{
		if (!cmd.nRequest && v == "aivolumes")
		{
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			cmd.nRequest = SendRequest(a.size() >= 3 ? "aivolumes " + cmd.sRest : Format("aivolumes %.0f %.0f %.0f %s", vPos.x, vPos.y - vDims.y, vPos.z, a.empty() ? "500" : a[0].c_str()));
		}
		if (!cmd.nRequest) cmd.nRequest = SendRequest("hazards " + (a.empty() ? std::string("3000") : a[0]));
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		sResult = pReply->sText;
		std::replace(sResult.begin(), sResult.end(), '\n', ';');
		return pReply->bOk ? kOk : kFail;
	}
	if (v == "scan")
	{
		// scan <x0> <z0> <x1> <z1> <step> [top]: a map of the floor heights, one log line per row of z.
		if (a.size() < 5)
		{
			sResult = "scan needs <x0> <z0> <x1> <z1> <step> [top]";
			return kFail;
		}
		float x0 = (float)atof(a[0].c_str()), z0 = (float)atof(a[1].c_str()), x1 = (float)atof(a[2].c_str()), z1 = (float)atof(a[3].c_str());
		float fStep = LTMAX((float)atof(a[4].c_str()), 8.0f);
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		float fTop = a.size() >= 6 ? (float)atof(a[5].c_str()) : vPos.y + 200.0f;
		int nRows = 0;
		for (float z = z0; (z1 >= z0) ? z <= z1 : z >= z1; z += (z1 >= z0 ? fStep : -fStep))
		{
			std::string sRow = Format("z %.0f:", z);
			for (float x = x0; (x1 >= x0) ? x <= x1 : x >= x1; x += (x1 >= x0 ? fStep : -fStep))
			{
				float fFloor = 0.0f;
				sRow += TestBotNav::FloorUnder(x, z, fTop, fFloor) ? Format(" %.0f", fFloor) : std::string(" -");
			}
			Log(cmd.sId, "info", sRow);
			if (++nRows > 200) break;
		}
		sResult = Format("%d rows from x %.0f to %.0f, top %.0f", nRows, x0, x1, fTop);
		return kOk;
	}
	if (v == "speed")
	{
		// speed walk|run|crouch
		if (!a.empty())
		{
			m_bRun = Lower(a[0]) == "run";
			m_bCrouch = Lower(a[0]) == "crouch";
		}
		sResult = m_bRun ? "the bot runs" : m_bCrouch ? "the bot walks crouched" : "the bot walks";
		return kOk;
	}
	if (v == "sneak")
	{
		if (!a.empty()) m_bSneak = Lower(a[0]) == "on";
		sResult = m_bSneak ? "sneak on" : "sneak off";
		return kOk;
	}
	if (v == "leanprobe") return LeanProbe(cmd, a, sResult);
	if (v == "leanlines") return LeanLines(cmd, a, sResult);
	if (v == "enemies") return LogEnemies(cmd, a, sResult);
	if (v == "cross") return Cross(cmd, a, sResult);
	if (v == "seen")
	{
		// seen [why] [<x> <y> <z> ...]: the AIs and the Finders that would see the player on each floor point (default: the feet).
		if (!cmd.nRequest)
		{
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			bool bWhy = !a.empty() && a[0] == "why";
			cmd.nRequest = SendRequest(a.size() >= 3 ? "seen " + cmd.sRest : Format("seen %s%.0f %.0f %.0f", bWhy ? "why " : "", vPos.x, vPos.y - vDims.y, vPos.z));
		}
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		sResult = pReply->sText;
		std::replace(sResult.begin(), sResult.end(), '\n', ';');
		return pReply->bOk ? kOk : kFail;
	}
	if (v == "guard")
	{
		if (!a.empty()) m_bGuard = Lower(a[0]) == "on";
		if (a.size() >= 2 && IsNumber(a[1])) m_fGuardRadius = (float)atof(a[1].c_str());
		m_bGuardNoRezzer = std::find(a.begin(), a.end(), std::string("norezzer")) != a.end();
		m_bGuardDumps = std::find(a.begin(), a.end(), std::string("dumps")) != a.end();
		m_bGuardHold = std::find(a.begin(), a.end(), std::string("hold")) != a.end();
		std::vector<std::string>::const_iterator itGap = std::find(a.begin(), a.end(), std::string("friendgap"));
		m_sGuardFriendGap = itGap != a.end() && itGap + 1 != a.end() ? *(itGap + 1) : std::string();
		sResult = m_bGuard ? Format("guard on within %.0f%s%s", m_fGuardRadius, m_bGuardNoRezzer ? ", no rezzer" : "", m_bGuardHold ? ", hold" : "") : std::string("guard off");
		return kOk;
	}
	if (v == "react")
	{
		// react on|off: on (the default), a hit on a walk or a wait starts a fight against the AI or the Finder that hurt the player.
		if (!a.empty()) m_bReact = Lower(a[0]) != "off";
		sResult = m_bReact ? "the bot fights back when an enemy hurts it" : "react off";
		return kOk;
	}
	if (v == "alarms") return SetAlarms(a, sResult);
	if (v == "postload") return SetPostload(a, sResult);
	if (v == "outrun") return SetOutrun(a, sResult);
	if (v == "cinematics")
	{
		// cinematics on|off: on plays the in-engine cinematics, off (the default) skips each one that can skip.
		if (!a.empty()) m_bSkipCinematics = Lower(a[0]) != "on";
		sResult = m_bSkipCinematics ? "the bot skips the cinematics" : "the bot plays the cinematics";
		return kOk;
	}
	if (v == "hud")
	{
		if (!a.empty()) g_pHUDMgr->Show(Lower(a[0]) != "off");
		sResult = g_pHUDMgr->IsShown() ? "the HUD shows" : "the HUD is hidden";
		return kOk;
	}
	if (v == "noitem") return NoItemCommand(a, sResult);
	if (v == "noweapon") return NoWeaponCommand(a, sResult);
	if (v == "hogbudget") return HogBudgetCommand(a, sResult);
	if (v == "aura") return AuraCommand(a, sResult);
	if (v == "tilewait") return TileWaitCommand(cmd, a, sResult);
	if (v == "hop") return HopCommand(cmd, a, sResult);
	if (v == "tilelog") return TileLogCommand(cmd, a, sResult);
	if (v == "tilegate") return TileGateCommand(cmd, a, sResult);
	if (v == "reserve")
	{
		// reserve auto: two shots of the costliest energy weapon of the player, with its subroutines now.
		if (!a.empty() && Lower(a[0]) == "auto")
		{
			std::string sWeapon = "none";
			m_fEnergyReserve = 0.0f;
			for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
			{
				if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i)) continue;
				const float fShot = ShotEnergy(i);
				if (2.0f * fShot <= m_fEnergyReserve) continue;
				m_fEnergyReserve = 2.0f * fShot;
				sWeapon = Format("%s %.1f a shot", g_pWeaponMgr->GetWeapon(i)->szName, fShot);
			}
			sResult = Format("the fights keep %.0f energy: two shots of %s", m_fEnergyReserve, sWeapon.c_str());
			return kOk;
		}
		if (!a.empty()) m_fEnergyReserve = (float)atof(a[0].c_str());
		sResult = Format("the fights keep %.0f energy", m_fEnergyReserve);
		return kOk;
	}
	if (v == "subs" && !a.empty())
	{
		// subs auto [combat|stealth] [yamp] [first <name>] [wait]: in the subroutines screen, as the player does with the mouse:
		// keep the better copy in the duplicate dialog, start the procedurals, choose the memory, spend the build
		// points, then compile. With yamp, YAmp comes first. With wait, the bot waits for the procedurals and does it again.
		TestBotSubs::Profile eProfile = TestBotSubs::kCombat;
		bool bWait = false;
		bool bYAmp = false;
		std::vector<std::string> aFirst;
		bool bHealth = false;
		for (size_t i = 1; i < a.size(); ++i)
		{
			if (Lower(a[i]) == "wait")
				bWait = true;
			else if (Lower(a[i]) == "yamp")
				bYAmp = true;
			else if (Lower(a[i]) == "first" && i + 1 < a.size())
				aFirst.push_back(a[++i]);
			else if (Lower(a[i]) == "health")
				bHealth = true;
			else if (!TestBotSubs::ParseProfile(a[i], eProfile))
			{
				sResult = "unknown profile " + a[i] + ": needs combat or stealth";
				return kFail;
			}
		}
		if (Lower(a[0]) != "auto")
		{
			sResult = "needs auto";
			return kFail;
		}
		TestBotSubs::SetKeepYAmp(bYAmp);
		TestBotSubs::SetFirst(aFirst);
		TestBotSubs::SetHealthFirst(bHealth);
		CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
		const bool bScreen = g_pInterfaceMgr->GetGameState() == GS_SCREEN && pScreenMgr->GetCurrentScreenID() == SCREEN_ID_SUBROUTINES;
		CScreenSubroutines* pScreen = (CScreenSubroutines*)pScreenMgr->GetScreenFromID(SCREEN_ID_SUBROUTINES);
		const CDuplicateSubDialog& dlg = bScreen ? pScreen->GetDuplicateDialog() : static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr)->GetDuplicateDialog();
		if (dlg.IsOpen() && cmd.nStage <= 2)
		{
			if (fNow - cmd.fValue < 1.0f) return kRunning;
			typedef CDuplicateSubDialog D;
			const bool bNewClean = !dlg.IsCorrupt(D::kKeepNew), bOwnedClean = !dlg.IsCorrupt(D::kKeepOwned);
			const bool bNew = bNewClean != bOwnedClean ? bNewClean : dlg.GetVersion(D::kKeepNew) > dlg.GetVersion(D::kKeepOwned);
			int x = 0, y = 0;
			if (!dlg.GetKeepCenter(bNew ? D::kKeepNew : D::kKeepOwned, x, y)) return kRunning;
			Log(cmd.sId, "info", Format("subs: duplicate %s: keep the %s copy", dlg.Describe().c_str(), bNew ? "new" : "owned"));
			g_pInterfaceMgr->OnMouseMove(x, y);
			g_pInterfaceMgr->OnLButtonDown(x, y);
			g_pInterfaceMgr->OnLButtonUp(x, y);
			cmd.fValue = fNow;
			return kRunning;
		}
		if (cmd.nStage == 0)
		{
			if (!bScreen)
			{
				if (!IsPlaying()) return kRunning;
				SendCommandOn(COMMAND_ID_SUBROUTINE_MENU);
				SendCommandOff(COMMAND_ID_SUBROUTINE_MENU);
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (cmd.nStage == 1)
		{
			if (!bScreen || !pScreen->IsIntroDone())
			{
				sResult = "the subroutines screen does not open";
				return fNow - cmd.fStageTime > 10.0f ? kFail : kRunning;
			}
			std::string sPlan = ApplySubsPlan(pScreen, (int)eProfile, cmd.sId);
			cmd.sValue += (cmd.sValue.empty() ? "" : "; then ") + sPlan;
			pScreen->Escape();
			cmd.nStage = 2;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (cmd.nStage == 2)
		{
			if (!IsPlaying())
			{
				if (fNow - cmd.fStageTime > 0.5f && bScreen)
				{
					pScreen->Escape();
					cmd.fStageTime = fNow;
				}
				return kRunning;
			}
			// The game gives the queued subroutines one by one after the screen closes. An open duplicate dialog stops the movement.
			if (static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr)->HasPendingSubroutines())
			{
				sResult = "subroutines wait in the queue after the screen closed";
				return fNow - cmd.fStageTime > 30.0f ? kFail : kRunning;
			}
			bool bBusy = false;
			for (int i = 0; i < g_pSubroutineMgr->GetNumProcedurals(); ++i)
				bBusy = bBusy || (g_pSubroutineMgr->GetProcedural(i)->bPlayerHasThis && g_pSubroutineMgr->GetProcedural(i)->pSub);
			if (!bWait || !bBusy || cmd.nValue >= 3)
			{
				sResult = Format("%s; after the compile: %s", cmd.sValue.c_str(), InstalledSubsText().c_str());
				return kOk;
			}
			cmd.nStage = 3;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		bool bBusy = false;
		for (int i = 0; i < g_pSubroutineMgr->GetNumProcedurals(); ++i)
			bBusy = bBusy || (g_pSubroutineMgr->GetProcedural(i)->bPlayerHasThis && g_pSubroutineMgr->GetProcedural(i)->pSub);
		if (bBusy)
		{
			sResult = "the procedurals work";
			return fNow - cmd.fStageTime > 120.0f ? kFail : kRunning;
		}
		Log(cmd.sId, "info", Format("subs: the procedurals are done after %.0f s", fNow - cmd.fStageTime));
		++cmd.nValue;
		cmd.nStage = 0;
		return kRunning;
	}
	if (v == "subs")
	{
		// The subroutines of the player (name, build, state, slot, corrupt cells; slot -1 is the library), then the procedurals and the primitives.
		static const char* const s_aBuilds[] = { "alpha", "beta", "gold" };
		static const char* const s_aStates[] = { "okay", "foreign", "corrupt", "unusable", "deleted" };
		const PlayerSubroutineArray& subs = g_pSubroutineMgr->GetPlayerSubroutines();
		for (PlayerSubroutineArray::const_iterator it = subs.begin(); it != subs.end(); ++it)
		{
			const PlayerSubroutine* pSub = *it;
			if (pSub->eState == SUBSTATE_UNUSABLE) continue;
			sResult += Format("%s%s %s %s %d c%d", sResult.empty() ? "" : ", ", pSub->pTronSubroutine->szName,
				pSub->eVersion < LAST_VERSION ? s_aBuilds[pSub->eVersion] : "?", pSub->eState < SUBSTATE_LAST ? s_aStates[pSub->eState] : "?", pSub->nSlot,
				pSub->nCorruptCells);
		}
		sResult = "subs [" + sResult + "] procs [";
		bool bFirstProc = true;
		for (int i = 0; i < g_pSubroutineMgr->GetNumProcedurals(); ++i)
		{
			Procedural* pProc = g_pSubroutineMgr->GetProcedural(i);
			if (!pProc->bPlayerHasThis) continue;
			sResult += Format("%s%s", bFirstProc ? "" : ", ", pProc->szName);
			bFirstProc = false;
		}
		sResult += "]";
		sResult += " prims [";
		bool bFirstPrim = true;
		for (PrimitiveArray::const_iterator it = g_pSubroutineMgr->GetPrimitives().begin(); it != g_pSubroutineMgr->GetPrimitives().end(); ++it)
		{
			if (!(*it)->bPlayerHasThis) continue;
			sResult += Format("%s%s", bFirstPrim ? "" : ", ", (*it)->szName);
			bFirstPrim = false;
		}
		sResult += "]";
		return kOk;
	}
	if (v == "infect" || v == "disinfect")
	{
		// Escapes: a hit by corruption on the sector of the installed subroutine, or an instant disinfect.
		if (a.empty())
		{
			sResult = "usage: " + v + " <installed subroutine>";
			return kFail;
		}
		const bool bDone = v == "infect" ? g_pSubroutineMgr->TestInfectInstalled(a[0].c_str()) : g_pSubroutineMgr->TestDisinfectInstalled(a[0].c_str());
		const PlayerSubroutine* pSub = g_pSubroutineMgr->FindInstalledSubroutine(a[0].c_str());
		g_pLTClient->CPrint("LTSANDBOX %s %s: %s", v.c_str(), a[0].c_str(), bDone ? "done" : "no change");
		sResult = Format("%s %s%s", a[0].c_str(), pSub ? (pSub->eState == SUBSTATE_CORRUPT ? "corrupt" : "clean") : "not installed",
			pSub ? Format(" c%d slot %d", pSub->nCorruptCells, pSub->nSlot).c_str() : "");
		return bDone ? kOk : kFail;
	}
	if (v == "compile")
	{
		// Escape: the compile of the subroutines screen (armor, utilities and ratings to the server).
		g_pSubroutineMgr->Compile();
		g_pLTClient->CPrint("LTSANDBOX compile");
		sResult = "compiled";
		return kOk;
	}
	if (v == "ratings")
	{
		// The build level (Jet version), the unspent rating points and each rating with its maximum.
		CRatingMgr& ratings = g_pTronPlayerStats->GetRatingMgr();
		uint16 nVersion = 0;
		g_pTronPlayerStats->GetJetVersion(nVersion);
		std::string sRatings;
		for (int i = 0; i < NUM_RATINGS; ++i)
			sRatings += Format("%s%d/%d", i ? " " : "", ratings.GetRating((PerformanceRating)i), ratings.GetMaxRating((PerformanceRating)i));
		sResult = Format("version %u points %d ratings [%s]", nVersion, ratings.GetPoints(), sRatings.c_str());
		return kOk;
	}
	if (v == "notes")
	{
		// notes on|off [radius]: take the build notes near the walks.
		// notes: the walk detours for build notes, the count of each note type, the build notes of each mission-level, and the
		// build note count of this level as the HUD shows it.
		// notes <m>-<l>: the notes that the player got in this mission-level (indices from 0), with their types.
		auto WalkText = [this]() { return m_bNotes ? Format("notes on within %.0f; %d taken, %d failed", m_fNotesRadius, m_nNotesTaken, m_nNotesFailed)
			: Format("notes off; %d taken, %d failed", m_nNotesTaken, m_nNotesFailed); };
		if (!a.empty() && (Lower(a[0]) == "on" || Lower(a[0]) == "off"))
		{
			m_bNotes = Lower(a[0]) == "on";
			if (a.size() >= 2 && IsNumber(a[1])) m_fNotesRadius = (float)atof(a[1].c_str());
			sResult = WalkText();
			return kOk;
		}
		const CTronNoteList* pNotes = g_pTronPlayerStats->GetNoteList();
		const int nHereMission = g_pMissionMgr->GetCurrentMission();
		const int nHereLevel = g_pMissionMgr->GetCurrentLevel();
		if (!a.empty())
		{
			int nWantMission = -1, nWantLevel = -1;
			if (sscanf(a[0].c_str(), "%d-%d", &nWantMission, &nWantLevel) != 2)
			{
				sResult = "notes on|off [radius], notes, or notes <mission>-<level>";
				return kFail;
			}
			std::string sNotes;
			for (uint32 i = 0; i < pNotes->GetCount(); ++i)
			{
				uint8 nMission = 0, nLevel = 0;
				pNotes->GetPlace(i, nMission, nLevel);
				if (nMission != nWantMission || nLevel != nWantLevel) continue;
				sNotes += Format("%s%s t%d", sNotes.empty() ? "" : ", ", pNotes->Get(i)->sName.c_str(), pNotes->Get(i)->nType);
			}
			sResult = Format("notes %d-%d [%s]", nWantMission, nWantLevel, sNotes.c_str());
			return kOk;
		}
		std::map<int, int> buildNotesByPlace;
		uint32 nEmails = 0, nBuildNotes = 0, nHelp = 0;
		for (uint32 i = 0; i < pNotes->GetCount(); ++i)
		{
			const int nType = pNotes->Get(i)->nType;
			if (nType == CTronNoteList::kTypeEmail) ++nEmails;
			else if (nType == CTronNoteList::kTypeBuildNote) ++nBuildNotes;
			else ++nHelp;
			if (nType != CTronNoteList::kTypeBuildNote) continue;
			uint8 nMission = 0, nLevel = 0;
			pNotes->GetPlace(i, nMission, nLevel);
			++buildNotesByPlace[nMission * 256 + nLevel];
		}
		std::string sPlaces;
		for (std::map<int, int>::const_iterator it = buildNotesByPlace.begin(); it != buildNotesByPlace.end(); ++it)
			sPlaces += Format("%s%d-%d:%d", sPlaces.empty() ? "" : " ", it->first / 256, it->first % 256, it->second);
		sResult = WalkText() + Format("; notes %u emails %u buildnotes %u help %u; buildnotes by level [%s]; here %d-%d %u hud %s", pNotes->GetCount(), nEmails, nBuildNotes, nHelp,
			sPlaces.c_str(), nHereMission, nHereLevel, pNotes->CountType(CTronNoteList::kTypeBuildNote, (uint8)nHereMission, (uint8)nHereLevel), ((CTronHUDMgr*)g_pHUDMgr)->GetBuildNoteCount()->GetText());
		return kOk;
	}
	if (v == "weapons")
	{
		// The arsenal has every player weapon; "available" lists those with their primitive and installed subroutine.
		std::string sAvailable;
		for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
		{
			const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
			if (!w || !g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponAvailable((uint8)i)) continue;
			sAvailable += Format("%s%s", sAvailable.empty() ? "" : ", ", w->szName);
		}
		sResult = Format("energy %u: available [%s]; %s", g_pPlayerStats->GetEnergy(), sAvailable.c_str(), DescribeWeapons().c_str());
		return kOk;
	}
	if (v == "percept")
	{
		// percept [on|off]: the state of the perception map; percept at <x> <z>: one cell.
		if (!a.empty() && (Lower(a[0]) == "on" || Lower(a[0]) == "off")) m_bPercept = Lower(a[0]) == "on";
		if (a.size() >= 3 && Lower(a[0]) == "at")
		{
			sResult = TestBotPercept::DescribeAt((float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
			return kOk;
		}
		sResult = Format("perception %s; %d replans, %d failed links; ", m_bPercept ? "on" : "off", m_nReplans, (int)m_aFailedLinks.size()) + TestBotPercept::FrameCost() + "; " + TestBotPercept::Describe();
		return kOk;
	}
	if (v == "climb")
	{
		// climb <units>|auto [gap <units>|auto]
		if (!a.empty()) m_bClimbAuto = a[0] == "auto";
		if (!a.empty() && !m_bClimbAuto) m_fMaxClimb = (float)atof(a[0].c_str());
		if (a.size() >= 3 && a[1] == "gap") m_bGapAuto = a[2] == "auto";
		if (a.size() >= 3 && a[1] == "gap" && !m_bGapAuto) m_fMaxGap = (float)atof(a[2].c_str());
		UpdateJumpLimits();
		sResult = Format("the planner climbs %.0f and jumps gaps of %.0f", m_fMaxClimb, m_fMaxGap);
		return kOk;
	}
	if (v == "string")
	{
		for (size_t i = 0; i < a.size(); ++i) sResult += Format("%s%s: %s", i ? " | " : "", a[i].c_str(), LoadTempString(atoi(a[i].c_str())));
		return kOk;
	}
	if (v == "console")
	{
		g_pLTClient->RunConsoleString(cmd.sRest.c_str());
		return kOk;
	}
	if (v == "timescale")
	{
		// Sandbox: the TimeScale console variable, which the client and the server read (at most 16).
		if (!a.empty())
		{
			float fScale = (float)atof(a[0].c_str());
			if (!(fScale > 0.0f) || fScale > 16.0f)
			{
				sResult = "timescale needs a number over 0, at most 16";
				return kFail;
			}
			g_pLTClient->CPrint("LTSANDBOX timescale %s", a[0].c_str());
			g_pLTClient->RunConsoleString(Format("TimeScale %s", a[0].c_str()).c_str());
		}
		HCONSOLEVAR hVar = g_pLTClient->GetConsoleVar("TimeScale");
		sResult = Format("timescale %g", hVar ? g_pLTClient->GetVarValueFloat(hVar) : 1.0f);
		return kOk;
	}
	if (v == "press" || v == "move")
	{
		// press <command name or id> [seconds]; move forward|back|left|right <seconds>
		// Several commands at once: "press forward+jump 0.6" is a running jump.
		// "jump@0.3" holds jump from 0.3 s on: a run-up before the jump.
		std::vector<int> aCommands;
		std::vector<float> aDelays;
		std::string sNames = a.empty() ? "" : a[0];
		for (size_t nStart = 0; nStart <= sNames.size();)
		{
			size_t nEnd = sNames.find('+', nStart);
			if (nEnd == std::string::npos) nEnd = sNames.size();
			std::string sName = sNames.substr(nStart, nEnd - nStart);
			size_t nAt = sName.find('@');
			aDelays.push_back(nAt == std::string::npos ? 0.0f : (float)atof(sName.c_str() + nAt + 1));
			if (nAt != std::string::npos) sName.resize(nAt);
			int n = FindCommand(sName);
			if (n < 0 || n >= kMaxCommands)
			{
				sResult = "unknown command name " + sNames.substr(nStart, nEnd - nStart);
				return kFail;
			}
			aCommands.push_back(n);
			nStart = nEnd + 1;
		}
		int nCommand = aCommands.empty() ? -1 : aCommands.back();
		float fHold = a.size() >= 2 ? (float)atof(a[1].c_str()) : 0.1f;
		// The result tells the highest rise of the feet during the command: it measures a jump.
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		if (cmd.nStage == 0) cmd.vAim = vPos;
		cmd.fValue = LTMAX(cmd.fValue, vPos.y - cmd.vAim.y);
		// The jump length: the flat distance from the take-off to the landing.
		bool bGround = !!g_pPlayerMgr->GetMoveMgr()->IsOnGround();
		if (cmd.nStage > 0 && !bGround && cmd.nTries == 0)
		{
			cmd.vStand = vPos;
			cmd.nTries = 1;
		}
		else if (cmd.nTries == 1 && bGround)
		{
			cmd.fReal = FlatDist(vPos, cmd.vStand);
			cmd.nTries = 2;
		}
		if (fElapsed >= fHold && cmd.nStage > 0)
		{
			sResult = Format("rise %.0f", cmd.fValue);
			if (cmd.nTries == 2) sResult += Format(", length %.0f", cmd.fReal);
			// A measured jump sets the highest ledge of the planner, with a margin.
			if (aCommands.size() == 1 && nCommand == COMMAND_ID_JUMP && cmd.fValue > 32.0f)
			{
				m_fMaxClimb = cmd.fValue - 6.0f;
				m_bClimbAuto = false;
				sResult += Format(", the planner climbs %.0f", m_fMaxClimb);
			}
			bool bRunningJump = std::find(aCommands.begin(), aCommands.end(), COMMAND_ID_JUMP) != aCommands.end()
				&& std::find(aCommands.begin(), aCommands.end(), COMMAND_ID_FORWARD) != aCommands.end();
			if (bRunningJump && cmd.nTries == 2 && cmd.fReal > 96.0f)
			{
				m_fMaxGap = cmd.fReal - 20.0f;
				m_bGapAuto = false;
				sResult += Format(", the planner jumps gaps of %.0f", m_fMaxGap);
			}
			return kOk;
		}
		cmd.nStage = 1;
		for (size_t i = 0; i < aCommands.size(); ++i)
			if (fElapsed >= aDelays[i]) Hold(aCommands[i]);
		if (v == "move" && (!m_bRun || !g_pPlayerMgr->GetMoveMgr()->RunLock())) Hold(COMMAND_ID_RUN);
		return kRunning;
	}
	if (v == "drop")
	{
		// The server teleport puts the player on the floor, so a fall test moves the client object up.
		HOBJECT hPlayer = g_pPlayerMgr->GetMoveMgr()->GetObject();
		if (a.empty() || !hPlayer) return kFail;
		LTVector vPos;
		g_pLTClient->GetObjectPos(hPlayer, &vPos);
		vPos.y += (float)atof(a[0].c_str());
		g_pPhysicsLT->MoveObject(hPlayer, &vPos, MOVEOBJECT_TELEPORT);
		g_pLTClient->SetObjectPos(hPlayer, &vPos);
		LTVector vZero(0.0f, 0.0f, 0.0f);
		g_pPhysicsLT->SetVelocity(hPlayer, &vZero);
		g_pLTClient->GetObjectPos(hPlayer, &vPos);
		sResult = Format("at %.1f %.1f %.1f", vPos.x, vPos.y, vPos.z);
		return kOk;
	}
	if (v == "look")
	{
		if (a.empty()) return kFail;
		SetView(g_pPlayerMgr->GetYaw(), -(float)atof(a[0].c_str()) * MATH_PI / 180.0f);
		return kOk;
	}
	if (v == "turn")
	{
		if (a.empty()) return kFail;
		SetView(g_pPlayerMgr->GetYaw() + (float)atof(a[0].c_str()) * MATH_PI / 180.0f, g_pPlayerMgr->GetPitch());
		return kOk;
	}
	if (v == "face")
	{
		Status eStatus = ResolveTarget(cmd, sResult);
		if (eStatus != kOk) return eStatus;
		AimAt(cmd.vTarget);
		// The view needs two frames: one to set it, one for the camera to follow.
		if (cmd.nStage++ < 2) return kRunning;
		sResult = Format("facing %s, yaw %.1f pitch %.1f", cmd.sTarget.c_str(), m_fYaw * 180.0f / MATH_PI, -m_fPitch * 180.0f / MATH_PI);
		return kOk;
	}
	if (v == "goto")
	{
		Status eStatus = ResolveTarget(cmd, sResult);
		if (eStatus != kOk) return eStatus;
		if (cmd.fValue > fNow) return kRunning;
		if (cmd.move.eState == Mover::kIdle)
		{
			Mover::Mode eMode = Mover::kVolumes;
			bool bWalk = false;
			bool bReady = false;
			float fRadius = 48.0f;
			for (size_t i = 1; i < a.size(); ++i)
			{
				if (Lower(a[i]) == "straight" || Lower(a[i]) == "direct") eMode = Mover::kStraight;
				else if (Lower(a[i]) == "grid") eMode = Mover::kGrid;
				else if (Lower(a[i]) == "walk") bWalk = true;
				else if (Lower(a[i]) == "ready") bReady = true;
				else if (Lower(a[i]) == "nostraight") cmd.move.bNoStraight = true;
				else if (Lower(a[i]) == "nodrop") cmd.move.bNoDrop = true;
				else if (IsNumber(a[i]) && (!cmd.sTarget.empty() && cmd.sTarget[0] != '(' ? i == 1 : i == 3)) fRadius = (float)atof(a[i].c_str());
			}
			float fFloor = 0.0f;
			if (bReady && !(TestBotNav::FloorUnder(cmd.vTarget.x, cmd.vTarget.z, cmd.vTarget.y + 40.0f, fFloor) && fFloor > cmd.vTarget.y - 48.0f))
			{
				sResult = "waits for a floor at the goal";
				return kRunning;
			}
			StartMove(cmd.move, cmd.vTarget, fRadius, eMode, bWalk, cmd.sTarget.empty() || cmd.sTarget[0] == '(');
			if (cmd.move.eState == Mover::kFailed)
			{
				sResult = "cannot reach " + cmd.sTarget + ": " + cmd.move.sNote;
				return kFail;
			}
		}
		Mover::State eMove = UpdateMove(cmd.move);
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		if (eMove == Mover::kArrived)
		{
			sResult = Format("at (%.0f %.0f %.0f), %.0f from %s, %u points%s%s", vPos.x, vPos.y, vPos.z, FlatDist(vPos, cmd.vTarget),
				cmd.sTarget.c_str(), (unsigned)cmd.move.aPoints.size(), cmd.move.sNote.empty() ? "" : ", ", cmd.move.sNote.c_str());
			if (cmd.move.nStops > 0) sResult += Format("; %d stops without progress", cmd.move.nStops);
			return kOk;
		}
		if (eMove == Mover::kFailed)
		{
			sResult = "cannot reach " + cmd.sTarget + ": " + cmd.move.sNote;
			if (!cmd.move.bDoorStop || fElapsed + 4.0f > cmd.fTimeout) return kFail;
			Log(cmd.sId, "info", sResult + "; a closed door stopped the walk: wait 2 s and plan again");
			cmd.move.eState = Mover::kIdle;
			cmd.fValue = fNow + 2.0f;
			return kRunning;
		}
		if (g_pPlayerMgr->IsPlayerDead())
		{
			sResult = "the player is dead";
			return kFail;
		}
		sResult = Format("at (%.0f %.0f %.0f), waypoint %u of %u", vPos.x, vPos.y, vPos.z, (unsigned)cmd.move.nNext, (unsigned)cmd.move.aPoints.size());
		return kRunning;
	}
	if (v == "rate")
	{
		// rate <rating> <n> [<rating> <n>...]: spend build points on the ratings of the subroutines screen, then close it.
		static const char* const s_aRatings[] = { "health", "energy", "accuracy", "stealth", "efficiency" };
		CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
		bool bScreen = g_pInterfaceMgr->GetGameState() == GS_SCREEN && pScreenMgr->GetCurrentScreenID() == SCREEN_ID_SUBROUTINES;
		CScreenSubroutines* pScreen = (CScreenSubroutines*)pScreenMgr->GetScreenFromID(SCREEN_ID_SUBROUTINES);
		if (cmd.nStage == 0)
		{
			if (a.size() < 2 || a.size() % 2 != 0)
			{
				sResult = "needs pairs of <health|energy|accuracy|stealth|efficiency> <points>";
				return kFail;
			}
			for (size_t i = 0; i < a.size(); i += 2)
			{
				if (std::find_if(std::begin(s_aRatings), std::end(s_aRatings), [&](const char* s) { return Lower(a[i]) == s; }) == std::end(s_aRatings))
				{
					sResult = "unknown rating " + a[i];
					return kFail;
				}
			}
			if (!bScreen)
			{
				SendCommandOn(COMMAND_ID_SUBROUTINE_MENU);
				SendCommandOff(COMMAND_ID_SUBROUTINE_MENU);
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			cmd.nValue = 0;
			return kRunning;
		}
		if (cmd.nStage == 1)
		{
			if (!bScreen)
			{
				if (fNow - cmd.fStageTime > 5.0f)
				{
					sResult = "the subroutines screen does not open";
					return kFail;
				}
				return kRunning;
			}
			// The arrows work after the intro of the screen: click until each rating has its points, or until 5 s pass.
			int nRaised = 0;
			for (size_t i = 0; i < a.size(); i += 2)
			{
				int iRating = (int)(std::find_if(std::begin(s_aRatings), std::end(s_aRatings), [&](const char* s) { return Lower(a[i]) == s; }) - std::begin(s_aRatings));
				int nWant = atoi(a[i + 1].c_str());
				int nDone = 0;
				for (; nDone < nWant && pScreen->RaiseRating(iRating); ++nDone) {}
				nRaised += nDone;
				cmd.aArgs[i + 1] = Format("%d", nWant - nDone);
			}
			cmd.nValue += nRaised;
			bool bAllDone = true;
			for (size_t i = 1; i < a.size(); i += 2) bAllDone = bAllDone && atoi(a[i].c_str()) == 0;
			if (bAllDone || fNow - cmd.fStageTime > 5.0f)
			{
				cmd.sValue = "";
				for (int i = 0; i < NUM_RATINGS; ++i) cmd.sValue += Format("%s%s %d", i ? ", " : "", s_aRatings[i], pScreen->GetRatingValue(i));
				cmd.sValue += Format("; %d points raised, %d build points left", cmd.nValue, pScreen->GetBuildPoints());
				cmd.bTarget = bAllDone;
				pScreen->Escape();
				cmd.nStage = 2;
			}
			return kRunning;
		}
		if (!IsPlaying()) return kRunning;
		sResult = cmd.sValue;
		return cmd.bTarget ? kOk : kFail;
	}
	if (v == "newgame")
	{
		// newgame [easy|normal|hard|insane]: on the main menu, pick New Game and the difficulty as a click does.
		CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
		if (cmd.nStage == 0)
		{
			static const char* const s_aDiff[] = { "easy", "normal", "hard", "insane" };
			static const uint32 s_aCmd[] = { CMD_EASY, CMD_MEDIUM, CMD_HARD, CMD_INSANE };
			std::string sDiff = a.empty() ? "normal" : a[0];
			cmd.nValue = -1;
			for (int i = 0; i < 4; i++)
				if (sDiff == s_aDiff[i]) cmd.nValue = (int)s_aCmd[i];
			if (cmd.nValue < 0)
			{
				sResult = "unknown difficulty " + sDiff;
				return kFail;
			}
			if (g_pInterfaceMgr->GetGameState() != GS_SCREEN || pScreenMgr->GetCurrentScreenID() != SCREEN_ID_MAIN) return kRunning;
			pScreenMgr->SetCurrentScreen(SCREEN_ID_SINGLE);
			CBaseScreen* pSingle = pScreenMgr->GetScreenFromID(SCREEN_ID_SINGLE);
			pSingle->OnCommand(CMD_NEW_GAME, 0, 0);
			pSingle->OnCommand((uint32)cmd.nValue, 0, 0);
			cmd.nStage = 1;
			return kRunning;
		}
		if (!IsPlaying()) return kRunning;
		sResult = Format("playing %s", g_pMissionMgr->GetCurrentWorldName());
		return kOk;
	}
	if (v == "continue")
	{
		// continue: on the main menu, pick Continue (load the latest save) as a click does.
		CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
		if (cmd.nStage == 0)
		{
			if (g_pInterfaceMgr->GetGameState() != GS_SCREEN || pScreenMgr->GetCurrentScreenID() != SCREEN_ID_MAIN) return kRunning;
			if (!g_pClientSaveLoadMgr->CanContinueGame())
			{
				sResult = "no save to continue";
				return kFail;
			}
			pScreenMgr->GetScreenFromID(SCREEN_ID_MAIN)->OnCommand(CMD_CONTINUE_GAME, 0, 0);
			cmd.nStage = 1;
			return kRunning;
		}
		if (!IsPlaying()) return kRunning;
		sResult = Format("playing %s", g_pMissionMgr->GetCurrentWorldName());
		return kOk;
	}
	if (v == "install" || v == "optimize" || v == "escape")
	{
		// install <sub>: open the subroutines screen, install the subroutine from the library, close.
		// optimize <sub>: in the screen that an optimizer opened, drop the subroutine on the optimizer, close.
		// escape: close the open screen.
		CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
		bool bScreen = g_pInterfaceMgr->GetGameState() == GS_SCREEN && pScreenMgr->GetCurrentScreenID() == SCREEN_ID_SUBROUTINES;
		CScreenSubroutines* pScreen = (CScreenSubroutines*)pScreenMgr->GetScreenFromID(SCREEN_ID_SUBROUTINES);
		std::string sSub = a.empty() ? "" : a[0];
		if (v == "escape")
		{
			if (IsPlaying()) return kOk;
			// A key press closes a popup text (CInterfaceMgr::OnKeyDown, GS_POPUP).
			if (g_pInterfaceMgr->GetGameState() == GS_POPUP && g_pInterfaceMgr->IsPopupVisible())
			{
				g_pInterfaceMgr->ClosePopup();
				return kRunning;
			}
			// The first Escape can only close a help window of the screen: press it again until the game plays.
			if (g_pInterfaceMgr->GetGameState() == GS_SCREEN && (cmd.nStage == 0 || fNow - cmd.fStageTime > 0.5f))
			{
				pScreenMgr->GetScreenFromID(pScreenMgr->GetCurrentScreenID())->Escape();
				cmd.nStage = 1;
				cmd.fStageTime = fNow;
			}
			return kRunning;
		}
		if (cmd.nStage == 0)
		{
			if (sSub.empty())
			{
				sResult = "needs a subroutine name";
				return kFail;
			}
			if (!g_pSubroutineMgr->FindOwnedSubroutine(sSub.c_str()))
			{
				sResult = "the player does not have " + sSub;
				return kFail;
			}
			if (v == "install" && g_pSubroutineMgr->FindInstalledSubroutine(sSub.c_str()))
			{
				sResult = sSub + " is installed already";
				return kOk;
			}
			if (!bScreen && v == "install")
			{
				SendCommandOn(COMMAND_ID_SUBROUTINE_MENU);
				SendCommandOff(COMMAND_ID_SUBROUTINE_MENU);
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (cmd.nStage == 1)
		{
			if (!bScreen)
			{
				if (fNow - cmd.fStageTime > 5.0f)
				{
					sResult = v == "install" ? "the subroutines screen does not open" : "no subroutines screen: use the optimizer first";
					return kFail;
				}
				return kRunning;
			}
			bool bDone = v == "install" ? pScreen->InstallByName(sSub.c_str()) : pScreen->OptimizeByName(sSub.c_str());
			cmd.sValue = bDone ? "" : (v == "install" ? "no free run of system memory, or not in the library" : "the optimizer does not take it");
			pScreen->Escape();
			cmd.nStage = 2;
			return kRunning;
		}
		if (!IsPlaying()) return kRunning;
		if (!cmd.sValue.empty())
		{
			sResult = sSub + ": " + cmd.sValue;
			return kFail;
		}
		const PlayerSubroutine* pSub = g_pSubroutineMgr->FindOwnedSubroutine(sSub.c_str());
		static const char* const s_aBuilds[] = { "alpha", "beta", "gold" };
		int nBuild = pSub ? (int)pSub->eVersion : -1;
		sResult = Format("%s %s, build %s, %s", sSub.c_str(), v == "install" ? "installed" : "optimized",
			nBuild >= 0 && nBuild < 3 ? s_aBuilds[nBuild] : "?", g_pSubroutineMgr->IsUtilitySubroutineActive((char*)sSub.c_str()) ? "active" : "not active");
		if (v == "install" && !g_pSubroutineMgr->FindInstalledSubroutine(sSub.c_str()))
		{
			sResult = sSub + " is not installed after the compile";
			return kFail;
		}
		return kOk;
	}
	if (v == "enter")
	{
		// Stage 0: find the trigger. 1: walk to its centre. 2: wait for it to fire; while it is locked, wait.
		// 3: walk out of its box, then back to 1. A trigger fires on a touch, and a touch needs a move.
		if (cmd.nStage == 0)
		{
			Status eStatus = ResolveTarget(cmd, sResult);
			if (eStatus != kOk) return eStatus;
			cmd.nStage = 1;
			cmd.nValue = 0;
		}
		for (; cmd.nMsgSeen < m_LevelMsgs.size(); ++cmd.nMsgSeen)
		{
			if (IsFrom(m_LevelMsgs[cmd.nMsgSeen], cmd.sTarget))
			{
				sResult = cmd.sTarget + " fired: " + m_LevelMsgs[cmd.nMsgSeen].sTargets + " " + m_LevelMsgs[cmd.nMsgSeen].sMsg;
				return kOk;
			}
		}
		if (cmd.nStage == 1 || cmd.nStage == 3 || cmd.nStage == 4)
		{
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			LTVector vIn = vPos - cmd.vTarget;
			bool bInside = fabsf(vIn.x) < cmd.vDims.x - 4.0f && fabsf(vIn.z) < cmd.vDims.z - 4.0f && fabsf(vIn.y) < cmd.vDims.y + vDims.y;
			if (cmd.nStage == 4)
			{
				if (fNow - cmd.fStageTime < 0.3f)
				{
					Hold(COMMAND_ID_JUMP);
					return kRunning;
				}
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
				cmd.nRequest = 0;
				return kRunning;
			}
			if (cmd.nStage == 1 && bInside && IsPlaying())
			{
				cmd.move.eState = Mover::kIdle;
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
				cmd.nRequest = 0;
				return kRunning;
			}
			if (cmd.move.eState == Mover::kIdle)
			{
				LTVector vGoal = cmd.vTarget;
				if (cmd.nStage == 3)
				{
					LTVector vOut = vPos - cmd.vTarget;
					vOut.y = 0.0f;
					if (vOut.MagSqr() < 1.0f) vOut = LTVector(1.0f, 0.0f, 0.0f);
					vOut.Normalize();
					vGoal = cmd.vTarget + vOut * (LTMAX(cmd.vDims.x, cmd.vDims.z) + 64.0f);
					vGoal.y = vPos.y - vDims.y;
				}
				StartMove(cmd.move, vGoal, cmd.nStage == 1 ? 16.0f : 24.0f, Mover::kVolumes, false, cmd.nStage == 3);
			}
			if (cmd.fValue > fNow) return kRunning;
			Mover::State eMove = UpdateMove(cmd.move);
			if (eMove == Mover::kFailed)
			{
				// A door or a moving platform can open the way later: plan again every 2 s until the timeout.
				sResult = "cannot reach " + cmd.sTarget + ": " + cmd.move.sNote;
				if (fElapsed + 4.0f > cmd.fTimeout) return kFail;
				if (cmd.nTries++ == 0) Log(cmd.sId, "info", sResult + "; the bot plans again every 2 s");
				cmd.move.eState = Mover::kIdle;
				cmd.fValue = fNow + 2.0f;
				return kRunning;
			}
			if (eMove == Mover::kArrived)
			{
				cmd.move.eState = Mover::kIdle;
				cmd.nStage = cmd.nStage == 1 ? 2 : 1;
				cmd.fStageTime = fNow;
				cmd.nRequest = 0;
			}
			return kRunning;
		}
		if (cmd.nStage == 2)
		{
			const Reply* pReply = cmd.nRequest ? GetReply(cmd.nRequest) : LTNULL;
			if (!pReply || (pReply->bDone && fNow - cmd.fValue > 0.5f))
			{
				bool bLocked = pReply && pReply->sText.find("\"locked\":true") != std::string::npos;
				if (pReply && !bLocked && fNow - cmd.fStageTime > 1.5f)
				{
					if (++cmd.nValue > 4)
					{
						sResult = cmd.sTarget + " does not fire: " + pReply->sText;
						return kFail;
					}
					// A trigger in the air needs a jump (the first retry). Then walk out and back in.
					cmd.nStage = (cmd.nValue % 2) ? 4 : 3;
					cmd.fStageTime = fNow;
					return kRunning;
				}
				if (bLocked) cmd.fStageTime = fNow;
				sResult = bLocked ? "waiting in " + cmd.sTarget + ": it is locked" : "waiting in " + cmd.sTarget;
				cmd.nRequest = SendRequest("obj " + cmd.sTarget);
				cmd.fValue = fNow;
			}
			return kRunning;
		}
		return kRunning;
	}
	if (v == "use" || v == "talk" || v == "download")
	{
		if (v == "talk" && cmd.sTarget.empty() && cmd.nStage == 0)
		{
			// "talk" alone waits for a character with a talk icon.
			std::string sTalker = FirstTalker();
			if (sTalker.empty())
			{
				sResult = "no character shows a talk icon";
				return kRunning;
			}
			cmd.aArgs.insert(cmd.aArgs.begin(), sTalker);
			ParseTarget(cmd, 0);
		}
		// Stage 0: find the object. 1: walk into range. 2: aim until the reticle targets it. 3: press.
		// 4: hold while an energy transfer runs. download: 5 waits for the bin window, 6 picks the slot.
		CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
		if (a.empty() && v == "use")
		{
			if (cmd.nStage == 0) cmd.nStage = 3;
		}
		else if (cmd.nStage == 0)
		{
			Status eStatus = ResolveTarget(cmd, sResult);
			if (eStatus != kOk) return eStatus;
			cmd.nStage = 1;
			// A permission set that the player has already is no reason to walk to the bin.
			int nSlotArg = v == "download" && a.size() >= 2 && IsNumber(a[1]) ? atoi(a[1].c_str()) - 1 : -1;
			int nOwnedPSet = nSlotArg >= 0 && nSlotArg < (int)cmd.aSlotPSets.size() ? cmd.aSlotPSets[nSlotArg] : 0;
			if (nOwnedPSet > 0 && PlayerHasPSet(nOwnedPSet))
			{
				sResult = Format("skipped slot %d of %s: the player has permission set %d already", nSlotArg + 1, cmd.sTarget.c_str(), nOwnedPSet);
				Log(cmd.sId, "info", "permission: " + sResult);
				return kOk;
			}
			// A bin window that is open already needs no walk: the bin can stand where the path search fails.
			if (v == "download" && g_pDecision && g_pDecision->IsVisible() && g_pDecision->IsArchiveBin() && g_pDecision->GetArchiveBin().GetObject() == cmd.hTarget)
			{
				cmd.nStage = 5;
				cmd.fStageTime = fNow;
			}
			// A core dump opens the same window as a bin. A window of another object stays open after its use.
			else if (g_pDecision && g_pDecision->IsVisible() && g_pDecision->IsArchiveBin())
			{
				Log(cmd.sId, "info", "close the item window of another object");
				g_pDecision->Choose(MAX_DECISION_CHOICES);
			}
		}
		if (v == "use" && cmd.nStage == 1 && OutrunRefusesWalk(cmd.hTarget, sResult)) return kFail;
		// A use walks to an activation pose and aims from there. Without a pose, it walks at the object and sweeps the aim.
		if (cmd.nStage == 1 && cmd.nPose == -2 && v != "talk") PlanPoses(cmd);
		if (cmd.nStage == 1 && cmd.nPose >= 0)
		{
			UpdatePoseWalk(cmd);
			return kRunning;
		}
		if (cmd.nStage == 2 && cmd.nPose >= 0)
		{
			UpdatePoseAim(cmd);
			return kRunning;
		}
		if (cmd.nStage == 1 && cmd.nPose == -1 && UnreachableObject(cmd, sResult)) return kFail;
		float fRange = 90.0f;
		if (cmd.nStage == 1)
		{
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			float fReach = fRange + LTMAX(cmd.vDims.x, cmd.vDims.z) * 0.5f;
			bool bHeightOk = vPos.y - vDims.y - cmd.vTarget.y < 200.0f;
			if (cmd.move.eState == Mover::kIdle && cmd.nTries > 0)
			{
				if (FlatDist(vPos, cmd.vStand) <= 20.0f)
				{
					cmd.nStage = 2;
					cmd.fStageTime = fNow;
				}
				else
				{
					StartMove(cmd.move, cmd.vStand, 16.0f, Mover::kVolumes, false, false);
				}
			}
			else if (cmd.move.eState == Mover::kIdle)
			{
				// The reticle can target the object out of this reach: a character behind a counter.
				bool bOnTarget = cmd.hTarget && pTargetMgr->GetTargetObject() == cmd.hTarget && pTargetMgr->CanActivateTarget();
				if ((FlatDist(vPos, cmd.vTarget) <= fReach && bHeightOk) || bOnTarget)
				{
					cmd.nStage = 2;
					cmd.fStageTime = fNow;
				}
				else
				{
					StartMove(cmd.move, cmd.vTarget, fReach * 0.8f, Mover::kVolumes, false, false);
				}
			}
			else if (cmd.nTries == 0 && cmd.move.nStuck >= 2 && FlatDist(vPos, cmd.vTarget) <= 200.0f && bHeightOk)
			{
				// Stuck near the object, which can stand on a block out of the path search: aim from here, then from the faces.
				cmd.move.eState = Mover::kIdle;
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
			}
			else
			{
				Mover::State eMove = UpdateMove(cmd.move);
				if (eMove == Mover::kFailed)
				{
					// A place for a retry can be in a wall: aim from here.
					if (cmd.nTries > 0)
					{
						cmd.move.eState = Mover::kIdle;
						cmd.nStage = 2;
						cmd.fStageTime = fNow;
						return kRunning;
					}
					sResult = "cannot reach " + cmd.sTarget + ": " + cmd.move.sNote;
					return kFail;
				}
				if (eMove == Mover::kArrived)
				{
					cmd.nStage = 2;
					cmd.fStageTime = fNow;
				}
			}
			return kRunning;
		}
		if (cmd.nStage == 2)
		{
			// Aim at the centre, then sweep the height of the object, then turn to each side: the visible model of a bin can be far from its centre.
			float fAimTime = fNow - cmd.fStageTime;
			int nStep = (int)(fAimTime / 0.15f);
			static const float s_aHeights[] = { 0.0f, 0.5f, -0.5f, 0.8f, -0.8f, 0.25f, -0.25f };
			static const float s_aYaws[] = { 0.0f, 8.0f, -8.0f, 16.0f, -16.0f, 24.0f, -24.0f };
			const int nHeights = (int)(sizeof(s_aHeights) / sizeof(s_aHeights[0]));
			const int nYaws = (int)(sizeof(s_aYaws) / sizeof(s_aYaws[0]));
			if (nStep >= nHeights * nYaws)
			{
				// Try again from the front of each face of the thin side: a switch is a plate on a wall or a console.
				// Then from the two other faces: a binary bit shows only one open side of its socket.
				if (cmd.nTries < kUseStands)
				{
					bool bThinX = cmd.vDims.x <= cmd.vDims.z;
					bool bAlongX = cmd.nTries < 2 ? bThinX : !bThinX;
					LTVector vAxis = bAlongX ? LTVector(1.0f, 0.0f, 0.0f) : LTVector(0.0f, 0.0f, 1.0f);
					float fSign = cmd.nTries % 2 == 0 ? 1.0f : -1.0f;
					cmd.vStand = cmd.vTarget + vAxis * (fSign * (fRange * 0.6f + LTMIN(cmd.vDims.x, cmd.vDims.z)));
					cmd.nTries++;
					cmd.nApproach++;
					cmd.nStage = 1;
					cmd.move.eState = Mover::kIdle;
					Log(cmd.sId, "info", Format("no target: try %d from (%.0f %.0f %.0f)", cmd.nTries, cmd.vStand.x, cmd.vStand.y, cmd.vStand.z));
					return kRunning;
				}
				sResult = Format("the reticle does not target %s (it targets %s)%s", cmd.sTarget.c_str(),
					pTargetMgr->GetTargetObject() ? (pTargetMgr->GetTargetString()[0] ? pTargetMgr->GetTargetString() : "an object without a prompt") : "nothing",
					cmd.hTarget ? "" : "; the object is not on the client (hidden?)");
				return kFail;
			}
			// A target can move (an optimizer on a keyframer, a character): follow its client object.
			if (cmd.hTarget) g_pLTClient->GetObjectPos(cmd.hTarget, &cmd.vTarget);
			LTVector vEye = GetEyePos();
			cmd.vAim = cmd.vTarget + LTVector(0.0f, s_aHeights[nStep % nHeights] * LTMAX(cmd.vDims.y, 24.0f), 0.0f) - vEye;
			float fYaw = MATH_DEGREES_TO_RADIANS(s_aYaws[nStep / nHeights]), fCos = cosf(fYaw), fSin = sinf(fYaw);
			cmd.vAim = vEye + LTVector(cmd.vAim.x * fCos + cmd.vAim.z * fSin, cmd.vAim.y, cmd.vAim.z * fCos - cmd.vAim.x * fSin);
			AimAt(cmd.vAim);
			// A hidden object has no client object. Ask the server again: the object can show up.
			if (!cmd.hTarget)
			{
				const Reply* pReply = cmd.nRequest ? GetReply(cmd.nRequest) : LTNULL;
				if (pReply && pReply->bDone && pReply->hObject) cmd.hTarget = pReply->hObject;
				else if (!pReply || pReply->bDone) cmd.nRequest = SendRequest("find " + cmd.sTarget);
			}
			// The reticle target comes from the view of the last frame: a new sweep step shows its target one frame later.
			bool bAimHeld = nStep == cmd.nAimStep;
			cmd.nAimStep = nStep;
			HOBJECT hTarget = pTargetMgr->GetTargetObject();
			bool bOnTarget = hTarget && hTarget == cmd.hTarget;
			// A visible part can pass its activation to the object (AllowParentActivateOwnership): a switch shows
			// its Active and Inactive world models. Accept an object at the same place, but not a character.
			// A binary bit must take the activation itself, also in its socket: the socket does not pass it.
			if (hTarget && !bOnTarget && cmd.sClass != "BinaryBit" && pTargetMgr->CanActivateTarget() && cmd.sValue.find("CAI") == std::string::npos
				&& !g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, hTarget))
			{
				LTVector vHit;
				g_pLTClient->GetObjectPos(hTarget, &vHit);
				bOnTarget = vHit.Dist(cmd.vTarget) <= cmd.vDims.Mag() + 24.0f;
			}
			// On the target but out of the activation range: walk to it and keep the aim, for 3 s at most.
			if (bOnTarget && !pTargetMgr->IsTargetInRange() && cmd.fValue < 3.0f)
			{
				cmd.fValue += g_pGameClientShell->GetFrameTime();
				cmd.fStageTime = fNow - (float)nStep * 0.15f;
				Hold(COMMAND_ID_FORWARD);
				return kRunning;
			}
			// A press out of the activation range does nothing in the game.
			if (bOnTarget && !pTargetMgr->IsTargetInRange())
			{
				if (cmd.nPose >= 0)
				{
					cmd.fValue = 0.0f;
					NextPose(cmd, Format("out of the activation range at %.0f", pTargetMgr->GetTargetRange()), true);
					return kRunning;
				}
				sResult = Format("%s is out of the activation range at %.0f", cmd.sTarget.c_str(), pTargetMgr->GetTargetRange());
				return kFail;
			}
			if (bOnTarget && bAimHeld && fAimTime > 0.1f)
			{
				cmd.nStage = 3;
				cmd.hPress = hTarget;
				cmd.fStageTime = fNow;
				cmd.sValue = pTargetMgr->GetTargetString();
				Log(cmd.sId, "info", "press" + PoseText(cmd));
			}
			return kRunning;
		}
		if (cmd.nStage == 3)
		{
			// The press goes to the activation target, which can differ from the reticle target: a socket in front of its bit.
			HOBJECT hActivate = pTargetMgr->GetActivationData().m_hTarget;
			if (cmd.hPress && !g_pLTClient->IsCommandOn(COMMAND_ID_ACTIVATE) && hActivate != cmd.hPress)
			{
				Log(cmd.sId, "info", Format("the press would go to %s, not to %s: aim again", hActivate ? "another object" : "nothing", cmd.sTarget.c_str()));
				if (cmd.nPose >= 0 && ++cmd.nAimAgain > 2)
				{
					NextPose(cmd, "the press would go to another object 3 times");
					return kRunning;
				}
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
				return kRunning;
			}
			// The client sends no activation for a target out of range: it reloads the weapon.
			if (cmd.hPress && !g_pLTClient->IsCommandOn(COMMAND_ID_ACTIVATE) && !pTargetMgr->IsTargetInRange())
			{
				Log(cmd.sId, "info", Format("the press would be out of the activation range at %.0f: aim again", pTargetMgr->GetTargetRange()));
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
				return kRunning;
			}
			if (!g_pLTClient->IsCommandOn(COMMAND_ID_ACTIVATE) && cmd.sClass == "BinaryBit") cmd.nBitState = ClientActivateState(cmd.hPress);
			if (cmd.hTarget) g_pLTClient->GetObjectPos(cmd.hTarget, &cmd.vTarget);
			if (cmd.bTarget) AimAt(cmd.vAim);
			if (cmd.nUseHealth < 0)
			{
				cmd.nUseHealth = (int)g_pPlayerStats->GetHealth();
				cmd.nUseEnergy = (int)g_pPlayerStats->GetEnergy();
			}
			Hold(COMMAND_ID_ACTIVATE);
			if (fNow - cmd.fStageTime < 0.15f) return kRunning;
			cmd.nStage = 4;
			cmd.fStageTime = fNow;
			cmd.nUseLast = (int)(g_pPlayerStats->GetHealth() + g_pPlayerStats->GetEnergy());
			cmd.fRiseTime = fNow;
			if (cmd.sValue.empty() && pTargetMgr->GetTargetObject()) cmd.sValue = pTargetMgr->GetTargetString();
		}
		if (cmd.nStage == 4)
		{
			float fHold = 0.0f;
			for (size_t i = 0; i + 1 < a.size(); ++i)
			{
				if (Lower(a[i]) == "hold") fHold = (float)atof(a[i + 1].c_str());
			}
			bool bTransfer = g_pTronPlayerMgr && g_pTronPlayerMgr->IsTransferringEnergy();
			// A patch routine gives while the key is down: hold until its health or energy stops.
			HOBJECT hDownload = g_pTronPlayerMgr ? g_pTronPlayerMgr->GetTronTargetMgr()->GetDownloadTarget() : LTNULL;
			bool bPatch = hDownload && hDownload == pTargetMgr->GetTargetObject();
			int nSum = (int)(g_pPlayerStats->GetHealth() + g_pPlayerStats->GetEnergy());
			if (nSum > cmd.nUseLast) cmd.fRiseTime = fNow;
			cmd.nUseLast = nSum;
			bool bDrain = bPatch && fNow - cmd.fRiseTime < kPatchPause;
			cmd.bTransferSeen = cmd.bTransferSeen || bTransfer;
			uint32 dwBitFlags = 0;
			if (cmd.hTarget) g_pCommonLT->GetObjectFlags(cmd.hTarget, OFT_User, dwBitFlags);
			bool bWaitTransfer = !cmd.bTransferSeen && (dwBitFlags & USRFLG_REQUIRES_ENERGY) && pTargetMgr->GetTargetObject() == cmd.hTarget;
			// A release before the transfer starts takes no energy: press again.
			if (bWaitTransfer && fNow - cmd.fStageTime >= kTransferStart && cmd.nPresses < 2)
			{
				cmd.nPresses++;
				Log(cmd.sId, "info", Format("no energy transfer %.1f s after the press on %s: press again", kTransferStart, cmd.sTarget.c_str()));
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
				return kRunning;
			}
			if (bWaitTransfer && fNow - cmd.fStageTime >= kTransferStart)
			{
				sResult = Format("no energy transfer to %s after %d presses: energy %u", cmd.sTarget.c_str(), cmd.nPresses + 1, g_pPlayerStats->GetEnergy());
				return kFail;
			}
			if (bTransfer || bDrain || fNow - cmd.fStageTime < fHold || (bWaitTransfer && fNow - cmd.fStageTime < kTransferStart))
			{
				if (cmd.bTarget) AimAt(cmd.vAim);
				Hold(COMMAND_ID_ACTIVATE);
				return kRunning;
			}
			cmd.nStage = v == "download" ? 5 : 7;
			cmd.fValue = (float)g_pPlayerStats->GetHealth();
			cmd.fStageTime = fNow;
		}
		// A core dump can open an item window (a permission set, for example): the bot takes each item, then closes it.
		if (cmd.nStage == 7)
		{
			bool bOpen = g_pDecision && g_pDecision->IsVisible() && g_pDecision->IsArchiveBin() && cmd.hTarget && g_pDecision->GetArchiveBin().GetObject() == cmd.hTarget;
			if (bOpen)
			{
				const CHUDArchiveBin& bin = g_pDecision->GetArchiveBin();
				bool bBusy = false;
				int nNext = -1;
				for (int i = 0; i < ARCHIVEBIN_SLOTS; ++i)
				{
					const char* pszItem = LTNULL;
					bool bDownloading, bDone, bHave;
					if (!bin.GetSlot(i, pszItem, bDownloading, bDone, bHave)) continue;
					bBusy = bBusy || bDownloading;
					if (nNext < 0 && !bDone && !bHave && !bDownloading && (cmd.nValue & (1 << i)) == 0)
					{
						int nPSet = bin.GetSlotPSet(i);
						if (nPSet > 0 && PlayerHasPSet(nPSet))
						{
							cmd.nValue |= 1 << i;
							cmd.sSkipped += Format("; skipped item %d: the player has permission set %d already", i + 1, nPSet);
							Log(cmd.sId, "info", Format("permission: skip item %d of the window of %s: the player has permission set %d already", i + 1, cmd.sTarget.c_str(), nPSet));
							continue;
						}
						nNext = i;
					}
				}
				// The player stands still in the window: a large loss of health or a long download ends the take. One hit
				// (15 to 20) does not end it: a core dump decays, and its subroutine is lost (m02-02: the Suffusion of Regular04).
				const float fHealthNow = (float)g_pPlayerStats->GetHealth();
				bool bHurt = fHealthNow < cmd.fValue - kTakeHurtLoss || (fHealthNow < cmd.fValue && fHealthNow < kTakeHurtFloor);
				if (bHurt) Log(cmd.sId, "info", "health falls: close the item window");
				if (bBusy && !bHurt && fNow - cmd.fStageTime < kTakeMax) return kRunning;
				if (nNext >= 0 && !bHurt && fNow - cmd.fStageTime < kTakeMax)
				{
					cmd.nValue |= 1 << nNext;
					SendCommandOn(COMMAND_ID_CHOOSE_1 + nNext);
					SendCommandOff(COMMAND_ID_CHOOSE_1 + nNext);
					Log(cmd.sId, "info", Format("take item %d of the window of %s", nNext + 1, cmd.sTarget.c_str()));
					return kRunning;
				}
				g_pDecision->Choose(MAX_DECISION_CHOICES);
			}
			else if (fNow - cmd.fStageTime < 0.5f) return kRunning;
			// The server can drop the press of a bit: the client then sees no new state.
			std::string sBitState;
			if (cmd.sClass == "BinaryBit" && cmd.nBitState >= 0 && !cmd.bTransferSeen)
			{
				int nNow = ClientActivateState(cmd.hPress);
				if (nNow == cmd.nBitState)
				{
					if (fNow - cmd.fStageTime < kBitStateWait) return kRunning;
					cmd.nBitPresses++;
					std::string sWhy = Format("the state of %s stays %s %.1f s after the press %d (range %.0f)", cmd.sTarget.c_str(),
						ActivateStateName(nNow), kBitStateWait, cmd.nBitPresses, pTargetMgr->GetTargetRange());
					if (cmd.nBitPresses >= kBitPressesMax)
					{
						sResult = "the server took no press: " + sWhy;
						return kFail;
					}
					Log(cmd.sId, "info", sWhy + ": press again");
					cmd.nStage = 2;
					cmd.fStageTime = fNow;
					return kRunning;
				}
				sBitState = Format("; state %s -> %s", ActivateStateName(cmd.nBitState), ActivateStateName(nNow));
			}
			TestBotPercept::MarkWorldChanged();
			sResult = "activated " + (cmd.sTarget.empty() ? std::string("the target") : cmd.sTarget) + (cmd.sValue.empty() ? "" : " (" + cmd.sValue + ")") + UseGainText(cmd) + cmd.sSkipped
				+ sBitState + (cmd.nBitPresses > 0 ? Format(", %d presses", cmd.nBitPresses + 1) : "") + (cmd.nApproach > 0 ? ";" + PoseText(cmd) : "");
			return kOk;
		}
		if (cmd.nStage == 5)
		{
			if (!g_pDecision || !g_pDecision->IsVisible() || !g_pDecision->IsArchiveBin() || g_pDecision->GetArchiveBin().GetObject() != cmd.hTarget)
			{
				// An activation in a landing or a turn can open no window: aim and press again.
				if (fNow - cmd.fStageTime > 3.0f && cmd.nPresses < 2)
				{
					cmd.nPresses++;
					cmd.nStage = 2;
					cmd.fStageTime = fNow;
					return kRunning;
				}
				// A bin opens no window after its last download.
				if (fNow - cmd.fStageTime > 8.0f && cmd.nChosenSlot >= 0)
				{
					sResult = Format("downloaded slot %d from %s before a guard fight; the bin opens no window now", cmd.nChosenSlot + 1, cmd.sTarget.c_str());
					return kOk;
				}
				if (fNow - cmd.fStageTime > 8.0f)
				{
					sResult = "no archive bin window after the activation of " + cmd.sTarget;
					return kFail;
				}
				return kRunning;
			}
			std::string sItem = a.size() >= 2 ? a[1] : "";
			const CHUDArchiveBin& bin = g_pDecision->GetArchiveBin();
			int nSlot = -1;
			std::string sList;
			for (int i = 0; i < ARCHIVEBIN_SLOTS; ++i)
			{
				const char* pszItem = LTNULL;
				bool bDownloading, bDone, bHave;
				if (!bin.GetSlot(i, pszItem, bDownloading, bDone, bHave)) continue;
				sList += Format("%s%d:%s", sList.empty() ? "" : " ", i + 1, pszItem);
				if ((IsNumber(sItem) && atoi(sItem.c_str()) == i + 1) || (!IsNumber(sItem) && Lower(sItem) == Lower(pszItem))) nSlot = i;
			}
			if (nSlot < 0)
			{
				// A slot leaves the window after its download. A named item was in a slot at the first activation of
				// this command, so its absence now is the download (c15: "download P4 submask" failed after a guard fight).
				if (cmd.nChosenSlot >= 0 && (!IsNumber(sItem) || atoi(sItem.c_str()) == cmd.nChosenSlot + 1))
				{
					sResult = Format("downloaded slot %d from %s before a guard fight", cmd.nChosenSlot + 1, cmd.sTarget.c_str());
					g_pDecision->Choose(MAX_DECISION_CHOICES);
					return kOk;
				}
				sResult = "the bin has no slot '" + sItem + "'. Slots: " + sList;
				return kFail;
			}
			int nSlotPSet = bin.GetSlotPSet(nSlot);
			if (nSlotPSet > 0 && PlayerHasPSet(nSlotPSet))
			{
				sResult = Format("skipped slot %d of %s: the player has permission set %d already", nSlot + 1, cmd.sTarget.c_str(), nSlotPSet);
				Log(cmd.sId, "info", "permission: " + sResult);
				g_pDecision->Choose(MAX_DECISION_CHOICES);
				return kOk;
			}
			cmd.nValue = nSlot;
			cmd.nChosenSlot = nSlot;
			cmd.sValue = Format("; the window showed the corruption line %s, slot %d marked %s", bin.ShowsCorruption() ? "yes" : "no",
				nSlot + 1, bin.IsSlotWarned(nSlot) ? "yes" : "no");
			SendCommandOn(COMMAND_ID_CHOOSE_1 + nSlot);
			SendCommandOff(COMMAND_ID_CHOOSE_1 + nSlot);
			cmd.nStage = 6;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (cmd.nStage == 6)
		{
			const char* pszItem = LTNULL;
			bool bDownloading = false, bDone = false, bHave = false;
			bool bOpen = g_pDecision->IsVisible() && g_pDecision->IsArchiveBin() && g_pDecision->GetArchiveBin().GetObject() == cmd.hTarget;
			if (bOpen && g_pDecision->GetArchiveBin().GetSlot(cmd.nValue, pszItem, bDownloading, bDone, bHave))
			{
				if (bDone)
				{
					sResult = Format("downloaded slot %d (%s) from %s%s", cmd.nValue + 1, pszItem, cmd.sTarget.c_str(), cmd.sValue.c_str()) + (cmd.nApproach > 0 ? ";" + PoseText(cmd) : "");
					// Close the window as the Escape key does.
					g_pDecision->Choose(MAX_DECISION_CHOICES);
					return kOk;
				}
				if (!bDownloading && fNow - cmd.fStageTime > 2.0f)
				{
					if (DownloadChooseAgain(cmd)) return kRunning;
					sResult = Format("the download of slot %d (%s) did not start%s", cmd.nValue + 1, pszItem, bHave ? ": the player has it" : DownloadCostText(cmd).c_str());
					return kFail;
				}
				return kRunning;
			}
			// The window closes after the last download.
			sResult = Format("downloaded slot %d from %s; the bin window closed%s", cmd.nValue + 1, cmd.sTarget.c_str(), cmd.sValue.c_str()) + (cmd.nApproach > 0 ? ";" + PoseText(cmd) : "");
			return kOk;
		}
		return kRunning;
	}
	// The duplicate dialog of the subroutines screen while the screen is open, else the one of the game.
	CScreenMgr* pDupScreenMgr = g_pInterfaceMgr->GetScreenMgr();
	const bool bSubScreen = g_pInterfaceMgr->GetGameState() == GS_SCREEN && pDupScreenMgr->GetCurrentScreenID() == SCREEN_ID_SUBROUTINES;
	CScreenSubroutines* pSubScreen = (CScreenSubroutines*)pDupScreenMgr->GetScreenFromID(SCREEN_ID_SUBROUTINES);
	const CDuplicateSubDialog& dupDlg = bSubScreen ? pSubScreen->GetDuplicateDialog() : static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr)->GetDuplicateDialog();
	if (v == "dialog")
	{
		sResult = std::string(bSubScreen ? "screen " : "") + "duplicate dialog " + dupDlg.Describe();
		return kOk;
	}
	if (v == "subscreen")
	{
		// subscreen: open the subroutines screen and wait for the end of its intro.
		if (cmd.nStage == 0)
		{
			if (!bSubScreen)
			{
				SendCommandOn(COMMAND_ID_SUBROUTINE_MENU);
				SendCommandOff(COMMAND_ID_SUBROUTINE_MENU);
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (!bSubScreen || !pSubScreen->IsIntroDone())
		{
			sResult = "the subroutines screen does not open";
			return fNow - cmd.fStageTime > 10.0f ? kFail : kRunning;
		}
		sResult = "subroutines screen open, duplicate dialog " + dupDlg.Describe();
		return kOk;
	}
	if (v == "hookproc")
	{
		// hookproc <procedural> <sub>: in the open subroutines screen, drop the subroutine on the procedural.
		if (a.size() < 2)
		{
			sResult = "needs a procedural and a subroutine";
			return kFail;
		}
		if (!bSubScreen)
		{
			sResult = "the subroutines screen is not open: use subscreen first";
			return kFail;
		}
		if (!pSubScreen->HookProceduralByName(a[0].c_str(), a[1].c_str()))
		{
			sResult = "the procedural " + a[0] + " does not take " + a[1];
			return kFail;
		}
		sResult = a[0] + " works on " + a[1];
		return kOk;
	}
	if (v == "keep")
	{
		// keep owned|new: waits for the duplicate dialog, then clicks its KEEP button.
		const CDuplicateSubDialog& dlg = dupDlg;
		bool bNew = !a.empty() && Lower(a[0]) == "new";
		if (a.empty() || (!bNew && Lower(a[0]) != "owned"))
		{
			sResult = "needs owned or new";
			return kFail;
		}
		if (cmd.nStage == 0)
		{
			int x = 0, y = 0;
			if (!dlg.GetKeepCenter(bNew ? CDuplicateSubDialog::kKeepNew : CDuplicateSubDialog::kKeepOwned, x, y)) return kRunning;
			cmd.sValue = dlg.Describe();
			g_pInterfaceMgr->OnMouseMove(x, y);
			g_pInterfaceMgr->OnLButtonDown(x, y);
			g_pInterfaceMgr->OnLButtonUp(x, y);
			cmd.nStage = 1;
			return kRunning;
		}
		if (dlg.IsOpen())
		{
			sResult = "the dialog stays open after the click";
			return fElapsed > 3.0f ? kFail : kRunning;
		}
		sResult = Format("kept the %s copy: %s", bNew ? "new" : "owned", cmd.sValue.c_str());
		return kOk;
	}
	if (v == "answer")
	{
		// answer yes|no: the yes/no message box, for example "Retry light cycles?" after a crash.
		if (!a.empty() && (Lower(a[0]) == "yes" || Lower(a[0]) == "no"))
		{
			if (!g_pInterfaceMgr->IsMessageBoxVisible()) return kRunning;
			g_pInterfaceMgr->CloseMessageBox(Lower(a[0]) == "yes");
			sResult = "answered " + Lower(a[0]);
			return kOk;
		}
		if (a.empty() || atoi(a[0].c_str()) < 1 || atoi(a[0].c_str()) > MAX_DECISION_CHOICES)
		{
			sResult = "needs a choice number from 1";
			return kFail;
		}
		int nChoice = atoi(a[0].c_str()) - 1;
		bool bOpen = g_pDecision && g_pDecision->IsVisible() && !g_pDecision->IsArchiveBin();
		if (cmd.nStage == 0)
		{
			if (!bOpen) return kRunning;
			uint32 nId = g_pDecision->GetChoiceID(nChoice);
			cmd.sValue = nId ? LoadTempString(nId) : "";
			SendCommandOn(COMMAND_ID_CHOOSE_1 + nChoice);
			SendCommandOff(COMMAND_ID_CHOOSE_1 + nChoice);
			cmd.nStage = 1;
			return kRunning;
		}
		if (bOpen)
		{
			sResult = "the window stays open after the choice";
			return fElapsed > 3.0f ? kFail : kRunning;
		}
		sResult = Format("chose %d: %s", nChoice + 1, cmd.sValue.c_str());
		return kOk;
	}
	if (v == "weapon")
	{
		CClientWeapon* pCurrent = GetCurrentWeapon();
		if (a.empty())
		{
			const AMMO* pAmmo = pCurrent ? g_pWeaponMgr->GetAmmo(pCurrent->GetAmmoId()) : LTNULL;
			sResult = "current " + (pCurrent ? WeaponName(pCurrent->GetWeaponId()) : std::string("none")) + " ammo " +
				(pAmmo && pAmmo->szName ? pAmmo->szName : "none");
			if (pAmmo)
				sResult += Format(" count %u", g_pPlayerStats->GetAmmoCount((uint8)pAmmo->nId));
			const AMMO* pDiscAmmo = g_pWeaponMgr->GetAmmo("DiscEnergy");
			if (pDiscAmmo && pDiscAmmo != pAmmo)
				sResult += Format(", DiscEnergy count %u", g_pPlayerStats->GetAmmoCount((uint8)pDiscAmmo->nId));
			sResult += Format(", energy %u", g_pPlayerStats->GetEnergy());
			CWeaponChooser* pChooser = g_pInterfaceMgr->GetWeaponChooser();
			if (pChooser && pChooser->IsOpen())
				sResult += " chooser " + WeaponName(pChooser->GetCurrentSelection());
			return kOk;
		}
		if (cmd.nStage == 0)
		{
			int nFound = -1;
			std::string sList;
			for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
			{
				if (!g_pPlayerStats->HaveWeapon((uint8)i)) continue;
				std::string sName = WeaponName(i);
				sList += (sList.empty() ? "" : ", ") + sName;
				if (nFound < 0 && (Lower(sName) == Lower(a[0]) || Contains(sName, a[0]))) nFound = i;
			}
			if (nFound < 0)
			{
				sResult = "the player has no weapon '" + a[0] + "'. Weapons: " + sList;
				return kFail;
			}
			cmd.nValue = nFound;
			if ((!pCurrent || pCurrent->GetWeaponId() != nFound) && !ChangeWeaponAfterShot(cmd.sId, nFound)) return kRunning;
			cmd.nStage = 1;
		}
		if (pCurrent && pCurrent->GetWeaponId() == cmd.nValue && fElapsed > 0.2f)
		{
			sResult = "weapon " + WeaponName(cmd.nValue);
			return kOk;
		}
		// m09-01: the game can drop the change request at the end of a shot.
		if (cmd.nStage < 3 && fElapsed > 1.5f * cmd.nStage && ChangeWeaponAfterShot(cmd.sId, cmd.nValue))
		{
			++cmd.nStage;
			Log(cmd.sId, "info", "the weapon is not " + WeaponName(cmd.nValue) + " yet: the bot asked for the change again");
		}
		if (fElapsed > 5.0f)
		{
			sResult = "the weapon did not change to " + WeaponName(cmd.nValue);
			return kFail;
		}
		return kRunning;
	}
	if (v == "fire" || v == "throw-disc")
	{
		bool bAt = cmd.nRequest != 0 || cmd.bTarget;
		if (bAt)
		{
			Status eStatus = ResolveTarget(cmd, sResult);
			if (eStatus != kOk) return eStatus;
			LTVector vAim = cmd.vTarget;
			if (cmd.hTarget) g_pLTClient->GetObjectPos(cmd.hTarget, &vAim);
			AimAt(vAim);
		}
		if (v == "throw-disc" && cmd.nStage == 0)
		{
			CClientWeapon* pCurrent = GetCurrentWeapon();
			if (!pCurrent || !Contains(WeaponName(pCurrent->GetWeaponId()), "disc"))
			{
				for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
				{
					if (g_pPlayerStats->HaveWeapon((uint8)i) && Lower(WeaponName(i)) == "disc" && !ChangeWeaponAfterShot(cmd.sId, i)) return kRunning;
				}
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
		}
		// Aim during two frames before the press, so the weapon uses the new view.
		if (fNow - cmd.fStageTime < 0.2f && cmd.nStage <= 1)
		{
			if (v == "throw-disc") return kRunning;
			cmd.nStage = 1;
			if (bAt && fElapsed < 0.1f) return kRunning;
		}
		float fHold = 0.15f;
		bool bHoldGiven = false;
		for (size_t i = 0; i < a.size(); ++i)
		{
			if (IsNumber(a[i]) && (i == 0 || Lower(a[i - 1]) != "at"))
			{
				fHold = (float)atof(a[i].c_str());
				bHoldGiven = true;
			}
		}
		if (cmd.nStage <= 1)
		{
			cmd.nStage = 2;
			cmd.fStageTime = fNow;
		}
		// A disc throw lets the key go at the fire key (see ThrowPending), unless the script gives the hold time.
		CClientWeaponDisc* pThrown = bHoldGiven ? LTNULL : dynamic_cast<CClientWeaponDisc*>(GetCurrentWeapon());
		bool bHold = pThrown ? fNow - cmd.fStageTime < kPressMax && !DiscState::IsAway(pThrown) && !DiscState::IsLeaving(pThrown) : fNow - cmd.fStageTime < fHold;
		if (bHold)
		{
			Hold(COMMAND_ID_FIRING);
			return kRunning;
		}
		CClientWeapon* pCurrent = GetCurrentWeapon();
		sResult = Format("fired %s%s", pCurrent ? WeaponName(pCurrent->GetWeaponId()).c_str() : "", bAt ? (" at " + cmd.sTarget).c_str() : "");
		return kOk;
	}
	if (v == "hold-fire")
	{
		if (a.empty())
		{
			m_bFireLatched = true;
			sResult = "fire held until release";
			return kOk;
		}
		if (fElapsed < (float)atof(a[0].c_str()))
		{
			Hold(COMMAND_ID_FIRING);
			return kRunning;
		}
		return kOk;
	}
	if (v == "release")
	{
		ReleaseAll();
		return kOk;
	}
	if (v == "recall")
	{
		if (fElapsed < 0.15f)
		{
			Hold(COMMAND_ID_DEFEND);
			return kRunning;
		}
		return kOk;
	}
	if (v == "fight" && OutrunStopsFight())
	{
		sResult = OutrunText();
		return kOk;
	}
	if (v == "fight") return UpdateFight(cmd, sResult);
	if (v == "defend") return DefendExtras(cmd, UpdateDefend(cmd, sResult), sResult);
	if (v == "holdout") return UpdateHoldout(cmd, sResult);
	if (v == "sweep") return UpdateSweep(cmd, sResult);
	if (v == "jumps") return UpdateHop(cmd, sResult);
	if (v == "snipe") return UpdateSnipe(cmd, sResult);
	if (v == "stalk") return UpdateStalk(cmd, sResult);
	if (v == "tally") return UpdateTallyCommand(cmd, sResult);
	if (v == "explore") return UpdateExplore(cmd, sResult);
	if (v == "wait-for")
	{
		std::string sKind = a.empty() ? "" : Lower(a[0]);
		std::string sArg = a.size() >= 2 ? a[1] : "";
		if (sKind == "msg" || sKind == "trigger")
		{
			std::string sPattern = cmd.sRest.substr(LTMIN(cmd.sRest.size(), cmd.sRest.find(' ') == std::string::npos ? cmd.sRest.size() : cmd.sRest.find(' ') + 1));
			size_t nTimeout = sPattern.find(" timeout ");
			if (nTimeout != std::string::npos) sPattern.erase(nTimeout);
			for (; cmd.nMsgSeen < m_LevelMsgs.size(); ++cmd.nMsgSeen)
			{
				const LevelMsg& msg = m_LevelMsgs[cmd.nMsgSeen];
				std::string sText = msg.sSender + (msg.sOwner.empty() ? "" : "/" + msg.sOwner) + " > " + msg.sTargets + " " + msg.sMsg;
				if ((sKind == "trigger" && IsFrom(msg, sPattern)) || (sKind == "msg" && Contains(sText, sPattern)))
				{
					sResult = sText;
					return kOk;
				}
			}
			if (cmd.nMsgSeen > m_LevelMsgs.size()) cmd.nMsgSeen = m_LevelMsgs.size();
			return kRunning;
		}
		if (sKind == "objective")
		{
			if (!cmd.nRequest || (GetReply(cmd.nRequest) && GetReply(cmd.nRequest)->bDone && fNow - cmd.fStageTime > 0.5f))
			{
				if (cmd.nRequest)
				{
					const Reply* pReply = GetReply(cmd.nRequest);
					std::string sWant = a.size() >= 3 ? Lower(a[2]) : "done";
					std::string sList = pReply->sText;
					size_t nKey = sList.find("\"" + std::string(sWant == "done" ? "done" : (sWant == "optional" ? "optional" : "current")) + "\":[");
					if (nKey != std::string::npos)
					{
						std::string sIds = sList.substr(nKey, sList.find(']', nKey) - nKey);
						if (sIds.find("[" + sArg + ",") != std::string::npos || sIds.find("," + sArg + ",") != std::string::npos
							|| sIds.find("[" + sArg) == sIds.size() - sArg.size() - 1 || sIds.find("," + sArg) == sIds.size() - sArg.size() - 1)
						{
							sResult = "objective " + sArg + " " + sWant;
							return kOk;
						}
					}
				}
				cmd.nRequest = SendRequest("state 1");
				cmd.fStageTime = fNow;
			}
			return kRunning;
		}
		if (sKind == "object")
		{
			std::string sCond = a.size() >= 3 ? Lower(a[2]) : "gone";
			if (!cmd.nRequest || (GetReply(cmd.nRequest) && GetReply(cmd.nRequest)->bDone && fNow - cmd.fStageTime > 0.3f))
			{
				if (cmd.nRequest)
				{
					const std::string& s = GetReply(cmd.nRequest)->sText;
					bool bExists = s.find("\"exists\":true") != std::string::npos;
					bool bMatch = false;
					if (sCond == "gone") bMatch = !bExists;
					else if (sCond == "exists") bMatch = bExists;
					else if (sCond == "dead") bMatch = !bExists || s.find("\"dead\":true") != std::string::npos;
					else if (sCond == "alive") bMatch = bExists && s.find("\"dead\":false") != std::string::npos;
					else if (sCond == "hidden") bMatch = bExists && s.find("\"visible\":false") != std::string::npos;
					else if (sCond == "visible") bMatch = bExists && s.find("\"visible\":true") != std::string::npos;
					else if ((sCond == "near" || sCond == "far") && bExists)
					{
						// near|far <d> [from <x> <y> <z>]: the distance to the player, or to the point.
						double fDist = -1.0;
						size_t nAt = s.find("\"dist\":");
						if (nAt != std::string::npos) fDist = atof(s.c_str() + nAt + 7);
						size_t nPos = s.find("\"pos\":[");
						if (a.size() >= 8 && Lower(a[4]) == "from" && nPos != std::string::npos)
						{
							LTVector vObj;
							sscanf(s.c_str() + nPos + 7, "%f,%f,%f", &vObj.x, &vObj.y, &vObj.z);
							LTVector vFrom((float)atof(a[5].c_str()), (float)atof(a[6].c_str()), (float)atof(a[7].c_str()));
							fDist = (vObj - vFrom).Mag();
						}
						double fWant = a.size() >= 4 ? atof(a[3].c_str()) : 200.0;
						if (fDist >= 0.0) bMatch = sCond == "near" ? fDist <= fWant : fDist >= fWant;
					}
					if ((sCond == "near" || sCond == "far") && fNow - cmd.fValue >= 2.0f)
					{
						cmd.fValue = fNow;
						Log(cmd.sId, "info", s.substr(0, 400));
					}
					if (bMatch)
					{
						sResult = s;
						return kOk;
					}
				}
				cmd.nRequest = SendRequest("obj " + sArg);
				cmd.fStageTime = fNow;
			}
			return kRunning;
		}
		if (sKind == "enemy")
		{
			// wait-for enemy [finder] near|far <d> from <x> <y> <z> [within <r>] [and ...]: a hostile AI within 5000 of the player (and
			// within r of the point) is near the point, or each one is far from it. Without a hostile AI within 5000, a clause is true. With
			// "and", all the clauses must be true in the same reply (for example two patrols at their points). "finder" tests
			// the Finders (within 1500 of the player, or 5000) instead of the AIs. "since <s>": the clause was true in a reply
			// of the last s seconds (a patrol left its point less than s seconds ago). "for <s>": the clause held for s seconds
			// (a patrol stayed at its point).
			// An AI name changes from run to run; a patrol point does not.
			struct EnemyClause { char cKind; bool bNear; float fWant; LTVector vFrom; float fWithin; float fSince; float fFor; };
			std::vector<EnemyClause> aClauses;
			for (size_t i = 1; i < a.size();)
			{
				const bool bFinder = Lower(a[i]) == "finder";
				if (bFinder) ++i;
				if (i + 5 >= a.size() || (Lower(a[i]) != "near" && Lower(a[i]) != "far") || Lower(a[i + 2]) != "from")
				{
					sResult = "needs [finder] near|far <d> from <x> <y> <z> [within <r>] [for <s>] [since <s>] [and ...]";
					return kFail;
				}
				EnemyClause c;
				c.cKind = bFinder ? 'F' : 'E';
				c.bNear = Lower(a[i]) == "near";
				c.fWant = (float)atof(a[i + 1].c_str());
				c.vFrom = LTVector((float)atof(a[i + 3].c_str()), (float)atof(a[i + 4].c_str()), (float)atof(a[i + 5].c_str()));
				c.fWithin = 1.0e9f;
				c.fSince = -1.0f;
				c.fFor = 0.0f;
				i += 6;
				if (i + 1 < a.size() && Lower(a[i]) == "within")
				{
					c.fWithin = (float)atof(a[i + 1].c_str());
					i += 2;
				}
				if (i + 1 < a.size() && Lower(a[i]) == "for")
				{
					c.fFor = (float)atof(a[i + 1].c_str());
					i += 2;
				}
				if (i + 1 < a.size() && Lower(a[i]) == "since")
				{
					c.fSince = (float)atof(a[i + 1].c_str());
					i += 2;
				}
				aClauses.push_back(c);
				if (i < a.size())
				{
					if (Lower(a[i]) != "and" || i + 1 >= a.size())
					{
						sResult = "needs [finder] near|far <d> from <x> <y> <z> [within <r>] [for <s>] [since <s>] [and ...]";
						return kFail;
					}
					++i;
				}
			}
			if (aClauses.empty())
			{
				sResult = "needs near|far <d> from <x> <y> <z>";
				return kFail;
			}
			if (!cmd.nRequest || (GetReply(cmd.nRequest) && GetReply(cmd.nRequest)->bDone && fNow - cmd.fStageTime > 0.3f))
			{
				if (cmd.nRequest)
				{
					bool bAll = true;
					std::string sAll;
					cmd.aClauseTimes.resize(2 * aClauses.size(), -1.0e9f);
					for (size_t k = 0; k < aClauses.size(); ++k)
					{
						const EnemyClause& c = aClauses[k];
						std::istringstream in(GetReply(cmd.nRequest)->sText);
						std::string sLine, sList;
						bool bAnyNear = false;
						bool bAnyEnemy = false;
						while (std::getline(in, sLine))
						{
							char cLine = 0;
							char szName[128] = "";
							LTVector vPos;
							if (sscanf(sLine.c_str(), "%c %127s %f %f %f", &cLine, szName, &vPos.x, &vPos.y, &vPos.z) != 5 || cLine != c.cKind) continue;
							bAnyEnemy = true;
							float fDist = vPos.Dist(c.vFrom);
							if (fDist > c.fWithin) continue;
							if (fDist <= c.fWant) bAnyNear = true;
							sList += Format("%s%s (%.0f %.0f %.0f) at %.0f", sList.empty() ? "" : ", ", szName, vPos.x, vPos.y, vPos.z, fDist);
						}
						float& fHeldFrom = cmd.aClauseTimes[2 * k];
						float& fLastTrue = cmd.aClauseTimes[2 * k + 1];
						const bool bTrue = !(c.bNear ? !bAnyNear && bAnyEnemy : bAnyNear);
						if (!bTrue) fHeldFrom = -1.0e9f;
						else if (fHeldFrom < -1.0e8f) fHeldFrom = fNow;
						if (bTrue && fNow - fHeldFrom >= c.fFor) fLastTrue = fNow;
						if (fNow - fLastTrue > LTMAX(c.fSince, 0.0f)) bAll = false;
						sAll += (sAll.empty() ? "" : "; ") + (sList.empty() ? std::string("no enemy") : sList);
					}
					if (bAll)
					{
						sResult = sAll;
						return kOk;
					}
					if (fNow - cmd.fValue >= 2.0f)
					{
						cmd.fValue = fNow;
						Log(cmd.sId, "info", sAll);
					}
				}
				cmd.nRequest = SendRequest("threats 5000");
				cmd.fStageTime = fNow;
			}
			return kRunning;
		}
		if (sKind == "decision")
		{
			if (g_pDecision && g_pDecision->IsVisible() && !g_pDecision->IsArchiveBin())
			{
				for (int i = 0; i < MAX_DECISION_CHOICES; ++i)
				{
					uint32 nId = g_pDecision->GetChoiceID(i);
					if (nId) sResult += Format("%s%d: %s", sResult.empty() ? "" : " | ", i + 1, LoadTempString(nId));
				}
				return kOk;
			}
			return kRunning;
		}
		if (sKind == "talk")
		{
			for (std::map<std::string, std::string>::iterator it = m_Talkers.begin(); it != m_Talkers.end(); ++it)
			{
				sResult += (sResult.empty() ? "" : " ") + it->first;
			}
			return m_Talkers.empty() ? kRunning : kOk;
		}
		if (sKind == "health")
		{
			const uint32 nWant = a.size() >= 2 ? (uint32)atoi(a[1].c_str()) : 1;
			const uint32 nHealth = g_pPlayerStats->GetHealth();
			if (nHealth < nWant) return kRunning;
			sResult = Format("health %u", nHealth);
			return kOk;
		}
		if (sKind == "still")
		{
			// The player stops moving, for example at the end of a lift ride.
			float fStill = sArg.empty() ? 1.0f : (float)atof(sArg.c_str());
			LTVector vPos, vDims;
			if (!IsPlaying() || !GetPlayerPos(vPos, vDims)) return kRunning;
			if (cmd.nStage == 0 || vPos.Dist(cmd.vAim) > 4.0f)
			{
				cmd.nStage = 1;
				cmd.vAim = vPos;
				cmd.fStageTime = fNow;
			}
			sResult = Format("still at (%.0f %.0f %.0f)", vPos.x, vPos.y - vDims.y, vPos.z);
			return fNow - cmd.fStageTime >= fStill ? kOk : kRunning;
		}
		if (sKind == "phase") return WaitForPhase(cmd, a, sResult);
		if (sKind == "meet") return WaitForMeet(cmd, a, sResult);
		if (sKind == "floor" && a.size() >= 4)
		{
			// A platform that the level moves comes to a point, for example a slider at the end of its way.
			const LTVector vPoint((float)atof(a[1].c_str()), (float)atof(a[2].c_str()), (float)atof(a[3].c_str()));
			float fFloor = 0.0f;
			if (!TestBotNav::FloorUnder(vPoint.x, vPoint.z, vPoint.y + 40.0f, fFloor) || fFloor < vPoint.y - 48.0f) return kRunning;
			sResult = Format("a floor at (%.0f %.0f %.0f)", vPoint.x, fFloor, vPoint.z);
			return kOk;
		}
		if (sKind == "walkin")
		{
			// Only the triggers that unlock after the start of the last action, the newest first.
			for (size_t i = m_WalkIns.size(); i-- > 0;)
			{
				if (m_WalkIns[i].second >= m_nLastActionTotal) sResult += (sResult.empty() ? "" : " ") + m_WalkIns[i].first;
			}
			return sResult.empty() ? kRunning : kOk;
		}
		if (sKind == "bin")
		{
			return g_pDecision && g_pDecision->IsVisible() && g_pDecision->IsArchiveBin() ? kOk : kRunning;
		}
		if (sKind == "playing")
		{
			if (!IsPlaying())
			{
				cmd.fStageTime = fNow;
				return kRunning;
			}
			sResult = g_pMissionMgr->GetCurrentWorldName() ? g_pMissionMgr->GetCurrentWorldName() : "";
			return fNow - cmd.fStageTime > 0.5f || fElapsed > 0.5f ? kOk : kRunning;
		}
		if (sKind == "world")
		{
			const char* szWorld = g_pMissionMgr->GetCurrentWorldName();
			if (IsPlaying() && szWorld && Contains(szWorld, sArg))
			{
				sResult = szWorld;
				return kOk;
			}
			return kRunning;
		}
		if (sKind == "screen")
		{
			CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
			const char* szScreen = pScreenMgr && g_pInterfaceMgr->GetGameState() == GS_SCREEN ? pScreenMgr->GetScreenName(pScreenMgr->GetCurrentScreenID()) : "";
			if (szScreen && szScreen[0] && Contains(szScreen, sArg))
			{
				sResult = szScreen;
				return kOk;
			}
			return kRunning;
		}
		if (sKind == "idle")
		{
			// No running energy transfer, no open window.
			bool bBusy = (g_pTronPlayerMgr && g_pTronPlayerMgr->IsTransferringEnergy()) || (g_pDecision && g_pDecision->IsVisible());
			return !bBusy && IsPlaying() ? kOk : kRunning;
		}
		sResult = "wait-for needs msg, trigger, talk, walkin, still, objective, object, decision, bin, playing, world, screen or idle";
		return kFail;
	}
	if (v == "save" || v == "quicksave")
	{
		const char* szFile = v == "save" ? g_pClientSaveLoadMgr->GetSlotSaveFile(a.empty() ? 1 : atoi(a[0].c_str())) : g_pClientSaveLoadMgr->GetQuickSaveFile();
		// The game refuses a save during a cutscene or a load: wait until it accepts one.
		if (cmd.nStage == 0 && !g_pClientSaveLoadMgr->CanSaveGame())
		{
			sResult = "the game refuses to save now";
			return kRunning;
		}
		if (cmd.nStage == 0)
		{
			cmd.fReal = FileTime(szFile);
			cmd.sValue = szFile ? szFile : "";
			bool bOk = v == "save" ? g_pClientSaveLoadMgr->SaveGameSlot(a.empty() ? 1 : atoi(a[0].c_str()), Format("testbot %s", a.empty() ? "1" : a[0].c_str()).c_str())
				: g_pClientSaveLoadMgr->QuickSave();
			if (!bOk)
			{
				sResult = "the game refuses to save now";
				return kFail;
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			if (v == "save") cmd.nRequest = SendRequest(Format("tally save %d", a.empty() ? 1 : atoi(a[0].c_str())));
			return kRunning;
		}
		double fTime = FileTime(cmd.sValue.c_str());
		if (fTime >= 0.0 && fTime != cmd.fReal)
		{
			sResult = "saved " + cmd.sValue;
			return kOk;
		}
		// The file time has a one second step: a second save in the same second keeps the time.
		if (fTime >= 0.0 && fNow - cmd.fStageTime > 3.0f)
		{
			sResult = "saved " + cmd.sValue + " (same file time)";
			return kOk;
		}
		return kRunning;
	}
	if (v == "load" || v == "quickload" || v == "reset")
	{
		// At start, the splash screen and the movies come before the main menu. The main menu sets up the single
		// player server (CScreenMain::OnFocus): a load before it starts no server and fails. A player can load only from a menu.
		if (cmd.nStage == 0 && v != "reset" && IsStartupState(g_pInterfaceMgr->GetGameState()))
		{
			if (!cmd.bStartupWait)
			{
				cmd.bStartupWait = true;
				Log(cmd.sId, "info", Format("the game shows its start (%s): the %s waits for the main menu", GameStateName(g_pInterfaceMgr->GetGameState()), v.c_str()));
			}
			return kRunning;
		}
		// A message box pauses the game and takes each key, so a player answers it before a load can start.
		// A box left open stays over the post-load screen of the new world and takes the key of the bot.
		if (cmd.nStage == 0 && g_pInterfaceMgr->IsMessageBoxVisible())
		{
			if (cmd.nPresses >= 3)
			{
				sResult = "a message box stays open after 3 presses of Enter";
				return kFail;
			}
			cmd.nPresses++;
			Log(cmd.sId, "info", "a message box is open (for example \"Retry light cycles?\" after a crash); the bot presses Enter, "
				"its default answer, before the " + v);
			g_pInterfaceMgr->OnKeyDown(SDLK_RETURN, 0);
			return kRunning;
		}
		if (cmd.nStage == 0 && v == "reset")
		{
			ReleaseAll();
			// Sandbox: start the current world again from its start, as +runworld does.
			std::string sWorld = g_pMissionMgr->GetCurrentWorldName() ? g_pMissionMgr->GetCurrentWorldName() : "";
			g_pLTClient->CPrint("LTSANDBOX reset %s", sWorld.c_str());
			if (sWorld.empty() || !g_pMissionMgr->StartGameFromLevel(sWorld.c_str()))
			{
				sResult = "the game refuses to start the world " + sWorld;
				return kFail;
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			cmd.fReal = RealTime();
			cmd.nValue = m_nWorldEntries;
			return kRunning;
		}
		if (cmd.nStage == 0)
		{
			ReleaseAll();
			// The same calls as the load screen and the quick load key: they start the game again from the save.
			// With "screen", the bot opens the load screen and picks the save as a click does.
			bool bScreen = std::find(a.begin(), a.end(), std::string("screen")) != a.end();
			int nSlot = a.empty() || a[0] == "screen" ? 1 : atoi(a[0].c_str());
			bool bExists = v == "load" ? g_pClientSaveLoadMgr->SlotSaveExists(nSlot) : g_pClientSaveLoadMgr->QuickSaveExists();
			CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
			if (bExists && bScreen && (g_pInterfaceMgr->GetGameState() != GS_SCREEN || pScreenMgr->GetCurrentScreenID() != SCREEN_ID_LOAD))
			{
				g_pInterfaceMgr->SwitchToScreen(SCREEN_ID_LOAD);
				return kRunning;
			}
			uint32 nLoadCmd = v == "load" ? CMD_CUSTOM + 1 + (uint32)nSlot : CMD_CUSTOM;
			bool bOk = bExists && (bScreen ? pScreenMgr->GetScreenFromID(SCREEN_ID_LOAD)->OnCommand(nLoadCmd, 0, 0) != 0
				: (v == "load" ? g_pMissionMgr->StartGameFromSaveSlot(nSlot) : g_pMissionMgr->StartGameFromQuickSave()));
			if (!bOk)
			{
				sResult = "the game refuses to load (no save or not now)";
				return kFail;
			}
			cmd.nStage = 1;
			cmd.fStageTime = fNow;
			cmd.fReal = RealTime();
			cmd.nValue = m_nWorldEntries;
			return kRunning;
		}
		// The load can run inside one frame: count the world entries.
		if (cmd.nStage == 1)
		{
			if (m_nWorldEntries != cmd.nValue && IsPlaying())
			{
				cmd.nStage = 2;
				cmd.fReal = RealTime();
			}
			else if (RealTime() - cmd.fReal > 60.0)
			{
				sResult = "the player did not enter the world again";
				return kFail;
			}
			return kRunning;
		}
		if (!IsPlaying() || RealTime() - cmd.fReal < 1.0) return kRunning;
		if (v == "load" && !cmd.nRequest)
		{
			cmd.nRequest = SendRequest(Format("tally load %d", a.empty() || a[0] == "screen" ? 1 : atoi(a[0].c_str())));
			return kRunning;
		}
		const Reply* pTally = cmd.nRequest ? GetReply(cmd.nRequest) : LTNULL;
		if (pTally && !pTally->bDone) return kRunning;
		sResult = Format("loaded, in %s", g_pMissionMgr->GetCurrentWorldName() ? g_pMissionMgr->GetCurrentWorldName() : "?");
		if (pTally) sResult += "; " + (pTally->bOk ? pTally->sText : std::string("no reply to the tally request"));
		return kOk;
	}
	if (v == "ride")
	{
		// ride [fight] [goal <x> <z> ...] [for <s>] [after <text>] [until <text>]: the autopilot rides the next race (or this one) without a route.
		// After a level message with the text (at once without "after"), it rides to the goal points.
		// fight: the fight mode of the autopilot (CLightCycleArena); the bot gives it the race end triggers near the cycle.
		// With "for", the ride ends well after <s> game seconds on the cycle (a sandbox has no race end).
		CLightCycleClientMgr& cycles = CLightCycleClientMgr::Instance();
		if (cmd.nStage == 0)
		{
			std::string sGoal, sAfter;
			cmd.fValue = 0.0f;
			cmd.fRiseTime = 0.0f;
			bool bGoal = false, bAfter = false, bUntil = false, bVia = false, bRebuild = false;
			std::vector<float> aVia;
			for (size_t i = 0; i < a.size(); ++i)
			{
				if (Lower(a[i]) == "until") { bUntil = true; continue; }
				if (bUntil) { cmd.sClass += (cmd.sClass.empty() ? "" : " ") + a[i]; continue; }
				if (!bAfter && Lower(a[i]) == "for" && i + 1 < a.size())
				{
					cmd.fValue = (float)atof(a[++i].c_str());
					bGoal = false;
					bVia = false;
					continue;
				}
				if (!bAfter && !bGoal && Lower(a[i]) == "fight") cmd.nValue = 1;
				else if (!bAfter && !bGoal && Lower(a[i]) == "rebuild") bRebuild = true;
				else if (!bAfter && !bGoal && Lower(a[i]) == "via") bVia = true;
				else if (!bAfter && Lower(a[i]) == "goal") { bGoal = true; bVia = false; }
				else if (Lower(a[i]) == "after") { bAfter = true; bVia = false; }
				else if (bVia) aVia.push_back((float)atof(a[i].c_str()));
				else if (bAfter) sAfter += (sAfter.empty() ? "" : " ") + a[i];
				else if (bGoal) sGoal += (sGoal.empty() ? "" : " ") + a[i];
			}
			cmd.sValue = sGoal;
			cmd.sTarget = sAfter;
			cmd.bTarget = sGoal.empty();
			CLightCycleAutopilot::SetBotRide(true);
			CLightCycleAutopilot::SetBotFight(cmd.nValue == 1);
			cmd.aVia.clear();
			for (size_t i = 0; i + 1 < aVia.size(); i += 2) cmd.aVia.push_back(LTVector(aVia[i], 0.0f, aVia[i + 1]));
			RideViaGoal(cmd);
			if (bRebuild && cycles.IsLocalRiding()) CLightCycleAutopilot::RebuildArena();
			cmd.nStage = cycles.IsLocalRiding() ? 2 : 1;
			cmd.fStageTime = fNow;
			return kRunning;
		}
		if (cmd.nStage == 1)
		{
			if (cycles.IsLocalRiding())
			{
				cmd.nStage = 2;
				cmd.fStageTime = fNow;
			}
			return kRunning;
		}
		if (!cmd.bTarget)
		{
			bool bSeen = cmd.sTarget.empty();
			for (; cmd.nMsgSeen < m_LevelMsgs.size() && !bSeen; ++cmd.nMsgSeen)
			{
				const LevelMsg& msg = m_LevelMsgs[cmd.nMsgSeen];
				bSeen = Contains(msg.sSender + (msg.sOwner.empty() ? "" : "/" + msg.sOwner) + " > " + msg.sTargets + " " + msg.sMsg, cmd.sTarget);
			}
			if (bSeen)
			{
				g_pLTClient->RunConsoleString(("LTAutopilotGoal \"" + cmd.sValue + "\"").c_str());
				Log(cmd.sId, "info", "goal " + cmd.sValue);
				cmd.bTarget = true;
			}
		}
		const float fRidden = fNow - cmd.fStageTime;
		if (cycles.IsLocalRiding() && !cycles.IsLocalCrashed() && RideViaReached(cmd, cycles.GetLocalFloorPoint()))
		{
			sResult = Format("via: the last point after %.0f s on the cycle", fRidden);
			return kOk;
		}
		if (RideUntilSeen(cmd) && cycles.IsLocalRiding() && !cycles.IsLocalCrashed())
		{
			sResult = Format("until: %s after %.0f s on the cycle", cmd.sClass.c_str(), fRidden);
			return kOk;
		}
		if (cmd.nValue == 1 && cycles.IsLocalRiding())
		{
			const Reply* pReply = cmd.nRequest ? GetReply(cmd.nRequest) : LTNULL;
			if (pReply && pReply->bDone)
			{
				std::vector<CLightCycleArena::Goal> aGoals;
				std::istringstream in(pReply->sText);
				std::string sLine;
				while (std::getline(in, sLine))
				{
					char szName[128] = "";
					float x, y, z, dx, dy, dz;
					int nLocked = 0, nEnd = 0;
					if (sscanf(sLine.c_str(), "T %127s %f %f %f %f %f %f %d %d", szName, &x, &y, &z, &dx, &dy, &dz, &nLocked, &nEnd) != 9 || !nEnd) continue;
					CLightCycleArena::Goal goal;
					goal.sName = szName;
					goal.x0 = x - dx;
					goal.x1 = x + dx;
					goal.z0 = z - dz;
					goal.z1 = z + dz;
					goal.bLocked = nLocked != 0;
					aGoals.push_back(goal);
					std::string sKey = goal.sName + (goal.bLocked ? " locked" : " unlocked");
					if (cmd.sSeen.find("[" + sKey + "]") == std::string::npos)
					{
						Log(cmd.sId, "info", Format("race end candidate %s at (%.0f %.0f), %.0f x %.0f, %s", szName, x, z, dx * 2.0f, dz * 2.0f, goal.bLocked ? "locked" : "unlocked"));
						cmd.sSeen += "[" + sKey + "]";
					}
				}
				if (!RideViaGoal(cmd)) CLightCycleArena::SetGoals(aGoals);
				cmd.nRequest = 0;
			}
			if (!cmd.nRequest && fNow - cmd.fRiseTime >= 1.0f)
			{
				LTVector vCycle = cycles.GetLocalFloorPoint();
				cmd.nRequest = SendRequest(Format("triggers %.0f %.0f 70000 0", vCycle.x, vCycle.z));
				cmd.fRiseTime = fNow;
			}
		}
		if (cmd.fValue > 0.0f && fRidden >= cmd.fValue && cycles.IsLocalRiding() && !cycles.IsLocalCrashed())
		{
			sResult = Format("rode %.0f s without a crash", fRidden);
			return kOk;
		}
		if (cycles.IsLocalRiding() && !cycles.IsLocalCrashed()) return kRunning;
		CLightCycleAutopilot::SetBotRide(false);
		CLightCycleAutopilot::SetBotFight(false);
		sResult = Format("%s after %.0f s on the cycle", cycles.IsLocalCrashed() ? "the cycle crashed" : "the ride ended", fRidden);
		return cycles.IsLocalCrashed() ? kFail : kOk;
	}
	if (v == "ride-route")
	{
		CLightCycleClientMgr& cycles = CLightCycleClientMgr::Instance();
		if (cmd.nStage == 0)
		{
			if (a.empty())
			{
				sResult = "needs a route file";
				return kFail;
			}
			FILE* pFile = fopen(a[0].c_str(), "r");
			if (!pFile)
			{
				sResult = "cannot read " + a[0];
				return kFail;
			}
			fclose(pFile);
			CLightCycleAutopilot::SetBotRoute(a[0].c_str());
			cmd.nStage = cycles.IsLocalRiding() ? 2 : 1;
			// After "answer yes" the retry ride starts at once, but the cycle waits for its rez-in at the start point.
			if (cmd.nStage == 2 && cycles.IsLocalHeld())
			{
				cycles.RestartAutopilot();
				Log(cmd.sId, "info", "the ride waits for its rez-in: the route starts now");
			}
			else if (cmd.nStage == 2) Log(cmd.sId, "info", "the ride runs already: the route starts at the next ride");
			return kRunning;
		}
		if (cmd.nStage == 1)
		{
			if (cycles.IsLocalRiding()) cmd.nStage = 2;
			return kRunning;
		}
		if (cmd.nStage == 2)
		{
			if (!cycles.IsLocalRiding() || cycles.IsLocalCrashed()) cmd.nStage = 3;
			return kRunning;
		}
		CLightCycleAutopilot::SetBotRoute("");
		sResult = cycles.IsLocalCrashed() ? "the cycle crashed" : "the ride ended";
		return cycles.IsLocalCrashed() ? kFail : kOk;
	}
	sResult = "unknown command '" + v + "'";
	return kFail;
}

std::string CTestBot::DescribeClient()
{
	std::string s = "{";
	s += Format("\"time\":%.2f,\"state\":\"%s\"", Now(), GameStateName(g_pInterfaceMgr->GetGameState()));
	const char* szWorld = g_pMissionMgr ? g_pMissionMgr->GetCurrentWorldName() : LTNULL;
	s += ",\"world\":" + JsonString(szWorld ? szWorld : "");
	CScreenMgr* pScreenMgr = g_pInterfaceMgr->GetScreenMgr();
	if (g_pInterfaceMgr->GetGameState() == GS_SCREEN && pScreenMgr)
	{
		const char* szScreen = pScreenMgr->GetScreenName(pScreenMgr->GetCurrentScreenID());
		s += ",\"screen\":" + JsonString(szScreen ? szScreen : "");
	}
	LTVector vPos, vDims;
	if (g_pPlayerMgr->IsPlayerInWorld() && GetPlayerPos(vPos, vDims))
	{
		s += Format(",\"pos\":[%.0f,%.0f,%.0f],\"feet\":%.0f,\"yaw\":%.1f,\"pitch\":%.1f,\"onGround\":%s", vPos.x, vPos.y, vPos.z, vPos.y - vDims.y,
			g_pPlayerMgr->GetYaw() * 180.0f / MATH_PI, -g_pPlayerMgr->GetPitch() * 180.0f / MATH_PI,
			g_pPlayerMgr->GetMoveMgr()->IsOnGround() ? "true" : "false");
	}
	s += Format(",\"dead\":%s,\"health\":%u,\"maxHealth\":%u,\"energy\":%u,\"maxEnergy\":%u",
		g_pPlayerMgr->IsPlayerDead() ? "true" : "false", g_pPlayerStats->GetHealth(), g_pPlayerStats->GetMaxHealth(),
		g_pPlayerStats->GetEnergy(), g_pPlayerStats->GetMaxEnergy());
	CClientWeapon* pCurrent = g_pPlayerMgr->IsPlayerInWorld() ? GetCurrentWeapon() : LTNULL;
	s += ",\"weapon\":" + JsonString(pCurrent ? WeaponName(pCurrent->GetWeaponId()).c_str() : "");
	s += ",\"weapons\":[";
	bool bFirst = true;
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i)) continue;
		s += (bFirst ? "" : ",") + JsonString(WeaponName(i).c_str());
		bFirst = false;
	}
	s += "]";
	CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
	if (pTargetMgr && pTargetMgr->GetTargetObject())
	{
		s += ",\"target\":" + JsonString(pTargetMgr->GetTargetString());
		s += Format(",\"targetRange\":%.0f,\"canActivate\":%s", pTargetMgr->GetTargetRange(), pTargetMgr->CanActivateTarget() ? "true" : "false");
	}
	if (g_pTronPlayerMgr && g_pTronPlayerMgr->IsTransferringEnergy()) s += ",\"transfer\":true";
	if (g_pDecision && g_pDecision->IsVisible())
	{
		if (g_pDecision->IsArchiveBin())
		{
			s += ",\"bin\":[";
			bool bFirstSlot = true;
			for (int i = 0; i < ARCHIVEBIN_SLOTS; ++i)
			{
				const char* pszItem = LTNULL;
				bool bDownloading, bDone, bHave;
				if (!g_pDecision->GetArchiveBin().GetSlot(i, pszItem, bDownloading, bDone, bHave)) continue;
				s += Format("%s{\"slot\":%d,\"item\":%s,\"downloading\":%s,\"done\":%s,\"have\":%s,\"warn\":%s}", bFirstSlot ? "" : ",", i + 1, JsonString(pszItem).c_str(),
					bDownloading ? "true" : "false", bDone ? "true" : "false", bHave ? "true" : "false",
					g_pDecision->GetArchiveBin().IsSlotWarned(i) ? "true" : "false");
				bFirstSlot = false;
			}
			s += Format("],\"binCorruption\":%s", g_pDecision->GetArchiveBin().ShowsCorruption() ? "true" : "false");
		}
		else
		{
			s += ",\"decision\":[";
			bool bFirstChoice = true;
			for (int i = 0; i < MAX_DECISION_CHOICES; ++i)
			{
				uint32 nId = g_pDecision->GetChoiceID(i);
				if (!nId) continue;
				s += Format("%s{\"choice\":%d,\"text\":%s}", bFirstChoice ? "" : ",", i + 1, JsonString(LoadTempString(nId)).c_str());
				bFirstChoice = false;
			}
			s += "]";
		}
	}
	if (m_bCurrent) s += ",\"command\":{\"id\":" + JsonString(m_Current.sId.c_str()) + ",\"line\":" + JsonString(m_Current.sLine.c_str()) + "}";
	if (g_pInterfaceMgr->IsMessageBoxVisible()) s += ",\"messageBox\":true";
	s += ",\"walkins\":[";
	for (size_t i = 0; i < m_WalkIns.size(); ++i) s += (i ? "," : "") + JsonString(m_WalkIns[i].first.c_str());
	s += "]";
	s += ",\"talkers\":[";
	for (std::map<std::string, std::string>::iterator it = m_Talkers.begin(); it != m_Talkers.end(); ++it)
	{
		s += (it == m_Talkers.begin() ? "" : ",") + JsonString(it->first.c_str());
	}
	s += "]";
	s += Format(",\"queued\":%u", (unsigned)m_Queue.size());
	s += Format(",\"nav\":{\"aiPaths\":%d,\"fallbacks\":%d,\"pathFails\":%d,\"deaths\":%d,\"replans\":%d}", m_nAIPaths, m_nFallbacks, m_nPathFails, m_nDeaths, m_nReplans);
	if (!m_sLastResult.empty()) s += ",\"last\":" + m_sLastResult;
	return s + "}";
}

void CTestBot::WriteStatus(bool bForce)
{
	double fNow = RealTime();
	if (!bForce && fNow < m_fNextStatus) return;
	m_fNextStatus = fNow + 0.25;
	std::string sTemp = m_sStatusFile + ".tmp";
	FILE* pFile = fopen(sTemp.c_str(), "w");
	if (!pFile) return;
	std::string s = DescribeClient() + "\n";
	fputs(s.c_str(), pFile);
	fclose(pFile);
	rename(sTemp.c_str(), m_sStatusFile.c_str());
}

void CTestBot::TrackTalkIcon(const LevelMsg& msg)
{
	std::string sMsg = Lower(msg.sMsg);
	const char* const aIcons[] = { "askicon", "listenicon", "sayicon" };
	for (size_t i = 0; i < sizeof(aIcons) / sizeof(aIcons[0]); ++i)
	{
		if (sMsg.compare(0, strlen(aIcons[i]), aIcons[i]) != 0) continue;
		bool bOn = atoi(sMsg.c_str() + strlen(aIcons[i])) != 0;
		std::string sKey = Lower(msg.sTargets) + "/" + aIcons[i];
		if (bOn) m_Talkers[sKey] = msg.sTargets;
		else m_Talkers.erase(sKey);
	}
}

// A character with a talk icon, or an empty name.
std::string CTestBot::FirstTalker()
{
	std::string sBest;
	for (std::map<std::string, std::string>::iterator it = m_Talkers.begin(); it != m_Talkers.end(); ++it)
	{
		if (sBest.empty()) sBest = it->second;
	}
	return sBest;
}

// True if a step in the direction keeps the player on a floor: no ledge, no pit, no new damage volume. It uses the floor rays
// of the grid search, so the walk and the plan agree. A plain volume brush counts as the grid counts it: the reformat wall
// UDead of m02-04 is a plain brush.
bool CTestBot::HasFloorAhead(const LTVector& vDir, float fDrop, float fAhead) const
{
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims)) return false;
	LTVector vAhead = vPos + vDir * fAhead;
	float fFeet = vPos.y - vDims.y;
	float fFloor = 0.0f;
	return TestBotNav::BoxFloorUnder(vAhead.x, vAhead.z, fFeet + 80.0f, vDims.x, fFloor) && fFloor >= fFeet - fDrop
		&& (!TestBotNav::IsHazard(vAhead.x, fFloor, vAhead.z, true) || TestBotNav::IsHazard(vPos.x, fFeet, vPos.z, true));
}

void CTestBot::UpdateFixedWorldModels()
{
	if (m_nFixedWMRequest)
	{
		const Reply* pReply = GetReply(m_nFixedWMRequest);
		if (!pReply || !pReply->bDone) return;
		m_nFixedWMRequest = 0;
		std::vector<TestBotNav::FixedWorldModel> aModels;
		const char* sz = pReply->sText.c_str();
		char szName[128];
		TestBotNav::FixedWorldModel m;
		int nUsed = 0;
		while (sscanf(sz, " %127s %f %f %f %f %f %f%n", szName, &m.vPos.x, &m.vPos.y, &m.vPos.z, &m.vDims.x, &m.vDims.y, &m.vDims.z, &nUsed) == 7)
		{
			m.sName = szName;
			aModels.push_back(m);
			sz += nUsed;
		}
		TestBotNav::SetFixedWorldModels(aModels);
		const char* szCount = strstr(sz, "count ");
		Log(m_bCurrent ? m_Current.sId : "-", "info", "fixed world models (a walk does not pass them as doors): " + std::string(szCount ? szCount : "none"));
		return;
	}
	if (m_nFixedWMEntry != m_nWorldEntries && IsPlaying())
	{
		m_nFixedWMEntry = m_nWorldEntries;
		m_nFixedWMRequest = SendRequest("staticwm");
	}
}

void CTestBot::OnEnterWorld()
{
	m_nWorldEntries++;
	TestBotPercept::Reset("world entry");
	m_aFailedLinks.clear();
	// A load restores the talk icons without level messages: the list starts again empty.
	m_Talkers.clear();
	m_WalkIns.clear();
	// The safe spots of a retreat belong to the world and the try before the load.
	m_aSafe.clear();
	m_sGuardDamager.clear();
}

void CTestBot::TrackWalkIn(const LevelMsg& msg)
{
	for (size_t i = 0; i < m_WalkIns.size(); ++i)
	{
		bool bFired = IsFrom(msg, m_WalkIns[i].first);
		bool bLocked = Lower(msg.sTargets) == Lower(m_WalkIns[i].first) && Lower(msg.sMsg).compare(0, 4, "lock") == 0;
		if (bFired || bLocked)
		{
			m_WalkIns.erase(m_WalkIns.begin() + i);
			--i;
		}
	}
	if (msg.nFlags & kTestBotLevelMsg_WalkIn) m_WalkIns.push_back(std::make_pair(msg.sTargets, m_nMsgTotal));
}

// True if the object sends the message, or owns it: a trigger sends its commands with the player as sender.
bool CTestBot::IsFrom(const LevelMsg& msg, const std::string& sName)
{
	return Lower(msg.sSender) == Lower(sName) || Lower(msg.sOwner) == Lower(sName);
}

CTestBot::Mover::Mover()
	: eState(kIdle), eMode(kVolumes), nNext(0), vGoal(0.0f, 0.0f, 0.0f), vFrom(0.0f, 0.0f, 0.0f), vLast(0.0f, 0.0f, 0.0f),
	  fRadius(0.0f), bWalk(false), bFloorGoal(false), bJumpDone(false), fJumpTime(0.0f), bRunUp(false), nJumps(0), bLegReplanned(false), bLastBlocked(false), vLastLegFrom(0.0f, 0.0f, 0.0f), nRequest(0), fCheckTime(0.0f),
	  fCheckDist(-1.0f), fBestDist(-1.0f), fCheckY(0.0f), nStuck(0), fActionUntil(0.0f), nAction(0), nReplans(0), nStops(0), nDropReplans(0), nHazardRequest(0), fHazardTime(0.0f), fHazardWait(-1.0f), nAIPlans(0), bFixedAsDoor(false), nDoorTried(-1), bDoorStop(false), nCharStops(0), bNoStraight(false), bNoDrop(false), bVolumes(false), nOffPlan(0), bGround(false),
	  vGround(0.0f, 0.0f, 0.0f), vJumpFrom(0.0f, 0.0f, 0.0f), bDropWalk(false), fMapCheck(-100.0f),
	  nSeenRequest(0), fSeenTime(-100.0f), fSneakWait(-1.0f)
{
}

bool CTestBot::DownloadChooseAgain(Command& cmd)
{
	// CHUDArchiveBin::Choose ignores a press while the energy is under the cost of the slot, and gives no reply to the bot.
	const CHUDArchiveBin& bin = g_pDecision->GetArchiveBin();
	if ((float)g_pPlayerStats->GetEnergy() < bin.GetSlotCost(cmd.nValue) || cmd.nChooseAgain >= 2) return false;
	cmd.nChooseAgain++;
	cmd.fStageTime = Now();
	SendCommandOn(COMMAND_ID_CHOOSE_1 + cmd.nValue);
	SendCommandOff(COMMAND_ID_CHOOSE_1 + cmd.nValue);
	Log(cmd.sId, "info", Format("the download of slot %d did not start, energy %u for a cost of %.0f: press the slot again", cmd.nValue + 1, g_pPlayerStats->GetEnergy(), bin.GetSlotCost(cmd.nValue)));
	return true;
}

std::string CTestBot::DownloadCostText(const Command& cmd) const
{
	return Format(": energy %u, the slot costs %.0f (the bin starts no download that the player cannot pay for)", g_pPlayerStats->GetEnergy(), g_pDecision->GetArchiveBin().GetSlotCost(cmd.nValue));
}

CTestBot::Command::Command()
	: fStart(0.0f), fTimeout(0.0f), nStage(0), fStageTime(0.0f), nRequest(0), hTarget(LTNULL), hPress(LTNULL), vTarget(0.0f, 0.0f, 0.0f),
	  vDims(0.0f, 0.0f, 0.0f), vAim(0.0f, 0.0f, 0.0f), vStand(0.0f, 0.0f, 0.0f), nTries(0), nPresses(0), bTarget(false), bStartupWait(false), fValue(0.0f),
	  fReal(0.0), nValue(0), nChosenSlot(-1), nChooseAgain(0), nUseHealth(-1), nUseEnergy(-1), nUseLast(0), fRiseTime(0.0f), bTransferSeen(false), nMsgSeen(0),
	  nPose(-2), nApproach(0), fPoseBest(0.0f), fPoseBestTime(0.0f), nAimFlips(0), bAimOn(false), bLiveAim(false), nAimAgain(0),
	  nAimStep(-1), nBitState(-1), nBitPresses(0),
	  nPoseChecked(-1), nPoseCheckFrames(0), fPoseCheckMs(0.0), fPoseCheckMaxMs(0.0)
{
}

bool CTestBot::HasLineOfFire(const LTVector& vFrom, const LTVector& vTo, HOBJECT hTarget) const
{
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = vFrom;
	query.m_To = vTo;
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = IgnorePlayerFilter;
	if (!g_pLTClient->IntersectSegment(&query, &info)) return true;
	if (info.m_hObject == hTarget) return true;
	// A character model is not solid on the client: the shot hits its hit box. Another character in the way takes the shot.
	CCharacterFX* pChar = g_pGameClientShell->GetSFXMgr()->GetCharacterFromHitBox(info.m_hObject);
	return pChar && pChar->GetServerObj() == hTarget;
}

bool CTestBot::FriendNearShot(const LTVector& vFrom, const LTVector& vTo, LTVector& vFriend) const
{
	// A program walks about 100 units in the flight of a disc: in m04-02 one walked from 60..100 off the line onto it, and the mission failed.
	const float kFriendNearLine = m_Fight.fFriendGap > 0.0f ? m_Fight.fFriendGap : 128.0f;
	const float kFriendNearEnd = m_Fight.fFriendGap > 0.0f ? m_Fight.fFriendGap : 160.0f;
	LTVector vSeg = vTo - vFrom;
	float fLen = vSeg.Mag();
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && fLen > 1.0f && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass == BAD || !pChar->GetServerObj()) continue;
		HOBJECT hObj = pChar->GetServerObj();
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		if (!(dwFlags & FLAG_VISIBLE)) continue;
		LTVector vChar;
		g_pLTClient->GetObjectPos(hObj, &vChar);
		float t = LTCLAMP((vChar - vFrom).Dot(vSeg) / (fLen * fLen), 0.0f, 1.0f);
		if ((vFrom + vSeg * t).Dist(vChar) < kFriendNearLine || vChar.Dist(vTo) < kFriendNearEnd)
		{
			vFriend = vChar;
			return true;
		}
	}
	for (size_t i = 0; fLen > 1.0f && i < m_Fight.aFriends.size(); ++i)
	{
		const LTVector& vChar = m_Fight.aFriends[i];
		float t = LTCLAMP((vChar - vFrom).Dot(vSeg) / (fLen * fLen), 0.0f, 1.0f);
		if ((vFrom + vSeg * t).Dist(vChar) < kFriendNearLine || vChar.Dist(vTo) < kFriendNearEnd)
		{
			vFriend = vChar;
			return true;
		}
	}
	return false;
}

bool CTestBot::FindAimPoint(HOBJECT hTarget, LTVector& vAim)
{
	LTVector vPos, vDims;
	g_pLTClient->GetObjectPos(hTarget, &vPos);
	g_pPhysicsLT->GetObjectDims(hTarget, &vDims);
	LTVector vEye = GetEyePos();
	// The AI scans the hit box of its target from the top down until it sees a part (CAITarget). The bot takes the
	// chest first: it is the widest part.
	static const float s_aHeights[] = { 0.3f, 0.6f, 0.0f, -0.4f, 0.8f };
	// The riot shield covers the head and the chest of a shield IC: a vector shot at them hits the shield.
	static const float s_aShieldHeights[] = { 0.0f, -0.4f, 0.3f, 0.6f, 0.8f };
	LTVector vVel(0.0f, 0.0f, 0.0f);
	const ThreatInfo* pThreat = ThreatOf(hTarget);
	bool bShieldShot = m_Fight.bShieldWeapon && pThreat && IsShieldIC(*pThreat);
	const float* aHeights = bShieldShot ? s_aShieldHeights : s_aHeights;
	std::map<HOBJECT, LTVector>::const_iterator itVel = m_Fight.mapVel.find(hTarget);
	if (pThreat && pThreat->vVel.MagSqr() > 1.0f) vVel = pThreat->vVel;
	else if (itVel != m_Fight.mapVel.end()) vVel = itVel->second;
	float fSpeed = 0.0f;
	CClientWeapon* pWeapon = GetCurrentWeapon();
	if (pWeapon && pWeapon->GetAmmo() && pWeapon->GetAmmo()->pProjectileFX) fSpeed = (float)pWeapon->GetAmmo()->pProjectileFX->nVelocity;
	// The disc leaves the hand at a key of the throw animation, after the press: the lead covers that delay too.
	float fRelease = m_bLeadRelease && m_Fight.nReleases > 0 ? m_Fight.fReleaseSum / (float)m_Fight.nReleases : 0.0f;
	// A disc that hits the head or the neck of an AI does twice the damage of a hit in the torso (CCharacterHitBox, the
	// node factors of the model butes). The head comes first while the line of fire to it is clear.
	LTVector vHead;
	std::string sFactors;
	bool bHead = !m_bAimChest && !bShieldShot && HeadAimPoint(hTarget, vHead, &sFactors) && HasLineOfFire(vEye, vHead, hTarget);
	if (bHead && !m_Fight.mapHeadAim.count(hTarget))
		Log(m_bCurrent ? (m_bGuardFight ? m_GuardCmd.sId : m_Current.sId) : "-", "info", "aim at the head between the Head and Neck nodes (" + sFactors + ")");
	m_Fight.mapHeadAim[hTarget] = bHead;
	for (int i = bHead ? -1 : 0; i < (int)(sizeof(s_aHeights) / sizeof(s_aHeights[0])); ++i)
	{
		LTVector vPoint = i < 0 ? vHead : vPos + LTVector(0.0f, vDims.y * aHeights[i], 0.0f);
		if (i >= 0 && !HasLineOfFire(vEye, vPoint, hTarget)) continue;
		vAim = vPoint;
		// Lead a moving target: the projectile flies for distance / speed seconds.
		if (fSpeed > 1.0f)
		{
			float fLeadTime = vEye.Dist(vPoint) / fSpeed + (m_Fight.fPressTime < 0.0f ? fRelease : LTMAX(0.0f, fRelease - (Now() - m_Fight.fPressTime)));
			LTVector vLead = vPoint + vVel * fLeadTime;
			vLead.y = vPoint.y;
			if (HasLineOfFire(vEye, vLead, hTarget) || vLead.Dist(vPoint) < vDims.x) vAim = vLead;
		}
		return true;
	}
	return false;
}

bool CTestBot::HeadAimPoint(HOBJECT hTarget, LTVector& vHead, std::string* pWhy) const
{
	CCharacterFX* pFX = g_pGameClientShell->GetSFXMgr()->GetCharacterFX(hTarget);
	if (!pFX) return false;
	ModelSkeleton eSkeleton = g_pModelButeMgr->GetModelSkeleton(pFX->GetModelId());
	ModelNode eHead = g_pModelButeMgr->GetSkeletonNode(eSkeleton, "Head");
	ModelNode eNeck = g_pModelButeMgr->GetSkeletonNode(eSkeleton, "Neck");
	if (eHead == eModelNodeInvalid) return false;
	LTVector aPos[2];
	int nFound = 0;
	const ModelNode aNodes[2] = { eHead, eNeck };
	for (int i = 0; i < 2; ++i)
	{
		if (aNodes[i] == eModelNodeInvalid) continue;
		HMODELNODE hNode;
		if (g_pModelLT->GetNode(hTarget, const_cast<char*>(g_pModelButeMgr->GetSkeletonNodeName(eSkeleton, aNodes[i])), hNode) != LT_OK) continue;
		LTransform transform;
		if (g_pModelLT->GetNodeTransform(hTarget, hNode, transform, LTTRUE) != LT_OK) continue;
		aPos[nFound++] = transform.m_Pos;
	}
	if (!nFound) return false;
	vHead = nFound == 2 ? (aPos[0] + aPos[1]) * 0.5f : aPos[0];
	if (pWhy)
	{
		ModelNode eTorso = g_pModelButeMgr->GetSkeletonNode(eSkeleton, "Torso");
		*pWhy = Format("damage factor head %.0f, neck %.0f, torso %.0f", g_pModelButeMgr->GetSkeletonNodeDamageFactor(eSkeleton, eHead),
			eNeck != eModelNodeInvalid ? g_pModelButeMgr->GetSkeletonNodeDamageFactor(eSkeleton, eNeck) : 0.0f,
			eTorso != eModelNodeInvalid ? g_pModelButeMgr->GetSkeletonNodeDamageFactor(eSkeleton, eTorso) : 0.0f);
	}
	return true;
}

void CTestBot::ReadThreats()
{
	const Reply* pReply = m_Fight.nThreatRequest ? GetReply(m_Fight.nThreatRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		m_Fight.nThreatRequest = 0;
		m_Fight.bThreatAnswer = true;
		m_Fight.aEnemies.clear();
		m_Fight.aProjectiles.clear();
		m_Fight.aHealth.clear();
		m_Fight.aHealthGives.clear();
		m_Fight.aEnergyGives.clear();
		m_Fight.aRezzers.clear();
		m_Fight.aFinders.clear();
		m_Fight.aFriends.clear();
		const char* sz = pReply->sText.c_str();
		while (*sz)
		{
			const char* szEnd = strchr(sz, '\n');
			std::string sLine(sz, szEnd ? (size_t)(szEnd - sz) : strlen(sz));
			sz = szEnd ? szEnd + 1 : sz + strlen(sz);
			char szName[128] = "", szWeapon[64] = "", szClass[64] = "", szState[64] = "";
			LTVector v, vVel;
			if (sLine[0] == 'E')
			{
				ThreatInfo t;
				int nLos = 0, nTargets = 0, nShoot = 0, nFireLocked = 0, nDefending = 0;
				t.vTorso = LTVector(0.0f, 0.0f, 0.0f);
				t.nClip = -1;
				t.bStuckBlock = false;
				if (sscanf(sLine.c_str(), "E %127s %f %f %f %f %f %f %f %f %d %d %d %f %f %f %f %63s %d %d %f %f %f %f %f %d %d %d %63s %d %f %f %d %d", szName, &t.vPos.x, &t.vPos.y, &t.vPos.z,
					&vVel.x, &vVel.y, &vVel.z, &t.fHalfHeight, &t.fDist, &nLos, &nTargets, &nShoot, &t.fHealth, &t.fMaxHealth,
					&t.fRangeMin, &t.fRangeMax, szWeapon, &t.nAIWeaponType, &t.nRangeStatus, &t.fThrownMin, &t.fThrownMax, &t.fMeleeMax, &t.fBurstMin, &t.fBurstMax,
					&t.nDamage, &t.nAreaRadius, &t.nProjectileSpeed, szState, &nFireLocked, &t.vTorso.x, &t.vTorso.z, &t.nClip, &nDefending) < 28) continue;
				t.bFireLocked = nFireLocked != 0;
				t.bDefending = nDefending != 0;
				t.sState = szState;
				t.vVel = vVel;
				t.sName = szName;
				t.sWeapon = szWeapon;
				t.bLos = nLos != 0;
				t.bTargetsPlayer = nTargets != 0;
				t.bCanShoot = nShoot != 0;
				t.nClass = WeaponClass(t);
				if (t.bDefending && t.nClip <= 0 && t.sState != "HumanDeflect")
				{
					if (!m_Fight.mapStuckBlock.count(t.sName)) m_Fight.mapStuckBlock[t.sName] = Now();
					else if (Now() - m_Fight.mapStuckBlock[t.sName] > kStuckBlockTime && !t.bStuckBlock)
					{
						if (!m_Fight.mapLogged["stuck " + t.sName]) Log(m_bCurrent ? m_Current.sId : "-", "info", Format("AI %s keeps its block without a disc in the clip (state %s) for %.0f s: the fight leaves it", szName, szState, kStuckBlockTime));
						m_Fight.mapLogged["stuck " + t.sName] = true;
					}
					t.bStuckBlock = Now() - m_Fight.mapStuckBlock[t.sName] > kStuckBlockTime;
				}
				else m_Fight.mapStuckBlock.erase(t.sName);
				if (IsUndying(t) || FightSkips(t)) continue;
				m_Fight.aEnemies.push_back(t);
				std::string sKey = t.sWeapon + Format(" %.0f %.0f", t.fRangeMin, t.fRangeMax);
				if (!m_Fight.mapLogged[sKey])
				{
					m_Fight.mapLogged[sKey] = true;
					Log(m_bCurrent ? m_Current.sId : "-", "info", Format("AI %s: weapon %s (%s), AttackRangedRange %.0f to %.0f, health %.0f", szName, szWeapon,
						kWeaponClassNames[t.nClass], t.fRangeMin, t.fRangeMax, t.fMaxHealth));
					if (!m_Fight.nDataRequest) m_Fight.nDataRequest = SendRequest("aidata 3000");
				}
			}
			else if (sLine[0] == 'N')
			{
				LTVector vFriend;
				if (sscanf(sLine.c_str(), "N %127s %f %f %f", szName, &vFriend.x, &vFriend.y, &vFriend.z) == 4) m_Fight.aFriends.push_back(vFriend);
			}
			else if (sLine[0] == 'P')
			{
				Projectile p;
				char szFirer[128] = "";
				if (sscanf(sLine.c_str(), "P %f %f %f %f %f %f %127s %63s", &p.vPos.x, &p.vPos.y, &p.vPos.z, &p.vVel.x, &p.vVel.y, &p.vVel.z, szFirer, szWeapon) >= 6)
				{
					p.bDisc = Contains(szWeapon, "disc");
					p.sFirer = szFirer;
					m_Fight.aProjectiles.push_back(p);
				}
			}
			else if (sLine[0] == 'Z')
			{
				Rezzer r;
				int nDisabled = 0, nCanDisable = 0, nSpawning = 0, nSets = 0, nPlayerSets = 0, nFlag = 0;
				if (sscanf(sLine.c_str(), "Z %127s %f %f %f %d %d %d %d %d %d", szName, &r.vPos.x, &r.vPos.y, &r.vPos.z, &nDisabled, &nCanDisable, &nSpawning, &nSets, &nPlayerSets, &nFlag) >= 7)
				{
					r.sName = szName;
					r.bDisabled = nDisabled != 0;
					r.bCanDisable = nCanDisable != 0;
					r.bSpawning = nSpawning != 0;
					m_Fight.aRezzers.push_back(r);
					std::string sKey = Format("rezzer %s: disabled %d, can disable %d, spawning %d, permission sets %d (player %d), activate flag %d", szName, nDisabled, nCanDisable, nSpawning, nSets, nPlayerSets, nFlag);
					if (!m_Fight.mapLogged[sKey])
					{
						m_Fight.mapLogged[sKey] = true;
						Log(m_bCurrent ? m_Current.sId : "-", "info", sKey + Format(" at (%.0f %.0f %.0f)", r.vPos.x, r.vPos.y, r.vPos.z));
					}
				}
			}
			else if (sLine[0] == 'F')
			{
				Finder fi;
				int nSees = 0, nWatches = 1, nDeaths = -1, nEyeLine = -1;
				float fMaxHealth = 0.0f;
				const int nFields = sscanf(sLine.c_str(), "F %127s %f %f %f %d %f %f %d %d %d", szName, &fi.vPos.x, &fi.vPos.y, &fi.vPos.z, &nSees, &fi.fHealth, &fMaxHealth, &nWatches, &nDeaths, &nEyeLine);
				if (nFields >= 6)
				{
					fi.sName = szName;
					fi.bSees = nSees != 0;
					fi.bWatches = nFields < 8 || nWatches != 0;
					fi.nEyeLine = nFields >= 10 ? nEyeLine : -1;
					// A Finder moves on a path: its velocity comes from the last report.
					fi.vVel = LTVector(0.0f, 0.0f, 0.0f);
					std::map<std::string, std::pair<LTVector, float> >::iterator itLast = m_Fight.mapFinderLast.find(fi.sName);
					if (itLast != m_Fight.mapFinderLast.end() && Now() - itLast->second.second > 0.05f && Now() - itLast->second.second < 1.0f)
					{
						fi.vVel = (fi.vPos - itLast->second.first) / (Now() - itLast->second.second);
					}
					// The first report of a fight gives no speed: count the Finder as moving until a second report.
					if (fi.vVel.Mag() > kFinderMoving || itLast == m_Fight.mapFinderLast.end()) m_Fight.mapFinderMoved[fi.sName] = Now();
					m_Fight.mapFinderLast[fi.sName] = std::make_pair(fi.vPos, Now());
					if (nFields >= 9) NoteFinderDeaths(fi.sName, nDeaths);
					m_Fight.aFinders.push_back(fi);
					std::string sKey = Format("Finder %s, clear line to the player %d", szName, nSees);
					if (!m_Fight.mapLogged[sKey])
					{
						m_Fight.mapLogged[sKey] = true;
						Log(m_bCurrent ? m_Current.sId : "-", "info", sKey + Format(", health %.0f, at (%.0f %.0f %.0f)", fi.fHealth, fi.vPos.x, fi.vPos.y, fi.vPos.z));
					}
				}
			}
			else if (sLine[0] == 'L')
			{
				if (sscanf(sLine.c_str(), "L %127s", szName) == 1 && m_Fight.fPendingDamage > 0.0f)
				{
					std::string sWeapon = "-";
					for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t) if (m_Fight.aEnemies[t].sName == szName) sWeapon = m_Fight.aEnemies[t].sWeapon;
					m_Fight.mapDamageBy[szName] += m_Fight.fPendingDamage;
					m_Fight.mapLastHitBy[szName] = Now();
					m_Fight.mapDamageByWeapon[sWeapon] += m_Fight.fPendingDamage;
					for (size_t f = 0; f < m_Fight.aFinders.size(); ++f) if (m_Fight.aFinders[f].sName == szName) { m_Fight.fLastFinderHit = m_Fight.mapFinderHit[szName] = Now(); NoteFinderBurstHit(szName); }
					Log(m_bCurrent ? m_Current.sId : "-", "info", Format("%.0f health lost to %s (%s)", m_Fight.fPendingDamage, szName, sWeapon.c_str()));
					m_Fight.fPendingDamage = 0.0f;
				}
			}
			else if (sLine[0] == 'S')
			{
				int an[6] = { 0, 0, 0, 0, 0, 0 };
				szName[0] = 0;
				if (sscanf(sLine.c_str(), "S %d %d %d %d %d %f %f %f %d %127s", &an[0], &an[1], &an[2], &an[3], &an[4], &v.x, &v.y, &v.z, &an[5], szName) >= 5)
				{
					if (!m_Fight.bImpactBase) for (int n = 0; n < 6; ++n) m_Fight.aImpactBase[n] = an[n];
					m_Fight.bImpactBase = true;
					if (an[1] > m_Fight.aImpacts[1] && m_Fight.aImpacts[0] > 0)
					{
						Log(m_bCurrent ? m_Current.sId : "-", "info", Format("the disc hit a wall at (%.0f %.0f %.0f)", v.x, v.y, v.z));
						NoteFinderWallMiss(v);
					}
					if (an[2] > m_Fight.aImpacts[2] && m_Fight.aImpacts[0] > 0) Log(m_bCurrent ? m_Current.sId : "-", "info", Format("the disc hit %s%s%s", szName, an[5] > m_Fight.aImpacts[5] ? ", and its block stopped the disc" : "", ClipText(szName).c_str()));
					for (int n = 0; n < 6; ++n) m_Fight.aImpacts[n] = an[n];
				}
			}
			else if (sLine[0] == 'H')
			{
				float fGives = -1.0f, fEnergy = -1.0f;
				if (sscanf(sLine.c_str(), "H %127s %f %f %f %63s %f %f", szName, &v.x, &v.y, &v.z, szClass, &fGives, &fEnergy) >= 5)
				{
					m_Fight.aHealth.push_back(std::make_pair(std::string(szName), v));
					m_Fight.aHealthGives.push_back(fGives);
					m_Fight.aEnergyGives.push_back(fEnergy);
				}
			}
		}
		// A dead AI leaves the list: its last health counts as damage.
		std::map<std::string, float> mapNow;
		for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i) mapNow[m_Fight.aEnemies[i].sName] = m_Fight.aEnemies[i].fHealth;
		for (std::map<std::string, float>::iterator it = m_Fight.mapEnemyHealth.begin(); it != m_Fight.mapEnemyHealth.end(); ++it)
		{
			std::map<std::string, float>::const_iterator itNow = mapNow.find(it->first);
			float fNowHealth = itNow == mapNow.end() ? 0.0f : itNow->second;
			if (fNowHealth < it->second - 0.5f)
			{
				m_Fight.nHits++;
				m_Fight.fDamageDealt += it->second - fNowHealth;
			}
		}
		m_Fight.mapEnemyHealth = mapNow;
	}
	const Reply* pData = m_Fight.nDataRequest ? GetReply(m_Fight.nDataRequest) : LTNULL;
	if (pData && pData->bDone)
	{
		m_Fight.nDataRequest = 0;
		std::istringstream in(pData->sText);
		std::string sLine;
		while (std::getline(in, sLine))
		{
			size_t nBrain = sLine.find(" template=");
			size_t nGoals = sLine.find(" goalset=");
			if (nBrain == std::string::npos) continue;
			std::string sKey = "data" + sLine.substr(nBrain, nGoals == std::string::npos ? std::string::npos : nGoals - nBrain);
			size_t nState = sKey.find(" state=");
			if (nState != std::string::npos) sKey.erase(nState, sKey.find(' ', nState + 1) - nState);
			if (m_Fight.mapLogged[sKey]) continue;
			m_Fight.mapLogged[sKey] = true;
			Log(m_bCurrent ? m_Current.sId : "-", "info", "retail " + sLine);
		}
	}
	if (!m_Fight.nThreatRequest && Now() - m_Fight.fThreatTime >= 0.2f)
	{
		m_Fight.nThreatRequest = SendRequest(m_Fight.bPeek ? Format("threats 3000 viewfrom %.0f %.0f %.0f", m_Fight.vPeekFrom.x, m_Fight.vPeekFrom.y, m_Fight.vPeekFrom.z) : std::string("threats 3000"));
		m_Fight.fThreatTime = Now();
	}
	const Reply* pCover = m_Fight.nCoverRequest ? GetReply(m_Fight.nCoverRequest) : LTNULL;
	if (pCover && pCover->bDone)
	{
		m_Fight.nCoverRequest = 0;
		m_Fight.aCover.clear();
		const char* sz = pCover->sText.c_str();
		char szName[128];
		LTVector v;
		int nUsed = 0;
		while (sscanf(sz, " C %127s %f %f %f%n", szName, &v.x, &v.y, &v.z, &nUsed) == 4)
		{
			m_Fight.aCover.push_back(v);
			sz += nUsed;
		}
	}
	if (!m_Fight.nCoverRequest && Now() - m_Fight.fCoverTime >= 2.0f)
	{
		m_Fight.nCoverRequest = SendRequest(HasDisc() ? "cover 1200" : "cover 1200 finders");
		m_Fight.fCoverTime = Now();
	}
	// The velocity of each character, from its positions on the client.
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	float fNow = Now();
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || !pChar->GetServerObj()) continue;
		HOBJECT hObj = pChar->GetServerObj();
		LTVector vPos;
		g_pLTClient->GetObjectPos(hObj, &vPos);
		std::map<HOBJECT, std::pair<LTVector, float> >::iterator it = m_Fight.mapLast.find(hObj);
		if (it != m_Fight.mapLast.end() && fNow - it->second.second >= 0.1f)
		{
			LTVector vVel = (vPos - it->second.first) / (fNow - it->second.second);
			m_Fight.mapVel[hObj] = m_Fight.mapVel[hObj] * 0.5f + vVel * 0.5f;
			it->second = std::make_pair(vPos, fNow);
		}
		else if (it == m_Fight.mapLast.end())
		{
			m_Fight.mapLast[hObj] = std::make_pair(vPos, fNow);
		}
	}
}

// A Finder faces along its path (AlignToPath) and sees only in its cone (FOV up to 165 in the retail levels). While it
// moves away from the player, it cannot see the player, it does not pause, and a lead on its velocity hits it.
bool CTestBot::FinderTurnedAway(const Finder& fi, const LTVector& vEye, LTVector& vLeadAim)
{
	const float kMaxPathSpeed = 400.0f;
	const float kMinAwayAngle = 95.0f;
	const float kViewPointReach = 150.0f;
	LTVector vHeading(fi.vVel.x, 0.0f, fi.vVel.z);
	const float fSpeed = vHeading.Mag();
	if (fSpeed < 20.0f || fSpeed > kMaxPathSpeed) return false;
	vHeading /= fSpeed;
	LTVector vToPlayer = vEye - fi.vPos;
	const float fDist = vToPlayer.Mag();
	if (fDist < 1.0f) return false;
	vToPlayer /= fDist;
	// The server tests the retail sight of the Finder for the view point: the player, or the stand point of peek.
	const bool bExact = !m_Fight.bPeek || FlatDist(vEye, m_Fight.vPeekFrom) < kViewPointReach;
	if (bExact ? fi.bWatches : vHeading.Dot(vToPlayer) > (float)cos(DEG2RAD(kMinAwayAngle))) return false;
	const float fRelease = m_Fight.nReleases > 0 ? m_Fight.fReleaseSum / (float)m_Fight.nReleases : 0.35f;
	const float fFlight = fRelease + fDist / kPlayerDiscSpeed;
	vLeadAim = fi.vPos + fi.vVel * fFlight;
	return true;
}

// fight peek <x> <y> <z>: the throws come from the fight start. A Finder that would see the fight start from far
// (over kPeekKillReach) hits about 10 times before a disc reaches it: the player waits at the peek point until no such
// Finder sees the fight start, then walks back. A near Finder stays a target: a disc comes before its lock ends.
void CTestBot::UpdatePeek(Command& cmd)
{
	const float kPeekKillReach = m_Fight.fPeekReach;
	if (!m_Fight.bPeek || !m_Fight.bThreatAnswer) return;
	const Finder* pWatcher = LTNULL;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i)
	{
		const Finder& fi = m_Fight.aFinders[i];
		if (fi.fHealth <= 0.0f) continue;
		// The sight test of the server can miss a Finder that hits from the edge of its range (m03-01, bfin05 through glass).
		if (FinderHitRecently(fi.sName) && !DiscReachesFinder(fi)) pWatcher = &fi;
		if (FinderBursts(fi.sName)) pWatcher = &fi;
		if (!fi.bWatches) continue;
		if (fi.vPos.Dist(m_Fight.vPeekFrom) > kPeekKillReach || !DiscReachesFinder(fi)) pWatcher = &fi;
	}
	if (!pWatcher) pWatcher = SecondPeekWatcher();
	const float kPeekHold = 1.5f;
	const float fNow = Now();
	if (pWatcher)
	{
		m_Fight.fPeekSince = fNow;
		if (!m_Fight.bPeekHidden)
		{
			m_Fight.bPeekHidden = true;
			Log(cmd.sId, "info", Format("peek: the Finder %s at %.0f would see the stand point: hide at (%.0f %.0f %.0f)", pWatcher->sName.c_str(),
				pWatcher->vPos.Dist(m_Fight.vPeekFrom), m_Fight.vPeek.x, m_Fight.vPeek.y, m_Fight.vPeek.z));
			m_Fight.vCover = m_Fight.vPeek;
			// The hide point can be a small safe spot: at (4011 -160), 21 from the hide point of m03-01, bfin04 and bfin05 hit.
			const float kHideReach = 8.0f;
			StartMove(cmd.move, m_Fight.vPeek, kHideReach, Mover::kVolumes, false, true);
		}
		m_Fight.fCoverUntil = fNow + 0.5f;
		return;
	}
	// A Finder at the edge of its cone flickers in and out of view: the player stays hidden kPeekHold after the last one.
	if (m_Fight.bPeekHidden && fNow - m_Fight.fPeekSince < kPeekHold)
	{
		m_Fight.fCoverUntil = fNow + 0.5f;
		return;
	}
	if (m_Fight.bPeekHidden)
	{
		m_Fight.bPeekHidden = false;
		Log(cmd.sId, "info", Format("peek: no far Finder would see the stand point for %.1f s: walk back", kPeekHold));
		m_Fight.vCover = m_Fight.vPeekFrom;
		StartMove(cmd.move, m_Fight.vPeekFrom, 24.0f, Mover::kVolumes, false, true);
		m_Fight.fCoverUntil = fNow + 8.0f;
	}
}

// The disc kills one Finder at a time: while two Finders would see the stand point, the second one hits during the flight.
const CTestBot::Finder* CTestBot::SecondPeekWatcher() const
{
	const Finder* pFirst = LTNULL;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i)
	{
		const Finder& fi = m_Fight.aFinders[i];
		if (!fi.bWatches || fi.fHealth <= 0.0f) continue;
		if (pFirst) return &fi;
		pFirst = &fi;
	}
	return LTNULL;
}

// The disc flies in the server world. The client world can have polygons that the server world does not have
// (m03-01: a window over the bridge at (3460 -129 -289) stops the client ray, but not the disc or the shot of bfin05).
// At the stand point the server line to the eye is known; elsewhere only the client ray from the stand point.
bool CTestBot::DiscReachesFinder(const Finder& fi) const
{
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const float kStandPointReach = 40.0f;
	const bool bAtStandPoint = FlatDist(vPos, m_Fight.vPeekFrom) < kStandPointReach;
	if (bAtStandPoint && fi.nEyeLine == 0) return false;
	IntersectQuery query;
	IntersectInfo info;
	query.m_From = m_Fight.vPeekFrom + (GetEyePos() - vPos);
	query.m_To = fi.vPos;
	query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
	query.m_FilterFn = IgnorePlayerFilter;
	if (!g_pLTClient->IntersectSegment(&query, &info) || info.m_Point.Dist(fi.vPos) <= 72.0f) return true;
	return bAtStandPoint && fi.nEyeLine == 1 && RayStopsOnGeometry(info);
}

// The server line ignores the characters: it can only overrule a client ray that stops on the world or a world model.
bool CTestBot::RayStopsOnGeometry(const IntersectInfo& info)
{
	uint32 nType = OT_NORMAL;
	if (info.m_hObject) g_pCommonLT->GetObjectType(info.m_hObject, &nType);
	return nType == OT_WORLDMODEL;
}

// fight peekreach <r> (default 1500), stillfinders and edge <units> (default kEdgeMargin). A Finder that moves away can detect the player during the flight
// of the disc and stop: a lead throw at it then flies past (m03-01, Finder04 at 1690, lead 68, Finder width 24).
void CTestBot::ParseFinderFightOptions(const std::vector<std::string>& a)
{
	m_Fight.fPeekReach = 1500.0f;
	m_Fight.fEdgeMargin = kEdgeMargin;
	m_Fight.bStillFinders = false;
	m_Fight.sUntilDown.clear();
	m_Fight.nUntilDownFrom = -1;
	m_Fight.sWindowOf.clear();
	m_Fight.fWindow = 0.0f;
	m_Fight.sNeeds.clear();
	m_Fight.bNoRetreat = false;
	m_Fight.bNoCover = false;
	m_Fight.fRetreatFloor = 0.4f;
	m_Fight.fFriendGap = 0.0f;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (Lower(a[i]) == "stillfinders") m_Fight.bStillFinders = true;
		if (Lower(a[i]) == "noretreat") m_Fight.bNoRetreat = true;
		if (Lower(a[i]) == "nocover") m_Fight.bNoCover = true;
		if (Lower(a[i]) == "retreat" && i + 1 < a.size()) m_Fight.fRetreatFloor = (float)atof(a[i + 1].c_str()) * 0.01f;
		if (Lower(a[i]) == "friendgap" && i + 1 < a.size()) m_Fight.fFriendGap = (float)atof(a[i + 1].c_str());
		if (Lower(a[i]) == "peekreach" && i + 1 < a.size()) m_Fight.fPeekReach = (float)atof(a[i + 1].c_str());
		if (Lower(a[i]) == "edge" && i + 1 < a.size()) m_Fight.fEdgeMargin = (float)atof(a[i + 1].c_str());
		if (Lower(a[i]) == "untildown" && i + 1 < a.size()) m_Fight.sUntilDown = a[i + 1];
		if (Lower(a[i]) == "needs" && i + 1 < a.size()) m_Fight.sNeeds = a[i + 1];
		if (Lower(a[i]) == "window" && i + 2 < a.size())
		{
			m_Fight.sWindowOf = a[i + 1];
			m_Fight.fWindow = (float)atof(a[i + 2].c_str());
		}
	}
}

// A peek fight goes on while a Finder in the radius of the stand point has health: the hidden player sees no target.
bool CTestBot::PeekFindersLeft(float fRadius)
{
	if (!m_Fight.bPeek) return false;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i)
	{
		if (m_Fight.aFinders[i].fHealth > 0.0f && m_Fight.aFinders[i].vPos.Dist(m_Fight.vPeekFrom) < fRadius) return true;
	}
	return false;
}

void CTestBot::NoteFinderDeaths(const std::string& sName, int nDeaths)
{
	std::map<std::string, std::pair<int, float> >::iterator it = m_mapFinderDeaths.find(sName);
	if (it == m_mapFinderDeaths.end())
	{
		m_mapFinderDeaths[sName] = std::make_pair(nDeaths, -1000.0f);
		return;
	}
	if (nDeaths <= it->second.first) return;
	it->second = std::make_pair(nDeaths, Now());
	Log(m_bCurrent ? m_Current.sId : "-", "info", Format("Finder %s: death %d", sName.c_str(), nDeaths));
}

// fight untildown <finder>, window <finder> <s> and needs <finder> (the fight ends when the Finder is gone, so the
// extra cycles of a script cost little after its death). A Finder with a fake death (m03-01, bfin04 over the bridge) goes
// back to the start of its path and waits there (its DeathCommand: 10 s), out of sight. The player kills it from a
// safe point (untildown), then fights from a stand point that it sees, and leaves before it comes back (window).
bool CTestBot::FinderDeathEndsFight(std::string& sResult)
{
	if (!m_Fight.sNeeds.empty() && m_Fight.bThreatAnswer)
	{
		bool bThere = false;
		for (size_t i = 0; i < m_Fight.aFinders.size(); ++i) bThere = bThere || Lower(m_Fight.aFinders[i].sName) == Lower(m_Fight.sNeeds);
		if (!bThere)
		{
			sResult = Format("the Finder %s is gone", m_Fight.sNeeds.c_str());
			return true;
		}
	}
	if (!m_Fight.sUntilDown.empty())
	{
		std::map<std::string, std::pair<int, float> >::const_iterator it = m_mapFinderDeaths.find(m_Fight.sUntilDown);
		if (it != m_mapFinderDeaths.end())
		{
			if (m_Fight.nUntilDownFrom < 0) m_Fight.nUntilDownFrom = it->second.first;
			if (it->second.first > m_Fight.nUntilDownFrom)
			{
				sResult = Format("the Finder %s died (death %d)", m_Fight.sUntilDown.c_str(), it->second.first);
				return true;
			}
		}
	}
	if (!m_Fight.sWindowOf.empty() && m_Fight.bThreatAnswer)
	{
		std::map<std::string, std::pair<int, float> >::const_iterator it = m_mapFinderDeaths.find(m_Fight.sWindowOf);
		const float fSince = it == m_mapFinderDeaths.end() ? 1000.0f : Now() - it->second.second;
		if (fSince >= m_Fight.fWindow)
		{
			sResult = Format("the window of %.1f s after the last death of the Finder %s is over (%.1f s)", m_Fight.fWindow, m_Fight.sWindowOf.c_str(), fSince);
			return true;
		}
	}
	return false;
}

bool CTestBot::FinderHitRecently(const std::string& sName)
{
	std::map<std::string, float>::const_iterator it = m_Fight.mapFinderHit.find(sName);
	return it != m_Fight.mapFinderHit.end() && Now() - it->second < 2.0f;
}

bool CTestBot::FinderMovesOnPath(const Finder& fi) const
{
	// One report can repeat the last position while the Finder still moves: m03-01 r17 threw 0.4 s after "it moves at 142",
	// and two discs flew past bfin04.
	if (fi.vVel.Mag() > kFinderMoving) return true;
	std::map<std::string, float>::const_iterator it = m_Fight.mapFinderMoved.find(fi.sName);
	return it != m_Fight.mapFinderMoved.end() && Now() - it->second < kFinderStill;
}

// A throw with the fire key down makes a disc that follows the view until the key goes up (retail hold-to-fire).
// Its first steer step (CDisc::SteerToward, retail 0x1003c001) turns it by TurnRate times the frame time: 3 degrees
// at 12 fps, a body hit in place of a head hit at 1400. With the key up at the throw, the disc flies straight along
// the view at any frame rate (retail click-to-fire). The weapon reads the key in the frame after the fire key.
bool CTestBot::ThrowPending(CClientWeaponDisc* pDisc)
{
	return m_Fight.fPressTime >= 0.0f && Now() - m_Fight.fPressTime < kPressMax && !DiscState::IsAway(pDisc);
}

// The fight follows the retail AI goals: a target by threat and visibility (CAITarget), a distance that fits the
// weapons (AttackRangedRange of the AI brain), a block or a side step before a projectile (the dodge states), and a
// retreat to a core dump or a cover node at low health.
CTestBot::Status CTestBot::UpdateFight(Command& cmd, std::string& sResult)
{
	m_Fight.bBlockNow = false;
	Status eStatus = UpdateFightStep(cmd, sResult);
	// A block stops only a disc that hits the front of the player.
	if (eStatus == kRunning && m_Fight.bBlockNow) AimAt(m_Fight.vBlockAt);
	// The pre-fire animation starts only after the block or the last post-fire animation ends (up to 0.4 s), and it
	// throws only if the fire key is still down at its end (CClientWeaponDisc::PlayFireAnimation). The defend key
	// stops it. So a press holds the fire key until the fire key of the animation, and lets it go before the throw.
	CClientWeaponDisc* pDisc = dynamic_cast<CClientWeaponDisc*>(GetCurrentWeapon());
	if (eStatus == kRunning && pDisc && ThrowPending(pDisc) && !DiscState::IsLeaving(pDisc) && !m_Fight.bBlockNow)
	{
		m_abHeld[COMMAND_ID_FIRING] = true;
		m_abHeld[COMMAND_ID_DEFEND] = false;
	}
	bool bEscape = eStatus == kRunning && EscapeAreaProjectiles(cmd.sId);
	// The held block does not stop a ball.
	if (bEscape && !m_Fight.bBlockNow) m_abHeld[COMMAND_ID_DEFEND] = false;
	if (eStatus == kRunning && (cmd.move.eState == Mover::kIdle || cmd.move.eState == Mover::kArrived))
	{
		// The view turns during the fight (a block, the aim off the target), and the player slides on its speed: each move
		// must have a floor in the final view, and the speed must not carry the player off a ledge within 0.3 s.
		LTVector vVel = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
		vVel.y = 0.0f;
		float fSpeed = vVel.Mag();
		float fAhead = 40.0f + fSpeed * 0.3f;
		static const int s_anMoves[4] = { COMMAND_ID_FORWARD, COMMAND_ID_REVERSE, COMMAND_ID_STRAFE_LEFT, COMMAND_ID_STRAFE_RIGHT };
		static const float s_afTurn[4] = { 0.0f, MATH_PI, -MATH_HALFPI, MATH_HALFPI };
		for (int i = 0; i < 4; ++i)
		{
			float fYaw = m_fYaw + s_afTurn[i];
			if (m_abHeld[s_anMoves[i]] && !HasFloorAhead(LTVector(sinf(fYaw), 0.0f, cosf(fYaw)), 64.0f, fAhead)) m_abHeld[s_anMoves[i]] = false;
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			LTVector vPad = vPos + LTVector(sinf(fYaw), 0.0f, cosf(fYaw)) * (fAhead + 56.0f);
			if (m_abHeld[s_anMoves[i]] && TestBotNav::PadAt(vPad.x, vPos.y - vDims.y, vPad.z)) m_abHeld[s_anMoves[i]] = false;
		}
		// A hit pushes the player: near an edge, the fight first steps away from it.
		LTVector vAway(0.0f, 0.0f, 0.0f);
		for (int nDir = 0; nDir < 8; ++nDir)
		{
			float fDirYaw = (float)nDir * MATH_PI / 4.0f;
			LTVector vDir(sinf(fDirYaw), 0.0f, cosf(fDirYaw));
			if (!HasFloorAhead(vDir, 64.0f, m_Fight.fEdgeMargin)) vAway -= vDir;
		}
		if (!bEscape && vAway.MagSqr() > 0.01f)
		{
			float fRel = atan2f(vAway.x, vAway.z) - m_fYaw;
			float fFwd = cosf(fRel), fRight = sinf(fRel);
			for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
			if (fabsf(fFwd) > 0.38f) Hold(fFwd > 0.0f ? COMMAND_ID_FORWARD : COMMAND_ID_REVERSE);
			if (fabsf(fRight) > 0.38f) Hold(fRight > 0.0f ? COMMAND_ID_STRAFE_RIGHT : COMMAND_ID_STRAFE_LEFT);
		}
		if (fSpeed > 50.0f && !HasFloorAhead(vVel / fSpeed, 64.0f, fAhead))
		{
			// Brake: hold the move against the speed.
			float fRel = atan2f(vVel.x, vVel.z) - m_fYaw;
			float fFwd = cosf(fRel), fRight = sinf(fRel);
			for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
			if (fabsf(fFwd) > 0.38f) Hold(fFwd > 0.0f ? COMMAND_ID_REVERSE : COMMAND_ID_FORWARD);
			if (fabsf(fRight) > 0.38f) Hold(fRight > 0.0f ? COMMAND_ID_STRAFE_LEFT : COMMAND_ID_STRAFE_RIGHT);
		}
	}
	if (eStatus == kRunning) UpdateLean(cmd, bEscape);
	return eStatus;
}

int CTestBot::FindFloorRetreatItem(const LTVector& vPos)
{
	int nItem = -1;
	for (size_t i = 0; i < m_Fight.aHealth.size(); ++i)
	{
		if (m_Fight.mapBadItems[m_Fight.aHealth[i].first]) continue;
		if (m_Fight.aHealthGives[i] >= 0.0f && m_Fight.aHealthGives[i] < kMinItemHealth) continue;
		if (FlatDist(m_Fight.aHealth[i].second, vPos) > kFloorRetreatReach || fabsf(m_Fight.aHealth[i].second.y - vPos.y) > 250.0f) continue;
		if (nItem < 0 || m_Fight.aHealth[i].second.Dist(vPos) < m_Fight.aHealth[nItem].second.Dist(vPos)) nItem = (int)i;
	}
	return nItem;
}

CTestBot::Status CTestBot::UpdateFightStep(Command& cmd, std::string& sResult)
{
	const std::vector<std::string>& a = cmd.aArgs;
	float fNow = Now();
	float fRadius = a.empty() || !IsNumber(a[0]) ? 2000.0f : (float)atof(a[0].c_str());
	float fMinHealth = 0.25f;
	bool bChase = true;
	bool bRezzers = true;
	float fChaseWithin = -1.0f;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (Lower(a[i]) == "nochase") bChase = false;
		if (Lower(a[i]) == "norezzer") bRezzers = false;
		if (Lower(a[i]) == "chasewithin" && i + 1 < a.size()) fChaseWithin = (float)atof(a[i + 1].c_str());
		if (Lower(a[i]) == "minhealth" && i + 1 < a.size()) fMinHealth = (float)atof(a[i + 1].c_str()) / 100.0f;
	}
	if (cmd.nStage == 0)
	{
		m_fAreaKeepMax = kAreaKeepMax;
		m_bLeadRelease = true;
		for (size_t i = 0; i + 1 < a.size(); ++i)
		{
			if (Lower(a[i]) == "areakeep") m_fAreaKeepMax = (float)atof(a[i + 1].c_str());
			if (Lower(a[i]) == "lead") m_bLeadRelease = Lower(a[i + 1]) != "flight";
		}
		m_bConeDodge = std::find(a.begin(), a.end(), std::string("nocone")) == a.end();
		m_bClassic = std::find(a.begin(), a.end(), std::string("classic")) != a.end();
		m_bAimChest = m_bClassic || std::find(a.begin(), a.end(), std::string("aimchest")) != a.end();
		cmd.nStage = 1;
		HOBJECT hNone = LTNULL;
		m_Fight = FightData();
		MarkNoWeapons();
		cmd.move.bNoStraight = true;
		LTVector vStartPos, vStartDims;
		GetPlayerPos(vStartPos, vStartDims);
		m_Fight.bPeek = m_Fight.bPeekHidden = false;
		m_Fight.fPeekSince = -100.0f;
		ParseFinderFightOptions(a);
		ParseLeanOption(a);
		ParseFocusOption(a);
		ParseHogOption(a);
		for (std::set<std::string>::const_iterator it = m_setNoItems.begin(); it != m_setNoItems.end(); ++it) m_Fight.mapBadItems[*it] = true;
		for (size_t i = 0; i + 3 < a.size(); ++i)
		{
			if (Lower(a[i]) != "peek") continue;
			m_Fight.bPeek = true;
			m_Fight.vPeek = LTVector((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str()));
			m_Fight.vPeekFrom = vStartPos;
		}
		m_Fight.vStart = vStartPos;
		m_Fight.sWorld = g_pMissionMgr->GetCurrentWorldName() ? g_pMissionMgr->GetCurrentWorldName() : "";
		m_Fight.fNotPlaying = -1.0f;
		m_Fight.nThreatRequest = m_Fight.nCoverRequest = 0;
		m_Fight.fThreatTime = m_Fight.fCoverTime = -100.0f;
		m_Fight.bThreatAnswer = false;
		m_Fight.hTarget = hNone;
		m_Fight.nTargetChanges = m_Fight.nBlocks = m_Fight.nDodges = m_Fight.nRetreats = m_Fight.nShots = 0;
		m_Fight.bRetreat = false;
		m_Fight.nItemHealth = m_Fight.nItemEnergy = m_Fight.nItemLast = 0;
		m_Fight.fItemRise = -100.0f;
		m_Fight.fLastShot = m_Fight.fDodgeUntil = m_Fight.fActivateTime = -100.0f;
		m_Fight.nDodgeSide = 1;
		m_Fight.fCoverUntil = m_Fight.fLastFinderHit = -100.0f;
		m_Fight.fLastSeen = fNow;
		m_Fight.fStartTime = fNow;
		m_Fight.fLastTarget = fNow;
		m_Fight.nHits = m_Fight.nReleases = m_Fight.nWaits = m_Fight.nClipHolds = 0;
		m_Fight.fLastClipHold = m_Fight.fFriendLog = -100.0f;
		m_Fight.bDiscAway = false;
		m_Fight.nImpactsAtPress = 0;
		m_Fight.fLastRecall = -100.0f;
		m_Fight.fShotDist = -1.0f;
		m_Fight.nRecalls = 0;
		m_Fight.fDamageDealt = m_Fight.fHealthLost = m_Fight.fReleaseSum = m_Fight.fAimErrorSum = 0.0f;
		m_Fight.nLastHealthPoints = g_pPlayerStats->GetHealth();
		m_Fight.fPressTime = -1.0f;
		m_Fight.fApproachUntil = -100.0f;
		m_Fight.fThrowYaw = m_Fight.fThrowPitch = 0.0f;
		m_Fight.bWeaponsLogged = false;
		m_Fight.nSwitchTo = -1;
		m_Fight.bShieldWeapon = false;
		m_Fight.nShieldShots = 0;
		m_Fight.aFriends.clear();
		m_Fight.fStrafeFor = 2.0f;
		m_Fight.fLineHeldSince = -1.0f;
		m_Fight.fLineTime = m_Fight.fLineAsked = m_Fight.fLastLineHeld = -100.0f;
		m_Fight.fShooterChaseUntil = -100.0f;
		m_Fight.nShooterChases = 0;
		m_Fight.sShooterChase.clear();
		m_Fight.nFloorRetreat = 0;
		m_Fight.bQuietFloorDone = false;
	}
	if (g_pPlayerStats->GetHealth() < m_Fight.nLastHealthPoints)
	{
		m_Fight.fHealthLost += (float)(m_Fight.nLastHealthPoints - g_pPlayerStats->GetHealth());
		LTVector vHitPos, vHitDims;
		GetPlayerPos(vHitPos, vHitDims);
		float fNearest = -1.0f;
		std::string sNearest = "-";
		for (size_t p = 0; p < m_Fight.aProjectiles.size(); ++p)
		{
			if (fNearest >= 0.0f && m_Fight.aProjectiles[p].vPos.Dist(vHitPos) >= fNearest) continue;
			fNearest = m_Fight.aProjectiles[p].vPos.Dist(vHitPos);
			sNearest = m_Fight.aProjectiles[p].sFirer;
		}
		m_Fight.fPendingDamage += (float)(m_Fight.nLastHealthPoints - g_pPlayerStats->GetHealth());
		Log(cmd.sId, "info", Format("hit: %u health lost, %u left, the nearest projectile (%s) at %.0f, the last throw %.2f s ago, block %d", m_Fight.nLastHealthPoints - g_pPlayerStats->GetHealth(), g_pPlayerStats->GetHealth(), sNearest.c_str(), fNearest, Now() - m_Fight.fLastShot, IsHeld(COMMAND_ID_DEFEND) ? 1 : 0));
	}
	m_Fight.nLastHealthPoints = g_pPlayerStats->GetHealth();
	std::string sCounts = FightCounts();
	if (g_pPlayerMgr->IsPlayerDead())
	{
		sResult = Format("the player died after %d target changes (%s)", m_Fight.nTargetChanges, sCounts.c_str());
		return kFail;
	}
	uint32 nHealth = g_pPlayerStats->GetHealth(), nMax = g_pPlayerStats->GetMaxHealth();
	if (nMax && (float)nHealth < fMinHealth * (float)nMax)
	{
		sResult = Format("low health %u of %u (%s)", nHealth, nMax, sCounts.c_str());
		return kFail;
	}
	const char* szWorldNow = g_pMissionMgr->GetCurrentWorldName();
	if (szWorldNow && !m_Fight.sWorld.empty() && m_Fight.sWorld != szWorldNow)
	{
		sResult = Format("the world changed to %s (%s)", szWorldNow, sCounts.c_str());
		return kOk;
	}
	if (!IsPlaying())
	{
		if (m_Fight.fNotPlaying < 0.0f) m_Fight.fNotPlaying = fNow;
		if (fNow - m_Fight.fNotPlaying > 3.0f && !m_Fight.bNotPlayingLogged)
		{
			m_Fight.bNotPlayingLogged = true;
			Log(cmd.sId, "info", "the game is not in play: " + DescribeClient());
		}
		return kRunning;
	}
	m_Fight.fNotPlaying = -1.0f;
	ReadThreats();
	UpdateDamageVolumes(cmd.move, 2.0f);
	float fHealth = nMax ? (float)nHealth / (float)nMax : 1.0f;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vEye = GetEyePos();
	CClientWeapon* pWeapon = GetCurrentWeapon();
	CClientWeaponDisc* pDisc = dynamic_cast<CClientWeaponDisc*>(pWeapon);
	bool bDiscReady = pDisc && !DiscState::IsAway(pDisc);
	if (!m_Fight.bWeaponsLogged)
	{
		m_Fight.bWeaponsLogged = true;
		Log(cmd.sId, "info", Format("player weapons, energy %u, reserve %.0f: %s", g_pPlayerStats->GetEnergy(), m_fEnergyReserve, DescribeWeapons().c_str()));
	}
	if (pDisc)
	{
		bool bAway = DiscState::IsAway(pDisc);
		if (m_Fight.bDiscAway && !bAway) Log(cmd.sId, "info", Format("the disc is back %.2f s after the press", fNow - m_Fight.fLastShot));
		m_Fight.bDiscAway = bAway;
		// The defend key recalls a disc that flies (CClientWeaponDisc): after an impact (a block of an IC holds it for
		// DeflectTotalTime), or after a miss. Without the disc in the hand the player cannot block.
		if (bAway && !m_bClassic && fNow - m_Fight.fLastShot > 0.3f && fNow - m_Fight.fLastRecall > 0.3f)
		{
			// A Finder target has no hTarget: the distance at the press times its flight.
			float fFlight = 1.2f;
			if (m_Fight.fShotDist > 0.0f) fFlight = 0.8f + m_Fight.fShotDist / kPlayerDiscSpeed;
			else if (m_Fight.hTarget)
			{
				LTVector vTargetPos;
				g_pLTClient->GetObjectPos(m_Fight.hTarget, &vTargetPos);
				fFlight = 0.8f + vTargetPos.Dist(GetEyePos()) / kPlayerDiscSpeed;
			}
			if (DiscImpacts() > m_Fight.nImpactsAtPress || fNow - m_Fight.fLastShot > fFlight)
			{
				m_Fight.fLastRecall = fNow;
				m_Fight.nRecalls++;
				Hold(COMMAND_ID_DEFEND);
			}
		}
	}
	if (m_Fight.fPressTime >= 0.0f && fNow - m_Fight.fPressTime > 1.5f) m_Fight.fPressTime = -1.0f;
	if (pDisc && m_Fight.fPressTime >= 0.0f && DiscState::IsAway(pDisc))
	{
		m_Fight.fReleaseSum += fNow - m_Fight.fPressTime;
		m_Fight.nReleases++;
		m_Fight.fPressTime = -1.0f;
		// The aim error: the distance from the target to the line of the view at the release.
		if (m_Fight.hTarget)
		{
			LTVector vTargetPos, vTargetDims;
			g_pLTClient->GetObjectPos(m_Fight.hTarget, &vTargetPos);
			LTVector vEyeNow = GetEyePos();
			LTVector vDir(sinf(m_fYaw) * cosf(m_fPitch), -sinf(m_fPitch), cosf(m_fYaw) * cosf(m_fPitch));
			LTVector vTo = vTargetPos - vEyeNow;
			m_Fight.fAimErrorSum += (vTo - vDir * vTo.Dot(vDir)).Mag();
		}
	}
	WEAPON const* pWeaponData = pWeapon ? pWeapon->GetWeapon() : LTNULL;
	float fWeaponRange = pWeaponData ? (float)pWeaponData->nRange : 0.0f;

	// A projectile that passes near the player within a second: the AI dodges it (DodgeProjectile), or blocks it.
	float fEta = -1.0f;
	bool bIncomingDisc = false;
	LTVector vIncoming(0.0f, 0.0f, 0.0f);
	for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i)
	{
		const Projectile& p = m_Fight.aProjectiles[i];
		float fSpeed2 = p.vVel.MagSqr();
		if (fSpeed2 < 100.0f) continue;
		float t = (vPos - p.vPos).Dot(p.vVel) / fSpeed2;
		if (t < 0.0f || t > 1.0f) continue;
		float fMiss = (p.vPos + p.vVel * t - vPos).Mag();
		if (fMiss < vDims.x + 60.0f && (fEta < 0.0f || t < fEta))
		{
			fEta = t;
			vIncoming = p.vVel;
			m_Fight.vBlockAt = p.vPos;
			bIncomingDisc = p.bDisc;
		}
	}

	// The target: the most dangerous enemy with a clear line of fire to a part of its hit box.
	int nHidden = 0;
	HOBJECT hBest = LTNULL;
	LTVector vBestAim(0.0f, 0.0f, 0.0f);
	const ThreatInfo* pBestThreat = LTNULL;
	float fBestScore = 0.0f;
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD || !pChar->GetServerObj()) continue;
		HOBJECT hObj = pChar->GetServerObj();
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		if (!(dwFlags & FLAG_VISIBLE)) continue;
		LTVector vChar;
		g_pLTClient->GetObjectPos(hObj, &vChar);
		float fDist = vChar.Dist(vEye);
		if (fDist > fRadius) continue;
		LTVector vAim;
		if (!FindAimPoint(hObj, vAim))
		{
			nHidden++;
			continue;
		}
		LTVector vFriend;
		if (FriendNearShot(vEye, vAim, vFriend))
		{
			nHidden++;
			if (fNow - m_Fight.fFriendLog > 2.0f)
			{
				m_Fight.fFriendLog = fNow;
				Log(m_bGuardFight ? m_GuardCmd.sId : cmd.sId, "info", Format("no shot at (%.0f %.0f %.0f): a character that is not hostile at (%.0f %.0f %.0f) is near the shot",
					vAim.x, vAim.y, vAim.z, vFriend.x, vFriend.y, vFriend.z));
			}
			continue;
		}
		const ThreatInfo* pThreat = LTNULL;
		for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
		{
			if (m_Fight.aEnemies[t].vPos.Dist(vChar) < 96.0f && (!pThreat || m_Fight.aEnemies[t].vPos.Dist(vChar) < pThreat->vPos.Dist(vChar))) pThreat = &m_Fight.aEnemies[t];
		}
		if (pThreat && pThreat->bStuckBlock) continue;
		if (!FocusAllows(pThreat)) continue;
		// The server lists the hostile AIs within 3000 that have goals. Byte in m02-04 is BAD on the client too, but not an enemy.
		if (!pThreat && (!m_Fight.bThreatAnswer || vChar.Dist(vPos) < 2800.0f)) continue;
		float fScore = 1000.0f / (fDist + 100.0f);
		if (pThreat)
		{
			if (pThreat->bCanShoot) fScore *= 3.0f;
			else if (pThreat->bTargetsPlayer) fScore *= 1.5f;
			if (pThreat->fMaxHealth > 0.0f) fScore *= 1.0f + 0.5f * (1.0f - pThreat->fHealth / pThreat->fMaxHealth);
			if (m_bClassic) fScore *= pThreat->nAreaRadius > 0 ? 1.5f : 1.0f;
			else fScore *= WeaponDanger(*pThreat);
			if (!m_bClassic && BlocksDisc(*pThreat)) fScore *= 0.4f;
			if (!m_bClassic) fScore *= ShieldTargetFactor(*pThreat) * HogTargetFactor(*pThreat);
		}
		if (hObj == m_Fight.hTarget) fScore *= 2.0f;
		if (!hBest || fScore > fBestScore)
		{
			hBest = hObj;
			vBestAim = vAim;
			pBestThreat = pThreat;
			fBestScore = fScore;
		}
	}
	// A rezzer takes damage only while it spawns (SecRezzer::Update). Then it comes before the ICs: it brings more of them.
	bool bRezzerTarget = false;
	for (size_t i = 0; i < m_Fight.aRezzers.size() && hBest && pDisc; ++i)
	{
		const Rezzer& r = m_Fight.aRezzers[i];
		if (r.bDisabled || !r.bSpawning || r.vPos.Dist(vEye) > kRezzerReach) continue;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vEye;
		query.m_To = r.vPos;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = IgnorePlayerFilter;
		if (g_pLTClient->IntersectSegment(&query, &info) && info.m_Point.Dist(r.vPos) > 72.0f) continue;
		if (!m_Fight.mapLogged["shoot " + r.sName])
		{
			m_Fight.mapLogged["shoot " + r.sName] = true;
			Log(cmd.sId, "info", "shoot " + r.sName + " while it spawns");
		}
		vBestAim = r.vPos;
		bRezzerTarget = true;
		break;
	}
	// A Finder hits at once and without a miss while it sees the player (hitscan): the bot cannot dodge it, and the disc
	// can destroy it. It comes before the AIs. With another weapon in the hand, the fight changes to the disc first.
	bool bFinderTarget = false;
	m_Fight.sFinderAim.clear();
	float fFinderNeedsDisc = -1.0f;
	// The nearest Finder first: it hits as hard as a far one, and a disc reaches it sooner and with less error.
	std::vector<std::pair<float, size_t> > aFinderOrder;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i) aFinderOrder.push_back(std::make_pair(m_Fight.aFinders[i].vPos.Dist(vEye), i));
	std::sort(aFinderOrder.begin(), aFinderOrder.end());
	for (size_t o = 0; o < aFinderOrder.size() && !bRezzerTarget && !m_bClassic; ++o)
	{
		const Finder& fi = m_Fight.aFinders[aFinderOrder[o].second];
		// The server tests the line to the feet of the player. A Finder can see the head over a rail and still hit.
		// A lean hides the body from the Finder: the ray from the leaned eye below decides.
		if ((!fi.bSees && !FinderHitRecently(fi.sName) && !m_Fight.bLeaning) || fi.fHealth <= 0.0f || fi.vPos.Dist(vEye) > fRadius) continue;
		if (FinderWalled(cmd.sId, fi, vEye)) continue;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vEye;
		query.m_To = fi.vPos;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = IgnorePlayerFilter;
		const bool bRayBlocked = g_pLTClient->IntersectSegment(&query, &info) && info.m_Point.Dist(fi.vPos) > 72.0f;
		const bool bBlocked = fi.nEyeLine == 0 || (bRayBlocked && !(fi.nEyeLine == 1 && RayStopsOnGeometry(info)));
		if (bBlocked && fi.nEyeLine == 0)
		{
			std::string sKey = "no server line to " + fi.sName;
			if (!m_Fight.mapLogged[sKey])
			{
				m_Fight.mapLogged[sKey] = true;
				Log(cmd.sId, "info", Format("no line to the Finder %s: the server line to the eye of the player is blocked", fi.sName.c_str()));
			}
			continue;
		}
		if (bBlocked)
		{
			std::string sKey = "no line to " + fi.sName;
			if (!m_Fight.mapLogged[sKey])
			{
				m_Fight.mapLogged[sKey] = true;
				uint32 dwFlags = 0, dwUser = 0, nType = 0;
				LTVector vHitObj(0.0f, 0.0f, 0.0f);
				if (info.m_hObject)
				{
					g_pCommonLT->GetObjectType(info.m_hObject, &nType);
					g_pLTClient->GetObjectPos(info.m_hObject, &vHitObj);
					g_pCommonLT->GetObjectFlags(info.m_hObject, OFT_Flags, dwFlags);
					g_pCommonLT->GetObjectFlags(info.m_hObject, OFT_User, dwUser);
				}
				Log(cmd.sId, "info", Format("no line to the Finder %s: the ray stops at (%.0f %.0f %.0f), %.0f from it, on an object of type %u at (%.0f %.0f %.0f), flags 0x%x, user flags 0x%x", fi.sName.c_str(), info.m_Point.x, info.m_Point.y, info.m_Point.z, info.m_Point.Dist(fi.vPos), nType, vHitObj.x, vHitObj.y, vHitObj.z, dwFlags, dwUser));
			}
			continue;
		}
		if (!pDisc)
		{
			fFinderNeedsDisc = fi.vPos.Dist(vEye);
			break;
		}
		// FinderExplosionAmmo: area damage 300 in a radius of 256. A Finder destroyed near the player kills the player too.
		const float kFinderBlastSafe = 340.0f;
		if (fi.vPos.Dist(vEye) < kFinderBlastSafe)
		{
			std::string sKey = "blast " + fi.sName;
			if (!m_Fight.mapLogged[sKey])
			{
				m_Fight.mapLogged[sKey] = true;
				Log(cmd.sId, "info", Format("no shot at the Finder %s at %.0f: its death blast reaches 256; walk away from it", fi.sName.c_str(), fi.vPos.Dist(vEye)));
			}
			LTVector vAway = vEye - fi.vPos;
			vAway.y = 0.0f;
			if (vAway.MagSqr() > 1.0f) HoldDirection(vAway);
			continue;
		}
		// A Finder on its path has not seen the player yet: it stops when it does, and only then fires (Finder::UpdateDetect).
		LTVector vLeadAim;
		if (fi.vVel.Mag() > 20.0f && !FinderHitRecently(fi.sName) && !m_Fight.bStillFinders && FinderTurnedAway(fi, vEye, vLeadAim))
		{
			if (!m_Fight.mapLogged["away " + fi.sName])
			{
				m_Fight.mapLogged["away " + fi.sName] = true;
				Log(cmd.sId, "info", Format("shoot the Finder %s: it moves away from the player at %.0f, lead %.0f", fi.sName.c_str(), fi.vVel.Mag(), vLeadAim.Dist(fi.vPos)));
			}
			vBestAim = vLeadAim;
			bRezzerTarget = bFinderTarget = true;
			m_Fight.sFinderAim = fi.sName;
			break;
		}
		if (FinderMovesOnPath(fi) && !FinderHitRecently(fi.sName))
		{
			if (!m_Fight.mapLogged["moves " + fi.sName])
			{
				m_Fight.mapLogged["moves " + fi.sName] = true;
				Log(cmd.sId, "info", Format("no shot at the Finder %s: it moves at %.0f on its path", fi.sName.c_str(), fi.vVel.Mag()));
			}
			continue;
		}
		if (!m_Fight.mapLogged["shoot " + fi.sName])
		{
			m_Fight.mapLogged["shoot " + fi.sName] = true;
			Log(cmd.sId, "info", Format("shoot the Finder %s (hitscan), health %.0f", fi.sName.c_str(), fi.fHealth));
		}
		// A Finder pauses its key framer when it senses the player (Finder::Update): no lead, the last report can still move.
		vBestAim = fi.vPos;
		bRezzerTarget = bFinderTarget = true;
		m_Fight.sFinderAim = fi.sName;
		break;
	}
	if (hBest && m_Fight.hTarget && hBest != m_Fight.hTarget) m_Fight.nTargetChanges++;
	if (hBest) m_Fight.hTarget = hBest;
	UpdateFocus(cmd.sId, hBest ? pBestThreat : LTNULL);
	// A weapon change that did not select the weapon in 2 s: the fight does not try that weapon again.
	bool bSwitching = m_Fight.nSwitchTo >= 0 && pWeapon && pWeapon->GetWeaponId() != m_Fight.nSwitchTo;
	if (bSwitching && fNow - m_Fight.fLastSwitch > 2.0f)
	{
		Log(cmd.sId, "info", "the weapon did not change to " + WeaponName(m_Fight.nSwitchTo));
		m_Fight.mapBadWeapons[m_Fight.nSwitchTo] = true;
		m_Fight.nSwitchTo = -1;
		bSwitching = false;
	}
	// The disc in the hand blocks the IC discs: no change of weapon while an IC disc can hit the player.
	bool bDiscThreat = false;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t) bDiscThreat = bDiscThreat || (m_Fight.aEnemies[t].bCanShoot && Contains(m_Fight.aEnemies[t].sWeapon, "disc"));
	// A locked IC throw comes at the player within 0.2 s of its release, less than one answer of the server. The held
	// block stops it only from the front: a walk to a core dump or to cover stops, faces the shooter and blocks.
	const ThreatInfo* pLockedDisc = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		if (e.nClass != kWeaponDisc || !e.bFireLocked || !e.bTargetsPlayer || !e.bCanShoot || e.fDist > fRadius) continue;
		if (!pLockedDisc || e.fDist < pLockedDisc->fDist) pLockedDisc = &e;
	}
	bool bFaceLock = pLockedDisc && bDiscReady && !m_bClassic;
	std::map<std::string, float>::const_iterator itLockStart = pLockedDisc ? m_Fight.mapLocked.find(pLockedDisc->sName) : m_Fight.mapLocked.end();
	if (bFaceLock && itLockStart != m_Fight.mapLocked.end())
	{
		std::string sLockKey = "lock block " + pLockedDisc->sName + Format(" %.2f", itLockStart->second);
		if (!m_Fight.mapLogged[sLockKey])
		{
			m_Fight.mapLogged[sLockKey] = true;
			m_Fight.nLockBlocks++;
		}
	}
	if (RecoverDisc(cmd.sId, pWeapon, bSwitching)) bSwitching = true;
	// A shield IC near the player comes before a Finder: the Finder does not take the vector weapon out of the hand.
	int nShieldWant = ShieldFightWeapon(cmd.sId, hBest ? pBestThreat : LTNULL, vEye.Dist(vBestAim), pWeapon ? pWeapon->GetWeaponId() : -1);
	bool bForFinder = fFinderNeedsDisc >= 0.0f && nShieldWant < 0;
	if (nShieldWant >= 0)
	{
		if (pWeapon && pWeapon->GetWeaponId() != nShieldWant && !bSwitching && fNow - m_Fight.fLastSwitch > 1.5f && (!pDisc || bDiscReady)
			&& ChangeWeaponAfterShot(cmd.sId, nShieldWant))
		{
			m_Fight.fLastSwitch = fNow;
			m_Fight.nSwitchTo = nShieldWant;
			Log(cmd.sId, "info", Format("weapon %s, energy %u, reserve %.0f (shield rule)", WeaponName(nShieldWant).c_str(), g_pPlayerStats->GetEnergy(), m_fEnergyReserve));
		}
	}
	else if ((hBest || bForFinder) && !bSwitching && !(pDisc && bDiscThreat) && fNow - m_Fight.fLastSwitch > 1.5f && (!pDisc || bDiscReady))
	{
		int nWant = bForFinder ? ChooseWeapon(fFinderNeedsDisc, false) : -1;
		if (nWant < 0 && hBest) nWant = ChooseWeapon(vEye.Dist(vBestAim), ShooterRecently(pBestThreat));
		if (nWant >= 0 && pWeapon && pWeapon->GetWeaponId() != nWant && ChangeWeaponAfterShot(cmd.sId, nWant))
		{
			m_Fight.fLastSwitch = fNow;
			m_Fight.nSwitchTo = nWant;
			Log(cmd.sId, "info", Format("weapon %s, energy %u, reserve %.0f", WeaponName(nWant).c_str(), g_pPlayerStats->GetEnergy(), m_fEnergyReserve));
		}
	}

	int nServerEnemies = 0, nShooters = 0;
	const ThreatInfo* pNearest = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		if (e.fDist > fRadius) continue;
		// chasewithin: an enemy that cannot shoot the player and is far from the fight start is not part of the fight.
		if (fChaseWithin > 0.0f && !e.bCanShoot && FlatDist(e.vPos, m_Fight.vStart) > fChaseWithin) continue;
		if (e.bStuckBlock) continue;
		nServerEnemies++;
		if (e.bCanShoot) nShooters++;
		if ((!pNearest || e.fDist < pNearest->fDist) && FocusAllows(&e)) pNearest = &e;
	}
	if (nServerEnemies > 0) m_Fight.fLastSeen = fNow;
	// A fight without chase (the guard) ends when nothing can shoot the player: a hidden AI on the server does not keep it.
	bool bFinderSees = false;
	for (size_t i = 0; i < m_Fight.aFinders.size(); ++i) bFinderSees = bFinderSees || ((m_Fight.aFinders[i].bSees || FinderHitRecently(m_Fight.aFinders[i].sName)) && m_Fight.aFinders[i].fHealth > 0.0f && m_Fight.aFinders[i].vPos.Dist(vPos) < fRadius);
	if (nShooters > 0 || hBest || bFinderSees || fNow - m_Fight.fStartTime < kGuardQuiet || HogWithdrawHolds()) m_Fight.fLastThreat = fNow;
	if (PeekFindersLeft(fRadius)) m_Fight.fLastThreat = m_Fight.fLastSeen = m_Fight.fLastTarget = fNow;
	if (FinderDeathEndsFight(sResult)) return kOk;
	if (Status eFocus = FocusEndsFight(sResult)) return eFocus;
	if (!m_Fight.sUntilDown.empty()) m_Fight.fLastThreat = m_Fight.fLastSeen = m_Fight.fLastTarget = fNow;
	if (!bChase && m_Fight.bThreatAnswer && !m_Fight.bRetreat && fNow - m_Fight.fLastThreat > kGuardQuiet && nServerEnemies > 0 &&
		!m_Fight.nFloorRetreat && !m_Fight.bQuietFloorDone && fHealth < kShooterWalkHealth)
	{
		m_Fight.bQuietFloorDone = true;
		// The walk after the fight goes on near the same enemies: under the health floor it can die there.
		int nItem = FindFloorRetreatItem(vPos);
		if (nItem >= 0)
		{
			m_Fight.nFloorRetreat = 1;
			cmd.move.eState = Mover::kIdle;
			Log(cmd.sId, "info", Format("nothing can shoot the player for %.0f s, but %d enemies are near and the health %.0f %% is under the floor %.0f %%: retreat to %s at %.0f before the walk",
				kGuardQuiet, nServerEnemies, fHealth * 100.0f, kShooterWalkHealth * 100.0f, m_Fight.aHealth[nItem].first.c_str(), m_Fight.aHealth[nItem].second.Dist(vPos)));
		}
		else Log(cmd.sId, "info", Format("the health %.0f %% is under the floor %.0f %%, but no health item is in reach: the walk goes on", fHealth * 100.0f, kShooterWalkHealth * 100.0f));
	}
	if (!bChase && m_Fight.bThreatAnswer && !m_Fight.bRetreat && !m_Fight.nFloorRetreat && fNow - m_Fight.fLastThreat > kGuardQuiet)
	{
		sResult = Format("nothing can shoot the player for %.0f s (%d enemies on the server; %s)", kGuardQuiet, nServerEnemies, sCounts.c_str());
		return kOk;
	}
	// An AI at the edge of its sight can shoot the player in turn with no line of fire back: the walk goes on.
	if (hBest || bFinderTarget) m_Fight.fLastTarget = fNow;
	// An enemy that can still shoot the player keeps the fight: the walk would go on under its fire. The fight walks
	// toward the nearest shooter until it is a target, at most kShooterChaseTime and kShooterChases times.
	const ThreatInfo* pShooter = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		if (e.fDist > fRadius || e.bStuckBlock || !e.bCanShoot) continue;
		if (!pShooter || e.fDist < pShooter->fDist) pShooter = &e;
	}
	if (fNow >= m_Fight.fShooterChaseUntil && m_Fight.fShooterChaseUntil > 0.0f)
	{
		Log(cmd.sId, "info", Format("the walk to %s ends after %.0f s without a line of fire", m_Fight.sShooterChase.c_str(), kShooterChaseTime));
		m_Fight.fShooterChaseUntil = -100.0f;
		cmd.move.eState = Mover::kIdle;
	}
	// An AI that hits the player with no line of fire back (a disc off a wall) is not a shooter on the server:
	// the fight walks to it after kHitNoTarget, not after kGuardNoTarget.
	const float kHitRecent = 3.0f;
	const float kHitNoTarget = 2.0f;
	const ThreatInfo* pHitter = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		const ThreatInfo& e = m_Fight.aEnemies[t];
		std::map<std::string, float>::const_iterator itHit = m_Fight.mapLastHitBy.find(e.sName);
		if (itHit == m_Fight.mapLastHitBy.end() || fNow - itHit->second > kHitRecent || e.fDist > fRadius || e.bStuckBlock) continue;
		if (!pHitter || e.fDist < pHitter->fDist) pHitter = &e;
	}
	if (pHitter) m_Fight.fLastThreat = fNow;
	if (!bChase && !m_Fight.bRetreat && pHitter && !hBest && !bFinderTarget && fNow - m_Fight.fLastTarget > kHitNoTarget && m_Fight.fShooterChaseUntil < 0.0f
		&& m_Fight.nShooterChases < kShooterChases && !m_Fight.nFloorRetreat && !ShooterWalkIntoGroup(cmd.sId, *pHitter) && !HogNoWalk(cmd.sId, *pHitter))
	{
		m_Fight.nShooterChases++;
		m_Fight.fShooterChaseUntil = fNow + kShooterChaseTime;
		m_Fight.sShooterChase = pHitter->sName;
		m_Fight.fLastTarget = fNow;
		cmd.move.eState = Mover::kIdle;
		Log(cmd.sId, "info", Format("%s at %.0f hits the player with no line of fire back: walk to it for a line of fire (%.0f s at most, try %d)",
			pHitter->sName.c_str(), pHitter->fDist, kShooterChaseTime, m_Fight.nShooterChases));
	}
	if (!bChase && !m_Fight.bRetreat && fNow - m_Fight.fLastTarget > kGuardNoTarget && m_Fight.fShooterChaseUntil < 0.0f)
	{
		// Under the health floor, a walk under fire is worse than a retreat (round 1: a walk at 17 health, then the death).
		if (pShooter && m_Fight.nShooterChases < kShooterChases && fHealth < kShooterWalkHealth && !m_Fight.nFloorRetreat)
		{
			int nPatch = FindFloorRetreatItem(vPos);
			if (nPatch < 0)
			{
				sResult = Format("no target for %.0f s; %s at %.0f can shoot the player, but the health %u of %u is under the floor %.0f %% and no health item is in reach: no walk under its fire (%s)",
					kGuardNoTarget, pShooter->sName.c_str(), pShooter->fDist, nHealth, nMax, kShooterWalkHealth * 100.0f, sCounts.c_str());
				return kOk;
			}
			m_Fight.nFloorRetreat = 1;
			m_Fight.nShooterChases++;
			m_Fight.fLastTarget = fNow;
			cmd.move.eState = Mover::kIdle;
			Log(cmd.sId, "info", Format("no target for %.0f s; %s at %.0f can shoot the player, but the health %u of %u is under the floor %.0f %%: retreat to %s at %.0f instead of a walk to it",
				kGuardNoTarget, pShooter->sName.c_str(), pShooter->fDist, nHealth, nMax, kShooterWalkHealth * 100.0f, m_Fight.aHealth[nPatch].first.c_str(), m_Fight.aHealth[nPatch].second.Dist(vPos)));
		}
		else if (pShooter && m_Fight.nShooterChases < kShooterChases && !m_Fight.nFloorRetreat && !ShooterWalkIntoGroup(cmd.sId, *pShooter))
		{
			m_Fight.nShooterChases++;
			m_Fight.fShooterChaseUntil = fNow + kShooterChaseTime;
			m_Fight.sShooterChase = pShooter->sName;
			m_Fight.fLastTarget = fNow;
			cmd.move.eState = Mover::kIdle;
			Log(cmd.sId, "info", Format("no target for %.0f s, but %s at %.0f can shoot the player: walk to it for a line of fire (%.0f s at most, try %d)",
				kGuardNoTarget, pShooter->sName.c_str(), pShooter->fDist, kShooterChaseTime, m_Fight.nShooterChases));
		}
		else
		{
			sResult = Format("no target for %.0f s (%d enemies on the server, %d can shoot; %s)", kGuardNoTarget, nServerEnemies, nShooters, sCounts.c_str());
			return kOk;
		}
	}

	// The defence comes first: block a projectile with the disc, else step aside.
	bool bBlock = false;
	if (fEta >= 0.0f && bDiscReady && bIncomingDisc && fEta < 0.45f)
	{
		bBlock = true;
		m_Fight.bBlockNow = true;
		if (fNow > m_Fight.fDodgeUntil) m_Fight.nBlocks++;
		m_Fight.fDodgeUntil = fNow + 0.3f;
		Hold(COMMAND_ID_DEFEND);
	}
	else if (fEta >= 0.0f && fNow > m_Fight.fDodgeUntil)
	{
		// Step at right angles to the flight, to the side with a floor.
		LTVector vSide(-vIncoming.z, 0.0f, vIncoming.x);
		vSide.Normalize();
		float fYawSide = Yaw(vSide);
		float fRel = fYawSide - m_fYaw;
		m_Fight.nDodgeSide = sinf(fRel) > 0.0f ? 1 : -1;
		if (!HasFloorAhead(vSide)) m_Fight.nDodgeSide = -m_Fight.nDodgeSide;
		// A ball explodes in an area: the step must leave its radius (the ammo data of the shooters).
		float fStep = 0.4f, fRun = g_pPlayerMgr->GetMoveMgr()->GetMaxVelMag();
		for (size_t i = 0; i < m_Fight.aEnemies.size() && fRun > 1.0f; ++i)
		{
			if (m_Fight.aEnemies[i].nAreaRadius > 0) fStep = LTMAX(fStep, LTMIN(((float)m_Fight.aEnemies[i].nAreaRadius + vDims.x) / fRun, 0.9f));
		}
		m_Fight.fDodgeUntil = fNow + fStep;
		m_Fight.nDodges++;
	}
	bool bDodging = !bBlock && fNow < m_Fight.fDodgeUntil;

	// Low health: go to the nearest core dump or patch routine, block on the way, and use it.
	// Go for health before the next hit can take the player under minhealth.
	if (m_Fight.fLastHealth > 0.0f && fHealth < m_Fight.fLastHealth) m_Fight.fBigHit = LTMAX(m_Fight.fBigHit, m_Fight.fLastHealth - fHealth);
	m_Fight.fLastHealth = fHealth;
	float fRetreat = LTMAX(fMinHealth + LTMAX(0.15f, m_Fight.fBigHit * 1.5f), m_Fight.fRetreatFloor);
	// A used core dump leaves the list of the server.
	if (m_Fight.bRetreat)
	{
		bool bListed = false;
		for (size_t i = 0; i < m_Fight.aHealth.size(); ++i) bListed = bListed || m_Fight.aHealth[i].first == m_Fight.sRetreatTo;
		if (!bListed)
		{
			Log(cmd.sId, "info", Format("used %s: health %d -> %u of %u, energy %d -> %u", m_Fight.sRetreatTo.c_str(), m_Fight.nItemHealth, nHealth, nMax, m_Fight.nItemEnergy, g_pPlayerStats->GetEnergy()));
			m_Fight.mapBadItems[m_Fight.sRetreatTo] = true;
			m_Fight.bRetreat = false;
			cmd.move.eState = Mover::kIdle;
		}
	}
	// A patch routine gives while the activate key is down and stays in the list: the retreat holds the key until it stops.
	// It stops when it is empty (it then leaves the list) or when the player is full: the fight can use it again later.
	bool bFilling = false;
	if (m_Fight.bRetreat && m_Fight.fAtItem >= 0.0f)
	{
		int nSum = (int)(g_pPlayerStats->GetHealth() + g_pPlayerStats->GetEnergy());
		if (nSum > m_Fight.nItemLast) m_Fight.fItemRise = fNow;
		m_Fight.nItemLast = nSum;
		bFilling = fNow - m_Fight.fItemRise < kPatchPause;
		if (!bFilling && m_Fight.fItemRise >= m_Fight.fAtItem)
		{
			Log(cmd.sId, "info", Format("used %s: health %d -> %u of %u, energy %d -> %u", m_Fight.sRetreatTo.c_str(), m_Fight.nItemHealth, nHealth, nMax, m_Fight.nItemEnergy, g_pPlayerStats->GetEnergy()));
			m_Fight.bRetreat = false;
			cmd.move.eState = Mover::kIdle;
		}
	}
	// A weapon that needs energy (the PRod) and no energy over the reserve: a core dump gives energy too.
	bool bNeedEnergy = pWeaponData && !pDisc && fWeaponRange > 0.0f && fWeaponRange < kFightDistance && (float)g_pPlayerStats->GetEnergy() <= m_fEnergyReserve + 1.0f;
	if (!bNeedEnergy && HogNeedsEnergy()) bNeedEnergy = true;
	if (m_Fight.nFloorRetreat == 2 && !m_Fight.bRetreat) m_Fight.nFloorRetreat = 0;
	bool bNeedHealth = !m_Fight.bNoRetreat && (fHealth < fRetreat || m_Fight.nFloorRetreat != 0);
	if (bNeedHealth && !m_Fight.bRetreat && fHealth > fMinHealth && ShieldShotBeforeRetreat(cmd.sId, pBestThreat, pWeapon ? pWeapon->GetWeaponId() : -1)) bNeedHealth = false;
	int nItem = -1;
	for (size_t i = 0; i < m_Fight.aHealth.size(); ++i)
	{
		if (m_Fight.mapBadItems[m_Fight.aHealth[i].first]) continue;
		const LTVector& vHere = m_Fight.aHealth[i].second;
		if (FlatDist(vHere, vPos) > (m_Fight.nFloorRetreat ? kFloorRetreatReach : kRetreatReach) || fabsf(vHere.y - vPos.y) > 250.0f) continue;
		// A core dump loses its energy and its health with time (CoreDump::Update): an old one gives nothing.
		bool bHealthLeft = m_Fight.aHealthGives[i] < 0.0f || m_Fight.aHealthGives[i] >= kMinItemHealth;
		bool bEnergyLeft = m_Fight.aEnergyGives[i] < 0.0f || m_Fight.aEnergyGives[i] >= kMinItemHealth;
		if (bFilling && m_Fight.aHealth[i].first == m_Fight.sRetreatTo) { nItem = (int)i; break; }
		if (!(bNeedHealth && bHealthLeft) && !(bNeedEnergy && bEnergyLeft)) continue;
		if (nItem < 0 || m_Fight.aHealth[i].second.Dist(vPos) < m_Fight.aHealth[nItem].second.Dist(vPos)) nItem = (int)i;
	}
	if (m_Fight.nFloorRetreat == 1 && nItem < 0)
	{
		Log(cmd.sId, "info", "no health item in reach for the retreat under the health floor");
		m_Fight.nFloorRetreat = 0;
	}
	if ((bNeedHealth || bNeedEnergy || bFilling) && nItem >= 0)
	{
		if (m_Fight.nFloorRetreat == 1) m_Fight.nFloorRetreat = 2;
		const LTVector& vItem = m_Fight.aHealth[nItem].second;
		if (!m_Fight.bRetreat || m_Fight.sRetreatTo != m_Fight.aHealth[nItem].first)
		{
			m_Fight.bRetreat = true;
			m_Fight.sRetreatTo = m_Fight.aHealth[nItem].first;
			m_Fight.fRetreatStart = fNow;
			m_Fight.fRetreatLimit = 10.0f + FlatDist(vItem, vPos) / kRetreatSpeed;
			m_Fight.bRetreatPathTimed = false;
			m_Fight.fAtItem = -1.0f;
			m_Fight.nRetreatFails = 0;
			m_Fight.nRetreats++;
			m_Fight.nItemHealth = (int)nHealth;
			m_Fight.nItemEnergy = (int)g_pPlayerStats->GetEnergy();
			Log(cmd.sId, "info", Format("health %u of %u, energy %u: retreat to %s at (%.0f %.0f %.0f)", nHealth, nMax, g_pPlayerStats->GetEnergy(), m_Fight.sRetreatTo.c_str(), vItem.x, vItem.y, vItem.z));
			StartMove(cmd.move, vItem, 48.0f, Mover::kVolumes, false, false);
		}
		// The way around a wall is longer than the straight line: the limit follows the first walk path.
		if (!m_Fight.bRetreatPathTimed && cmd.move.eState == Mover::kMoving && !cmd.move.aPoints.empty())
		{
			m_Fight.bRetreatPathTimed = true;
			float fLength = 0.0f;
			LTVector vFrom = vPos;
			for (size_t i = cmd.move.nNext; i < cmd.move.aPoints.size(); ++i)
			{
				fLength += FlatDist(vFrom, cmd.move.aPoints[i].vPos);
				vFrom = cmd.move.aPoints[i].vPos;
			}
			if (HogRetreatTooLong(cmd.sId, m_Fight.sRetreatTo, fLength))
			{
				m_Fight.mapBadItems[m_Fight.sRetreatTo] = true;
				m_Fight.bRetreat = false;
				cmd.move.eState = Mover::kIdle;
				return kRunning;
			}
			const float fLimit = 10.0f + fLength / kRetreatSpeed + (fNow - m_Fight.fRetreatStart);
			if (fLimit > m_Fight.fRetreatLimit)
			{
				Log(cmd.sId, "info", Format("the retreat path to %s is %.0f long: the walk can take %.0f s", m_Fight.sRetreatTo.c_str(), fLength, fLimit));
				m_Fight.fRetreatLimit = fLimit;
			}
		}
		// A core dump on a ledge or behind a blocker: after the time limit or 3 failed walks, the fight goes on without it.
		if (fNow - m_Fight.fRetreatStart > m_Fight.fRetreatLimit || m_Fight.nRetreatFails > 3)
		{
			Log(cmd.sId, "info", "cannot reach " + m_Fight.sRetreatTo + ": the fight goes on");
			m_Fight.mapBadItems[m_Fight.sRetreatTo] = true;
			m_Fight.bRetreat = false;
			cmd.move.eState = Mover::kIdle;
			return kRunning;
		}
		if (FlatDist(vPos, vItem) < 100.0f || vEye.Dist(vItem) < 110.0f)
		{
			if (m_Fight.fAtItem < 0.0f)
			{
				m_Fight.fAtItem = fNow;
				m_Fight.nItemLast = (int)(g_pPlayerStats->GetHealth() + g_pPlayerStats->GetEnergy());
				m_Fight.fItemRise = -100.0f;
			}
			float fAt = fNow - m_Fight.fAtItem;
			// As the use command: the reticle must target the core dump in reach. The model can float over the centre.
			static const float s_afPitch[] = { 0.0f, 0.2f, -0.2f, 0.4f, -0.4f };
			AimAt(vItem);
			CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
			bool bOnItem = pTargetMgr->GetTargetObject() && pTargetMgr->CanActivateTarget();
			if (!bOnItem) SetView(m_fYaw, m_fPitch + s_afPitch[(int)(fAt / 0.15f) % 5]);
			else if (!pTargetMgr->IsTargetInRange()) Hold(COMMAND_ID_FORWARD);
			if (fAt > 3.0f && m_Fight.fItemRise < m_Fight.fAtItem)
			{
				Log(cmd.sId, "info", Format("cannot use %s: health %u of %u", m_Fight.sRetreatTo.c_str(), nHealth, nMax));
				m_Fight.mapBadItems[m_Fight.sRetreatTo] = true;
				m_Fight.bRetreat = false;
				cmd.move.eState = Mover::kIdle;
				return kRunning;
			}
			if (bOnItem && pTargetMgr->IsTargetInRange() && fNow - m_Fight.fActivateTime > 0.4f) m_Fight.fActivateTime = fNow;
			if (fNow - m_Fight.fActivateTime < 0.15f) Hold(COMMAND_ID_ACTIVATE);
			HOBJECT hDownload = g_pTronPlayerMgr ? g_pTronPlayerMgr->GetTronTargetMgr()->GetDownloadTarget() : LTNULL;
			if (bOnItem && pTargetMgr->IsTargetInRange() && hDownload && hDownload == pTargetMgr->GetTargetObject()) Hold(COMMAND_ID_ACTIVATE);
		}
		else if (bFaceLock)
		{
			m_Fight.bBlockNow = true;
			m_Fight.vBlockAt = pLockedDisc->vPos;
			Hold(COMMAND_ID_DEFEND);
		}
		else
		{
			Mover::State eMove = UpdateMove(cmd.move);
			if (eMove == Mover::kFailed || eMove == Mover::kArrived) {
				m_Fight.nRetreatFails++;
				// m03-01 r17: the planner found no path to PatchRoutine04, 176 away on the same floor (the start is off the AI volumes).
				bool bStraight = FlatDist(vPos, vItem) < kRetreatStraight && fabsf(vItem.y - vPos.y) < 120.0f;
				if (bStraight) Log(cmd.sId, "info", Format("no walk path to %s at %.0f: walk straight to it", m_Fight.sRetreatTo.c_str(), FlatDist(vPos, vItem)));
				StartMove(cmd.move, vItem, 48.0f, bStraight ? Mover::kStraight : Mover::kVolumes, false, false);
			}
		}
		if (bDiscReady && !bBlock && (bDiscThreat || m_bClassic)) Hold(COMMAND_ID_DEFEND);
		sResult = Format("retreating to %s, health %u of %u", m_Fight.sRetreatTo.c_str(), nHealth, nMax);
		return kRunning;
	}
	if (m_Fight.bRetreat)
	{
		if (m_Fight.fAtItem >= 0.0f) Log(cmd.sId, "info", Format("leave %s: health %d -> %u of %u, energy %d -> %u", m_Fight.sRetreatTo.c_str(), m_Fight.nItemHealth, nHealth, nMax, m_Fight.nItemEnergy, g_pPlayerStats->GetEnergy()));
		m_Fight.bRetreat = false;
		cmd.move.eState = Mover::kIdle;
	}

	if (fNow - cmd.fValue >= 2.0f)
	{
		cmd.fValue = fNow;
		Log(cmd.sId, "info", Format("fight at (%.0f %.0f %.0f): health %u of %u, %d enemies on the server (%d can shoot), %d in the line of fire, %d projectiles, %u core dumps, %u cover nodes", vPos.x, vPos.y - vDims.y, vPos.z, nHealth, nMax,
			nServerEnemies, nShooters, hBest ? 1 : 0, (int)m_Fight.aProjectiles.size(), (unsigned)m_Fight.aHealth.size(), (unsigned)m_Fight.aCover.size()));
	}
	// Under fire at low health without a core dump, or under fire with no line of fire back (an area weapon over a ledge):
	// hide at a near cover node that no AI sees, for a few seconds.
	// A Finder hits each 0.75 s: with no line back to it, the cover comes sooner than for an AI.
	bool bNoLineBack = (nShooters > 0 || bFinderSees) && !hBest && !bFinderTarget && fNow - m_Fight.fLastTarget > (nShooters > 0 ? kNoLineCover : kNoLineFinderCover);
	// Only the disc destroys a Finder: without it, a Finder that hits sends the player to cover, also while an IC is the target.
	bool bFinderHits = !HasDisc() && fNow - m_Fight.fLastFinderHit < kNoLineFinderCover;
	if (!m_Fight.bNoCover && fNow >= m_Fight.fCoverUntil && fNow - m_Fight.fCoverUntil > 3.0f && HogWithdraw(cmd.sId, vPos, vPos.y - vDims.y)) StartMove(cmd.move, m_Fight.vCover, 32.0f, Mover::kVolumes, false, true);
	HogWithdrawEnds(cmd.sId, hBest != LTNULL);
	if (!m_Fight.bNoCover && fNow >= m_Fight.fCoverUntil && (fHealth < fRetreat || bNoLineBack || bFinderHits || HogWantsCover(cmd.sId)) && (nShooters > 0 || bFinderSees || bFinderHits) && !m_Fight.aCover.empty())
	{
		size_t nCover = 0;
		for (size_t i = 1; i < m_Fight.aCover.size(); ++i)
		{
			if (m_Fight.aCover[i].Dist(vPos) < m_Fight.aCover[nCover].Dist(vPos)) nCover = i;
		}
		if (m_Fight.aCover[nCover].Dist(vPos) < kCoverReach && fNow - m_Fight.fCoverUntil > 3.0f)
		{
			m_Fight.vCover = m_Fight.aCover[nCover];
			m_Fight.fCoverUntil = fNow + 5.0f;
			m_Fight.nRetreats++;
			Log(cmd.sId, "info", Format("health %u of %u%s: take cover at (%.0f %.0f %.0f)", nHealth, nMax, fHealth < fRetreat ? "" : bFinderHits ? ", a Finder hits and the player has no disc" : ", no line of fire back", m_Fight.vCover.x, m_Fight.vCover.y, m_Fight.vCover.z));
			StartMove(cmd.move, m_Fight.vCover, 24.0f, Mover::kVolumes, false, true);
		}
	}
	UpdatePeek(cmd);
	if (fNow < m_Fight.fCoverUntil)
	{
		Mover::State eMove = cmd.move.eState == Mover::kArrived || bFaceLock ? cmd.move.eState : UpdateMove(cmd.move);
		if (m_Fight.bPeek && !m_Fight.bPeekHidden && eMove == Mover::kArrived) m_Fight.fCoverUntil = fNow;
		if (bFaceLock)
		{
			m_Fight.bBlockNow = true;
			m_Fight.vBlockAt = pLockedDisc->vPos;
			Hold(COMMAND_ID_DEFEND);
		}
		if (eMove == Mover::kFailed) m_Fight.fCoverUntil = fNow;
		if (eMove == Mover::kArrived) Hold(COMMAND_ID_DUCK);
		if (bDiscReady && !bBlock && (bDiscThreat || m_bClassic)) Hold(COMMAND_ID_DEFEND);
		sResult = "taking cover";
		return kRunning;
	}

	// A security rezzer brings new ICs until the player disables it (SecRezzer::HandleActivate): the fight goes to the
	// nearest one that the player can disable and uses it, as the use command does.
	const Rezzer* pRezzer = LTNULL;
	for (size_t i = 0; i < m_Fight.aRezzers.size() && bRezzers; ++i)
	{
		const Rezzer& r = m_Fight.aRezzers[i];
		if (r.bDisabled || m_Fight.mapBadItems[r.sName] || FlatDist(r.vPos, vPos) > kRezzerReach || fabsf(r.vPos.y - vPos.y) > 250.0f) continue;
		if (!r.bCanDisable && r.sName != m_Fight.sRezzerTo) continue;
		if (!pRezzer || r.vPos.Dist(vPos) < pRezzer->vPos.Dist(vPos)) pRezzer = &r;
	}
	if (!pRezzer && !m_Fight.sRezzerTo.empty())
	{
		bool bDone = false;
		for (size_t i = 0; i < m_Fight.aRezzers.size(); ++i) bDone = bDone || (m_Fight.aRezzers[i].sName == m_Fight.sRezzerTo && m_Fight.aRezzers[i].bDisabled);
		if (bDone)
		{
			m_Fight.nRezzers++;
			Log(cmd.sId, "info", "disabled " + m_Fight.sRezzerTo);
		}
		m_Fight.sRezzerTo.clear();
		cmd.move.eState = Mover::kIdle;
	}
	if (pRezzer)
	{
		if (m_Fight.sRezzerTo != pRezzer->sName)
		{
			m_Fight.sRezzerTo = pRezzer->sName;
			m_Fight.fRezzerStart = fNow;
			m_Fight.fAtRezzer = -1.0f;
			Log(cmd.sId, "info", Format("disable %s at (%.0f %.0f %.0f)", pRezzer->sName.c_str(), pRezzer->vPos.x, pRezzer->vPos.y, pRezzer->vPos.z));
			StartMove(cmd.move, pRezzer->vPos, 64.0f, Mover::kVolumes, false, false);
		}
		if (fNow - m_Fight.fRezzerStart > 20.0f)
		{
			Log(cmd.sId, "info", "cannot disable " + m_Fight.sRezzerTo + ": the fight goes on");
			m_Fight.mapBadItems[m_Fight.sRezzerTo] = true;
			m_Fight.sRezzerTo.clear();
			cmd.move.eState = Mover::kIdle;
			return kRunning;
		}
		if (FlatDist(vPos, pRezzer->vPos) < 110.0f || vEye.Dist(pRezzer->vPos) < 120.0f)
		{
			if (m_Fight.fAtRezzer < 0.0f) m_Fight.fAtRezzer = fNow;
			float fAt = fNow - m_Fight.fAtRezzer;
			static const float s_afPitch[] = { 0.0f, 0.2f, -0.2f, 0.4f, -0.4f };
			AimAt(pRezzer->vPos);
			CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
			bool bOnRezzer = pTargetMgr->GetTargetObject() && pTargetMgr->CanActivateTarget();
			if (!bOnRezzer) SetView(m_fYaw, m_fPitch + s_afPitch[(int)(fAt / 0.15f) % 5]);
			else if (!pTargetMgr->IsTargetInRange()) Hold(COMMAND_ID_FORWARD);
			if (bOnRezzer && pTargetMgr->IsTargetInRange() && fNow - m_Fight.fActivateTime > 0.4f) m_Fight.fActivateTime = fNow;
			if (fNow - m_Fight.fActivateTime < 0.15f) Hold(COMMAND_ID_ACTIVATE);
			// The rezzer takes an activation only while it is idle: between two spawns the bot waits next to it.
		}
		else
		{
			Mover::State eMove = UpdateMove(cmd.move);
			if (eMove == Mover::kFailed || eMove == Mover::kArrived) StartMove(cmd.move, pRezzer->vPos, 64.0f, Mover::kVolumes, false, false);
		}
		if (bDiscReady && !bBlock && (bDiscThreat || m_bClassic)) Hold(COMMAND_ID_DEFEND);
		sResult = "disabling " + m_Fight.sRezzerTo + ", " + sCounts;
		return kRunning;
	}

	if (hBest || bFinderTarget)
	{
		m_Fight.fLastSeen = fNow;
		cmd.fStageTime = fNow;
		float fThrowGap = fHealth < 0.6f && nShooters > 0 ? 1.2f : 0.6f;
		bool bThrowNow = pDisc && !bBlock && bDiscReady && !ThrowPending(pDisc) && fNow - m_Fight.fLastShot > fThrowGap;
		// An IC throws its disc and must wait for it to come back. The held block stops a disc that comes from the front
		// (CTronPlayerObj::GetDefensePercentage). So the bot throws while the discs of the ICs that can hit it fly.
		int nReadyDiscs = 0, nDiscShooters = 0;
		for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
		{
			const ThreatInfo& e = m_Fight.aEnemies[t];
			if (!e.bCanShoot || !Contains(e.sWeapon, "disc") || e.fDist > fRadius) continue;
			nDiscShooters++;
			bool bFlying = false;
			for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i) bFlying = bFlying || m_Fight.aProjectiles[i].sFirer == e.sName;
			if (!bFlying) nReadyDiscs++;
		}
		// With many ICs one of them nearly always holds its disc: the wait gets shorter, or the bot would not throw.
		float fMaxWait = nDiscShooters > 2 ? kMaxThrowWait * 0.5f : kMaxThrowWait;
		if (bThrowNow && nReadyDiscs > 0 && fNow - m_Fight.fLastShot < fMaxWait)
		{
			bThrowNow = false;
			if (fNow - m_Fight.fLastShot > fThrowGap && fNow - m_Fight.fLastWait > 1.0f)
			{
				m_Fight.nWaits++;
				m_Fight.fLastWait = fNow;
			}
		}
		if (bThrowNow && !m_bClassic && !bRezzerTarget && pBestThreat && pBestThreat->bTargetsPlayer && BlocksDisc(*pBestThreat) && fNow - m_Fight.fLastShot < kMaxClipHold)
		{
			bThrowNow = false;
			if (fNow - m_Fight.fLastClipHold > 1.0f)
			{
				m_Fight.nClipHolds++;
				m_Fight.fLastClipHold = fNow;
			}
		}
		// The disc flies as a point from the eye (CProjectile, FLAG_POINTCOLLIDE): the server tests that line before the
		// throw. If it is not clear, the strafe goes to a side with a clear line, and the throw waits.
		bool bLineBlocked = false;
		if (pDisc && !bRezzerTarget && !m_bClassic)
		{
			UpdateFireLine(vEye, vBestAim);
			// The disc leaves the hand at the release, 0.15 to 0.35 s after the press: a strafe moves the eye to one side by then.
			LTVector vMove = g_pPlayerMgr->GetMoveMgr()->GetVelocity();
			float fRelease = m_Fight.nReleases > 0 ? m_Fight.fReleaseSum / (float)m_Fight.nReleases : 0.25f;
			float fSideMove = vMove.Dot(m_Fight.vLineSide) * fRelease;
			int nMoveSide = fSideMove > kLineStep * 0.4f ? 1 : (fSideMove < -kLineStep * 0.4f ? 2 : 0);
			bLineBlocked = fNow - m_Fight.fLineTime < 0.4f && m_Fight.vLineAim.Dist(vBestAim) < 64.0f && (m_Fight.anLine[0] != 0 || (nMoveSide && m_Fight.anLine[nMoveSide] != 0));
			if (!bLineBlocked) m_Fight.fLineHeldSince = -1.0f;
			else
			{
				if (m_Fight.fLineHeldSince < 0.0f) m_Fight.fLineHeldSince = fNow;
				int nClearSide = m_Fight.anLine[1] == 0 && m_Fight.anLine[2] != 0 ? 1 : (m_Fight.anLine[2] == 0 && m_Fight.anLine[1] != 0 ? -1 : 0);
				if (nClearSide != 0)
				{
					m_Fight.nDodgeSide = nClearSide;
					m_Fight.fDodgeUntil = LTMAX(m_Fight.fDodgeUntil, fNow);
				}
				if (bThrowNow && fNow - m_Fight.fLineHeldSince < kLineHoldMax)
				{
					bThrowNow = false;
					if (fNow - m_Fight.fLastLineHeld > 1.0f)
					{
						m_Fight.nLineHeld++;
						m_Fight.fLastLineHeld = fNow;
						Log(cmd.sId, "info", Format("hold the throw, the line is not clear (%s), clear side %d", m_Fight.sLineWhat.c_str(), nClearSide));
					}
				}
			}
		}
		// The weapon writes the throw after the move of the next frame: aim from the eye of that time. At 12 fps a strafe
		// moves the eye 25 units in one frame, enough to hit an arm in place of the head.
		LTVector vAimFrom = vEye;
		if (pDisc && (bThrowNow || ThrowPending(pDisc))) vAimFrom += g_pPlayerMgr->GetMoveMgr()->GetVelocity() * g_pLTClient->GetFrameTime();
		SetView(Yaw(vBestAim - vAimFrom), Pitch(vBestAim - vAimFrom));
		m_Fight.fThrowYaw = m_fYaw;
		m_Fight.fThrowPitch = m_fPitch;
		// An AI shuffles aside when the player faces it within 18 degrees (CAIBrain::CharacterIsAimingAtMe, every
		// DodgeVectorCheckTime). Between two throws, the view stays off the target; it turns to the target for the throw.
		bool bReleasing = pDisc && fNow - m_Fight.fLastShot < 1.0f && !DiscState::IsAway(pDisc);
		float fGunGap = pWeaponData ? LTMAX((float)pWeaponData->m_nFireDelay / 1000.0f, 0.35f) : 0.35f;
		bool bGun = !pDisc && fWeaponRange >= kFightDistance;
		// The shield rule spends energy on each shot: the view stays on the target, and the key stays down longer.
		float fGunHold = m_Fight.bShieldWeapon ? kShieldShotHold : 0.1f;
		if (m_Fight.bShieldWeapon) fGunGap = LTMAX(fGunGap, 2.0f * kShieldShotHold);
		bool bGunAim = bGun && (m_Fight.bShieldWeapon || fNow - m_Fight.fLastShot > fGunGap - 0.1f || fNow - m_Fight.fLastShot < fGunHold);
		// A Finder does not dodge, and the turn back to it before a throw costs aim: the view stays on a Finder.
		if (((pDisc && !bThrowNow && !bReleasing) || (bGun && !bGunAim)) && !bFinderTarget) SetView(m_fYaw + kOffAim * (float)m_Fight.nDodgeSide, m_fPitch);
		// The held block stops a disc only from the front half (OrientationMaxZone 90 degrees). Between two throws the view
		// faces the middle of the ICs that throw discs at the player. If they spread wider than the front, the bot backs away
		// from them: from farther, they take a smaller angle.
		bool bSpread = false;
		if (pDisc && !bThrowNow && !bReleasing)
		{
			std::vector<float> aYaws;
			for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
			{
				const ThreatInfo& e = m_Fight.aEnemies[t];
				if (!e.bCanShoot || !Contains(e.sWeapon, "disc") || e.fDist > fRadius) continue;
				LTVector vTo = e.vPos - vPos;
				vTo.y = 0.0f;
				if (vTo.MagSqr() < 1.0f) continue;
				aYaws.push_back(Yaw(vTo));
			}
			if (!aYaws.empty())
			{
				std::sort(aYaws.begin(), aYaws.end());
				// The smallest arc that holds every shooter: the largest gap between two yaws is outside it.
				size_t nGap = aYaws.size() - 1;
				float fGap = aYaws[0] + MATH_CIRCLE - aYaws.back();
				for (size_t i = 0; i + 1 < aYaws.size(); ++i)
				{
					if (aYaws[i + 1] - aYaws[i] > fGap)
					{
						fGap = aYaws[i + 1] - aYaws[i];
						nGap = i;
					}
				}
				float fArc = MATH_CIRCLE - fGap;
				float fMiddle = aYaws[(nGap + 1) % aYaws.size()] + fArc * 0.5f;
				SetView(fMiddle, m_fPitch);
				bSpread = fArc > kBlockArc;
			}
		}
		float fDist = vEye.Dist(vBestAim);
		// A short-range weapon (the PRod, range 130) fires while held and drains energy each second: walk in, and hold the
		// key only near the target and over the energy reserve.
		if (!pDisc && fWeaponRange > 0.0f && fWeaponRange < kFightDistance)
		{
			bool bOverReserve = (float)g_pPlayerStats->GetEnergy() > m_fEnergyReserve;
			if (!bOverReserve && !m_Fight.bReserveLogged)
			{
				m_Fight.bReserveLogged = true;
				Log(cmd.sId, "info", Format("energy %u: the reserve of %.0f stops the fire", g_pPlayerStats->GetEnergy(), m_fEnergyReserve));
			}
			if (fDist > fWeaponRange * 0.7f) Hold(COMMAND_ID_FORWARD);
			if (fDist <= fWeaponRange * 1.2f && bOverReserve) Hold(COMMAND_ID_FIRING);
			DodgeFireCone(cmd.sId, vPos, fRadius);
			sResult = Format("fighting at close range, %d enemies hidden", nHidden);
			return kRunning;
		}
		// Keep out of the reach of a launcher (its splash) and of the melee, and inside the range of the weapon.
		float fKeepMin = kFightDistance;
		float fAreaKeep = AreaKeepDistance(pBestThreat, vDims.x);
		fKeepMin = LTMAX(fKeepMin, fAreaKeep);
		if (pBestThreat && pBestThreat->nAIWeaponType == kAIWeaponMelee) fKeepMin = LTMAX(fKeepMin, pBestThreat->fMeleeMax + 250.0f);
		float fKeepMax = LTMIN(fWeaponRange > 0.0f ? fWeaponRange * 0.8f : 900.0f, 900.0f);
		// A disc from near gives the AI less time to move out of its way.
		if (pDisc) fKeepMax = LTMIN(fKeepMax, LTMAX(420.0f, fAreaKeep + 200.0f));
		if (fKeepMax < fKeepMin + 100.0f) fKeepMax = fKeepMin + 100.0f;
		// Out of range with no floor on the straight line: the AI path goes there while the disc flies (the AIs move to
		// their AttackRangedRange on their path). The walk turns the back to the enemies: only when no IC disc can hit the player.
		LTVector vToTarget = vBestAim - vPos;
		vToTarget.y = 0.0f;
		float fFlatDist = vToTarget.Mag();
		bool bFar = hBest && pDisc && nDiscShooters == 0 && fFlatDist > fKeepMax + 150.0f && fNow >= m_Fight.fApproachUntil;
		if (bFar && !bThrowNow && !bReleasing && !bBlock && !bDodging && !HasFloorAhead(vToTarget / fFlatDist, 64.0f, 120.0f))
		{
			LTVector vGoal;
			g_pLTClient->GetObjectPos(hBest, &vGoal);
			if (cmd.move.eState == Mover::kIdle || cmd.move.eState == Mover::kFailed || cmd.move.eState == Mover::kArrived || cmd.move.vGoal.Dist(vGoal) > 200.0f)
			{
				StartMove(cmd.move, vGoal, fKeepMax, Mover::kVolumes, false, false);
			}
			Mover::State eMove = UpdateMove(cmd.move);
			if (eMove == Mover::kFailed || eMove == Mover::kArrived)
			{
				cmd.move.eState = Mover::kIdle;
				m_Fight.fApproachUntil = fNow + 3.0f;
			}
			sResult = Format("approaching from %.0f, %s", fFlatDist, sCounts.c_str());
			return kRunning;
		}
		cmd.move.eState = Mover::kIdle;
		float fBack = m_fYaw + MATH_PI;
		LTVector vFwd(sinf(m_fYaw), 0.0f, cosf(m_fYaw));
		if ((bSpread || FlatDist(vPos, vBestAim) < fKeepMin) && HasFloorAhead(LTVector(sinf(fBack), 0.0f, cosf(fBack))) && InLeash(LTVector(sinf(fBack), 0.0f, cosf(fBack)))) Hold(COMMAND_ID_REVERSE);
		// A step moves the eye at the release: the bot stands still to throw at a Finder.
		else if (FlatDist(vPos, vBestAim) > fKeepMax && HasFloorAhead(vFwd) && !bFinderTarget) Hold(COMMAND_ID_FORWARD);
		// The AIs strafe when a target aims at them (DodgeVector): the bot does the same against an enemy that can shoot it.
		if (bDodging || bLineBlocked || (pBestThreat && pBestThreat->bCanShoot) || nShooters > 0)
		{
			// The AIs aim at the place of the player, without a lead: a long strafe in one direction makes them miss. A turn
			// at a regular time brings the player back to the place they aimed at.
			if (!bDodging && fNow > m_Fight.fDodgeUntil + m_Fight.fStrafeFor)
			{
				m_Fight.nDodgeSide = -m_Fight.nDodgeSide;
				m_Fight.fDodgeUntil = fNow;
				m_Fight.fStrafeFor = GetRandom(1.6f, 2.6f);
			}
			float fSide = m_fYaw + (m_Fight.nDodgeSide < 0 ? -MATH_HALFPI : MATH_HALFPI);
			if (HasFloorAhead(LTVector(sinf(fSide), 0.0f, cosf(fSide))) && InLeash(LTVector(sinf(fSide), 0.0f, cosf(fSide))) && !WallBeside(LTVector(sinf(fSide), 0.0f, cosf(fSide)))) Hold(m_Fight.nDodgeSide < 0 ? COMMAND_ID_STRAFE_LEFT : COMMAND_ID_STRAFE_RIGHT);
			else m_Fight.nDodgeSide = -m_Fight.nDodgeSide;
		}
		if (!bBlock) DodgeFireCone(cmd.sId, vPos, fRadius);
		if (!bBlock && !bSwitching)
		{
			if (pDisc)
			{
				// A disc flies at each press. Between two throws, the disc in the hand blocks the shots of the enemies.
				if (fNow - m_Fight.fLastShot < 0.2f) { if (ThrowPending(pDisc) && !DiscState::IsLeaving(pDisc)) Hold(COMMAND_ID_FIRING); }
				else if (bThrowNow)
				{
					m_Fight.fLastShot = fNow;
					m_Fight.fPressTime = fNow;
					m_Fight.nImpactsAtPress = DiscImpacts();
					m_Fight.fShotDist = vBestAim.Dist(vEye);
					m_Fight.nShots++;
					if (m_Fight.mapHeadAim.count(m_Fight.hTarget) && m_Fight.mapHeadAim[m_Fight.hTarget]) m_Fight.nHeadShots++;
					if (bFinderTarget)
					{
						m_Fight.nFinderShots++;
						m_Fight.sFinderShot = m_Fight.sFinderAim;
						m_Fight.vFinderShotFrom = vEye;
					}
					if (pBestThreat && pBestThreat->nClass == kWeaponDisc) Log(cmd.sId, "info", Format("throw at %s: clip %d, block %d", pBestThreat->sName.c_str(), pBestThreat->nClip, pBestThreat->bDefending ? 1 : 0));
					Hold(COMMAND_ID_FIRING);
				}
				else if (bDiscReady && (bDiscThreat || (m_bClassic && nShooters > 0))) Hold(COMMAND_ID_DEFEND);
			}
			else if (fNow - m_Fight.fLastShot < fGunHold)
			{
				Hold(COMMAND_ID_FIRING);
			}
			else if (fNow - m_Fight.fLastShot > fGunGap && !ShieldShotHeld(cmd.sId, pBestThreat))
			{
				m_Fight.fLastShot = fNow;
				m_Fight.nShots++;
				if (m_Fight.bShieldWeapon) m_Fight.nShieldShots++;
				Hold(COMMAND_ID_FIRING);
			}
		}
		sResult = Format("fighting %sat %.0f, %d enemies hidden, %s", bRezzerTarget ? "a rezzer " : "", fDist, nHidden, sCounts.c_str());
		return kRunning;
	}

	// The client lists only the characters near it. The server lists each hostile AI: walk to the nearest one.
	const ThreatInfo* pChase = bChase ? pNearest : LTNULL;
	if (!bChase && m_Fight.fShooterChaseUntil > fNow)
	{
		for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
		{
			if (m_Fight.aEnemies[t].sName == m_Fight.sShooterChase) pChase = &m_Fight.aEnemies[t];
		}
		if (!pChase)
		{
			Log(cmd.sId, "info", Format("%s is gone: the walk to it ends", m_Fight.sShooterChase.c_str()));
			m_Fight.fShooterChaseUntil = -100.0f;
		}
	}
	if (pChase && fNow >= m_Fight.fNoChaseUntil)
	{
		if (cmd.move.eState == Mover::kIdle || cmd.move.eState == Mover::kFailed || cmd.move.eState == Mover::kArrived
			|| cmd.move.vGoal.Dist(pChase->vPos) > 200.0f)
		{
			StartMove(cmd.move, pChase->vPos, 150.0f, Mover::kVolumes, false, false);
		}
		Mover::State eChase = UpdateMove(cmd.move);
		if (eChase == Mover::kFailed)
		{
			Log(cmd.sId, "info", "no path to the enemy: wait 3 s");
			cmd.move.eState = Mover::kIdle;
			m_Fight.fNoChaseUntil = fNow + 3.0f;
		}
		else if (eChase == Mover::kArrived)
		{
			// An enemy in the arrival radius that is still no target: a new walk arrives at once, in each frame (m02-02 c2:
			// 32 s next to an IC 59 away).
			cmd.move.eState = Mover::kIdle;
			m_Fight.fNoChaseUntil = fNow + 3.0f;
			if (!bChase)
			{
				// A fight without chase only walked to it for a line of fire: no other place gives one.
				m_Fight.fShooterChaseUntil = -100.0f;
				sResult = Format("no target: at %.0f from %s and no line of fire, the fight ends (%s)", pChase->fDist, pChase->sName.c_str(), sCounts.c_str());
				return kOk;
			}
			Log(cmd.sId, "info", Format("at %.0f from %s and no line of fire: the walk to it ends, wait 3 s", pChase->fDist, pChase->sName.c_str()));
		}
		if (bDiscReady && !bBlock && (bDiscThreat || m_bClassic)) Hold(COMMAND_ID_DEFEND);
		cmd.fStageTime = fNow;
		sResult = Format("chasing, %d enemies on the server", nServerEnemies);
		return kRunning;
	}
	if (m_Fight.bThreatAnswer && fNow - m_Fight.fLastSeen > 2.5f)
	{
		sResult = Format("no enemy left within %.0f (%d hidden, %d on the server; %s)", fRadius, nHidden, nServerEnemies, sCounts.c_str());
		return kOk;
	}
	return kRunning;
}

float CTestBot::AreaKeepDistance(const ThreatInfo* pThreat, float fPlayerRadius) const
{
	if (!pThreat || pThreat->nAreaRadius <= 0 || pThreat->nProjectileSpeed <= 0) return 0.0f;
	float fRun = g_pPlayerMgr->GetMoveMgr()->GetMaxVelMag();
	if (fRun < 1.0f) return 0.0f;
	// The threats come 5 times a second: the bot sees a projectile up to 0.2 s after the shot.
	float fFlight = ((float)pThreat->nAreaRadius + fPlayerRadius) / fRun + 0.2f;
	return LTMIN((float)pThreat->nProjectileSpeed * fFlight, m_fAreaKeepMax);
}

std::string CTestBot::FightCounts() const
{
	std::string sLostTo;
	for (std::map<std::string, float>::const_iterator it = m_Fight.mapDamageByWeapon.begin(); it != m_Fight.mapDamageByWeapon.end(); ++it) sLostTo += Format("%s%s %.0f", sLostTo.empty() ? "" : " ", it->first.c_str(), it->second);
	float fRelease = m_Fight.nReleases ? m_Fight.fReleaseSum / (float)m_Fight.nReleases : 0.0f;
	float fAimError = m_Fight.nReleases ? m_Fight.fAimErrorSum / (float)m_Fight.nReleases : 0.0f;
	return Format("%d target changes, %d shots, %d hits, %.0f damage dealt, %.0f health lost, %.0f s, release %.2f s, aim error %.0f, "
		"%d waits, %d holds for a ready block, %d blocks, %d dodges, %d retreats, %d rezzers disabled, %d cone dodges, %d ball escapes, %d disc impacts: %d wall, %d enemy (%d blocked), %d other character, %d releases, %d throws held for the line, %d lock blocks, %d throws at a Finder, %d recalls, health lost to: %s, %d throws at the head, %d shield shots", m_Fight.nTargetChanges, m_Fight.nShots, m_Fight.nHits, m_Fight.fDamageDealt,
		m_Fight.fHealthLost, Now() - m_Fight.fStartTime, fRelease, fAimError, m_Fight.nWaits, m_Fight.nClipHolds, m_Fight.nBlocks, m_Fight.nDodges, m_Fight.nRetreats, m_Fight.nRezzers, m_Fight.nConeDodges, m_Fight.nBallEscapes,
		m_Fight.aImpacts[0] - m_Fight.aImpactBase[0], m_Fight.aImpacts[1] - m_Fight.aImpactBase[1], m_Fight.aImpacts[2] - m_Fight.aImpactBase[2], m_Fight.aImpacts[5] - m_Fight.aImpactBase[5], m_Fight.aImpacts[3] - m_Fight.aImpactBase[3], m_Fight.nReleases, m_Fight.nLineHeld, m_Fight.nLockBlocks, m_Fight.nFinderShots, m_Fight.nRecalls, sLostTo.empty() ? "-" : sLostTo.c_str(), m_Fight.nHeadShots, m_Fight.nShieldShots) + LeanCounts();
}

std::string CTestBot::ClipText(const std::string& sName) const
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		if (m_Fight.aEnemies[i].sName == sName) return Format(" (clip %d, block %d)", m_Fight.aEnemies[i].nClip, m_Fight.aEnemies[i].bDefending ? 1 : 0);
	}
	return std::string();
}

int CTestBot::DiscImpacts() const
{
	return m_Fight.aImpacts[1] + m_Fight.aImpacts[2] + m_Fight.aImpacts[3] + m_Fight.aImpacts[4];
}

bool CTestBot::BlocksDisc(const ThreatInfo& t) const
{
	if (t.nClass != kWeaponDisc) return false;
	if (t.nClip > 0 || t.bDefending) return true;
	// The disc of the IC is out. The IC blocks the disc of the player if it catches its own disc first.
	float fRelease = m_Fight.nReleases > 0 ? m_Fight.fReleaseSum / (float)m_Fight.nReleases : 0.35f;
	float fArrival = fRelease + t.fDist / kPlayerDiscSpeed + 0.1f;
	for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i)
	{
		const Projectile& p = m_Fight.aProjectiles[i];
		if (p.sFirer != t.sName) continue;
		LTVector vFromAI = p.vPos - t.vPos;
		float fBack = vFromAI.Mag() / LTMAX(p.vVel.Mag(), 1000.0f);
		if (p.vVel.Dot(vFromAI) > 0.0f) fBack *= 2.0f;
		return fBack < fArrival;
	}
	return false;
}

const CTestBot::ThreatInfo* CTestBot::ThreatOf(HOBJECT hObj) const
{
	LTVector vChar;
	g_pLTClient->GetObjectPos(hObj, &vChar);
	const ThreatInfo* pThreat = LTNULL;
	for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
	{
		float fDist = m_Fight.aEnemies[t].vPos.Dist(vChar);
		if (fDist < 96.0f && (!pThreat || fDist < pThreat->vPos.Dist(vChar))) pThreat = &m_Fight.aEnemies[t];
	}
	return pThreat;
}

std::string CTestBot::DescribeWeapons() const
{
	std::string s;
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i)) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (!w) continue;
		s += Format("%sweapon=%s range=%d fireDelay=%u", s.empty() ? "" : "; ", w->szName, w->nRange, w->m_nFireDelay);
		if (pAmmo)
		{
			s += Format(" ammo=%s damage=%d area=%d/%d speed=%d energy=%.1f-%.1f", pAmmo->szName, pAmmo->nInstDamage, pAmmo->nAreaDamage,
				pAmmo->nAreaDamageRadius, pAmmo->pProjectileFX ? pAmmo->pProjectileFX->nVelocity : 0, pAmmo->fEnergyRequiredMin, pAmmo->fEnergyRequiredMax);
		}
	}
	return s;
}

int CTestBot::ChooseWeapon(float fDist, bool bThreat) const
{
	// The disc costs no energy. An energy weapon serves against an enemy that can shoot the player, while the energy
	// stays over the reserve: the one with the most damage for each point of energy.
	int nFree = -1, nEnergy = -1;
	float fBestFree = 0.0f, fBestEnergy = 0.0f;
	float fEnergy = (float)g_pPlayerStats->GetEnergy();
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i) || !g_pPlayerMgr->GetClientWeaponMgr()->CanChangeToWeapon((uint8)i)) continue;
		std::map<int, bool>::const_iterator itBad = m_Fight.mapBadWeapons.find(i);
		if (itBad != m_Fight.mapBadWeapons.end() && itBad->second) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (!w || !pAmmo || pAmmo->nInstDamage + pAmmo->nAreaDamage <= 0 || (float)w->nRange < fDist) continue;
		float fDamage = (float)(pAmmo->nInstDamage + pAmmo->nAreaDamage);
		float fCost = ShotEnergy(i);
		if (fCost <= 0.0f)
		{
			if (nFree < 0 || fDamage > fBestFree)
			{
				nFree = i;
				fBestFree = fDamage;
			}
		}
		else if (bThreat && fEnergy - 2.0f * fCost >= m_fEnergyReserve && w->m_nFireDelay > 0 && (nEnergy < 0 || fDamage / fCost > fBestEnergy))
		{
			nEnergy = i;
			fBestEnergy = fDamage / fCost;
		}
	}
	return nEnergy >= 0 ? nEnergy : nFree;
}

bool CTestBot::IsShieldIC(const ThreatInfo& t) const
{
	// The weapon set ShieldWeapons of the template IC_Shield: RiotShield (melee) and the ICShieldDisc launchers.
	return Contains(t.sWeapon, "ICShieldDisc") || Contains(t.sWeapon, "RiotShield");
}

static const float kDefendNear = 1200.0f;

void CTestBot::LogDefendScan(const std::string& sId)
{
	const DefendData& d = m_Defend;
	if (!d.bScan) return;
	for (int nNear = 0; nNear < 2; ++nNear)
	{
		const std::vector<int>& aSeen = nNear ? d.aSpotNear : d.aSpotSeen;
		std::vector<std::pair<int, size_t> > aRank;
		for (size_t s = 0; s < d.aSpots.size(); ++s) aRank.push_back(std::make_pair(-aSeen[s], s));
		std::sort(aRank.begin(), aRank.end());
		std::string sTop;
		for (size_t r = 0; r < aRank.size() && r < 8; ++r)
		{
			const LTVector& v = d.aSpots[aRank[r].second];
			sTop += Format("%s(%.0f %.0f %.0f) %d", r ? ", " : "", v.x, v.y, v.z, -aRank[r].first);
		}
		Log(sId, "info", Format("scan: the %s of the best points in %d scans: %s", nNear ? Format("sights of the enemies within %.0f of the point", kDefendNear).c_str() : "enemy sights", d.nScans, sTop.c_str()));
	}
}

HOBJECT CTestBot::DefendTarget(const LTVector& vNode, float& fNodeDist) const
{
	// The enemy that is nearest to the defended point and in the line of fire of the player.
	HOBJECT hBest = LTNULL;
	fNodeDist = -1.0f;
	LTVector vEye = GetEyePos();
	CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
	for (int i = 0; pList && i < pList->GetSize(); ++i)
	{
		CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
		if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD || DefendSkips(pChar)) continue;
		HOBJECT hObj = pChar->GetServerObj();
		if (!hObj) continue;
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		if (!(dwFlags & FLAG_VISIBLE)) continue;
		LTVector vPos, vDims;
		g_pLTClient->GetObjectPos(hObj, &vPos);
		g_pPhysicsLT->GetObjectDims(hObj, &vDims);
		float fDist = FlatDist(vPos, vNode);
		if (fNodeDist < 0.0f || fDist < fNodeDist) fNodeDist = fDist;
		if (!HasLineOfFire(vEye, vPos, hObj) && !HasLineOfFire(vEye, vPos + LTVector(0.0f, vDims.y * 0.3f, 0.0f), hObj)) continue;
		if (hBest)
		{
			LTVector vBest;
			g_pLTClient->GetObjectPos(hBest, &vBest);
			if (FlatDist(vBest, vNode) <= fDist) continue;
		}
		hBest = hObj;
	}
	return hBest;
}

CTestBot::Status CTestBot::UpdateDefend(Command& cmd, std::string& sResult)
{
	// defend <x> <y> <z> [patch <x> <y> <z>] [for <s>]: the player stays in place and shoots the enemy nearest to the
	// point with a vector weapon (no projectile: no lead, no block). The m04-03 waves run to a node and fail the mission there.
	const std::vector<std::string>& a = cmd.aArgs;
	float fNow = Now();
	DefendData& d = m_Defend;
	if (cmd.nStage == 0)
	{
		if (a.size() < 3)
		{
			sResult = "needs a point: defend <x> <y> <z> [patch <x> <y> <z>] [for <s>]";
			return kFail;
		}
		d = DefendData();
		d.vNode = LTVector((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
		d.fFor = 120.0f;
		float fScanRadius = 480.0f;
		for (size_t i = 3; i < a.size(); ++i)
		{
			if (Lower(a[i]) == "patch" && i + 3 < a.size())
			{
				d.vPatch = LTVector((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str()));
				d.bPatch = true;
				i += 3;
			}
			else if (Lower(a[i]) == "skip" && i + 1 < a.size()) d.sSkip = Lower(a[++i]);
			else if (Lower(a[i]) == "for" && i + 1 < a.size())
			{
				d.fFor = (float)atof(a[++i].c_str());
			}
			else if (Lower(a[i]) == "weapon" && i + 1 < a.size())
			{
				d.sWeapon = a[++i];
			}
			else if (Lower(a[i]) == "scan")
			{
				d.bScan = true;
				if (i + 1 < a.size() && IsNumber(a[i + 1])) fScanRadius = (float)atof(a[++i].c_str());
			}
		}
		if (d.bScan)
		{
			// The points with a floor within the scan radius of the player, on a grid of 48, at the height of the eye.
			LTVector vPos, vDims;
			GetPlayerPos(vPos, vDims);
			float fEyeUp = GetEyePos().y - (vPos.y - vDims.y);
			for (float dx = -fScanRadius; dx <= fScanRadius; dx += 48.0f)
			{
				for (float dz = -fScanRadius; dz <= fScanRadius; dz += 48.0f)
				{
					float fFloor = 0.0f;
					if (!TestBotNav::FloorUnder(vPos.x + dx, vPos.z + dz, vPos.y + 40.0f, fFloor) || fabsf(fFloor - (vPos.y - vDims.y)) > 48.0f) continue;
					d.aSpots.push_back(LTVector(vPos.x + dx, fFloor + fEyeUp, vPos.z + dz));
					d.aSpotSeen.push_back(0);
					d.aSpotNear.push_back(0);
				}
			}
			Log(cmd.sId, "info", Format("scan of %u points for a post", (unsigned)d.aSpots.size()));
		}
		d.fLastShot = -100.0f;
		d.fFireUntil = -1.0f;
		d.nWeapon = -1;
		d.fNearest = -1.0f;
		d.fNotPlaying = -1.0f;
		LTVector vDims;
		GetPlayerPos(d.vPost, vDims);
		d.sWorld = g_pMissionMgr->GetCurrentWorldName() ? g_pMissionMgr->GetCurrentWorldName() : "";
		cmd.nStage = 1;
	}
	const char* szWorld = g_pMissionMgr->GetCurrentWorldName();
	if (szWorld && d.sWorld != szWorld)
	{
		LogDefendScan(cmd.sId);
		sResult = Format("the world changed to %s after %.0f s: %d targets, %d shots, %d refills, nearest enemy %.0f from the point", szWorld, fNow - cmd.fStart, d.nTargets, d.nShots, d.nRefills, d.fNearest);
		return kOk;
	}
	if (!IsPlaying())
	{
		if (d.fNotPlaying < 0.0f) d.fNotPlaying = RealTime();
		if (RealTime() - d.fNotPlaying < 15.0) return kRunning;
		LogDefendScan(cmd.sId);
		sResult = Format("the game left the playing state (a mission failure?) after %.0f s: %d targets, %d shots, nearest enemy %.0f from the point", fNow - cmd.fStart, d.nTargets, d.nShots, d.fNearest);
		return kFail;
	}
	d.fNotPlaying = -1.0f;
	float fElapsed = fNow - cmd.fStart;
	if (d.bScan && fNow - d.fScanTime >= 1.0f)
	{
		d.fScanTime = fNow;
		d.nScans++;
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		for (int i = 0; pList && i < pList->GetSize(); ++i)
		{
			CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
			if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD || !pChar->GetServerObj()) continue;
			HOBJECT hObj = pChar->GetServerObj();
			LTVector vPos;
			g_pLTClient->GetObjectPos(hObj, &vPos);
			for (size_t s = 0; s < d.aSpots.size(); ++s)
			{
				if (!HasLineOfFire(d.aSpots[s], vPos, hObj)) continue;
				d.aSpotSeen[s]++;
				if (FlatDist(vPos, d.vNode) < kDefendNear) d.aSpotNear[s]++;
			}
		}
	}
	if (fElapsed >= d.fFor)
	{
		sResult = Format("defended %.0f s: %d targets, %d shots, %d refills, nearest enemy %.0f from the point", fElapsed, d.nTargets, d.nShots, d.nRefills, d.fNearest);
		LogDefendScan(cmd.sId);
		return kOk;
	}
	float fNodeDist = -1.0f;
	HOBJECT hTarget = DefendTarget(d.vNode, fNodeDist);
	if (fNodeDist >= 0.0f && (d.fNearest < 0.0f || fNodeDist < d.fNearest)) d.fNearest = fNodeDist;
	if (cmd.nRequest)
	{
		const Reply* pLine = GetReply(cmd.nRequest);
		if (pLine && pLine->bDone)
		{
			cmd.nRequest = 0;
			std::string sLines = pLine->sText;
			for (size_t p = 0; (p = sLines.find('\n', p)) != std::string::npos;) sLines.replace(p, 1, "; ");
			Log(cmd.sId, "info", "defend lines of the server: " + sLines + d.sLineSide);
		}
	}
	if (fNow - cmd.fValue >= 10.0f)
	{
		cmd.fValue = fNow;
		if (!cmd.nRequest)
		{
			// The server line of fire to each enemy (through the invisible surfaces), next to the client line.
			std::string sArgs;
			d.sLineSide.clear();
			LTVector vEye = GetEyePos();
			CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
			for (int i = 0; pList && i < pList->GetSize(); ++i)
			{
				CCharacterFX* pChar = (CCharacterFX*)(*pList)[i];
				if (!pChar || pChar->m_cs.bIsPlayer || pChar->m_cs.eCrosshairCharacterClass != BAD || !pChar->GetServerObj()) continue;
				LTVector vPos;
				g_pLTClient->GetObjectPos(pChar->GetServerObj(), &vPos);
				sArgs += Format(" %.0f %.0f %.0f %.0f %.0f %.0f", vEye.x, vEye.y, vEye.z, vPos.x, vPos.y, vPos.z);
				d.sLineSide += Format(" | (%.0f %.0f %.0f) client %s", vPos.x, vPos.y, vPos.z, HasLineOfFire(vEye, vPos, pChar->GetServerObj()) ? "clear" : "blocked");
			}
			if (!sArgs.empty()) cmd.nRequest = SendRequest("fireline" + sArgs);
		}
		Log(cmd.sId, "info", Format("defend %.0f s: energy %u, %s, nearest enemy %.0f from the point, %d targets, %d shots, %d refills, %d walks to the patch", fElapsed, g_pPlayerStats->GetEnergy(), hTarget ? "a target" : "no target", fNodeDist, d.nTargets, d.nShots, d.nRefills, d.nPatchWalks));
	}
	CClientWeapon* pWeapon = GetCurrentWeapon();
	int nInHand = pWeapon ? pWeapon->GetWeaponId() : -1;
	if (d.nWeapon < 0)
	{
		// The choice ignores the energy: the patch gives it back.
		float fReserve = m_fEnergyReserve;
		m_fEnergyReserve = -1000.0f;
		d.nWeapon = d.sWeapon.empty() ? ChooseHitscanWeapon(kFightDistance) : DefendWeaponByName(d.sWeapon);
		m_fEnergyReserve = fReserve;
		if (d.nWeapon < 0)
		{
			sResult = "no vector weapon (as LOL): install one first";
			return kFail;
		}
		Log(cmd.sId, "info", Format("defend (%.0f %.0f %.0f) with %s for %.0f s%s", d.vNode.x, d.vNode.y, d.vNode.z, WeaponName(d.nWeapon).c_str(), d.fFor, d.bPatch ? ", energy from the patch" : ""));
	}
	float fCost = ShotEnergy(d.nWeapon);
	float fEnergy = (float)g_pPlayerStats->GetEnergy();
	float fMaxEnergy = (float)g_pPlayerStats->GetMaxEnergy();
	// With no energy for a shot, the game takes the weapon out of the hand: the refill comes first.
	if (nInHand != d.nWeapon && fEnergy >= fCost)
	{
		if (fNow - cmd.fStageTime > 2.0f && ChangeWeaponAfterShot(cmd.sId, d.nWeapon)) cmd.fStageTime = fNow;
		return kRunning;
	}
	// Refill: with no energy for a shot, or with no target and not full. The patch gives while the activate key is down.
	// A patch out of the activation range: the player walks to it when the energy is low, and back to the post.
	bool bLow = fEnergy < fCost;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	const float kPatchReach = 90.0f;
	bool bPatchNear = FlatDist(vPos, d.vPatch) <= kPatchReach;
	// A walk to the patch or back to the post has a time limit: the defence is at the post.
	const float kBackTime = 8.0f;
	const float kToPatchTime = 10.0f;
	const float kAtPost = 24.0f;
	if (d.nLeg == 2)
	{
		Mover::State eMove = UpdateMove(cmd.move);
		if (eMove == Mover::kFailed) Log(cmd.sId, "info", "the walk back to the post fails, the player stays here: " + cmd.move.sNote);
		else if (fNow - d.fLegStart > kBackTime) Log(cmd.sId, "info", Format("the walk back to the post takes more than %.0f s, the player stays here, %.0f from the post", kBackTime, FlatDist(vPos, d.vPost)));
		else if (eMove != Mover::kArrived && FlatDist(vPos, d.vPost) > kAtPost) return kRunning;
		cmd.move.eState = Mover::kIdle;
		d.nLeg = 0;
	}
	// With energy for a shot, no walk while an enemy is near the point: the walk takes the view off the last part of its way.
	const float kDefendDanger = 1500.0f;
	bool bDanger = fNodeDist >= 0.0f && fNodeDist < kDefendDanger;
	bool bWantPatch = (bLow || (!hTarget && fEnergy < fMaxEnergy - 1.0f && (bPatchNear || (fEnergy < fMaxEnergy * 0.5f && !bDanger)))) && (bPatchNear || fNow >= d.fNoPatchUntil);
	if (d.bPatch && !bPatchNear && !d.bFilling && (bWantPatch || d.nLeg == 1))
	{
		if (d.nLeg == 0)
		{
			LTVector vAway = d.vPost - d.vPatch;
			vAway.y = 0.0f;
			if (vAway.MagSqr() > 1.0f) vAway.Normalize();
			// 0, +45, -45, +90 degrees: another way around an obstacle next to the patch.
			static const float s_aTurns[] = { 0.0f, 45.0f, -45.0f, 90.0f };
			float fTurn = s_aTurns[d.nPatchFails % 4] * MATH_PI / 180.0f;
			LTVector vTurned(vAway.x * cosf(fTurn) - vAway.z * sinf(fTurn), 0.0f, vAway.x * sinf(fTurn) + vAway.z * cosf(fTurn));
			LTVector vStand = d.vPatch + vTurned * 60.0f;
			vStand.y = d.vPost.y;
			StartMove(cmd.move, vStand, 24.0f, Mover::kGrid, false, true);
			d.nLeg = 1;
			d.fLegStart = fNow;
			d.nPatchWalks++;
		}
		Mover::State eMove = UpdateMove(cmd.move);
		if (eMove == Mover::kFailed || fNow - d.fLegStart > kToPatchTime)
		{
			// A failed walk does not stop the defence: back to the post, and no walk to the patch for 3 s.
			Log(cmd.sId, "info", "the walk to the patch fails: " + (eMove == Mover::kFailed ? cmd.move.sNote : Format("more than %.0f s", kToPatchTime)));
			d.nPatchFails++;
			d.fNoPatchUntil = fNow + 3.0f;
			StartMove(cmd.move, d.vPost, 16.0f, Mover::kGrid, false, true);
			d.nLeg = 2;
			d.fLegStart = fNow;
			return kRunning;
		}
		if (eMove != Mover::kArrived) return kRunning;
		cmd.move.eState = Mover::kIdle;
	}
	// The presses are at the patch only: with a far patch and no walk now, the player waits at the post.
	if (d.bPatch && !bPatchNear && d.nLeg != 1 && !d.bFilling && bLow) return kRunning;
	if (d.bPatch && (bPatchNear || d.nLeg == 1) && (bLow || (!hTarget && fEnergy < fMaxEnergy - 1.0f) || d.nLeg == 1 || d.bFilling))
	{
		int nEnergy = (int)fEnergy;
		if (!d.bFilling)
		{
			d.bFilling = true;
			d.fFillRise = fNow;
			d.nFillLast = nEnergy;
			d.fFillPress = fNow + 0.2f;
			d.nFillTries = 0;
			d.bFillRose = false;
			d.nRefills++;
		}
		if (nEnergy > d.nFillLast)
		{
			d.fFillRise = fNow;
			d.bFillRose = true;
		}
		d.nFillLast = nEnergy;
		// The patch takes the activation at the press only: with no rise, release the key and press again.
		const float kNoRise = 1.2f;
		const int kFillTries = 3;
		bool bStop = fEnergy >= fMaxEnergy - 1.0f || (fNow - d.fFillRise > kNoRise && d.nFillTries + 1 >= kFillTries) || (hTarget && fEnergy >= fCost * 2.0f);
		if (!bStop)
		{
			AimAt(d.vPatch);
			if (fNow - d.fFillRise > kNoRise)
			{
				d.nFillTries++;
				d.fFillRise = fNow;
				d.fFillPress = fNow + 0.25f;
			}
			if (fNow >= d.fFillPress) Hold(COMMAND_ID_ACTIVATE);
			return kRunning;
		}
		d.bFilling = false;
		if (!d.bFillRose)
		{
			d.fNoPatchUntil = fNow + 10.0f;
			Log(cmd.sId, "info", Format("refill: the patch gave nothing after %d presses, energy %.0f", d.nFillTries + 1, fEnergy));
		}
		// With no energy for a shot, the player stays at the patch and presses again: a fail ends the mission at once.
		if (bLow && fEnergy < fCost) return kRunning;
		if (d.nLeg == 1)
		{
			StartMove(cmd.move, d.vPost, 16.0f, Mover::kGrid, false, true);
			d.nLeg = 2;
			d.fLegStart = fNow;
			return kRunning;
		}
	}
	if (!hTarget || fEnergy < fCost || nInHand != d.nWeapon)
	{
		d.hTarget = LTNULL;
		return kRunning;
	}
	if (hTarget != d.hTarget)
	{
		d.hTarget = hTarget;
		d.fAimSince = fNow;
		d.nTargets++;
		LTVector vPos;
		g_pLTClient->GetObjectPos(hTarget, &vPos);
		Log(cmd.sId, "info", Format("target at (%.0f %.0f %.0f), %.0f from the point, energy %.0f", vPos.x, vPos.y, vPos.z, FlatDist(vPos, d.vNode), fEnergy));
	}
	LTVector vAim;
	if (!FindAimPoint(hTarget, vAim)) g_pLTClient->GetObjectPos(hTarget, &vAim);
	AimAt(vAim);
	// The view needs two frames on the target before the press; a vector shot hits at once.
	const float kHold = 0.15f;
	float fGap = LTMAX(pWeapon->GetWeapon() ? (float)pWeapon->GetWeapon()->m_nFireDelay / 1000.0f : 0.0f, 0.35f);
	if (fNow < d.fFireUntil)
	{
		Hold(COMMAND_ID_FIRING);
		return kRunning;
	}
	if (fNow - d.fAimSince >= 0.1f && fNow - d.fLastShot >= fGap)
	{
		d.fLastShot = fNow;
		d.fFireUntil = fNow + kHold;
		d.nShots++;
		Hold(COMMAND_ID_FIRING);
	}
	return kRunning;
}

int CTestBot::ChooseHitscanWeapon(float fDist) const
{
	// A vector weapon (ammo type VECTOR, as LOL) makes no projectile: no disc stimulus starts the deflect of the AI.
	int nBest = -1;
	float fBest = 0.0f;
	float fEnergy = (float)g_pPlayerStats->GetEnergy();
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		if (!g_pPlayerStats->HaveWeapon((uint8)i) || !g_pTronPlayerStats->IsWeaponSelectable((uint8)i) || !g_pPlayerMgr->GetClientWeaponMgr()->CanChangeToWeapon((uint8)i)) continue;
		std::map<int, bool>::const_iterator itBad = m_Fight.mapBadWeapons.find(i);
		if (itBad != m_Fight.mapBadWeapons.end() && itBad->second) continue;
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
		if (!w || !pAmmo || pAmmo->eType != VECTOR || pAmmo->nInstDamage <= 0) continue;
		if ((float)w->nRange < LTMAX(fDist, kFightDistance)) continue;
		float fCost = ShotEnergy(i);
		if (fCost <= 0.0f || fEnergy - fCost < m_fEnergyReserve) continue;
		float fValue = (float)pAmmo->nInstDamage / fCost;
		if (nBest < 0 || fValue > fBest)
		{
			nBest = i;
			fBest = fValue;
		}
	}
	return nBest;
}

int CTestBot::ShieldFightWeapon(const std::string& sId, const ThreatInfo* pTarget, float fDist, int nInHand)
{
	// A shield IC holds a disc in its clip at all times (ICShieldDisc: 6 shots a clip): CAIGoalDeflect starts a block for
	// each disc within its SeeDangerousProjectileDistance of 1000, and the block stops 100 % of the damage. The deflect
	// stimulus comes only from a disc (CDisc), so a vector weapon hits the IC. Returns -1 if the rule does not choose.
	// The vector weapon stays also while another IC can throw a disc: the shield IC discs hit the player through a held
	// block too (m04-02 b24, b26, b27, chain2), and with the disc in the hand the fight against the shield IC does not end.
	int nHog = HogFightWeapon(sId, pTarget, fDist);
	if (nHog >= 0) return nHog;
	if (pTarget && IsShieldIC(*pTarget))
	{
		int nWeapon = ChooseHitscanWeapon(fDist);
		std::string sKey = "shield " + pTarget->sName + (nWeapon >= 0 ? " hitscan" : " none");
		if (!m_Fight.mapLogged[sKey])
		{
			m_Fight.mapLogged[sKey] = true;
			if (nWeapon >= 0) Log(sId, "info", Format("%s is a shield IC: it blocks each disc; fire %s (a vector weapon, no deflect)", pTarget->sName.c_str(), WeaponName(nWeapon).c_str()));
			else Log(sId, "info", Format("%s is a shield IC, but no vector weapon has the energy (energy %u, reserve %.0f): the fight keeps its weapon rules", pTarget->sName.c_str(), g_pPlayerStats->GetEnergy(), m_fEnergyReserve));
		}
		if (nWeapon < 0) return -1;
		m_Fight.bShieldWeapon = true;
		return nWeapon;
	}
	if (!m_Fight.bShieldWeapon) return -1;
	// A weapon change takes about 1.5 s with no block: while a shield IC or another IC of its group can still shoot the
	// player, the vector weapon stays. The test takes the chosen vector weapon, not the weapon in the hand: during the change
	// the hand still holds the disc.
	int nVector = ShieldShooterNear(3000.0f) || ShooterNear(3000.0f) ? ChooseHitscanWeapon(fDist) : -1;
	if (nVector >= 0) return nVector;
	// The disc comes back to the hand, its block stops the IC discs. The rule keeps the choice until the change is done:
	// else the next frame the other weapon rules choose an energy weapon.
	int nFree = ChooseWeapon(fDist, false);
	if (nFree < 0 || nFree == nInHand)
	{
		m_Fight.bShieldWeapon = false;
		return -1;
	}
	return nFree;
}

float CTestBot::ShieldTargetFactor(const ThreatInfo& t) const
{
	// One vector hit kills a shield IC, and its discs do most of the damage of a mixed group: it comes first. Without the
	// energy for a vector shot, a disc does nothing to it: the other ICs come first.
	if (!IsShieldIC(t)) return 1.0f;
	return ChooseHitscanWeapon(t.fDist) >= 0 ? 2.5f : 0.3f;
}

bool CTestBot::ShieldShotHeld(const std::string& sId, const ThreatInfo* pTarget)
{
	// CAI::FilterDamage takes the defense of a blocking AI off all the damage, also off a vector shot.
	if (!m_Fight.bShieldWeapon || !pTarget || !pTarget->bDefending) return false;
	std::string sKey = "shield held " + pTarget->sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		Log(sId, "info", Format("%s blocks: the vector shot waits for the end of its block", pTarget->sName.c_str()));
	}
	return true;
}

bool CTestBot::ShieldShooterNear(float fRadius) const
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		// The sight of a near shield IC comes and goes: the weapon stays, else each change of 1.5 s stops the shots (m04-02 b10).
		const float kShieldKeep = 1500.0f;
		if ((e.bCanShoot || e.fDist <= kShieldKeep) && e.fDist <= fRadius && IsShieldIC(e)) return true;
	}
	return false;
}

bool CTestBot::ShooterNear(float fRadius) const
{
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		if (m_Fight.aEnemies[i].bCanShoot && m_Fight.aEnemies[i].fDist <= fRadius) return true;
	}
	return false;
}

bool CTestBot::ShieldShotBeforeRetreat(const std::string& sId, const ThreatInfo* pTarget, int nInHand)
{
	// One vector hit kills a shield IC. A walk to a core dump turns the back to it, and its riot shield hits 100 in melee.
	if (!pTarget || !IsShieldIC(*pTarget) || !pTarget->bCanShoot || !pTarget->bLos || pTarget->fDist > 900.0f) return false;
	if (nInHand < 0 || ChooseHitscanWeapon(pTarget->fDist) != nInHand) return false;
	std::string sKey = "shield shot " + pTarget->sName;
	if (!m_Fight.mapLogged[sKey])
	{
		m_Fight.mapLogged[sKey] = true;
		Log(sId, "info", Format("low health, but %s (a shield IC at %.0f) is the target and the vector weapon is in the hand: shoot first, then retreat", pTarget->sName.c_str(), pTarget->fDist));
	}
	return true;
}

bool CTestBot::InLeash(const LTVector& vDir) const
{
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims)) return false;
	LTVector vNext = vPos + vDir * 40.0f;
	LTVector vPadCheck = vPos + vDir * 96.0f;
	if (TestBotNav::PadAt(vPadCheck.x, vPos.y - vDims.y, vPadCheck.z)) return false;
	float fNext = FlatDist(vNext, m_Fight.vStart);
	return fNext < kLeash || fNext < FlatDist(vPos, m_Fight.vStart);
}

void CTestBot::HoldDirection(const LTVector& vDir)
{
	static const int s_anMoves[4] = { COMMAND_ID_FORWARD, COMMAND_ID_REVERSE, COMMAND_ID_STRAFE_LEFT, COMMAND_ID_STRAFE_RIGHT };
	for (int i = 0; i < 4; ++i) m_abHeld[s_anMoves[i]] = false;
	float fRel = atan2f(vDir.x, vDir.z) - m_fYaw;
	float fFwd = cosf(fRel), fRight = sinf(fRel);
	if (fabsf(fFwd) > 0.38f) Hold(fFwd > 0.0f ? COMMAND_ID_FORWARD : COMMAND_ID_REVERSE);
	if (fabsf(fRight) > 0.38f) Hold(fRight > 0.0f ? COMMAND_ID_STRAFE_RIGHT : COMMAND_ID_STRAFE_LEFT);
}

bool CTestBot::DodgeFireCone(const std::string& sId, const LTVector& vPos, float fRadius)
{
	const ThreatInfo* pLocked = LTNULL;
	LTVector vAway(0.0f, 0.0f, 0.0f);
	float fBestCos = kConeDodgeCos;
	std::map<std::string, float> mapLocked;
	std::map<std::string, int> mapFlying;
	for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i) mapFlying[m_Fight.aProjectiles[i].sFirer]++;
	for (size_t i = 0; i < m_Fight.aEnemies.size(); ++i)
	{
		const ThreatInfo& e = m_Fight.aEnemies[i];
		std::map<std::string, float>::const_iterator itLock = m_Fight.mapLocked.find(e.sName);
		if (!e.bFireLocked || !e.bTargetsPlayer || e.fDist > fRadius || e.nClass == kWeaponMelee || e.nClass == kWeaponNone) continue;
		if (m_bClassic && e.nClass != kWeaponDisc) continue;
		LTVector vTo = vPos - e.vPos, vTorso = e.vTorso;
		vTo.y = vTorso.y = 0.0f;
		if (vTo.MagSqr() < 1.0f || vTorso.MagSqr() < 0.01f) continue;
		float fFlat = vTo.Mag();
		vTo.Normalize();
		vTorso.Normalize();
		float fCos = vTo.Dot(vTorso);
		// An area projectile that flies along the torso hurts the player within its area radius of that line.
		float fLane = (float)e.nAreaRadius + kPlayerRadius + kAreaMargin;
		bool bDanger = fCos > kConeDodgeCos || (e.nClass == kWeaponArea && !m_bClassic && fCos > 0.0f && fFlat * sqrtf(LTMAX(0.0f, 1.0f - fCos * fCos)) < fLane);
		float fDegrees = acosf(LTCLAMP(fCos, -1.0f, 1.0f)) * 180.0f / MATH_PI;
		mapLocked[e.sName] = itLock == m_Fight.mapLocked.end() ? Now() : itLock->second;
		if (itLock == m_Fight.mapLocked.end())
		{
			Log(sId, "info", Format("locked throw of %s at %.0f, the player %.0f degrees off its torso", e.sName.c_str(), e.fDist, fDegrees));
			if (bDanger) m_Fight.nConeDodges++;
		}
		if (mapFlying[e.sName] > m_Fight.mapFlying[e.sName])
		{
			std::string sShot;
			for (size_t p = 0; p < m_Fight.aProjectiles.size(); ++p)
			{
				const Projectile& pr = m_Fight.aProjectiles[p];
				if (pr.sFirer != e.sName) continue;
				LTVector vToPlayer = vPos - pr.vPos, vFlat = pr.vVel;
				vToPlayer.y = vFlat.y = 0.0f;
				if (vToPlayer.MagSqr() < 1.0f || vFlat.MagSqr() < 1.0f) continue;
				sShot += Format(", projectile speed %.0f (up %.0f), %.0f degrees off the player", pr.vVel.Mag(), pr.vVel.y, acosf(LTCLAMP(vToPlayer.Unit().Dot(vFlat.Unit()), -1.0f, 1.0f)) * 180.0f / MATH_PI);
			}
			Log(sId, "info", Format("release of %s after %.2f s, the player %.0f degrees off its torso", e.sName.c_str(), Now() - mapLocked[e.sName], fDegrees) + sShot);
		}
		if (!bDanger || (pLocked && fCos <= fBestCos)) continue;
		fBestCos = fCos;
		pLocked = &e;
		// Away from the torso axis, on the side where the player is already; on the axis, to the left of the AI.
		vAway = vTo - vTorso * fCos;
		if (vAway.MagSqr() < 0.0004f) vAway = LTVector(-vTorso.z, 0.0f, vTorso.x);
		vAway.Normalize();
	}
	m_Fight.mapLocked = mapLocked;
	m_Fight.mapFlying = mapFlying;
	if (!pLocked || !m_bConeDodge) return false;
	if (!HasFloorAhead(vAway) || !InLeash(vAway))
	{
		vAway = -vAway;
		if (!HasFloorAhead(vAway) || !InLeash(vAway)) return false;
	}
	HoldDirection(vAway);
	return true;
}

bool CTestBot::EscapeAreaProjectiles(const std::string& sId)
{
	LTVector vPos, vDims;
	if (!GetPlayerPos(vPos, vDims)) return false;
	std::vector<std::pair<LTVector, float> > aBalls;
	for (size_t i = 0; i < m_Fight.aProjectiles.size(); ++i)
	{
		const Projectile& p = m_Fight.aProjectiles[i];
		if (p.bDisc || p.vVel.MagSqr() > kRestingSpeed * kRestingSpeed) continue;
		float fArea = 0.0f;
		for (size_t t = 0; t < m_Fight.aEnemies.size(); ++t)
		{
			if (m_Fight.aEnemies[t].sName == p.sFirer) fArea = (float)m_Fight.aEnemies[t].nAreaRadius;
		}
		float fClear = fArea + vDims.x + kAreaMargin;
		if (fArea > 0.0f && p.vPos.Dist(vPos) < fClear) aBalls.push_back(std::make_pair(p.vPos, fClear));
	}
	if (aBalls.empty()) return false;
	if (Now() - m_Fight.fLastEscape > 1.0f)
	{
		m_Fight.nBallEscapes++;
		Log(sId, "info", "run out of the area of a ball");
	}
	m_Fight.fLastEscape = Now();
	// A wall can be behind the player: each direction counts only the walk that it has room for.
	int nBest = -1;
	float fBestScore = 0.0f;
	LTVector vBest;
	for (int nDir = 0; nDir < 16; ++nDir)
	{
		float fYaw = (float)nDir * MATH_CIRCLE / 16.0f;
		LTVector vDir(sinf(fYaw), 0.0f, cosf(fYaw));
		LTVector vPad = vPos + vDir * 96.0f;
		if (!HasFloorAhead(vDir) || TestBotNav::PadAt(vPad.x, vPos.y - vDims.y, vPad.z)) continue;
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vPos;
		query.m_To = vPos + vDir * kEscapeWalk;
		query.m_Flags = IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = IgnorePlayerFilter;
		float fRoom = g_pLTClient->IntersectSegment(&query, &info) ? LTMAX(0.0f, info.m_Point.Dist(vPos) - vDims.x) : kEscapeWalk;
		LTVector vEnd = vPos + vDir * fRoom;
		float fScore = 0.0f;
		for (size_t i = 0; i < aBalls.size(); ++i) fScore += LTMAX(0.0f, aBalls[i].second - vEnd.Dist(aBalls[i].first));
		if (nBest < 0 || fScore < fBestScore)
		{
			nBest = nDir;
			fBestScore = fScore;
			vBest = vDir;
		}
	}
	if (nBest < 0) return false;
	HoldDirection(vBest);
	return true;
}

int CTestBot::WeaponClass(const ThreatInfo& t)
{
	if (t.sWeapon.empty() || t.sWeapon == "-") return kWeaponNone;
	if (t.nAIWeaponType == kAIWeaponMelee) return kWeaponMelee;
	if (Contains(t.sWeapon, "disc")) return kWeaponDisc;
	if (t.nAreaRadius > 0) return kWeaponArea;
	if (t.nProjectileSpeed <= 0) return kWeaponHitscan;
	return kWeaponProjectile;
}

float CTestBot::WeaponDanger(const ThreatInfo& t) const
{
	static const float s_afClass[] = { 0.5f, 1.0f, 1.5f, 2.0f, 0.7f, 1.2f };
	float fDanger = s_afClass[t.nClass];
	std::map<std::string, float>::const_iterator it = m_Fight.mapDamageBy.find(t.sName);
	if (it != m_Fight.mapDamageBy.end()) fDanger *= 1.0f + it->second / 30.0f;
	return fDanger;
}

void CTestBot::UpdateFireLine(const LTVector& vEye, const LTVector& vAim)
{
	const Reply* pReply = m_Fight.nLineRequest ? GetReply(m_Fight.nLineRequest) : LTNULL;
	if (pReply && pReply->bDone)
	{
		m_Fight.nLineRequest = 0;
		std::istringstream in(pReply->sText);
		std::string sLine;
		for (int i = 0; i < 3; ++i)
		{
			m_Fight.anLine[i] = 0;
			if (!pReply->bOk || !std::getline(in, sLine)) continue;
			m_Fight.anLine[i] = sLine.compare(0, 5, "clear") == 0 ? 0 : 1;
			if (i == 0) m_Fight.sLineWhat = sLine;
		}
		m_Fight.fLineTime = m_Fight.fLineAsked;
		m_Fight.vLineAim = m_Fight.vLineAimAsked;
	}
	if (m_Fight.nLineRequest || Now() - m_Fight.fLineAsked < 0.1f) return;
	LTVector vTo = vAim - vEye;
	vTo.y = 0.0f;
	if (vTo.MagSqr() < 1.0f) return;
	vTo.Normalize();
	// The right of the player: the strafe right moves along it.
	m_Fight.vLineSide = LTVector(vTo.z, 0.0f, -vTo.x);
	LTVector vRight = vEye + m_Fight.vLineSide * kLineStep, vLeft = vEye - m_Fight.vLineSide * kLineStep;
	m_Fight.fLineAsked = Now();
	m_Fight.vLineAimAsked = vAim;
	m_Fight.nLineRequest = SendRequest(Format("fireline %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f",
		vEye.x, vEye.y, vEye.z, vAim.x, vAim.y, vAim.z, vRight.x, vRight.y, vRight.z, vAim.x, vAim.y, vAim.z, vLeft.x, vLeft.y, vLeft.z, vAim.x, vAim.y, vAim.z));
}

std::string CTestBot::UseGainText(const Command& cmd) const
{
	if (cmd.nUseHealth < 0 || !g_pPlayerStats) return "";
	int nHealth = (int)g_pPlayerStats->GetHealth(), nEnergy = (int)g_pPlayerStats->GetEnergy();
	if (nHealth == cmd.nUseHealth && nEnergy == cmd.nUseEnergy) return "";
	return Format(": health %d -> %d, energy %d -> %d", cmd.nUseHealth, nHealth, cmd.nUseEnergy, nEnergy);
}

bool CTestBot::PlayerHasPSet(int nPSet) const
{
	return nPSet >= 1 && nPSet <= 8 && g_pTronPlayerStats && g_pTronPlayerStats->HasPermissionSet((uint8)(1 << (nPSet - 1)));
}

std::string CTestBot::InstalledSubsText() const
{
	std::string s;
	int nUsed = 0;
	for (const PlayerSubroutine* pSub : g_pSubroutineMgr->GetPlayerSubroutines())
	{
		if (pSub->nSlot < 0 || pSub->nSlot >= 100) continue;
		nUsed += TestBotSubs::Size(pSub);
		if (TestBotSubs::IsFixed(pSub)) continue;
		s += (s.empty() ? "" : ", ") + TestBotSubs::Describe(pSub);
	}
	return Format("memory [%s], %d of 24 blocks used", s.c_str(), nUsed);
}

std::string CTestBot::ApplySubsPlan(CScreenSubroutines* pScreen, int nProfile, const std::string& sId)
{
	using namespace TestBotSubs;
	const Profile eProfile = (Profile)nProfile;
	const PlayerSubroutineArray& aSubs = pScreen->GetScreenSubroutines();
	int nMoves = 0;

	std::vector<PlayerSubroutine*> aWant;
	PlanLoadout(aSubs, eProfile, aWant);
	std::vector<PlayerSubroutine*> aTargets;
	OptimizerTargets(aWant, eProfile, aTargets);
	for (PlayerSubroutine* pSub : aTargets)
	{
		const std::string sBefore = Describe(pSub);
		if (!pScreen->OptimizeSub(pSub)) continue;
		Log(sId, "info", "subs: the optimizer raises " + sBefore + " to " + Describe(pSub));
		break;
	}

	std::vector<Hook> aHooks;
	std::vector<std::string> aNotes;
	PlanHooks(aSubs, eProfile, aHooks, aNotes);
	for (const std::string& sNote : aNotes)
		Log(sId, "info", "subs: " + sNote);
	for (PlayerSubroutine* pSub : aSubs)
	{
		if (pSub->eState != SUBSTATE_CORRUPT || !InMemory(pSub) || pSub->bWorking) continue;
		if (std::any_of(aHooks.begin(), aHooks.end(), [pSub](const Hook& h) { return h.pSub == pSub; })) continue;
		if (pScreen->UninstallSub(pSub))
		{
			++nMoves;
			Log(sId, "info", "subs: " + Describe(pSub) + " leaves system memory: no procedural is free to fix it, and it spreads");
		}
	}
	std::string sProcs;
	for (const Hook& hook : aHooks)
	{
		const bool bDone = pScreen->HookProcedural(hook.pProc, hook.pSub);
		Log(sId, bDone ? "info" : "warn", Format("subs: %s %s %s (%s)", hook.pProc->szName, bDone ? "works on" : "does not take",
			Describe(hook.pSub).c_str(), hook.sWhy.c_str()));
		if (bDone) sProcs += (sProcs.empty() ? "" : ", ") + std::string(hook.pProc->szName) + " on " + hook.pSub->pTronSubroutine->szName;
	}

	// The optimizer and the procedurals change the builds and the states: plan the memory again.
	aWant.clear();
	PlanLoadout(aSubs, eProfile, aWant);
	for (PlayerSubroutine* pSub : aSubs)
	{
		if (!InMemory(pSub) || IsFixed(pSub) || std::find(aWant.begin(), aWant.end(), pSub) != aWant.end()) continue;
		if (pScreen->UninstallSub(pSub))
		{
			++nMoves;
			Log(sId, "info", Format("subs: uninstall %s, score %.1f", Describe(pSub).c_str(), Score(pSub, eProfile)));
		}
	}
	std::vector<PlayerSubroutine*> aInstall;
	for (PlayerSubroutine* pSub : aWant)
		if (!InMemory(pSub)) aInstall.push_back(pSub);
	std::stable_sort(aInstall.begin(), aInstall.end(), [](const PlayerSubroutine* a, const PlayerSubroutine* b) { return Size(a) > Size(b); });
	std::vector<PlayerSubroutine*> aFailed;
	for (PlayerSubroutine* pSub : aInstall)
	{
		if (pScreen->InstallSub(pSub))
		{
			++nMoves;
			Log(sId, "info", Format("subs: install %s, score %.1f", Describe(pSub).c_str(), Score(pSub, eProfile)));
		}
		else
			aFailed.push_back(pSub);
	}
	if (!aFailed.empty())
	{
		// The free blocks are in short runs: take the chosen subroutines out, then put them back, the largest first.
		Log(sId, "info", Format("subs: %d subroutines find no free run of memory: the bot packs the memory again", (int)aFailed.size()));
		for (PlayerSubroutine* pSub : aWant)
			if (InMemory(pSub)) pScreen->UninstallSub(pSub);
		aInstall = aWant;
		std::stable_sort(aInstall.begin(), aInstall.end(), [](const PlayerSubroutine* a, const PlayerSubroutine* b) { return Size(a) > Size(b); });
		for (PlayerSubroutine* pSub : aInstall)
		{
			if (InMemory(pSub) || pScreen->InstallSub(pSub)) continue;
			Log(sId, "warn", "subs: " + Describe(pSub) + " finds no free run of memory");
		}
	}

	std::string sRatings;
	const std::vector<int>& aOrder = RatingOrder(eProfile);
	int aRaised[NUM_RATINGS] = {};
	while (HealthFirst() && pScreen->GetBuildPoints() > 0 && pScreen->RaiseRating(Rating_Health)) ++aRaised[Rating_Health];
	for (bool bRaised = true; bRaised && pScreen->GetBuildPoints() > 0;)
	{
		bRaised = false;
		for (int iRating : aOrder)
		{
			if (pScreen->GetBuildPoints() <= 0 || !pScreen->RaiseRating(iRating)) continue;
			++aRaised[iRating];
			bRaised = true;
		}
	}
	static const char* const s_aRatings[] = { "health", "energy", "weapon efficiency", "transfer rate", "processor" };
	for (int i = 0; i < NUM_RATINGS; ++i)
		if (aRaised[i]) sRatings += Format("%s%s +%d", sRatings.empty() ? "" : ", ", s_aRatings[i], aRaised[i]);
	if (!sRatings.empty())
		Log(sId, "info", Format("subs: build points: %s, %d left", sRatings.c_str(), pScreen->GetBuildPoints()));

	std::string sWant;
	for (const PlayerSubroutine* pSub : aWant)
		sWant += (sWant.empty() ? "" : ", ") + Describe(pSub) + (InMemory(pSub) ? "" : " (not in memory)");
	return Format("%s profile: want [%s]; %d moves; procedurals [%s]; ratings [%s]", ProfileName(eProfile), sWant.c_str(), nMoves,
		sProcs.c_str(), sRatings.c_str());
}

float CTestBot::ShotEnergy(int nWeapon) const
{
	const WEAPON* w = g_pWeaponMgr->GetWeapon(nWeapon);
	const AMMO* pAmmo = w ? g_pWeaponMgr->GetAmmo(w->nDefaultAmmoId) : LTNULL;
	if (!pAmmo) return 0.0f;
	CClientWeaponMgr* pWeaponMgr = g_pPlayerMgr->GetClientWeaponMgr();
	CClientWeapon* pWeapon = pWeaponMgr ? dynamic_cast<CClientWeapon*>(pWeaponMgr->GetClientWeapon((uint8)nWeapon)) : LTNULL;
	if (pWeapon) return pWeapon->GetEnergyCost();
	static std::set<int> s_Logged;
	if (s_Logged.insert(nWeapon).second)
		g_pLTClient->CPrint("TestBot: no client weapon for %s: the shot energy comes from the ammo data, without the subroutines", w->szName);
	return LTMAX(pAmmo->fEnergyRequiredMin, pAmmo->fEnergyRequiredMax);
}

bool CTestBot::HasDisc() const
{
	for (int i = 0; i < g_pWeaponMgr->GetNumWeapons(); ++i)
	{
		const WEAPON* w = g_pWeaponMgr->GetWeapon(i);
		if (w && !strcmp(w->szName, "Disc") && g_pPlayerStats->HaveWeapon((uint8)i) && g_pTronPlayerStats->IsWeaponAvailable((uint8)i)) return true;
	}
	return false;
}

bool CTestBot::ParseExplore(const std::string& sText, uint32& nNext)
{
	nNext = 0;
	std::istringstream in(sText);
	std::string sLine;
	while (std::getline(in, sLine))
	{
		if (sLine.size() < 2) continue;
		if (sLine[0] == 'M')
		{
			nNext = (uint32)atoi(sLine.c_str() + 2);
		}
		else if (sLine[0] == 'V')
		{
			std::istringstream vin(sLine.substr(2));
			unsigned nIndex = 0;
			ExploreVolume vol;
			vin >> nIndex >> vol.vMin.x >> vol.vMin.y >> vol.vMin.z >> vol.vMax.x >> vol.vMax.y >> vol.vMax.z;
			int nNeighbor = 0;
			while (vin >> nNeighbor) vol.aNeighbors.push_back(nNeighbor);
			vol.bReachable = vol.bVisited = vol.bExit = false;
			vol.nFails = 0;
			if (nIndex != m_Explore.aVolumes.size()) return false;
			m_Explore.aVolumes.push_back(vol);
		}
		else if (sLine[0] == 'O')
		{
			char szClass[64] = "", szName[128] = "";
			ExploreObject obj;
			if (sscanf(sLine.c_str(), "O %63s %127s %f %f %f %f %f %f %d %d", szClass, szName, &obj.vPos.x, &obj.vPos.y, &obj.vPos.z,
				&obj.vDims.x, &obj.vDims.y, &obj.vDims.z, &obj.nA, &obj.nB) != 10) continue;
			obj.sClass = szClass;
			obj.sName = szName;
			obj.nTries = 0;
			obj.bUsed = false;
			m_Explore.aObjects.push_back(obj);
		}
	}
	return true;
}

int CTestBot::ExploreExpand(int nSeed)
{
	if (nSeed < 0 || m_Explore.aVolumes[nSeed].bReachable) return 0;
	int nNew = 1;
	m_Explore.aVolumes[nSeed].bReachable = true;
	std::deque<int> aOpen(1, nSeed);
	while (!aOpen.empty())
	{
		int n = aOpen.front();
		aOpen.pop_front();
		const std::vector<int>& aNext = m_Explore.aVolumes[n].aNeighbors;
		for (size_t k = 0; k < aNext.size(); ++k)
		{
			if (aNext[k] < 0 || aNext[k] >= (int)m_Explore.aVolumes.size() || m_Explore.aVolumes[aNext[k]].bReachable) continue;
			m_Explore.aVolumes[aNext[k]].bReachable = true;
			nNew++;
			aOpen.push_back(aNext[k]);
		}
	}
	return nNew;
}

int CTestBot::ExploreVolumeAt(const LTVector& vFeet) const
{
	for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
	{
		const ExploreVolume& vol = m_Explore.aVolumes[i];
		if (vFeet.x >= vol.vMin.x && vFeet.x <= vol.vMax.x && vFeet.z >= vol.vMin.z && vFeet.z <= vol.vMax.z
			&& vFeet.y >= vol.vMin.y - 24.0f && vFeet.y <= vol.vMax.y + 24.0f)
			return (int)i;
	}
	return -1;
}

std::string CTestBot::ExploreReport() const
{
	int nReachable = 0, nVisited = 0, nExit = 0, nOff = 0;
	std::string sFailed;
	int nFailed = 0;
	for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
	{
		const ExploreVolume& vol = m_Explore.aVolumes[i];
		if (vol.bExit) nExit++;
		if (!vol.bReachable) nOff++;
		if (!vol.bReachable || vol.bExit) continue;
		nReachable++;
		if (vol.bVisited) nVisited++;
		else if (vol.nFails > 0 && ++nFailed <= 12)
			sFailed += Format("%s%u (%.0f %.0f %.0f)", sFailed.empty() ? "" : ", ", (unsigned)i, (vol.vMin.x + vol.vMax.x) / 2.0f, vol.vMax.y, (vol.vMin.z + vol.vMax.z) / 2.0f);
	}
	std::string sNotUsed;
	for (size_t i = 0; i < m_Explore.aObjects.size(); ++i)
	{
		const ExploreObject& obj = m_Explore.aObjects[i];
		if (obj.bUsed || obj.sClass == "ExitTrigger") continue;
		if (obj.sClass == "CoreDump" && obj.nA == 0 && obj.nB == 0) continue;
		sNotUsed += (sNotUsed.empty() ? "" : ", ") + obj.sName + (obj.sClass == "ArchiveBin" ? " (bin)" : obj.nTries ? " (failed)" : "");
	}
	std::string sUsed;
	for (size_t i = 0; i < m_Explore.aUsed.size(); ++i) sUsed += (i ? ", " : "") + m_Explore.aUsed[i];
	return Format("visited %d of %d reachable volumes (%u in the level, %d exit, %d not reachable on the graph from volume %d; %d walks off the graph); %d volumes failed%s%s; used: %s; not used: %s",
		nVisited, nReachable, (unsigned)m_Explore.aVolumes.size(), nExit, nOff, m_Explore.nStart, m_Explore.nOffTries, nFailed, nFailed ? ": " : "", sFailed.c_str(),
		sUsed.empty() ? "-" : sUsed.c_str(), sNotUsed.empty() ? "-" : sNotUsed.c_str());
}

// explore [radius <r>] [nouse]: walks the level alone. It visits each AI volume that the volume graph reaches from the player,
// the nearest first, and uses the switches, core dumps and patch routines on its way. It never walks into a volume of an
// ExitTrigger. It ends when no volume is left, when the world changes, or at the timeout.
CTestBot::Status CTestBot::UpdateExplore(Command& cmd, std::string& sResult)
{
	const std::vector<std::string>& a = cmd.aArgs;
	float fRadius = -1.0f;
	bool bUse = true;
	for (size_t i = 0; i < a.size(); ++i)
	{
		if (Lower(a[i]) == "radius" && i + 1 < a.size()) fRadius = (float)atof(a[i + 1].c_str());
		if (Lower(a[i]) == "nouse") bUse = false;
	}
	const char* szWorld = g_pMissionMgr->GetCurrentWorldName();
	std::string sWorld = szWorld ? szWorld : "";
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet(vPos.x, vPos.y - vDims.y, vPos.z);

	if (cmd.nStage == 0)
	{
		m_Explore.bSub = false;
		if (m_Explore.bLoaded && m_Explore.sWorld == sWorld)
		{
			cmd.nStage = 2;
		}
		else
		{
			m_Explore = ExploreData();
			m_Explore.sWorld = sWorld;
			m_Explore.bLoaded = false;
			m_Explore.nTarget = m_Explore.nStart = -1;
			m_Explore.bSub = false;
			m_Explore.nSubObject = -1;
			m_Explore.nSubs = 0;
			m_Explore.nOffTries = 0;
			m_Explore.fWalkStart = 0.0f;
			cmd.nRequest = SendRequest("explore 0");
			cmd.nValue = SendRequest("state 1");
			cmd.nStage = 1;
		}
		cmd.sValue = sWorld;
		cmd.vStand = vPos;
	}
	if (cmd.nStage == 1)
	{
		const Reply* pReply = GetReply(cmd.nRequest);
		if (!pReply || !pReply->bDone) return kRunning;
		uint32 nNext = 0;
		if (!pReply->bOk || !ParseExplore(pReply->sText, nNext))
		{
			sResult = "the server sent no volume graph: " + pReply->sText.substr(0, 200);
			return kFail;
		}
		if (nNext)
		{
			cmd.nRequest = SendRequest(Format("explore %u", nNext));
			return kRunning;
		}
		if (m_Explore.aVolumes.empty())
		{
			sResult = "the level has no AI volume";
			return kFail;
		}
		for (size_t o = 0; o < m_Explore.aObjects.size(); ++o)
		{
			const ExploreObject& obj = m_Explore.aObjects[o];
			if (obj.sClass != "ExitTrigger") continue;
			LTVector vMin = obj.vPos - obj.vDims - LTVector(32.0f, 32.0f, 32.0f), vMax = obj.vPos + obj.vDims + LTVector(32.0f, 32.0f, 32.0f);
			for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
			{
				ExploreVolume& vol = m_Explore.aVolumes[i];
				if (vol.vMin.x <= vMax.x && vol.vMax.x >= vMin.x && vol.vMin.y <= vMax.y && vol.vMax.y >= vMin.y && vol.vMin.z <= vMax.z && vol.vMax.z >= vMin.z)
					vol.bExit = true;
			}
		}
		int nStart = ExploreVolumeAt(vFeet);
		if (nStart < 0)
		{
			float fBest = -1.0f;
			for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
			{
				const ExploreVolume& vol = m_Explore.aVolumes[i];
				LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
				if (fBest < 0.0f || vNear.Dist(vFeet) < fBest)
				{
					fBest = vNear.Dist(vFeet);
					nStart = (int)i;
				}
			}
		}
		m_Explore.nStart = nStart;
		// The player can stand next to a small volume without links: each volume within 300 starts the reachable set.
		ExploreExpand(nStart);
		for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
		{
			const ExploreVolume& vol = m_Explore.aVolumes[i];
			LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
			if (vNear.Dist(vFeet) < 300.0f) ExploreExpand((int)i);
		}
		// A start on a lone volume (a transport, an IO node): the nearest volume with links starts the set too.
		int nReachStart = 0;
		for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i) nReachStart += m_Explore.aVolumes[i].bReachable ? 1 : 0;
		if (nReachStart < 3)
		{
			int nNearest = -1;
			float fNearest = 0.0f;
			for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
			{
				const ExploreVolume& vol = m_Explore.aVolumes[i];
				if (vol.bReachable || vol.aNeighbors.empty()) continue;
				LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
				if (nNearest < 0 || vNear.Dist(vFeet) < fNearest)
				{
					nNearest = (int)i;
					fNearest = vNear.Dist(vFeet);
				}
			}
			if (nNearest >= 0)
			{
				Log(cmd.sId, "info", Format("the start volume has no links: the set starts also at volume %d, %.0f away", nNearest, fNearest));
				ExploreExpand(nNearest);
			}
		}
		const Reply* pState = GetReply(cmd.nValue);
		if (pState && pState->bDone)
		{
			size_t nAt = pState->sText.find("\"objectives\":");
			size_t nEnd = nAt == std::string::npos ? nAt : pState->sText.find('}', nAt);
			if (nEnd != std::string::npos) m_Explore.sObjectivesStart = pState->sText.substr(nAt + 13, nEnd - nAt - 12);
		}
		int nReach = 0, nExit = 0;
		for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
		{
			nReach += m_Explore.aVolumes[i].bReachable ? 1 : 0;
			nExit += m_Explore.aVolumes[i].bExit ? 1 : 0;
		}
		Log(cmd.sId, "info", Format("explore %s: %u volumes, %d reachable from volume %d, %d at an exit, %u objects; objectives %s",
			sWorld.c_str(), (unsigned)m_Explore.aVolumes.size(), nReach, nStart, nExit, (unsigned)m_Explore.aObjects.size(), m_Explore.sObjectivesStart.c_str()));
		m_Explore.bLoaded = true;
		cmd.nStage = 2;
	}
	if (sWorld != m_Explore.sWorld)
	{
		sResult = "the world changed to " + sWorld + "; " + ExploreReport();
		return kOk;
	}
	int nHere = ExploreVolumeAt(vFeet);
	if (nHere >= 0 && !m_Explore.aVolumes[nHere].bVisited)
	{
		m_Explore.aVolumes[nHere].bVisited = true;
		// A volume that the graph does not reach, but the player stands in: the graph missed a link (a jump, a lift).
		if (!m_Explore.aVolumes[nHere].bReachable)
		{
			int nNew = ExploreExpand(nHere);
			Log(cmd.sId, "info", Format("in volume %d, which the graph does not reach from volume %d: %d more volumes", nHere, m_Explore.nStart, nNew));
		}
	}
	if (cmd.nStage == 3)
	{
		std::string sSub;
		Status eSub = UpdateCommand(m_ExploreSub, sSub);
		if (eSub == kRunning && Now() - m_ExploreSub.fStart > m_ExploreSub.fTimeout)
		{
			eSub = kFail;
			sSub = Format("timeout after %.0f s: %s", m_ExploreSub.fTimeout, sSub.c_str());
		}
		if (eSub == kRunning)
		{
			sResult = "explore: " + sSub;
			return kRunning;
		}
		Log(m_ExploreSub.sId, eSub == kOk ? "ok" : "fail", sSub);
		std::string sSubName = m_ExploreSub.aArgs.empty() ? "" : m_ExploreSub.aArgs[0];
		if (m_Explore.nSubObject >= 0 && eSub == kOk) m_Explore.aObjects[m_Explore.nSubObject].bUsed = true;
		if (eSub == kOk) m_Explore.aUsed.push_back(m_ExploreSub.sVerb == "talk" ? "talk " + sSubName : sSubName);
		m_Explore.bSub = false;
		ReleaseAll();
		cmd.nStage = 2;
	}
	if (cmd.nStage == 4)
	{
		Mover::State eMove = UpdateMove(cmd.move);
		bool bDone = m_Explore.nTarget < 0 || m_Explore.aVolumes[m_Explore.nTarget].bVisited;
		if (!bDone && eMove == Mover::kArrived)
		{
			m_Explore.aVolumes[m_Explore.nTarget].bVisited = true;
			if (!m_Explore.aVolumes[m_Explore.nTarget].bReachable)
			{
				int nNew = ExploreExpand(m_Explore.nTarget);
				Log(cmd.sId, "info", Format("reached volume %d off the graph: %d more volumes", m_Explore.nTarget, nNew));
			}
			bDone = true;
		}
		bool bTooLong = !bDone && Now() - m_Explore.fWalkStart > kExploreWalkTime;
		if (!bDone && (eMove == Mover::kFailed || bTooLong))
		{
			ExploreVolume& vol = m_Explore.aVolumes[m_Explore.nTarget];
			vol.nFails++;
			Log(cmd.sId, "info", Format("cannot reach volume %d (%.0f %.0f %.0f), try %d%s", m_Explore.nTarget, (vol.vMin.x + vol.vMax.x) / 2.0f, vol.vMin.y,
				(vol.vMin.z + vol.vMax.z) / 2.0f, vol.nFails, bTooLong ? Format(": no arrival after %.0f s", kExploreWalkTime).c_str() : ""));
			bDone = true;
		}
		if (!bDone)
		{
			sResult = Format("explore: walk to volume %d", m_Explore.nTarget);
			return kRunning;
		}
		cmd.move.eState = Mover::kIdle;
		ReleaseAll();
		cmd.nStage = 2;
	}
	if (cmd.nStage != 2) return kRunning;

	// A decision window blocks the play: the walk takes choice 1.
	if (g_pDecision && g_pDecision->IsVisible() && !g_pDecision->IsArchiveBin())
	{
		m_ExploreSub = Command();
		m_ExploreSub.sId = Format("%sa%d", cmd.sId.c_str(), m_Explore.nSubs++);
		m_ExploreSub.sVerb = "answer";
		m_ExploreSub.aArgs.push_back("1");
		m_ExploreSub.sLine = "answer 1";
		StartCommand(m_ExploreSub);
		m_ExploreSub.fTimeout = 10.0f;
		Log(m_ExploreSub.sId, "start", m_ExploreSub.sLine + " (explore: a decision window is open)");
		m_Explore.bSub = true;
		m_Explore.nSubObject = -1;
		cmd.nStage = 3;
		return kRunning;
	}
	// A character with a talk icon first: the story levels open their doors after a talk.
	std::string sTalker = FirstTalker();
	if (bUse && !sTalker.empty() && m_Explore.mapTalks[sTalker] < 2)
	{
		m_Explore.mapTalks[sTalker]++;
		m_ExploreSub = Command();
		m_ExploreSub.sId = Format("%st%d", cmd.sId.c_str(), m_Explore.nSubs++);
		m_ExploreSub.sVerb = "talk";
		m_ExploreSub.aArgs.push_back(sTalker);
		m_ExploreSub.sLine = "talk " + sTalker;
		StartCommand(m_ExploreSub);
		m_ExploreSub.fTimeout = 60.0f;
		Log(m_ExploreSub.sId, "start", m_ExploreSub.sLine + " (explore: a talk icon)");
		m_Explore.bSub = true;
		m_Explore.nSubObject = -1;
		cmd.nStage = 3;
		return kRunning;
	}
	// The objects near the player next.
	if (bUse)
	{
		uint32 nHealth = g_pPlayerStats->GetHealth(), nMaxHealth = g_pPlayerStats->GetMaxHealth();
		uint32 nEnergy = g_pPlayerStats->GetEnergy(), nMaxEnergy = g_pPlayerStats->GetMaxEnergy();
		for (size_t o = 0; o < m_Explore.aObjects.size(); ++o)
		{
			ExploreObject& obj = m_Explore.aObjects[o];
			if (obj.bUsed || obj.nTries >= 2 || FlatDist(obj.vPos, vPos) > 500.0f || fabsf(obj.vPos.y - vFeet.y) > 200.0f) continue;
			bool bWant = (obj.sClass == "CoreDump" && (obj.nA > 0 || nHealth < nMaxHealth || nEnergy < nMaxEnergy))
				|| (obj.sClass == "PatchRoutine" && ((obj.nA > 0 && nHealth < nMaxHealth) || (obj.nB > 0 && nEnergy < nMaxEnergy)))
				|| (obj.sClass != "CoreDump" && obj.sClass != "PatchRoutine" && obj.sClass != "ArchiveBin" && obj.sClass != "ExitTrigger" && obj.nB == 1);
			if (!bWant) continue;
			obj.nTries++;
			m_ExploreSub = Command();
			m_ExploreSub.sId = Format("%su%d", cmd.sId.c_str(), m_Explore.nSubs++);
			m_ExploreSub.sVerb = "use";
			m_ExploreSub.aArgs.push_back(obj.sName);
			m_ExploreSub.sLine = "use " + obj.sName;
			StartCommand(m_ExploreSub);
			m_ExploreSub.fTimeout = 60.0f;
			Log(m_ExploreSub.sId, "start", m_ExploreSub.sLine + Format(" (explore: a %s within %.0f)", obj.sClass.c_str(), FlatDist(obj.vPos, vPos)));
			m_Explore.bSub = true;
			m_Explore.nSubObject = (int)o;
			cmd.nStage = 3;
			return kRunning;
		}
	}
	int nBest = -1;
	float fBest = 0.0f;
	for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
	{
		const ExploreVolume& vol = m_Explore.aVolumes[i];
		if (!vol.bReachable || vol.bVisited || vol.bExit || vol.nFails >= 2) continue;
		LTVector vCenter((vol.vMin.x + vol.vMax.x) / 2.0f, vol.vMax.y, (vol.vMin.z + vol.vMax.z) / 2.0f);
		if (fRadius > 0.0f && FlatDist(vCenter, cmd.vStand) > fRadius && FlatDist(vCenter, vPos) > fRadius) continue;
		LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
		float fCost = FlatDist(vNear, vFeet) + 2.0f * fabsf(vNear.y - vFeet.y) + 400.0f * (float)vol.nFails;
		if (nBest < 0 || fCost < fBest)
		{
			nBest = (int)i;
			fBest = fCost;
		}
	}
	// The graph has gaps (a jump, a lift, a door): after the graph, try the nearest volumes off it with the walk.
	bool bOffGraph = false;
	for (size_t i = 0; nBest < 0 && m_Explore.nOffTries < kExploreOffTries && i < m_Explore.aVolumes.size(); ++i)
	{
		const ExploreVolume& vol = m_Explore.aVolumes[i];
		if (vol.bReachable || vol.bExit || vol.nFails > 0) continue;
		LTVector vCenter((vol.vMin.x + vol.vMax.x) / 2.0f, vol.vMax.y, (vol.vMin.z + vol.vMax.z) / 2.0f);
		if (fRadius > 0.0f && FlatDist(vCenter, cmd.vStand) > fRadius && FlatDist(vCenter, vPos) > fRadius) continue;
		LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
		float fCost = FlatDist(vNear, vFeet) + 2.0f * fabsf(vNear.y - vFeet.y);
		if (!bOffGraph || fCost < fBest)
		{
			bOffGraph = true;
			fBest = fCost;
		}
	}
	if (bOffGraph)
	{
		for (size_t i = 0; i < m_Explore.aVolumes.size(); ++i)
		{
			const ExploreVolume& vol = m_Explore.aVolumes[i];
			if (vol.bReachable || vol.bExit || vol.nFails > 0) continue;
			LTVector vNear(LTCLAMP(vFeet.x, vol.vMin.x, vol.vMax.x), LTCLAMP(vFeet.y, vol.vMin.y, vol.vMax.y), LTCLAMP(vFeet.z, vol.vMin.z, vol.vMax.z));
			if (FlatDist(vNear, vFeet) + 2.0f * fabsf(vNear.y - vFeet.y) <= fBest)
			{
				nBest = (int)i;
				break;
			}
		}
		m_Explore.nOffTries++;
		Log(cmd.sId, "info", Format("the graph has no more volumes: try volume %d off the graph (%d of %d)", nBest, m_Explore.nOffTries, kExploreOffTries));
	}
	if (nBest < 0)
	{
		sResult = ExploreReport();
		return kOk;
	}
	m_Explore.nTarget = nBest;
	const ExploreVolume& vol = m_Explore.aVolumes[nBest];
	LTVector vGoal((vol.vMin.x + vol.vMax.x) / 2.0f, vol.vMax.y, (vol.vMin.z + vol.vMax.z) / 2.0f);
	float fGoalRadius = LTMAX(24.0f, LTMIN(96.0f, LTMIN(vol.vMax.x - vol.vMin.x, vol.vMax.z - vol.vMin.z) / 2.0f - 24.0f));
	StartMove(cmd.move, vGoal, fGoalRadius, Mover::kVolumes, false, true);
	m_Explore.fWalkStart = Now();
	cmd.nStage = 4;
	sResult = Format("explore: walk to volume %d", nBest);
	return kRunning;
}

std::string CTestBot::PoseText(const Command& cmd) const
{
	if (cmd.nPose < 0 || cmd.nPose >= (int)cmd.aPoses.size())
		return Format(" without a pose, approach %d", cmd.nApproach);
	const TestBotPose::Pose& pose = cmd.aPoses[cmd.nPose];
	LTVector vDir = pose.vAim - (pose.vFeet + LTVector(0.0f, GetEyePos().y - pose.vFeet.y, 0.0f));
	return Format(" from pose %d at (%.0f %.0f %.0f), yaw %.0f, pitch %.0f, ray %.0f of %.0f, approach %d", cmd.nPose + 1,
		pose.vFeet.x, pose.vFeet.y, pose.vFeet.z, MATH_RADIANS_TO_DEGREES(Yaw(vDir)), MATH_RADIANS_TO_DEGREES(Pitch(vDir)), pose.fRayDist, pose.fRange, cmd.nApproach);
}

void CTestBot::PlanPoses(Command& cmd)
{
	cmd.aPoses.clear();
	cmd.nPose = -1;
	cmd.nPoseChecked = -1;
	cmd.pPoseSearch.reset();
	cmd.move = Mover();
	cmd.nApproach++;
	if (!cmd.hTarget)
	{
		Log(cmd.sId, "info", "no activation pose: the object is not on the client; walk at it and aim with the sweep");
		return;
	}
	if (g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, cmd.hTarget))
	{
		Log(cmd.sId, "info", "no activation pose for a character: walk at it and aim with the sweep");
		return;
	}
	g_pLTClient->GetObjectPos(cmd.hTarget, &cmd.vTarget);
	TestBotPose::Target target;
	target.hObject = cmd.hTarget;
	target.vCenter = cmd.vTarget;
	target.vDims = cmd.vDims;
	target.bOwnHit = cmd.sClass == "BinaryBit";
	target.bCharacter = false;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet = vPos - LTVector(0.0f, vDims.y, 0.0f);
	LTVector vEye = GetEyePos();
	TestBotPose::RayResult ray;
	LTVector vHereAim;
	HOBJECT hMiss = LTNULL;
	if (TestBotPose::FindAim(target, vEye, vHereAim, ray, hMiss) >= 0)
	{
		TestBotPose::Pose pose;
		pose.vFeet = vFeet;
		pose.vAim = vHereAim;
		pose.fRayDist = ray.fDist;
		pose.fRange = ray.fRange;
		pose.fCost = 0.0f;
		cmd.aPoses.push_back(pose);
		cmd.nPose = 0;
		Log(cmd.sId, "info", "the player stands at an activation pose:" + PoseText(cmd));
		return;
	}
	std::string sNote;
	TestBotPose::Find(target, vFeet, vDims, vEye.y - vFeet.y, cmd.aPoses, sNote);
	for (size_t i = 0; i < cmd.aPoses.size();)
	{
		bool bTried = false;
		for (size_t j = 0; j < cmd.aTriedPoses.size() && !bTried; ++j) bTried = FlatDist(cmd.aPoses[i].vFeet, cmd.aTriedPoses[j]) < 40.0f;
		if (bTried) cmd.aPoses.erase(cmd.aPoses.begin() + i);
		else ++i;
	}
	if (cmd.aPoses.empty())
	{
		Log(cmd.sId, "info", "no activation pose: " + sNote + "; walk at the object and aim with the sweep");
		return;
	}
	cmd.nPose = 0;
	Log(cmd.sId, "info", Format("activation pose 1 of %u:", (unsigned)cmd.aPoses.size()) + PoseText(cmd) + "; " + sNote);
}

bool CTestBot::UnreachableObject(const Command& cmd, std::string& sResult) const
{
	// m04-02 t97d: every pose of EndlessEnergy01 (2738 away) had no walk path; the walk at the object went straight
	// off a ledge (a fall of 760). With "reachable" (refill), a far object that no pose can reach is not a walk target.
	// Without it, the walk at the object stays: m04-03 reaches Health01 this way (campaign-b2: "without a pose, approach 2").
	bool bReachable = false;
	for (size_t i = 0; i < cmd.aArgs.size(); ++i) bReachable = bReachable || Lower(cmd.aArgs[i]) == "reachable";
	if (!bReachable) return false;
	const float kFarObject = 600.0f;
	const int kNoPathPoses = 2;	// more pose walks only move the player about (t88a: onto a ledge, then a fall)
	if (cmd.nNoPathPoses < kNoPathPoses || cmd.nNoPathPoses < (int)cmd.aTriedPoses.size()) return false;
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	float fFlat = FlatDist(vPos, cmd.vTarget);
	if (fFlat < kFarObject) return false;
	sResult = Format("no walk path to any of %u activation poses, and the object is %.0f away: no straight walk at it",
		(unsigned)cmd.aTriedPoses.size(), fFlat);
	return true;
}

void CTestBot::NextPose(Command& cmd, const std::string& sWhy, bool bApproached)
{
	Log(cmd.sId, "info", Format(bApproached ? "pose %d fails: " : "pose %d skipped before the approach: ", cmd.nPose + 1) + sWhy);
	if (sWhy.compare(0, 12, "no walk path") == 0) cmd.nNoPathPoses++;
	cmd.aTriedPoses.push_back(cmd.aPoses[cmd.nPose].vFeet);
	cmd.move = Mover();
	cmd.nStage = 1;
	cmd.fStageTime = Now();
	cmd.nAimFlips = 0;
	cmd.nAimAgain = 0;
	cmd.bAimOn = false;
	std::string sUnused;
	const size_t kMaxPoses = 6;
	if (cmd.aTriedPoses.size() < kMaxPoses && !UnreachableObject(cmd, sUnused))
	{
		for (size_t i = (size_t)cmd.nPose + 1; i < cmd.aPoses.size(); ++i)
		{
			bool bNear = false;
			for (size_t j = 0; j < cmd.aTriedPoses.size() && !bNear; ++j) bNear = FlatDist(cmd.aPoses[i].vFeet, cmd.aTriedPoses[j]) < 40.0f;
			if (bNear) continue;
			cmd.nPose = (int)i;
			if (bApproached) cmd.nApproach++;
			Log(cmd.sId, "info", Format("activation pose %d of %u:", cmd.nPose + 1, (unsigned)cmd.aPoses.size()) + PoseText(cmd));
			return;
		}
	}
	Log(cmd.sId, "info", Format("no activation pose left after %u tries: walk at the object and aim with the sweep", (unsigned)cmd.aTriedPoses.size()));
	cmd.nPose = -1;
	cmd.nTries = 0;
	cmd.nApproach++;
}

void CTestBot::UpdatePoseWalk(Command& cmd)
{
	const TestBotPose::Pose& pose = cmd.aPoses[cmd.nPose];
	float fNow = Now();
	LTVector vPos, vDims;
	GetPlayerPos(vPos, vDims);
	LTVector vFeet = vPos - LTVector(0.0f, vDims.y, 0.0f);
	float fFlat = FlatDist(vFeet, pose.vFeet);
	if (cmd.hTarget)
	{
		LTVector vNow;
		g_pLTClient->GetObjectPos(cmd.hTarget, &vNow);
		if (vNow.Dist(cmd.vTarget) > 24.0f)
		{
			Log(cmd.sId, "info", Format("the object moved %.0f: plan the poses again", vNow.Dist(cmd.vTarget)));
			cmd.nApproach--;
			PlanPoses(cmd);
			return;
		}
	}
	bool bAtPose = fFlat <= 14.0f && fabsf(vFeet.y - pose.vFeet.y) < 30.0f;
	if (cmd.move.eState == Mover::kIdle)
	{
		if (bAtPose)
		{
			cmd.nStage = 2;
			cmd.fStageTime = fNow;
			cmd.nAimFlips = 0;
			cmd.bAimOn = false;
			cmd.bLiveAim = false;
			return;
		}
		StartMove(cmd.move, pose.vFeet, 10.0f, Mover::kVolumes, false, true);
		cmd.fPoseBest = fFlat;
		cmd.fPoseBestTime = fNow;
		return;
	}
	Mover::State eMove = UpdateMove(cmd.move);
	if (eMove == Mover::kFailed)
	{
		NextPose(cmd, "the walk fails: " + cmd.move.sNote);
		return;
	}
	if (eMove == Mover::kMoving && UpdatePoseCheck(cmd)) return;
	// A stuck walk without a grid path to the pose does not get there: the next pose is better than the retries.
	if (cmd.move.nStuck > 0 && cmd.move.sNote.compare(0, 12, "no walk path") == 0)
	{
		NextPose(cmd, "no walk path to the pose: " + cmd.move.sNote);
		return;
	}
	if (eMove == Mover::kArrived)
	{
		if (fFlat > 24.0f)
		{
			NextPose(cmd, Format("the walk ends %.0f from the pose", fFlat));
			return;
		}
		cmd.nStage = 2;
		cmd.fStageTime = fNow;
		cmd.nAimFlips = 0;
		cmd.bAimOn = false;
		cmd.bLiveAim = false;
		return;
	}
	// Near the pose, a walk that turns back and forth and comes no nearer is an oscillation.
	if (fFlat < cmd.fPoseBest - 8.0f)
	{
		cmd.fPoseBest = fFlat;
		cmd.fPoseBestTime = fNow;
	}
	else if (fFlat < 160.0f && fNow - cmd.fPoseBestTime > 4.0f)
	{
		NextPose(cmd, Format("oscillation: no progress for 4 s at %.0f from the pose", fFlat));
	}
}

// If the dry run of the walk plan stops before the pose, a grid search from the start of the last walk tells before
// the approach whether the pose is on the grid of the way. It runs some cells each frame, while the walk goes on.
// It tests each step with the player box, as the grid plan of a walk without progress does.
// Returns true if the pose is skipped.
bool CTestBot::UpdatePoseCheck(Command& cmd)
{
	const int kCellsPerFrame = 150;
	if (!cmd.move.bLastBlocked) return false;
	if (!cmd.pPoseSearch)
	{
		if (cmd.nPoseChecked == cmd.nPose) return false;
		LTVector vPos, vDims;
		GetPlayerPos(vPos, vDims);
		cmd.pPoseSearch = std::make_shared<TestBotNav::Search>(cmd.move.vLastLegFrom, cmd.aPoses[cmd.nPose].vFeet, vDims, 24.0f, true, m_fMaxClimb, m_fMaxGap, true);
		cmd.nPoseChecked = cmd.nPose;
		cmd.nPoseCheckFrames = 0;
		cmd.fPoseCheckMs = cmd.fPoseCheckMaxMs = 0.0;
	}
	double fStart = RealTime();
	TestBotNav::Search::Result eResult = cmd.pPoseSearch->Step(kCellsPerFrame);
	double fMs = (RealTime() - fStart) * 1000.0;
	cmd.fPoseCheckMs += fMs;
	cmd.fPoseCheckMaxMs = LTMAX(cmd.fPoseCheckMaxMs, fMs);
	++cmd.nPoseCheckFrames;
	if (eResult == TestBotNav::Search::kRunning) return false;
	std::shared_ptr<TestBotNav::Search> pSearch = cmd.pPoseSearch;
	cmd.pPoseSearch.reset();
	const LTVector& vFrom = cmd.move.vLastLegFrom;
	std::string sStats = Format("%d cells in %d frames, %.0f ms, at most %.1f ms in a frame", pSearch->Cells(), cmd.nPoseCheckFrames,
		cmd.fPoseCheckMs, cmd.fPoseCheckMaxMs);
	if (eResult == TestBotNav::Search::kFound)
	{
		Log(cmd.sId, "info", Format("pose %d: the grid reaches it from (%.0f %.0f %.0f), the start of the last walk (", cmd.nPose + 1, vFrom.x, vFrom.y, vFrom.z) + sStats + ")");
		return false;
	}
	if (!pSearch->Exhausted())
	{
		Log(cmd.sId, "info", Format("pose %d: the grid check stops at the cell limit (", cmd.nPose + 1) + sStats + "): the walk goes on");
		return false;
	}
	NextPose(cmd, Format("no walk path on the grid from (%.0f %.0f %.0f), the start of the last walk (", vFrom.x, vFrom.y, vFrom.z) + sStats + ")", false);
	return true;
}

bool CTestBot::AimFromLiveEye(Command& cmd)
{
	TestBotPose::Pose& pose = cmd.aPoses[cmd.nPose];
	TestBotPose::Target target;
	target.hObject = cmd.hTarget;
	target.vCenter = cmd.vTarget;
	target.vDims = cmd.vDims;
	target.bOwnHit = cmd.sClass == "BinaryBit";
	target.bCharacter = false;
	const LTVector vEye = GetEyePos();
	const float fUp = LTMIN(cmd.vDims.y * 0.6f, 24.0f);
	const LTVector aAims[] = { pose.vAim, cmd.vTarget, cmd.vTarget + LTVector(0.0f, fUp, 0.0f), cmd.vTarget - LTVector(0.0f, fUp, 0.0f),
		pose.vAim + LTVector(0.0f, 8.0f, 0.0f), pose.vAim - LTVector(0.0f, 8.0f, 0.0f) };
	for (size_t i = 0; i < sizeof(aAims) / sizeof(aAims[0]); ++i)
	{
		TestBotPose::RayResult ray = TestBotPose::TestRay(target, vEye, aAims[i]);
		if (!ray.bOk) continue;
		Log(cmd.sId, "info", Format("no target after 1 s of aim: aim point %d from the live eye at (%.0f %.0f %.0f), %.0f from the pose eye, ray %.0f of %.0f",
			(int)i + 1, vEye.x, vEye.y, vEye.z, vEye.Dist(pose.vFeet) , ray.fDist, ray.fRange));
		pose.vAim = aAims[i];
		return true;
	}
	return false;
}

void CTestBot::UpdatePoseAim(Command& cmd)
{
	const TestBotPose::Pose& pose = cmd.aPoses[cmd.nPose];
	float fNow = Now();
	float fAimTime = fNow - cmd.fStageTime;
	CTargetMgr* pTargetMgr = g_pPlayerMgr->GetTargetMgr();
	cmd.vAim = pose.vAim;
	AimAt(cmd.vAim);
	HOBJECT hTarget = pTargetMgr->GetTargetObject();
	bool bOnTarget = hTarget && hTarget == cmd.hTarget;
	if (hTarget && !bOnTarget && cmd.sClass != "BinaryBit" && pTargetMgr->CanActivateTarget()
		&& !g_pGameClientShell->GetSFXMgr()->FindSpecialFX(SFX_CHARACTER_ID, hTarget))
	{
		LTVector vHit;
		g_pLTClient->GetObjectPos(hTarget, &vHit);
		bOnTarget = vHit.Dist(cmd.vTarget) <= cmd.vDims.Mag() + 24.0f;
	}
	if (fAimTime < 0.1f) return;
	if (bOnTarget != cmd.bAimOn)
	{
		cmd.bAimOn = bOnTarget;
		if (++cmd.nAimFlips >= 5)
		{
			NextPose(cmd, "oscillation: the reticle goes on and off the object");
			return;
		}
	}
	if (bOnTarget)
	{
		if (!pTargetMgr->IsTargetInRange())
		{
			NextPose(cmd, Format("the reticle targets the object at %.0f, out of the range", pTargetMgr->GetTargetRange()));
			return;
		}
		cmd.nStage = 3;
		cmd.hPress = hTarget;
		cmd.fStageTime = fNow;
		cmd.sValue = pTargetMgr->GetTargetString();
		Log(cmd.sId, "info", Format("press after %.1f s of aim,", fAimTime) + PoseText(cmd));
		return;
	}
	if (fAimTime > 1.0f && !cmd.bLiveAim && AimFromLiveEye(cmd))
	{
		cmd.bLiveAim = true;
		cmd.fStageTime = fNow;
		cmd.nAimFlips = 0;
		cmd.bAimOn = false;
		return;
	}
	if (fAimTime > 1.0f)
	{
		NextPose(cmd, Format("the reticle targets %s after 1 s of aim", hTarget ? (pTargetMgr->GetTargetString()[0] ? pTargetMgr->GetTargetString() : "an object without a prompt") : "nothing"));
	}
}
