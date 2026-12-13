#ifndef __TEST_BOT_H__
#define __TEST_BOT_H__

#include "ltbasetypes.h"
#include "TestBotNav.h"
#include "TestBotPose.h"
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Test tool: LT_TESTBOT=<file> turns on a bot that plays the player for test agents. It is off by default.
// The bot reads command lines from the file (the same rename-then-read pattern as LT_DEBUG_INPUTFILE), runs
// them one after the other, and writes one result line per command to <file>.log. It drives the player with
// the game commands (forward, jump, fire, activate...) and the view angles, so the normal movement, weapon
// and activation code runs. docs/test-bot.md lists the commands.
class CCharacterFX;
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
			bool		bLastBlocked;	// the dry run of the last walk of the plan stops before the goal
			LTVector	vLastLegFrom;	// the start of that last walk
			uint32		nRequest;
			float		fCheckTime;
			float		fCheckDist;
			float		fBestDist;	// the nearest distance to the current point: a step back and forth is no progress
			float		fCheckY;
			int			nStuck;
			float		fActionUntil;
			int			nAction;
			int			nReplans;
			int			nStops;		// the progress checks without progress since the command started
			int			nDropReplans;	// the grid plans after a drop ahead, during this walk
			uint32		nHazardRequest;	// the request for the damage volumes
			float		fHazardTime;
			float		fHazardWait;	// the start of a wait for a damage volume ahead to turn off, or -1
			std::vector<std::string>	aExclude;	// the AI volume links that the player box cannot pass, for this goal
			std::vector<std::string>	aFixedExcluded;	// the links in aExclude that only a fixed world model blocks
			bool		bFixedAsDoor;	// the dry run passes a fixed world model as a door
			int			nDoorTried;	// the point where the walk pressed the activate key at a door, or -1
			bool		bDoorStop;	// a closed door stopped this walk: a goto waits for it to open
			int			nCharStops;	// the stops of this walk with a character in the way
			int			nAIPlans;	// the AI volume paths asked for this goal
			bool		bNoStraight;	// without a path on the AI volumes or the grid, the walk fails: no straight line (a fight walk, goto nostraight)
			bool		bNoDrop;	// goto nodrop: no drop check and no sneak at edges, to run across the small cracks of a walkway (m05-02)
			bool		bVolumes;	// the walk asks the AI volume paths: a replan asks one again
			int			nOffPlan;	// the replans for this goal after the player left the plan (a fall, a push, a failed jump)
			bool		bGround;	// vGround holds the feet at the last frame on the ground
			LTVector	vGround;
			LTVector	vJumpFrom;	// the feet at the start of the last jump
			bool		bDropWalk;	// the walk slowed down beside a drop
			float		fMapCheck;	// the game time of the last check of the path ahead against the perception map
			// The passages (x0, z0, x1, z1) that made a replan of this goal: the check does not stop at them again. The planner
			// and the check can read the passage at two heights (a floor over a floor), and then the new plan uses it again.
			struct CellLine { float x0, z0, x1, z1; };
			std::vector<CellLine>	aMapClosed;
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
			bool		bStartupWait;	// load, quickload: the wait for the main menu is in the log
			float		fValue;
			double		fReal;		// a real time or a file time
			int			nValue;
			int			nChosenSlot;	// the slot that a download chose, or -1. A guard fight does not reset it.
			int			nChooseAgain;	// download: the presses of the slot after the first one
			int			nNoPathPoses = 0;	// use: the activation poses that failed with no walk path
			std::string	sSkipped;	// use: the items of a window that the bot did not take, for the result
			std::vector<int>	aSlotPSets;	// download: the permission set of each bin slot on the server (0: another item)
			int			nUseHealth;	// use: the health and the energy before the activation, for the result
			int			nUseEnergy;
			int			nUseLast;	// use: the health plus the energy at the last frame
			float		fRiseTime;	// use: the last rise of the health or the energy
			bool		bTransferSeen;	// use: an energy transfer started after the press
			std::string	sValue;
			size_t		nMsgSeen;
			std::vector<float>	aClauseTimes;	// wait-for enemy: the last time that each clause was true
			std::string	sSeen;		// ride fight: the race end candidates that the log shows already
			std::vector<LTVector>	aVia;	// ride fight via: the waypoints still ahead
			std::vector<TestBotPose::Pose>	aPoses;	// use: the activation poses, best first
			std::vector<LTVector>	aTriedPoses;	// use: the feet of the poses that failed
			int			nPose;		// use: the pose of the walk; -1 without a pose plan, -2 before the plan
			int			nApproach;	// use: the approaches (each pose, each stand of the aim sweep)
			float		fPoseBest;	// use: the nearest flat distance to the pose, and the time when it last fell
			float		fPoseBestTime;
			int			nAimFlips;	// use: the changes of the reticle between on and off the target at a pose
			bool		bAimOn;
			bool		bLiveAim;	// use: the aim point of the pose comes from the live eye
			int			nAimAgain;	// use: the presses that would go to another object
			int			nAimStep;	// use: the sweep step of the aim at the last frame, or -1
			int			nBitState;	// use: the activate state of a binary bit at the press, or -1
			int			nBitPresses;	// use: the presses that did not change the state of a binary bit
			std::shared_ptr<TestBotNav::Search>	pPoseSearch;	// use: the grid check of the pose that runs over frames
			int			nPoseChecked;	// use: the pose of the last grid check, or -1
			int			nPoseCheckFrames;
			double		fPoseCheckMs, fPoseCheckMaxMs;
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
			bool		bWatches;	// the retail sight test: it would see the view point (the player, or the fight start of peek)
			float		fHealth;
			LTVector	vVel;
			int			nEyeLine;	// the server line from the Finder to the eye of the player: 1 clear, 0 blocked, -1 not sent
		};
		struct Rezzer
		{
			std::string	sName;
			LTVector	vPos;
			bool		bDisabled, bCanDisable, bSpawning;
		};
		struct FocusShelf
		{
			float	fHealth = -1.0f;	// the health at the last update
			float	fAimed = 0.0f;	// the time as the target in sight since the last health loss
			float	fUntil = -100.0f;	// no target until this time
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
			int			nHeadShots;	// the throws aimed at the head
			std::map<HOBJECT, bool>	mapHeadAim;	// the last aim point of each enemy was its head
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
			float		fRetreatLimit;	// seconds: a retreat walk stops after this time
			bool		bRetreatPathTimed;	// the limit follows the length of the walk path
			float		fAtItem;	// the time the player came in reach of the core dump, or -1
			float		fCoverUntil;	// the end of the stay at a cover node
			float		fLastFinderHit;	// the time of the last Finder hit on the player
			bool		bPeek;			// fight peek <x> <y> <z>: hide there while a far Finder would see the fight start
			LTVector	vPeek;
			LTVector	vPeekFrom;		// the fight start: the stand point of the throws
			bool		bPeekHidden;
			int			nLean = 0;		// fight lean left|right: 1 left, -1 right (eLeanDirection of CLeanMgr)
			bool		bLeaning = false;
			float		fLeanStart = 0.0f;	// the time of the last lean start
			// The Finder wall rule (TestBotCover.cpp): the discs at a Finder that hit a wall short of it.
			std::string	sFinderAim;		// the Finder that the aim takes in this frame, or empty
			std::string	sFinderShot;	// the Finder of the last throw
			LTVector	vFinderShotFrom;	// the player position at that throw
			std::map<std::string, int>	mapFinderWallMisses;
			std::map<std::string, LTVector>	mapFinderWalledFrom;	// the player position at the last wall miss
			std::map<std::string, LTVector>	mapFinderWalledAt;		// the Finder position at the last wall miss
			float		fFinderWalledSince = -1.0f;	// the time of the second wall miss, or -1
			int			nLeanReleases = 0;	// the throws from the leaned eye
			int			nLeanSeenReleases = 0;
			float		fPeekSince;		// the time of the last hide, or of the last far Finder seen while hidden
			std::string	sOnly;			// fight only <name> (TestBotFocus.cpp): the one AI that the fight takes as a target
			std::string	sSkip;			// fight skip <model> (TestBotFocus.cpp): the model that the fight does not count as an enemy
			bool		bOnlySeen = false;	// an AI of the only name was on the server
			std::map<std::string, FocusShelf>	mapShelf;	// TestBotFocus.cpp: the AIs that take no damage now
			float		fShelfUpdate = -1.0f;
			float		fShelfAim = 0.0f;	// fight shelf <s>
			float		fPeekReach;		// fight peekreach <r>: a Finder farther than r from the stand point that would see it sends the player to hide
			bool		bStillFinders;	// fight stillfinders: no lead throw at a Finder that moves
			float		fEdgeMargin;	// fight edge <units>: a drop nearer than this makes the player step away from the edge
			std::string	sUntilDown;		// fight untildown <finder>: the fight ends at the next death of this Finder
			int			nUntilDownFrom;	// its death count at the first report of the fight, or -1
			std::string	sWindowOf;		// fight window <finder> <s>: the fight ends s seconds after the last death of this Finder
			float		fWindow;
			std::string	sNeeds;			// fight needs <finder>: the fight ends when this Finder is gone (destroyed for good)
			bool		bNoRetreat;		// fight noretreat: no walk to a health item at low health
			bool		bNoCover;		// fight nocover: no walk to a cover node (m05-02: the cover walks jump gaps and fall)
			float		fRetreatFloor = 0.4f;	// fight retreat <percent>: the low health share is at least this
			float		fFriendGap;		// fight friendgap <units>: the friend margin of a shot, 0 for the defaults
			LTVector	vCover;
			bool		bBlockNow;
			LTVector	vBlockAt;	// the projectile that the block faces
			int			nRetreatFails;
			float		fLastHealth;
			float		fBigHit;	// the largest loss of health in one hit, as a fraction of the maximum
			float		fNoChaseUntil;	// no chase before this time: the last chase had no path
			float		fShooterChaseUntil;	// a fight without chase walks to a shooter that it cannot target until this time
			int			nShooterChases;
			std::string	sShooterChase;	// the name of that shooter
			int			nFloorRetreat;	// under the health floor of the walk to a shooter: 1 retreat to a health item (also a far one), 2 on the way
			bool		bQuietFloorDone;	// the end of a guard fight retreats under the health floor once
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
			float		fThrowYaw, fThrowPitch;	// the view of the last throw aim: a walk must not turn it before the disc leaves
			float		fReleaseSum;	// the time from the press to the release of each throw
			int			nReleases;
			float		fAimErrorSum;	// the distance from the aim point to the target at each release
			int			nWaits;		// the throws that waited for the disc of an IC to fly
			int			nClipHolds;	// the throws that waited while the target held its disc (its block was ready)
			float		fFriendLog;	// the last log of a shot that waits for a character that is not hostile
			float		fLastClipHold;
			bool		bDiscAway;
			int			nImpactsAtPress;	// the disc impacts on the server at the last press
			float		fLastRecall;
			float		fShotDist;		// the distance to the aim point at the last press
			int			nRecalls;
			float		fApproachUntil;
			float		fLastWait;
			float		fLastSwitch;
			float		fStrafeFor;	// the time of the strafe in one direction
			bool		bReserveLogged;
			int			nSwitchTo;	// the weapon of the last change, or -1
			bool		bShieldWeapon;	// the shield rule chose the weapon in the hand (ShieldFightWeapon)
			int			nShieldShots;
			bool		bHogWeapon = false;	// the hog rule chose the vector weapon (TestBotHog.cpp)
			bool		bNoHog = false;
			float		fHogVectorFrom = 900.0f;	// fight hogvector <d>
			float		fHogShotAt = -100.0f;	// the last time a hog could shoot the player
			float		fHogShooterAt = -100.0f;	// the last time a hog within 3000 could shoot the player
			bool		bHogWithdraw = false;	// the cover is a hog withdraw (TestBotHogs.cpp)
			std::vector<LTVector>	aFriends;	// the characters that are not hostile, from the server (N lines)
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
			std::map<std::string, float>	mapLastHitBy;	// the time of the last hit of each AI on the player
			float		fPendingDamage;	// the health lost since the last answer of the server, for the next last damager
			std::map<std::string, float>	mapDamageByWeapon;
			// The AIs that keep the block on after the deflect state, without a disc in the clip: the time since then.
			// A disc does no damage to them. After kStuckBlockTime the fight leaves them.
			std::map<std::string, float>	mapStuckBlock;
			std::map<std::string, std::pair<LTVector, float> >	mapFinderLast;	// the last position of each Finder, and its time
			std::map<std::string, float>	mapFinderHit;	// the time of the last hit of each Finder on the player
			std::map<std::string, float>	mapFinderMoved;	// the time of the last report of each Finder that moved on its path
			std::map<std::string, std::pair<int, float> >	mapFinderBurst;	// the hits of each Finder in its last burst, and the time of the first one
			std::map<std::string, float>	mapFinderBurstLast;	// the time of the last hit of each burst
		};
		FightData	m_Fight;
		// defend: the state of the defence of a point (UpdateDefend).
		struct DefendData
		{
			LTVector	vNode;		// the point that the enemies run to
			LTVector	vPatch;		// the patch routine that gives energy
			std::string	sSkip;		// defend skip <model> (TestBotFocus.cpp)
			bool		bPatch;
			float		fFor;
			HOBJECT		hTarget;
			float		fAimSince;
			float		fLastShot;
			float		fFireUntil;
			bool		bFilling;
			float		fFillRise;
			int			nFillLast;
			int			nShots, nTargets, nRefills, nWeapon;
			float		fNearest;	// the smallest distance of an enemy to vNode
			bool		bScan;		// count the enemies that each point near the player sees (the choice of a post)
			float		fScanTime;
			std::vector<LTVector>	aSpots;
			std::vector<int>		aSpotSeen;
			std::vector<int>		aSpotNear;	// the sights of the enemies within kDefendNear of the point
			int			nScans;
			std::string	sLineSide;
			float		fNotPlaying;	// the start of a time out of the playing state, or -1
			LTVector	vPost;		// the place of the player at the start
			std::string	sWorld;		// a change of the world ends the defence: the mission went on
			std::string	sWeapon;	// the weapon of the option weapon, else the best vector weapon
			int			nLean;		// the option lean: 1 left, -1 right, 0 none
			bool		bLeaning;
			float		fLeanStart;
			uint32		nHealthRequest;	// the server request "threats" for the health log of the enemies
			float		fHealthTime;
			std::string	sHealthLast;
			bool		bSawEnemy;
			bool		bClear;		// the last health reply has no enemy, after one with an enemy
			bool		bHealthSeen;	// a health reply came
			float		fLastTarget;
			LTVector	vOnly;		// the last place of the AI of the option "only" (TestBotBoss.cpp)
			bool		bOnlySeen;
			int			nLeg;		// 0 at the post, 1 on the way to the patch, 2 on the way back
			int			nPatchWalks;
			float		fLegStart;
			int			nPatchFails;	// the failed walks to the patch: each one turns the next stand point by 45 degrees
			float		fFillPress;	// the activate key goes down at this time: the view is on the patch first
			int			nFillTries;
			bool		bFillRose;
			float		fNoPatchUntil;	// after a refill that gave nothing, the walks wait for a low energy until this time
		};
		DefendData	m_Defend;
		// The death count of each Finder from the server, and the game time when the bot saw it go up. A fake death
		// (FakeDeath) resets the health in the same frame: only the count shows it. Kept from one fight to the next.
		std::map<std::string, std::pair<int, float> >	m_mapFinderDeaths;
		float		m_fAreaKeepMax;	// the most that this fight backs off from an area damage projectile (fight areakeep <units>)
		bool		m_bAimChest;	// fight aimchest: the aim takes the chest first, as before the head aim (an A/B)
		// The point between the Head and the Neck nodes of the model: both take the highest damage factor of the
		// retail skeleton (10, the torso 5). pWhy gets the factors.
		bool		HeadAimPoint(HOBJECT hTarget, LTVector& vHead, std::string* pWhy = LTNULL) const;
		bool		m_bLeadRelease;	// fight lead flight: the lead covers the flight only, not the release delay
		// explore: the AI volume graph of the level, the objects that the walk can use, and what the walk did.
		struct ExploreVolume
		{
			LTVector	vMin, vMax;
			std::vector<int>	aNeighbors;
			bool		bReachable, bVisited, bExit;
			int			nFails;
		};
		struct ExploreObject
		{
			std::string	sClass, sName;
			LTVector	vPos, vDims;
			int			nA, nB;		// see the "explore" request of the server
			int			nTries;
			bool		bUsed;
		};
		struct ExploreData
		{
			std::string	sWorld;		// the world of the graph: a load of another world asks for it again
			std::vector<ExploreVolume>	aVolumes;
			std::vector<ExploreObject>	aObjects;
			bool		bLoaded;
			int			nTarget;	// the volume of the walk, or -1
			int			nStart;		// the volume where the reachable set starts
			bool		bSub;		// a "use" runs in sub
			int			nSubObject;
			int			nSubs;
			std::vector<std::string>	aUsed, aFailed;
			std::string	sObjectivesStart;
			std::map<std::string, int>	mapTalks;	// the talks that the walk started with each character
			int			nOffTries;	// the walks to volumes off the graph
			float		fWalkStart;	// the start of the walk to the target volume
		};
		ExploreData	m_Explore;
		Command		m_ExploreSub;
		Status	UpdateExplore(Command& cmd, std::string& sResult);
		void	PlanPoses(Command& cmd);
		void	NextPose(Command& cmd, const std::string& sWhy, bool bApproached = true);
		void	UpdatePoseWalk(Command& cmd);
		bool	UnreachableObject(const Command& cmd, std::string& sResult) const;
		bool	UpdatePoseCheck(Command& cmd);
		// Finds an aim point with an activation ray from the live eye, when the eye is not at the pose eye.
		bool	AimFromLiveEye(Command& cmd);
		void	UpdatePoseAim(Command& cmd);
		std::string	PoseText(const Command& cmd) const;
		bool	ParseExplore(const std::string& sText, uint32& nNext);
		int		ExploreVolumeAt(const LTVector& vFeet) const;
		int		ExploreExpand(int nSeed);	// marks the volumes that the graph reaches from the seed; returns the new ones
		std::string	ExploreReport() const;
		Status	UpdateFight(Command& cmd, std::string& sResult);
		Status	UpdateFightStep(Command& cmd, std::string& sResult);
		Status	UpdateDefend(Command& cmd, std::string& sResult);
		void	LogDefendScan(const std::string& sId);
		int		DefendWeaponByName(const std::string& sName) const;
		Status	LeanLines(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		void	DefendLean(Command& cmd);
		void	LogDefendHealth(Command& cmd);
		bool	DefendTargetCounts(Command& cmd, HOBJECT hTarget);
		Status	DefendExtras(Command& cmd, Status eDefend, std::string& sResult);
		Status	LogEnemies(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		Status	Cross(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		HOBJECT	DefendTarget(const LTVector& vNode, float& fNodeDist) const;
		bool	DefendSkips(CCharacterFX* pChar) const;
		bool	FightSkips(const ThreatInfo& t);
		// The nearest health item for a retreat under the health floor, or -1.
		int		FindFloorRetreatItem(const LTVector& vPos);
		bool	ThrowPending(class CClientWeaponDisc* pDisc);
		bool	FinderHitRecently(const std::string& sName);
		bool	FinderMovesOnPath(const Finder& fi) const;
		void	NoteFinderBurstHit(const std::string& sName);
		bool	FinderBursts(const std::string& sName) const;
		bool	FinderTurnedAway(const Finder& fi, const LTVector& vEye, LTVector& vLeadAim);
		void	UpdatePeek(Command& cmd);
		void	ParseFinderFightOptions(const std::vector<std::string>& a);
		bool	PeekFindersLeft(float fRadius);
		void	NoteFinderDeaths(const std::string& sName, int nDeaths);
		bool	FinderDeathEndsFight(std::string& sResult);
		bool	DiscReachesFinder(const Finder& fi) const;
		// fight lean left|right and leanprobe (TestBotLean.cpp).
		void	ParseLeanOption(const std::vector<std::string>& a);
		void	UpdateLean(Command& cmd, bool bEscape);
		std::string	LeanCounts() const;
		// fight only <name> (TestBotFocus.cpp).
		void	ParseFocusOption(const std::vector<std::string>& a);
		bool	FocusAllows(const ThreatInfo* pThreat) const;
		bool	FocusNameMatches(const std::string& sName) const;
		void	UpdateFocus(const std::string& sId, const ThreatInfo* pTarget);
		Status	FocusEndsFight(std::string& sResult);
		// The resource hog rule of the fights (TestBotHog.cpp).
		void	ParseHogOption(const std::vector<std::string>& a);
		bool	IsHog(const ThreatInfo& t);
		bool	HogShooterNear(bool bFar);
		int		HogFightWeapon(const std::string& sId, const ThreatInfo* pTarget, float fDist);
		float	HogTargetFactor(const ThreatInfo& t);
		bool	HogNoVector();
		bool	HogWantsCover(const std::string& sId);
		bool	HogNeedsEnergy();
		bool	HogNoWalk(const std::string& sId, const ThreatInfo& t);
		bool	HogNear();
		int		HogChooseVector(float fDist) const;
		// The energy budget of the hog rule (TestBotHogs.cpp).
		int		HogKills() const;
		int		HogShooters(float fMin, float fMax);
		int		HogDiscHold(const std::string& sId);
		float	HogNearFactor(const ThreatInfo& t);
		bool	HogOutgunned();
		bool	HogWithdraw(const std::string& sId, const LTVector& vPos, float fFeet);
		void	HogWithdrawEnds(const std::string& sId, bool bLineOfFire);
		bool	HogWithdrawHolds();
		bool	HogSeesSpot(const LTVector& vFeet);
		bool	HogRetreatTooLong(const std::string& sId, const std::string& sItem, float fLength);
		std::vector<float>	m_afHogWithdraws;	// the times of the last hog withdraws
		Status	HogBudgetCommand(const std::vector<std::string>& a, std::string& sResult);
		bool	m_bHogBudget = false;	// hogbudget on: the energy budget of the hog rule
		float	m_fHogRetreatMax = 0.0f;	// hogbudget retreat <units>: the longest retreat walk while a hog is near (0: no limit)
		Status	NoItemCommand(const std::vector<std::string>& a, std::string& sResult);
		std::set<std::string>	m_setNoItems;	// noitem: the health and energy items that the fights skip
		bool	HasHitscanWeapon() const;
		std::set<std::string>	m_setHogNames;	// the AIs seen with the HogSuffusion beam
		// aura <model> <radius> (TestBotAura.cpp).
		Status	AuraCommand(const std::vector<std::string>& a, std::string& sResult);
		std::string	AuraAhead(const LTVector& vPos, const LTVector& vAhead) const;
		std::map<std::string, float>	m_mapAuras;	// aura: the walks keep out of this flat distance of these models
		// tilewait (TestBotWalkway.cpp).
		struct TileWait
		{
			std::string	aNames[3];		// the tile, then the two targets
			uint32		anRequest[3] = { 0, 0, 0 };
			LTVector	vTile;
			bool		bTileSeen = false;
			float		fSteadySince = -1.0f;	// the tile is visible in each reply since this time
			LTVector	avPos[2], avVel[2];
			float		afSeen[2] = { -1.0f, -1.0f };
			bool		abMoving[2] = { false, false };
			float		fClear = 400.0f, fCross = 2.0f, fSteady = 1.0f;
		};
		TileWait	m_TileWait;
		struct TileLog
		{
			std::vector<std::string>	aNames;
			std::vector<bool>		abTarget;
			std::vector<uint32>		anRequest;
			std::vector<int>		anVisible;
			std::vector<HOBJECT>	ahObject;
			std::vector<LTVector>	aFloor;
			float		fUntil = 0.0f, fLastTargets = -1.0f;
			bool		bFloorDone = false;
			bool		bBackground = false;	// "bg": the log goes on while the next commands run
			std::string	sId;
		};
		TileLog	m_TileLog;
		struct TileGate
		{
			struct Tile
			{
				std::string	sName;
				float		fArrive = 0.0f, fLeave = 0.0f, fArc = 0.0f, fHalf = 256.0f;
				float		fHitAt = -1.0f, fLastHidden = -100.0f;
				bool		bVisible = false, bSeen = false;
				bool		bMargin = false;
				float		fMargin = 0.0f;
				uint32		nRequest = 0;
			};
			std::vector<Tile>	aTiles;
			std::vector<std::string>	aTargets;
			uint32		anTargetRequest[2] = { 0, 0 };
			float		afArc[2] = { 0.0f, 0.0f }, afArcNow[2] = { 0.0f, 0.0f }, afSeen[2] = { -1.0f, -1.0f };
			int			anDir[2] = { 0, 0 };
			bool		bLogged = false;
			bool		bLogAll = false;
			float		fLastLog = -1.0f;
			LTVector	avTargetPos[2];
			float		fSpeed = 220.0f, fMargin = 50.0f, fBack = 10.5f, fLag = 0.7f;
		};
		TileGate	m_TileGate;
		Status	TileGateCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		Status	TileLogCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		void	UpdateTileLogBackground();
		Status	TileWaitCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		Status	WaitForPhase(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		Status	WaitForMeet(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		Status	HopCommand(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		LTVector	LeanedEye(const LTVector& vEye, const LTVector& vToward, int nLean) const;
		Status	LeanProbe(Command& cmd, const std::vector<std::string>& a, std::string& sResult);
		// The light cycle rides of a level that is one long ride (TestBotRide.cpp).
		bool	RideUntilSeen(Command& cmd);
		bool	RideViaGoal(Command& cmd);
		bool	RideViaReached(Command& cmd, const LTVector& vCycle);
		// The Finder wall rule and the walk into a group (TestBotCover.cpp).
		void	NoteFinderWallMiss(const LTVector& vImpact);
		bool	FinderWalled(const std::string& sId, const Finder& fi, const LTVector& vPos);
		std::string	WalledFinderHits() const;
		bool	ShooterWalkIntoGroup(const std::string& sId, const ThreatInfo& shooter);
		bool	HurtOnlyWait(const std::string& sVerb) const;
		static bool	RayStopsOnGeometry(const IntersectInfo& info);
		const Finder*	SecondPeekWatcher() const;
		void	ReadThreats();
		// An AI that stays alive far under 0 health cannot die: the fight drops it (TestBotUndying.cpp).
		bool	IsUndying(const ThreatInfo& t);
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
		// A character that is not hostile near the shot line or near its end: a miss or a bounce can kill it.
		bool	FriendNearShot(const LTVector& vFrom, const LTVector& vTo, LTVector& vFriend) const;
		// The weapons of the player with their retail data, one per line.
		std::string	DescribeWeapons() const;
		// The best weapon of the player for a target at this distance: -1 if no weapon fits.
		int		ChooseWeapon(float fDist, bool bThreat) const;
		// A shield IC (IC_Shield) blocks each disc: a hitscan weapon hits it.
		bool	IsShieldIC(const ThreatInfo& t) const;
		int		ChooseHitscanWeapon(float fDist) const;
		int		ShieldFightWeapon(const std::string& sId, const ThreatInfo* pTarget, float fDist, int nInHand);
		bool	ShieldShooterNear(float fRadius) const;
		bool	ShooterNear(float fRadius) const;
		bool	DownloadChooseAgain(Command& cmd);
		std::string	DownloadCostText(const Command& cmd) const;
		float	ShieldTargetFactor(const ThreatInfo& t) const;
		bool	ShieldShotHeld(const std::string& sId, const ThreatInfo* pTarget);
		bool	ShieldShotBeforeRetreat(const std::string& sId, const ThreatInfo* pTarget, int nInHand);
		const ThreatInfo*	ThreatOf(HOBJECT hObj) const;
		bool					BlocksDisc(const ThreatInfo& t) const;
		int						DiscImpacts() const;
		std::string				ClipText(const std::string& sName) const;
		std::string				UseGainText(const Command& cmd) const;
		bool					HasDisc() const;
		// The client copy of the permission sets of the player (IC_PSETS_ID), set 1 to 8.
		bool					PlayerHasPSet(int nPSet) const;
		// subs auto: the procedurals, the system memory and the ratings in the open subroutines screen. Returns the summary.
		std::string				ApplySubsPlan(class CScreenSubroutines* pScreen, int eProfile, const std::string& sId);
		std::string				InstalledSubsText() const;
		// The energy of one shot of the weapon now, with its subroutines.
		float					ShotEnergy(int nWeapon) const;
		std::string	FightCounts() const;
		// guard on: a walk stops while an enemy can shoot the player, and the fight runs first.
		void	UpdateGuard();
		void	UpdateHurtLog();
		bool		m_bGuard;
		bool		m_bReactRetreat;	// a walk back to the last safe spot runs (m_ReactCmd)
		Command		m_ReactCmd;
		std::vector<LTVector>	m_aSafe;	// the feet on the way, where the player took no hit for kSafeQuiet before
		LTVector	m_vSafe;			// the goal of the retreat
		std::string	m_sGuardDamager;	// the damager that started the guard fight, or empty
		float		m_fMoveStepTime;	// the game time of the last UpdateMoveStep
		float		m_fLastHurt;
		float		m_fLastRetreat;
		uint32		m_nSafeHealth;
		bool		m_bReact;		// a hit on a walk or a wait starts a fight against the damager, also without "guard on"
		float		m_fGuardRadius;
		std::string	m_sGuardFriendGap;	// "guard on <radius> friendgap <units>": the friend margin of the guard fights (m10-02: mp02 near the first fight)
		bool		m_bGuardHold;	// "guard on <radius> hold": the guard fights take noretreat and nocover
		bool		m_bGuardNoRezzer;	// "guard on <radius> norezzer": the guard fights go to no security rezzer
		bool		m_bGuardDumps = false;	// "guard on <radius> dumps": after a guard fight with hits, take the core dumps with items that the player lacks
		bool		m_bDumpDetour = false;
		bool		m_bDumpUse = false;		// the detour walks to a core dump (else it waits for the object list)
		float		m_fDumpPaused = 0.0f;	// the start of the guard fight before the detour
		Command		m_DumpCmd;
		uint32		m_nGuardRequest;
		float		m_fGuardPoll;
		float		m_fGuardQuietUntil;
		uint32		m_nGuardHealth;	// the health at the last guard poll
		uint32		m_nHurtHealth;	// the health at the last frame, outside a fight
		uint32		m_nHurtLost;
		int			m_nHurtRequest;
		bool		m_bGuardFight;
		Command		m_GuardCmd;
		// notes on: a walk stops near a build note, and the bot takes it (a use), then walks on.
		void	UpdateNotes();
		bool	IsWalkStage(const Command& cmd) const;
		void	RestartWalk(float fPausedSince);
		bool		m_bNotes;
		float		m_fNotesRadius;
		uint32		m_nNotesRequest;
		float		m_fNotesPoll;
		bool		m_bNoteDetour;
		Command		m_NoteCmd;
		std::set<std::string>	m_NotesTried;	// the notes of this world that a detour took or failed
		int			m_nNotesTaken;
		int			m_nNotesFailed;
		// alarms on (the default): a walk stops near a security rezzer that the player can disable, and a use disables it.
		void	UpdateAlarms();
		Status	UpdateAlarmDetour(std::string& sResult);
		// guard on <radius> dumps (TestBotDumpDetour.cpp).
		bool	StartDumpDetour();
		void	UpdateDumpDetour();
		void	EndAlarmDetour();
		Status	SetAlarms(const std::vector<std::string>& aArgs, std::string& sResult);
		void	LogAlarm(const std::string& sRezzer, const std::string& sState, const std::string& sText);
		bool		m_bAlarms = true;
		float		m_fAlarmRadius = 1000.0f;
		uint32		m_nAlarmRequest = 0;
		float		m_fAlarmPoll = -1.0f;
		bool		m_bAlarmDetour = false;
		Command		m_AlarmCmd;
		std::string	m_sAlarmOwner;	// the id of the walk that the detour stopped
		int			m_nAlarmDetours = 0;
		std::string	m_sAlarmWorld;
		std::map<std::string, std::string>	m_mapAlarmState;	// the last state of each rezzer in the log
		std::map<std::string, int>			m_mapAlarmFails;
		std::map<std::string, std::string>	m_mapAlarmPressed;	// rezzer -> the id of the detour that pressed it
		uint32		m_nAlarmSeenRequest = 0;	// the AIs and the Finders that would see the player at the rezzer
		std::string	m_sAlarmSeenFor;
		float		m_fAlarmPatrolTime = -1000.0f;	// the last frame of a "wait-for enemy" command
		float		m_fEnergyReserve;	// reserve <energy>: the fight keeps this energy for the level (a binary bit)
		// cinematics off (the default): the bot presses Space, as a player does, while a Camera that can skip is on.
		void	UpdateCinematic();
		void	UpdatePopup();
		void	UpdateDuplicateDialog();
		float		m_fDuplicateSince = -1.0f;
		bool		m_bSkipCinematics;
		uint32		m_nCameraRequest;
		float		m_fCameraPoll;
		float		m_fCinematicStart;
		float		m_fPopupSince;
		std::string	m_sCinematicLogged;
		// The post-load screen after each single player load (TestBotPostload.cpp).
		void	UpdatePostload();
		Status	SetPostload(const std::vector<std::string>& aArgs, std::string& sResult);
		float		m_fPostloadDwell = 1.0f;	// seconds before the key; negative: no key
		float		m_fPostloadSeen = -1.0f;
		// outrun <volume> (TestBotOutrun.cpp): no fight and no guard fight in front of a moving damage volume.
		Status	SetOutrun(const std::vector<std::string>& aArgs, std::string& sResult);
		void	UpdateOutrun();
		std::string	OutrunText() const;
		bool	OutrunStopsFight() const { return m_Outrun.bDanger; }
		bool	OutrunRefusesWalk(HOBJECT hTarget, std::string& sResult) const;
		struct Outrun
		{
			std::string	sVolume;
			float		fMargin = 400.0f;
			float		fAhead = 6.0f;
			uint32		nRequest = 0;
			float		fPoll = -1.0f;
			float		fSeen = -1.0f;
			bool		bHave = false;
			bool		bDanger = false;
			LTVector	vCenter = LTVector(0.0f, 0.0f, 0.0f);
			LTVector	vVel = LTVector(0.0f, 0.0f, 0.0f);
			LTVector	vMin = LTVector(0.0f, 0.0f, 0.0f);
			LTVector	vMax = LTVector(0.0f, 0.0f, 0.0f);
			float		fDist = 0.0f;
			float		fClosing = 0.0f;
		};
		Outrun		m_Outrun;
		// holdout <x> <y> <z> (TestBotHoldout.cpp): fight rounds from a point under fire until an object changes.
		Status	UpdateHoldout(Command& cmd, std::string& sResult);
		void	WalkHoldout(Command& cmd, const LTVector& vGoal, float fRadius);
		struct Holdout
		{
			LTVector	vAnchor = LTVector(0.0f, 0.0f, 0.0f);
			LTVector	vBack = LTVector(0.0f, 0.0f, 0.0f);
			bool		bBack = false;
			bool		bBackLeg = false;	// outrun ended the fights: the player holds the back point
			float		fBackSince = 0.0f;
			std::string	sObject;
			std::string	sState;
			float		fFor = 0.0f;
			float		fRadius = 2500.0f;	// the radius of each fight round
			float		fDrift = 150.0f;	// farther than this from the point, the player walks back before a round
			std::string	sMinHealth = "5";
			uint32		nObjRequest = 0;
			float		fObjPoll = -100.0f;
			bool		bFighting = false;
			Command		fight;
			float		fRoundEnd = -100.0f;
			float		fWalkFail = -100.0f;
			int			nRounds = 0;
			uint32		nHealthStart = 0;
		};
		Holdout		m_Holdout;
		// sweep <x> <y> <z> <radius> (TestBotSweep.cpp): kill each hostile AI of an area, room by room, and refill the
		// health and the energy between the fights. tally: the kills and removals of the server count.
		Status	UpdateSweep(Command& cmd, std::string& sResult);
		void	StartSweepLine(const std::string& sId, const std::string& sLine, float fTimeout);
		Status	UpdateTallyCommand(Command& cmd, std::string& sResult);
		bool	SweepFighting() const;
		struct Sweep
		{
			enum Sub { kNone, kFight, kUse, kWalk, kRoute };
			LTVector	vCenter = LTVector(0.0f, 0.0f, 0.0f);
			float		fRadius = 1500.0f;
			float		fHeight = 600.0f;		// an AI farther up or down from the centre is not in the area
			float		fFightRadius = 1200.0f;
			std::string	sMinHealth = "20";
			float		fHealthWant = 0.6f;		// part of the maximum: under it, a refill comes before the next fight
			float		fEnergyWant = 0.6f;
			float		fQuiet = 6.0f;			// no enemy in the area for this time: the area is clear
			std::set<std::string>	setSkipItems;
			LTVector	vAnchor = LTVector(0.0f, 0.0f, 0.0f);	// a spot that no Finder sees: the fights start there, and the ICs come
			bool		bAnchor = false;
			float		fLure = 20.0f;		// at the anchor, the wait for the ICs before a walk to the nearest one
			float		fLureTotal = 0.0f;	// the time at the anchor in the lure wait: a run counts it with its waits
			float		fLureLast = -1.0f;
			float		fNoRefillUntil = -100.0f;
			float		fReach = 0.0f;		// away from the anchor, a shooter farther than this sends the player back to the anchor (0: no rule)
			float		fAnchorSince = -1.0f;
			int		nAnchorFails = 0;	// failed walks to the anchor in a row
			bool		bForceHealth = false;	// a fight lost on low health: the refill comes also under fire
			bool		bFinderHit = false;
			bool		bToAnchor = false;	// the first walk goes to the anchor, as after a Finder hit
			bool		bHunting = false;	// after the lure time: walks to the ICs that do not come, until a Finder hit
			uint32		nPollHealth = 0;
			bool		bSubItems = false;	// the use sub command goes to a core dump with items
			std::string	sRouteItem;		// route: an energy item that only a chain of jumps reaches
			std::vector<LTVector>	aRoute;	// the floor start, then each block up to the top
			std::vector<std::string>	aRouteLines;
			size_t		nRouteLine = 0;
			int			nRouteFails = 0;
			int			nRoutes = 0;
			std::string	sHitBy;		// the last IC that took health from the player
			int			nFinderHits = 0;
			int			nUselessFights = 0;
			float		fFightDamage = 0.0f;
			float		fDamageTime = -100.0f;	// the last damage that the running fight dealt
			Sub			eSub = kNone;
			Command		sub;
			std::string	sSubTarget;
			int			nSubs = 0;
			uint32		nThreats = 0;
			float		fPoll = -100.0f;
			bool		bFresh = false;
			std::string	sThreats;
			uint32		nTally = 0;
			int			nKilledStart = -1;
			int			nRemovedStart = -1;
			bool		bEnding = false;
			float		fQuietSince = -1.0f;
			float		fLastFightEnd = -100.0f;
			std::string	sLastFightTarget;
			int			nEmptyFights = 0;
			std::map<std::string, int>	mapWalkFails;
			std::set<std::string>	setUnreachable;
			std::set<std::string>	setBadItems;
			int			nFights = 0;
			int			nUses = 0;
			int			nWalks = 0;
			uint32		nHealthStart = 0;
			uint32		nLowHealth = 0;
			std::string	sNoItemLogged;
		};
		Sweep		m_Sweep;
		// hop <x> <y> <z> [<x> <y> <z>]... (TestBotParkour.cpp): a chain of jumps from block to block, each landing checked.
		Status	UpdateHop(Command& cmd, std::string& sResult);
		struct Hop
		{
			std::vector<LTVector>	aPoints;
			float		fRadius = 30.0f;
			int			nTries = 3;		// the walks to one point, before the command fails
			size_t		nNext = 0;
			int			nTry = 0;
			int			nRetries = 0;
			float		fLastFloor = 0.0f;	// the height of the block of the last landing
			float		fEndTime = -1.0f;
			float		fStillSince = -1.0f;	// the player stops before the next jump
		};
		Hop			m_Hop;
		// noweapon <name>... | clear (TestBotSweep.cpp): the fights do not change to these weapons.
		Status	NoWeaponCommand(const std::vector<std::string>& a, std::string& sResult);
		void	MarkNoWeapons();
		std::set<std::string>	m_setNoWeapons;
		// snipe <finder> (TestBotSweep.cpp): the weapon in the hand fires at a Finder while it sees the player, until it is down.
		Status	UpdateSnipe(Command& cmd, std::string& sResult);
		struct Snipe
		{
			std::string	sFinder;
			LTVector	vFinder = LTVector(0.0f, 0.0f, 0.0f);
			bool		bKnown = false;
			bool		bSees = false;
			bool		bFiring = false;
			int			nBursts = 0;
			float		fBurstStart = 0.0f;
			LTVector	vWalk = LTVector(0.0f, 0.0f, 0.0f);
			bool		bWalk = false;
			bool		bFollow = false;	// follow: the walk goes to the floor under the live position of the Finder
			bool		bBackOff = false;	// the player walks out of the blast radius of the Finder
			uint32		nThreats = 0;
			float		fPoll = -100.0f;
		};
		Snipe		m_Snipe;
		// stalk <name>... (TestBotStalk.cpp): the PRod kills patrol ICs from behind, before they are alert.
		Status	UpdateStalk(Command& cmd, std::string& sResult);
		void	ReadStalkThreats(Command& cmd, const std::string& sText, const LTVector& vPos, float fStep);
		int		PickStalkTarget(const LTVector& vPos) const;
		std::string	StalkSummary(const Command& cmd) const;
		struct StalkTarget
		{
			std::string	sName, sKey;
			LTVector	vPos = LTVector(0.0f, 0.0f, 0.0f);
			LTVector	vFace = LTVector(0.0f, 0.0f, 1.0f);	// the walk direction of the AI, else its torso forward
			float		fHalf = 0.0f;
			float		fFacing = 0.0f;	// the cosine between vFace and the line to the player
			bool		bWalks = false;
			bool		bKnown = false;
			bool		bListed = false;
			bool		bDead = false;
			bool		bLos = false;
			bool		bInView = false;
			bool		bAlert = false;
			float		fAlertDist = 0.0f;
			float		fViewTime = 0.0f;
			bool		bViewLogged = false;
			float		fStrikeStart = -1.0f;
		};
		struct Stalk
		{
			std::vector<StalkTarget>	aTargets;
			int			nCurrent = -1;
			float		fBehind = 90.0f;
			bool		bBelow = false;	// below <y>: a target with its floor over y comes last (m02-02: the deck in the sight of Finder02)
			float		fBelow = 0.0f;
			LTVector	vGoal = LTVector(0.0f, 0.0f, 0.0f);
			bool		bStrike = false;
			float		fFireTime = 0.0f;
			float		fLastFrame = 0.0f;
			float		fFinderTime = 0.0f;
			float		fSneakTime = 0.0f;
			bool		bFinderLogged = false;
			int			nSwitches = 0;
			int			nPlans = 0;
			int			nWalkFails = 0;
			int			nAnswers = 0;
			uint32		nStartHealth = 0;
			uint32		nStartEnergy = 0;
			uint32		nThreats = 0;
			float		fPoll = -100.0f;
			float		fLastSample = -1.0f;
		};
		Stalk		m_Stalk;
		// Energy rules of the walks (TestBotEnergy.cpp): no fight without a weapon that can fight, and a detour to an energy item.
		bool	IsArmed(std::string& sWhy) const;
		bool	HasAmmoDamageWeapon() const;
		float	WalkLeft() const;
		bool	EnergyItemNear(const std::string& sThreats, std::string& sItem, float& fDist) const;
		bool	IsWalking() const;
		bool	UnarmedNearGoal();
		bool	GuardFightUseless(std::string& sResult);
		float		m_fUselessUntil = -100.0f;
		bool	NoFightUnarmed(const std::string& sShooter, const std::string& sDamager);
		void	StartEnergyDetour(const std::string& sItem, float fDist, const std::string& sWhy);
		void	UpdateEnergyKeep();
		Status	UpdateEnergyDetour(std::string& sResult);
		bool		m_bEnergyDetour = false;
		Command		m_EnergyCmd;
		std::string	m_sEnergyOwner;
		int			m_nEnergyDetours = 0;
		uint32		m_nEnergyRequest = 0;
		float		m_fEnergyPoll = -100.0f;
		float		m_fEnergyPatrolTime = -1000.0f;
		float		m_fUnarmedLog = -100.0f;
		std::string	m_sEnergyThreats;
		float		m_fEnergyThreatsTime = -100.0f;
		std::string	m_sEnergyDeferLog;
		std::string	m_sEnergyWorld;
		std::map<std::string, float>	m_mapEnergyItemTime;
		// The stall log (TestBotStall.cpp): a command that must move the player, and the player stays in place.
		void	UpdateStall();
		const Command*	ActiveMoveCommand(std::string& sWhat) const;
		std::string	StallText(const Command& cmd, const std::string& sWhat) const;
		void	UpdateFightStall();
		bool		m_bFightStalled = false;
		float		m_fFightStallSince = 0.0f;
		std::string	m_sFightStallId;
		int			m_nFightStalls = 0;
		bool		m_bStalled = false;
		LTVector	m_vStallFrom = LTVector(0.0f, 0.0f, 0.0f);
		float		m_fStallSince = 0.0f;
		float		m_fStallLog = 0.0f;
		float		m_fStallMax = 0.0f;
		std::string	m_sStallId;
		int			m_nStalls = 0;
		int			m_nStallHits = 0;
		float		m_fStallHitTime = -100.0f;
		// Fight rules (TestBotFightKeep.cpp): the weapon choice remembers the shooters, and a strafe stops at a wall.
		bool	ShooterRecently(const ThreatInfo* pThreat);
		bool	WallBeside(const LTVector& vDir) const;
		bool	RecoverDisc(const std::string& sId, class CClientWeapon* pWeapon, bool bSwitching);
		bool	ChangeWeaponAfterShot(const std::string& sId, int nWeapon);
		std::map<std::string, float>	m_mapShooterSeen;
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
		void	UpdateJumpLimits();
		// The last spot where the player took no hit for some time.
		void	UpdateSafeSpot();
		// Under half health after a hit: a walk back to the last safe spot, out of the line of fire. False if none.
		bool	StartReactRetreat(const std::string& sDamager, bool bAnyHealth = false);
		// In a fight, the moves of the dodges, the strafes, the chases and the back-offs stop before a void, a fall deeper
		// than 320 or a damage volume: the keys brake the player.
		void	GuardFightEdge();
		// A straight walk without a plan: a gap ahead, and a floor on the far side in the reach of the jump at this speed.
		bool	StraightGapJump(const LTVector& vPos, float fFeet, const LTVector& vDims, LTVector vDir, float fDist, float fSpeed) const;
		// A planned jump that the speed of the player does not clear, by the jump model: the text for the log, or empty.
		std::string	JumpTooShort(const LTVector& vPos, float fFeet, const LTVector& vLanding, float fSpeed) const;
		// The floor behind the player, away from the landing, for the back-up of a run-up: 96, 32 (a short back-up) or 0.
		float	RunUpRoom(const LTVector& vPos, const LTVector& vLanding) const;
		// The face of a ledge is within fWithin of the player, on the way to the landing.
		bool	FaceAhead(const LTVector& vPos, float fFeet, const LTVector& vLanding, float fWithin) const;
		// After the back-up of a run-up: the player runs at the take-off point again.
		bool	RunUpAtTakeOff(const Mover& move, const LTVector& vPos, float fSpeed) const;
		void	SetPath(Mover& move, const std::vector<TestBotNav::PathPoint>& aPath);
		// Asks the server for a path on the AI volumes, without the excluded links.
		void	RequestAIPath(Mover& move);
		// A grid path where the AI volume path does not serve: it logs the reason and counts it.
		bool	FallBackToGrid(Mover& move, const std::string& sWhy, std::vector<TestBotNav::PathPoint>& aPath);
		// Excludes the link of the current point and asks the server again. False if the link is unknown or after too many tries.
		bool	AvoidLink(Mover& move, const std::string& sWhy);
		// The index of a door point (the next point or the one after it) within 96 units of the player, or -1.
		int		DoorAhead(const Mover& move, const LTVector& vPos) const;
		// True if a character (not the player) stands within 80 units ahead of vPos, within 40 units of the line to vTo.
		bool	CharacterInWay(const LTVector& vPos, const LTVector& vTo, LTVector& vChar) const;
		// The player is not where the plan expects (a fall, a push, a failed jump): a new plan from the feet, with the perception map
		// and the learned facts. False after too many replans for the goal: the walk then fails.
		bool	Replan(Mover& move, const std::string& sWhy);
		// The AI volume links of jumps that failed twice in this world: each AI path request excludes them.
		void	AddFailedLink(const std::string& sLink);
		// Senses the cells around the player for the perception map, in each frame, and logs its state now and then.
		void	UpdatePercept();
		// The first passage of the grid path ahead that the perception map holds as closed, or an empty string.
		std::string	ClosedPassageAhead(const Mover& move, Mover::CellLine& passage) const;
		// The log prefix of a grid plan for one leg. On an AI volume path it is a fallback: it counts it.
		std::string	LegFallback(Mover& move, const std::string& sWhy);
		bool	PlanGrid(Mover& move, const LTVector& vGoal, bool bFloorGoal, std::vector<TestBotNav::PathPoint>& aPath);
		bool	PlanGridToNearGoal(Mover& move);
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
		// The fixed world models of the server (staticwm), asked again after each world entry.
		uint32		m_nFixedWMRequest;
		int			m_nFixedWMEntry;
		void	UpdateFixedWorldModels();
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
		bool		m_bClimbAuto;	// the climb and the gap come from the jump model of the player, not from a script
		bool		m_bGapAuto;
		int			m_nEdgeStops;	// the fight moves that the edge guard stopped
		float		m_fEdgeLog;
		bool		m_bRun;			// "speed run": the player runs, whatever the "Always run" option
		bool		m_bCrouch;		// "speed crouch": the player walks crouched, with the lowest footstep volume
		bool		m_bSneak;		// "sneak on": a walk waits while an AI would see the next part of the path
		int			m_nAIPaths;		// the AI volume paths that the bot walked
		int			m_nFallbacks;	// the grid paths where the AI volume path did not serve
		int			m_nPathFails;	// the walks that failed
		int			m_nReplans;		// the plans again from the feet after the player left the plan
		std::vector<std::string>	m_aFailedLinks;	// see AddFailedLink
		bool		m_bPercept;		// the perception map senses the cells around the player in each frame
		float		m_fPerceptLog;	// the game time of the last perception log line
		int			m_nDeaths;
		bool		m_bWasDead;
};

#endif
