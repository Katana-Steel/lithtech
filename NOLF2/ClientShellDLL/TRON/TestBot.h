#ifndef __TEST_BOT_H__
#define __TEST_BOT_H__

#include "ltbasetypes.h"
#include "TestBotNav.h"
#include <deque>
#include <map>
#include <string>
#include <vector>

// Test tool: LT_TESTBOT=<file> turns on a bot that plays the player for test agents. It is off by default.
// The bot reads command lines from the file (the same rename-then-read pattern as LT_DEBUG_INPUTFILE), runs
// them one after the other, and writes one result line per command to <file>.log. It drives the player with
// the game commands (forward, jump, fire, activate...) and the view angles, so the normal movement, weapon
// and activation code runs. docs/macos.md lists the commands.
class CTestBot
{
	public :

		static CTestBot&	Instance();
		static bool			IsEnabled();

		// Called at the start of each client frame, before the interface and the player update.
		void	Update();
		void	OnMessage(ILTMessage_Read* pMsg);
		// Called each time the player enters a world: a new level or a load.
		void	OnEnterWorld();

		bool	IsHeld(int nCommand) const;

	private :

		CTestBot();

		enum Status { kRunning, kOk, kFail };

		struct Reply
		{
			bool		bDone;
			bool		bOk;
			HOBJECT		hObject;
			std::string	sText;
			double		fSent;
		};

		// Walks the player along a path: the AI volume path of the server, the grid path of TestBotNav, or a straight line.
		struct Mover
		{
			Mover();
			enum State { kIdle, kWaitPath, kMoving, kArrived, kFailed };
			enum Mode { kVolumes, kGrid, kStraight };
			State		eState;
			Mode		eMode;
			std::vector<TestBotNav::PathPoint>	aPoints;
			size_t		nNext;
			LTVector	vGoal;
			LTVector	vFrom;
			LTVector	vLast;		// the player position at the last update, to see a teleport
			float		fRadius;
			bool		bWalk;
			bool		bFloorGoal;	// the goal is a floor point, not the centre of an object
			bool		bJumpDone;	// the jump to the current point is done
			float		fJumpTime;
			bool		bRunUp;		// backing up before a jump
			int			nJumps;		// the jumps to the current point
			bool		bLegReplanned;	// the grid planned the current leg again after a stop
			uint32		nRequest;
			float		fCheckTime;
			float		fCheckDist;
			float		fCheckY;
			int			nStuck;
			float		fActionUntil;
			int			nAction;
			int			nReplans;
			int			nDropReplans;	// the grid plans after a drop ahead, during this walk
			uint32		nHazardRequest;	// the request for the damage volumes
			float		fHazardTime;
			float		fHazardWait;	// the start of a wait for a damage volume ahead to turn off, or -1
			std::vector<std::string>	aExclude;	// the AI volume links that the player box cannot pass, for this goal
			int			nAIPlans;	// the AI volume paths asked for this goal
			bool		bNoStraight;	// without a path on the AI volumes or the grid, the walk fails: no straight line (a fight walk)
			uint32		nSeenRequest;	// sneak: the request for the AIs that see the way
			float		fSeenTime;
			std::string	sSeenHere;	// sneak: the AIs that see the player position, and the way ahead
			std::string	sSeenAhead;
			float		fSneakWait;	// the start of a sneak wait, or -1
			std::string	sNote;
		};

		struct Command
		{
			Command();
			std::string	sId;
			std::string	sLine;
			std::string	sVerb;
			std::string	sRest;
			std::vector<std::string>	aArgs;
			float		fStart;
			float		fTimeout;
			int			nStage;
			float		fStageTime;
			uint32		nRequest;
			HOBJECT		hTarget;
			std::string	sTarget;
			std::string	sClass;		// use: the server class of the target
			HOBJECT		hPress;		// use: the object that the press must reach
			LTVector	vTarget;
			LTVector	vDims;
			LTVector	vAim;
			LTVector	vStand;		// use: the place to stand for the next try
			int			nTries;
			int			nPresses;
			bool		bTarget;
			float		fValue;
			double		fReal;		// a real time or a file time
			int			nValue;
			int			nChosenSlot;	// the slot that a download chose, or -1. A guard fight does not reset it.
			int			nUseHealth;	// use: the health and the energy before the activation, for the result
			int			nUseEnergy;
			int			nUseLast;	// use: the health plus the energy at the last frame
			float		fRiseTime;	// use: the last rise of the health or the energy
			bool		bTransferSeen;	// use: an energy transfer started after the press
			std::string	sValue;
			size_t		nMsgSeen;
			std::vector<float>	aClauseTimes;	// wait-for enemy: the last time that each clause was true
			Mover		move;
		};

