#ifndef __AI_LIGHT_CYCLE_H__
#define __AI_LIGHT_CYCLE_H__

#include "GameBase.h"
#include "LightCycleMgr.h"
#include "LightCycleButeMgr.h"
#include "LightCycleSpeed.h"
#include "LightCycleShared.h"
#include <string>
#include <vector>

class AILightCycle : public GameBase, public ILightCycleRider
{
	public :

		AILightCycle();
		virtual ~AILightCycle();

		virtual void OnLightCycleCrash(const LTVector& vPoint);
		virtual bool AbsorbTrailHit();
		virtual bool HasLightCycleShield() const;

		virtual void	GiveLightCyclePowerup(uint8 nType);
		virtual uint8	GetHeldLightCyclePowerup() const { return m_nHeldPowerup; }
		virtual void	TakeLightCyclePowerup(uint32 /*nTakerNameId*/) { m_nHeldPowerup = kLCPowerup_None; }
		virtual void	ForceLightCyclePowerupUse() { UsePowerup(); }
		virtual void	StartLightCycleTurboCurse(float fDuration) { m_Speed.StartTurboCurse(fDuration); }
		virtual void	StopLightCycleTurbo() { m_Speed.StopTurbo(); }
		virtual void	ResetLightCycleTrail();
		virtual void	OnLightCycleRezInDone();

		// Retail 0x1002c430 and 0x1002c490: in the physics update, a speed or slow zone marks an AI cycle that is in it.
		enum ZoneMark { kZoneMark_Speed = 1, kZoneMark_Slow = 2 };
		void	MarkLightCycleZone(ZoneMark eMark) { m_nZoneMarks |= (uint8)eMark; }

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		// Retail AI states (OBJECT.LTO 0x10004a10). The level Behavior has no effect in retail.
		enum State { kState_Ride = 0, kState_Chase = 1, kState_TurnToSide = 2, kState_Alongside = 3, kState_Powerup = 4 };

		// What a sensor ray hits, as the retail sensor 0x10002980 returns it.
		enum HitKind { kHit_None = 0, kHit_Own = 2, kHit_Other = 4, kHit_Player = 8, kHit_World = 0x10, kHit_InVolume = 0x20 };

		struct SensorHit
		{
			uint8		nKind;
			float		fDist;
			LTVector	vPoint;
		};

		// What the cycle knows about the player cycle in this update.
		struct PlayerView
		{
			bool		bOnCycle;
			bool		bInSight;
			bool		bLastSeenVisible;
			bool		bClose;
			LTVector	vPoint;
			float		fDist;
			LTVector	vPos;
			LTVector	vDir;
			float		fSpeed;
			int			nHeading;
		};

		void		ReadProp(ObjectCreateStruct *pStruct);
		void		InitialUpdate();
		void		ReadAnimSize();
		void		Update();
		// A load starts the ride again without the rez-in.
		void		Start(bool bRezIn);
		void		CountRates(float fNow, bool bThink);

		float		GetBaseSpeed() const;
		LTVector	GetDir(int nHeading) const;
		void		SetHeading(int nHeading);
		void		SetBoxDims();
		void		SetVelocity(const LTVector& vVelocity);
		LTVector	GetPos() const;

		SensorHit	Sense(int nHeading, float fDist);
		uint8		ClassifyTrail(HOBJECT hOwner) const;
		bool		IsSegmentBlocked(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const;
		void		LookAtPlayer(PlayerView& view);
		uint32		TrailHitsAhead(float fRange, LTVector* aHits, uint8* aKinds, uint32 nMax);

		bool		IsLeft(const LTVector& vPoint) const;
		bool		IsAhead(const LTVector& vPoint) const;
		int			HeadingTo(const LTVector& vPoint) const;
		bool		IsTrailLoop() const;

		void		Decide(float fNow, float fMove, const SensorHit& R, const SensorHit& L, const SensorHit& F,
						const SensorHit& LFar, const SensorHit& RFar, const PlayerView& view, bool bUsedPowerup);
		bool		UsePowerupRules(float fNow, float fMove, const SensorHit& R, const SensorHit& L, const SensorHit& F,
						const PlayerView& view, bool bLoop);
		void		UsePowerup();
		void		PushHistory(uint8 nValue);
		void		SetState(State eState);
		void		Turn(bool bRight, const char* szWhy);
		void		Say(int nKind);
		void		SeekPowerup(const PlayerView& view);
		bool		BuildPowerupPath(const LTVector& vTarget);
		bool		IsPowerupPathClear() const;
		void		AbandonPowerup();
		void		FollowPowerupPath(float fMove);
		float		GetDifficultyFactor() const;

		void		DoCrash(const LTVector& vPoint);
		void		Save(ILTMessage_Write *pMsg);
		void		Load(ILTMessage_Read *pMsg);

		uint8				m_nColorId;
		bool				m_bColorValid;
		LIGHTCYCLE_SPEEDS	m_Speeds;
		const LIGHTCYCLE_TYPE*	m_pType;
		uint8				m_nLevelBehavior;
		bool				m_bGoForward;
		uint32				m_nNameId;
		std::string			m_sCrashCmd;
		std::string			m_sRemoveCmd;
		std::string			m_sRezInFXDoneCmd;
		bool				m_bStartPaused;
		bool				m_bRunning;
		bool				m_bPaused;
		bool				m_bCrashed;
		int					m_nHeading;			// 0 +Z, 1 +X, 2 -Z, 3 -X; +1 is a right turn
		CLightCycleSpeed	m_Speed;
		float				m_fRemoveTime;
		// Retail: the rider does not ride or decide until a client ends its IntroFX.
		bool				m_bRezIn;
		float				m_fRezInTimeout;
		float				m_fStartTime;
		LTVector			m_vLastUpdatePos;
		LTVector			m_vAnimDims;
		LightCycleZone		m_eZone;
		uint8				m_nZoneMarks;
		bool				m_bShield;

		State				m_eState;
		State				m_ePrevState;		// retail +0x8c and +0x70: the state and the sight of the last decision
		bool				m_bPrevInSight;
		int					m_nSide;			// retail +0x80: 1 right, 3 left, -1 none
		LTVector			m_vSavedPos;
		LTVector			m_vLastSeen;		// retail +0x9c: the player point of the last sighting
		bool				m_bSeenOnce;
		float				m_fHalfLength;		// retail: z of the object dims at AddCyclist
		float				m_fHalfWidth;		// retail: x of the object dims at AddCyclist
		uint8				m_aHistory[4];		// last turns, newest first: 1 right, 0 left, 0xff powerup or no turn
		float				m_fDelayStart;
		float				m_fDelay;
		uint8				m_nHeldPowerup;
		LTObjRef			m_hPowerupTarget;	// retail +0xf4 and the path +0xec of state 4
		std::vector<LTVector>	m_PowerupPath;
		float				m_fHeldTime;
		float				m_fCurSpeed;
		float				m_fNextThink;
		// The time of the last think, or -1, and the time between the last two thinks.
		float				m_fLastThink;
		float				m_fThinkStep;
		// LT_DEBUG_LIGHTCYCLE: the distance of the front sensor hit in this think, or -1.
		float				m_fFrontDist;
		// LT_DEBUG_LIGHTCYCLE: the sensor values and the player sight of this think, for the turn log.
		char				m_szSense[160];
		// LT_DEBUG_LIGHTCYCLE: the counts of updates, thinks, decisions and turns since m_fRateStart.
		float				m_fRateStart;
		int					m_aRateCounts[4];
};

#endif // __AI_LIGHT_CYCLE_H__