		struct LevelMsg
		{
			std::string	sSender;
			std::string	sOwner;		// the default target of the command, for example the trigger
			std::string	sTargets;
			std::string	sMsg;
			uint8		nFlags;
		};

		// The fight data of the server (TestBotThreats) and what the fight tracks between two frames.
		// The fight strategy against an AI weapon, from its retail data. The held block stops only a disc; an area weapon hurts
		// through the block; a hitscan weapon hits at once, so only cover helps.
		enum EWeaponClass { kWeaponNone, kWeaponDisc, kWeaponArea, kWeaponHitscan, kWeaponMelee, kWeaponProjectile };
		struct ThreatInfo
		{
			std::string	sName;
			LTVector	vPos;
			float		fHalfHeight;
			float		fDist;
			bool		bLos;
			bool		bTargetsPlayer;
			bool		bCanShoot;
			float		fHealth, fMaxHealth;
			float		fRangeMin, fRangeMax;	// AttackRangedRange of the AI brain
			std::string	sWeapon;
			// The retail AI data: the AI weapon type (1 ranged, 2 melee, 3 thrown), the range status of the brain for it
			// (0 ok, 1 too close, 2 too far, -1 no target), the thrown and melee ranges, the burst interval, the ammo damage,
			// the area damage radius and the projectile speed (0 for a vector or melee weapon).
			int			nAIWeaponType, nRangeStatus;
			float		fThrownMin, fThrownMax, fMeleeMax, fBurstMin, fBurstMax;
			int			nDamage, nAreaRadius, nProjectileSpeed;
			std::string	sState;
			LTVector	vVel;	// the velocity of the AI on the server
			bool		bFireLocked;	// a locked fire animation: the shot goes along vTorso if the player is more than 30 degrees off it
			LTVector	vTorso;		// the flat torso forward of the AI
			int			nClass;		// EWeaponClass of the weapon of the AI
			// The ammo in the clip of the primary weapon (-1: none), and the block of the AI. An IC blocks a disc only with a disc
			// in its clip (CAIGoalDeflect::HandleGoalSenseTrigger): its disc is out between its throw and its catch.
			int			nClip;
			bool		bDefending;
			bool		bStuckBlock;	// see mapStuckBlock
		};
		struct Projectile
		{
			LTVector	vPos, vVel;
			bool		bDisc;	// a disc: the disc of the player blocks it. A ball or a mortar must be dodged.
			std::string	sFirer;
		};
		struct Finder
		{
			std::string	sName;
			LTVector	vPos;
			bool		bSees;		// a clear line from the Finder to the player: it can fire
			float		fHealth;
			LTVector	vVel;
		};
		struct Rezzer
		{
			std::string	sName;
			LTVector	vPos;
			bool		bDisabled, bCanDisable, bSpawning;
		};
		struct FightData
		{
			std::string	sWorld;
			uint32		nThreatRequest;
			float		fThreatTime;
			bool		bThreatAnswer;
			uint32		nCoverRequest;
			float		fCoverTime;
			std::vector<ThreatInfo>	aEnemies;
			std::vector<Projectile>	aProjectiles;
			std::vector<std::pair<std::string, LTVector> >	aHealth;	// core dumps and patch routines
			std::vector<float>	aHealthGives;	// the health that each item of aHealth gives now, -1 for a patch without end
			std::vector<float>	aEnergyGives;	// the energy that each item of aHealth gives now, -1 if unknown
			std::vector<LTVector>	aCover;
			std::vector<Rezzer>	aRezzers;
			std::vector<Finder>	aFinders;
			int			nFinderShots;	// the throws at a Finder
			float		fLastThreat;	// the last time an enemy or a Finder could shoot the player, or an enemy was in the line of fire
			float		fLastTarget;	// the last time the fight had a target
			std::string	sRezzerTo;	// the rezzer that the fight walks to, to disable it
			float		fRezzerStart;
			float		fAtRezzer;
			int			nRezzers;	// the rezzers that the bot disabled
			std::map<HOBJECT, std::pair<LTVector, float> >	mapLast;	// the last position and time of each target
			std::map<HOBJECT, LTVector>	mapVel;
			HOBJECT		hTarget;
			int			nTargetChanges;
			int			nBlocks, nDodges, nRetreats, nShots;
			bool		bRetreat;
			std::string	sRetreatTo;
			int			nItemHealth, nItemEnergy;	// the health and the energy at the start of the retreat, for the log
			int			nItemLast;	// the health plus the energy at the last frame at the item
			float		fItemRise;	// the last rise of the health or the energy at the item
			float		fLastShot;
			float		fDodgeUntil;
			int			nDodgeSide;
			float		fLastSeen;
			float		fActivateTime;
			std::map<std::string, bool>	mapLogged;	// the AI brains already in the log
			uint32		nDataRequest;	// the retail data of the AIs (aidata), asked when a new AI type comes
			std::map<std::string, bool>	mapBadItems;	// the core dumps that the bot cannot reach
			float		fRetreatStart;
			float		fAtItem;	// the time the player came in reach of the core dump, or -1
			float		fCoverUntil;	// the end of the stay at a cover node
			float		fLastFinderHit;	// the time of the last Finder hit on the player
			LTVector	vCover;
			bool		bBlockNow;
			LTVector	vBlockAt;	// the projectile that the block faces
			int			nRetreatFails;
			float		fLastHealth;
			float		fBigHit;	// the largest loss of health in one hit, as a fraction of the maximum
			float		fNoChaseUntil;	// no chase before this time: the last chase had no path
			LTVector	vStart;	// the player position at the start of the fight
			float		fNotPlaying;	// the start of a time out of play (a window, a cinematic), or -1
			bool		bNotPlayingLogged;
			float		fStartTime;
			std::map<std::string, float>	mapEnemyHealth;	// the last health of each enemy on the server
			int			nHits;		// the health drops of the enemies
			float		fDamageDealt;
			float		fHealthLost;	// the health that the player lost, in points
			uint32		nLastHealthPoints;
			float		fPressTime;	// the press of the last throw, or -1 after the disc left the hand
			float		fReleaseSum;	// the time from the press to the release of each throw
			int			nReleases;
			float		fAimErrorSum;	// the distance from the aim point to the target at each release
			int			nWaits;		// the throws that waited for the disc of an IC to fly
			int			nClipHolds;	// the throws that waited while the target held its disc (its block was ready)
			float		fLastClipHold;
			bool		bDiscAway;
			int			nImpactsAtPress;	// the disc impacts on the server at the last press
			float		fLastRecall;
			int			nRecalls;
			float		fApproachUntil;
			float		fLastWait;
			float		fLastSwitch;
			float		fStrafeFor;	// the time of the strafe in one direction
			bool		bReserveLogged;
			int			nSwitchTo;	// the weapon of the last change, or -1
			std::map<int, bool>	mapBadWeapons;	// the weapons that a change did not select
			bool		bWeaponsLogged;
			int			nConeDodges;	// the locked throws that the bot ran out of the fire cone of
			int			nBallEscapes;	// the balls that the bot ran out of the area of
			int			nLockBlocks;	// the locked IC throws at the player while the disc was in the hand: a walk stops for them, to block
			float		fLastEscape;
			std::map<std::string, float>	mapLocked;	// the start of the locked fire animation of each AI in one
			std::map<std::string, int>	mapFlying;	// the projectiles of each AI in the air
			// The first impact of each disc of the player, from the server: throws, wall, enemy, other character, other, enemy blocked.
			int			aImpacts[6], aImpactBase[6];
			bool		bImpactBase;
			// The server test of the line of the next throw (fireline): the aim point, the answer for the eye and for one step
			// to each side (0 clear, 1 in the way), and its time.
			uint32		nLineRequest;
			float		fLineAsked;
			LTVector	vLineAimAsked;
			float		fLineHeldSince;	// the start of the hold of the throws for the line, or -1
			float		fLineTime;
			LTVector	vLineAim, vLineSide;
			int			anLine[3];
			std::string	sLineWhat;
			int			nLineHeld;	// the throws held because the line of the disc was not clear
			float		fLastLineHeld;
			std::map<std::string, float>	mapDamageBy;	// the health that each AI took from the player in this fight
			float		fPendingDamage;	// the health lost since the last answer of the server, for the next last damager
			std::map<std::string, float>	mapDamageByWeapon;
			// The AIs that keep the block on after the deflect state, without a disc in the clip: the time since then.
			// A disc does no damage to them. After kStuckBlockTime the fight leaves them.
			std::map<std::string, float>	mapStuckBlock;
			std::map<std::string, std::pair<LTVector, float> >	mapFinderLast;	// the last position of each Finder, and its time
		};
		FightData	m_Fight;
		float		m_fAreaKeepMax;	// the most that this fight backs off from an area damage projectile (fight areakeep <units>)
		bool		m_bLeadRelease;	// fight lead flight: the lead covers the flight only, not the release delay
		Status	UpdateFight(Command& cmd, std::string& sResult);
		Status	UpdateFightStep(Command& cmd, std::string& sResult);
		bool	ThrowPending(class CClientWeaponDisc* pDisc);
		void	ReadThreats();
		// The point to aim at on the hit box of a character, with the lead for the projectile speed. False if no point of
		// the hit box has a clear line of fire: a wall or another character is in the way.
		bool	FindAimPoint(HOBJECT hTarget, LTVector& vAim);
		// The distance from an AI with an area damage projectile (a ball): the projectile flies long enough for the player
		// to run out of the area radius. 0 for another weapon.
		float	AreaKeepDistance(const ThreatInfo* pThreat, float fPlayerRadius) const;
		static int	WeaponClass(const ThreatInfo& t);
		// The danger of an AI for the order of the targets: the class of its weapon, and the damage that it did to the player.
		float	WeaponDanger(const ThreatInfo& t) const;
		// Asks the server for the line of a disc throw from the eye and from one step to each side, and reads the answer.
		void	UpdateFireLine(const LTVector& vEye, const LTVector& vAim);
		// True if a step in the direction stays within kLeash of the start of the fight, or comes back toward it, and does
		// not lead onto a teleport pad.
		bool	InLeash(const LTVector& vDir) const;
		// A locked throw goes along the torso of the AI if the player is more than 30 degrees off it. If an AI that can hit
		// the player is in a locked throw, this holds the moves that take the player out of its fire cone, and returns true.
		bool	DodgeFireCone(const std::string& sId, const LTVector& vPos, float fRadius);
		// A ball of a Z-Lot lies on the floor and explodes about 1.8 s after the throw. If the player is in the area radius of
		// a ball that lies still, this holds the moves that take the player out, and returns true.
		bool	EscapeAreaProjectiles(const std::string& sId);
		bool		m_bConeDodge;	// fight nocone: no run out of the fire cone (an A/B of the dodge)
		bool		m_bClassic;	// fight classic: the rules of round 7 (block against each shooter, cone dodge for discs only, no line test), for an A/B
		// Holds the moves that walk the player in a flat world direction.
		void	HoldDirection(const LTVector& vDir);
		bool	HasLineOfFire(const LTVector& vFrom, const LTVector& vTo, HOBJECT hTarget) const;
		// The weapons of the player with their retail data, one per line.
		std::string	DescribeWeapons() const;
		// The best weapon of the player for a target at this distance: -1 if no weapon fits.
		int		ChooseWeapon(float fDist, bool bThreat) const;
		const ThreatInfo*	ThreatOf(HOBJECT hObj) const;
		bool					BlocksDisc(const ThreatInfo& t) const;
		int						DiscImpacts() const;
		std::string				ClipText(const std::string& sName) const;
		std::string				UseGainText(const Command& cmd) const;
		bool					HasDisc() const;
		std::string	FightCounts() const;
		// guard on: a walk stops while an enemy can shoot the player, and the fight runs first.
		void	UpdateGuard();
		void	UpdateHurtLog();
		bool		m_bGuard;
		float		m_fGuardRadius;
		bool		m_bGuardNoRezzer;	// "guard on <radius> norezzer": the guard fights go to no security rezzer
		uint32		m_nGuardRequest;
		float		m_fGuardPoll;
		float		m_fGuardQuietUntil;
		uint32		m_nGuardHealth;	// the health at the last guard poll
		uint32		m_nHurtHealth;	// the health at the last frame, outside a fight
		uint32		m_nHurtLost;
		int			m_nHurtRequest;
		bool		m_bGuardFight;
		Command		m_GuardCmd;
		float		m_fEnergyReserve;	// reserve <energy>: the fight keeps this energy for the level (a binary bit)
		// cinematics off (the default): the bot presses Space, as a player does, while a Camera that can skip is on.
		void	UpdateCinematic();
		bool		m_bSkipCinematics;
		uint32		m_nCameraRequest;
		float		m_fCameraPoll;
		float		m_fCinematicStart;
		std::string	m_sCinematicLogged;
		void	ReadCommandFile();
		void	AddCommand(const std::string& sLine);
		void	StartCommand(Command& cmd);
		Status	UpdateCommand(Command& cmd, std::string& sResult);
		void	FinishCommand(Status eStatus, const std::string& sResult);
		void	ApplyControls();
		void	ReleaseAll();

		void	Log(const std::string& sId, const char* szStatus, const std::string& sText);
		void	WriteStatus(bool bForce);
		std::string	DescribeClient();

		uint32	SendRequest(const std::string& sRequest);
		const Reply*	GetReply(uint32 nId);

		void	Hold(int nCommand) { m_abHeld[nCommand] = true; }
		void	SetView(float fYaw, float fPitch);
		void	AimAt(const LTVector& vPoint);

		void	StartMove(Mover& move, const LTVector& vGoal, float fRadius, Mover::Mode eMode, bool bWalk, bool bFloorGoal);
		void	SetPath(Mover& move, const std::vector<TestBotNav::PathPoint>& aPath);
		// Asks the server for a path on the AI volumes, without the excluded links.
		void	RequestAIPath(Mover& move);
		// A grid path where the AI volume path does not serve: it logs the reason and counts it.
		bool	FallBackToGrid(Mover& move, const std::string& sWhy, std::vector<TestBotNav::PathPoint>& aPath);
		// Excludes the link of the current point and asks the server again. False if the link is unknown or after too many tries.
		bool	AvoidLink(Mover& move, const std::string& sWhy);
		// The log prefix of a grid plan for one leg. On an AI volume path it is a fallback: it counts it.
		std::string	LegFallback(Mover& move, const std::string& sWhy);
		bool	PlanGrid(Mover& move, const LTVector& vGoal, bool bFloorGoal, std::vector<TestBotNav::PathPoint>& aPath);
		Mover::State	UpdateMove(Mover& move);
		Mover::State	UpdateMoveStep(Mover& move);
		// Asks the server for the damage volumes now and then, and gives the answer to TestBotNav. True after an answer.
		bool	UpdateDamageVolumes(Mover& move, float fEvery);
		bool	UpdateSneak(Mover& move, const LTVector& vPos, float fFeet);

		bool	IsPlaying() const;
		bool	GetPlayerPos(LTVector& vPos, LTVector& vDims) const;
		LTVector	GetEyePos() const;
		bool	HasLineOfSight(const LTVector& vFrom, const LTVector& vTo, HOBJECT hTarget) const;
		bool	HasFloorAhead(const LTVector& vDir, float fDrop = 64.0f, float fAhead = 40.0f) const;
		HOBJECT	FindEnemy(float fRadius, int& nHidden, LTVector& vAim) const;
		bool	ParseTarget(Command& cmd, size_t nArg);
		Status	ResolveTarget(Command& cmd, std::string& sResult);
		float	Now() const;

		bool	m_bInit;
		std::string	m_sFile;
		std::string	m_sLogFile;
		std::string	m_sStatusFile;
		std::string	m_sStateFile;
		std::deque<Command>	m_Queue;
		Command		m_Current;
		bool		m_bCurrent;
		int			m_nNextId;
		std::string	m_sLastResult;
		double		m_fNextStatus;

		uint32		m_nNextRequest;
		std::map<uint32, Reply>	m_Replies;
		std::vector<LevelMsg>	m_LevelMsgs;
		// The characters that show a talk icon (AskIcon, ListenIcon, SayIcon), from the level messages. Key: lower case name.
		std::map<std::string, std::string>	m_Talkers;
		// The unlocked triggers that the player can walk into, the newest last. A trigger leaves the list when it fires or locks.
		std::vector<std::pair<std::string, uint32> >	m_WalkIns;	// name, number of the unlock message
		uint32		m_nMsgTotal;		// the number of level messages since the start
		uint32		m_nLastActionTotal;	// m_nMsgTotal at the start of the last action command
		void	TrackWalkIn(const LevelMsg& msg);
		std::string	m_sWorld;
		int			m_nWorldEntries;
		size_t		m_nLastStartMsgs;	// the message count at the start of the last action command
		void	TrackTalkIcon(const LevelMsg& msg);
		std::string	FirstTalker();
		static bool	IsFrom(const LevelMsg& msg, const std::string& sName);

		enum { kMaxCommands = 256 };
		bool		m_abHeld[kMaxCommands];
		bool		m_abWasHeld[kMaxCommands];
		bool		m_bFireLatched;
		bool		m_bSetView;
		float		m_fYaw;
		float		m_fPitch;
		float		m_fMaxClimb;	// the highest ledge that a jump reaches: the planner climbs it
		float		m_fMaxGap;		// the longest jump over a gap: the planner jumps it
		bool		m_bRun;			// "speed run": the player runs, whatever the "Always run" option
		bool		m_bCrouch;		// "speed crouch": the player walks crouched, with the lowest footstep volume
		bool		m_bSneak;		// "sneak on": a walk waits while an AI would see the next part of the path
		int			m_nAIPaths;		// the AI volume paths that the bot walked
		int			m_nFallbacks;	// the grid paths where the AI volume path did not serve
		int			m_nPathFails;	// the walks that failed
		int			m_nDeaths;
		bool		m_bWasDead;
};

#endif
