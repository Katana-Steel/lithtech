#ifndef _LIGHTCYCLEMGR_H_
#define _LIGHTCYCLEMGR_H_

#include "LightCycleTrail.h"
#include "LightCycleLooseWalls.h"
#include "LightCycleDialog.h"
#include <vector>

class ILightCycleRider
{
	public :

		virtual ~ILightCycleRider() {}

		// The cycle hits a wall at vPoint. The manager has started the derez of the trail.
		virtual void OnLightCycleCrash(const LTVector& vPoint) = 0;

		// The client of the player answers the retry question after a crash.
		virtual void OnLightCycleRaceReply(bool /*bRetry*/) {}

		// Returns true if a shield takes the hit into a trail. The cycle does not crash.
		virtual bool AbsorbTrailHit() { return false; }

		// A cycle with a shield crashes a cycle without one when their bodies touch.
		virtual bool HasLightCycleShield() const { return false; }

		// Powerups that cross between cycles (grab, force use, turbo curse, wall reset).
		virtual void	GiveLightCyclePowerup(uint8 /*nType*/) {}
		virtual uint8	GetHeldLightCyclePowerup() const { return 0xff; }
		virtual void	TakeLightCyclePowerup(uint32 /*nTakerNameId*/) {}
		virtual void	OnLightCycleGrab(uint8 /*nResult*/, uint32 /*nVictimNameId*/) {}
		virtual void	OnLightCyclePowerupUsed() {}
		virtual void	ForceLightCyclePowerupUse() {}
		virtual void	StartLightCycleTurboCurse(float /*fDuration*/) {}
		// The rider used a turbo curse: its own turbo stops. The client stops the turbo of the player.
		virtual void	StopLightCycleTurbo() {}
		virtual void	ResetLightCycleTrail() {}

		// A client played the IntroFX of the cycle to its end (LCI_REZ_IN_DONE).
		virtual void	OnLightCycleRezInDone() {}
};

class CLightCycleMgr
{
	public :

		CLightCycleMgr();
		~CLightCycleMgr() { Term(); }

		bool	Init();
		void	Term();
		// The loose walls and the missiles have no object: a new world must clear them, as the client does.
		void	ClearWorld();
		void	Update();

		// hObj is the object that rides the cycle. vStart is a floor point (see GetFloorPoint).
		// nNameId is the string id of the name in the HUD roster, 0 for none.
		// fLength and fWidth are the half sizes of the cycle in the crash tests, along and across its heading
		// (retail cyclist +0xb0 and +0xb4).
		bool	AddCyclist(HOBJECT hObj, ILightCycleRider* pRider, uint8 nColorId, const LTVector& vStart, bool bTestCrashes,
					uint32 nNameId, float fLength, float fWidth);
		bool	RemoveCyclist(HOBJECT hObj);
		bool	IsCyclist(HOBJECT hObj) const { return FindCyclist(hObj) != NULL; }

		// The objects of the cyclists that ride and have not crashed.
		void	GetRidingObjects(std::vector<HOBJECT>& objects) const;

		// The box of the cycle of hObj, as retail sets the object dims (OBJECT.LTO 0x100bcd60): the size of the
		// cyclist, its half width across the heading, and the height of the object. The box covers the move of the
		// last frame, as the engine touch tests the move. Returns false for no cyclist.
		bool	GetRiderBox(HOBJECT hObj, LTVector& vMin, LTVector& vMax) const;

		// The trail of the cyclist restarts at vStart.
		void	RestartTrail(HOBJECT hObj, const LTVector& vStart);
		void	AddCorner(HOBJECT hObj, const LTVector& vPoint);

		// Derezzes the cycle and its trail, then calls the rider.
		void	Crash(HOBJECT hObj, const LTVector& vPoint);

		// KILLALLAILC: every AI rider crashes where it is.
		void	KillAllAI();

		void	EnableDialog(bool bEnable) { m_bDialogEnabled = bEnable; }

		// Tests a move of the cycle of hObj against all the trails. With nHalfWidth >= 0, the test is the crash
		// test of retail, with a move of that half width (see CLightCycleTrail::SweepWide).
		bool	TestMove(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, int nHalfWidth = -1) const;
		// The trail test of the AI sensors (retail 0x10002980): the first cyclist in the add order whose sensed piece
		// (see GetSensedPiece) the ray crosses gives the hit, the nearest crossing of that piece. The sensors do not
		// test the other pieces. pfDist gets the distance of the last crossing of that piece (see CLightCycleTrail::Sweep).
		bool	TestSensorRay(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const;
		// The nearest crossing of the ray with the sensed piece of each cyclist, in the add order (retail 0x10003080),
		// and the distance of the last crossing of that piece. Retail adds the hit once for each piece of the cyclist.
		// Returns the number of hits, at most nMax.
		uint32	CollectTrailHits(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* aHits, float* aDists, HOBJECT* aOwners, uint32 nMax) const;
		// The trail part of the clear line test of the AI (retail 0x10003640): each piece of each cyclist gives the
		// distance of its last crossing. The piece with the smallest distance gives pfDist and its nearest crossing.
		bool	TestClearLine(HOBJECT hObj, const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit, float* pfDist) const;
		// The retail wall gap of the speed boost (CLightCycleTrail::SideGap) for the move of the cycle from its last
		// tested point to vPoint, over the trails and the loose walls. Returns a negative value if there is none.
		int		GetWallGap(HOBJECT hObj, const LTVector& vPoint) const;
		// The last corners of the live trail of hObj, oldest first, without the head. The live trail is the growing
		// wall of retail: a sever starts it again at the cut. Returns the number of corners, at most nMax.
		uint32	GetTrailCorners(HOBJECT hObj, LTVector* aCorners, uint32 nMax) const;

		// Powerups. vFloorPoint is the floor point of the cycle, vDir its heading.
		void	FireMissile(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir);
		void	UseTrailSpike(HOBJECT hOwner, const LTVector& vFloorPoint, const LTVector& vDir);

		// Gives a powerup to the rider of hObj. A Random powerup becomes one of the allowed types (retail 0x10051530).
		void	GivePowerup(HOBJECT hObj, uint8 nType);
		uint8	GetHeldPowerup(HOBJECT hObj) const;

		// The effects of the powerups that touch other cycles or the trail length (retail OBJECT.LTO 0x100bcfe0
		// and 0x10051824): wall extender, turbo curse, grab, wall reset, force use, random.
		void	UsePowerup(HOBJECT hUser, uint8 nType);

		// Tells the clients that a cycle uses a powerup: they play its FX on the cycle (retail CSHELL 0x10014a40).
		void	SendPowerupUsed(HOBJECT hUser, uint8 nType);

		// The clients play the IntroFX of the cycle colour on the cycle and tell the rider at its end.
		void	RequestRezIn(HOBJECT hObj);
		// The IntroFX of the cycle ended (retail OBJECT.LTO 0x10051136, MID_LIGHT_CYCLE_INFO sub id 15).
		void	EndRezIn(HOBJECT hObj);

		void	HandleClientMessage(HCLIENT hSender, ILTMessage_Read* pMsg);

		// Sends all the cyclists and trails to a client that comes in late, for example after a load.
		void	SendAll(HCLIENT hClient);

		static LTVector GetFloorPoint(HOBJECT hObj);

		// A rider asks for a voice line of a kind of ELightCycleDialog.
		void	RequestDialog(HOBJECT hSpeaker, int nKind);

		// The owner of the trail that the last TestMove hit, or NULL for a loose wall.
		HOBJECT	GetLastHitOwner() const { return m_hLastHitOwner; }

	private :

		void	SetRiderDims(class CPlayerObj* pPlayer, const LTVector& vDims);
		static uint8	PickRandomPowerup();

		struct Cyclist
		{
			LTObjRef			hObject;
			// The messages name the cyclist by this id: the object can be gone on the client.
			uint16				nId;
			ILightCycleRider*	pRider;
			uint8				nColorId;
			uint32				nNameId;
			CLightCycleTrail	Trail;
			LTVector			vLastPoint;
			bool				bTestCrashes;
			bool				bCrashed;
			// The shield of the player: the client uses it and tells the server (AI riders keep their own).
			bool				bShield;
			float				fLength;
			float				fWidth;
			// The heading on the XZ plane, a unit vector on an axis.
			LTVector			vDir;
			// The floor point before vLastPoint: the pickup of a powerup tests the move between the two (engine touch).
			LTVector			vPrevPoint;
			// A new object reaches the clients after this frame: the add message waits.
			float				fSendTime;
			bool				bSent;
			// LCI_REZ_IN waits for the add message.
			bool				bRezInPending;
			// Retail record +0x10: from the rez-in request to its end, the server does not test the cycle (0x1004ff87).
			bool				bRezzing;
			float				fRezInLimit;
			// A cycle that its client moves waits for LCI_TRAIL_START: before it, the server position can be stale.
			bool				bAwaitClientStart;
			float				fAddTime;
			// LT_DEBUG_LIGHTCYCLE: the time of the add, and the first move after it.
			float				fStartTime;
			bool				bMoveLogged;
			LTVector			vRestPoint;
			float				fRestTime;
			// LT_DEBUG_LIGHTCYCLE: the last corner and the speed sample.
			float				fLastCornerTime;
			LTVector			vLastCorner;
			float				fSampleTime;
			LTVector			vSamplePoint;
			// The order of the live trail in the pieces of the cyclist (see GetSensedPiece).
			uint32				nTrailPiece;
		};

		// Retail keeps the trail of a cyclist as a list of pieces. A sever keeps the old part in its place and
		// adds the live part at the end (0x100bd1a0). A trail spike adds its two walls at the end (0x100bdac0).
		// A piece leaves the list at the end of its derez. The AI sensors read only the first piece of the list.
		// The port keeps the cut parts and the spike walls as loose walls with their owner and order.
		const CLightCycleTrail*	GetSensedPiece(const Cyclist* pCyclist, uint32* pnPieces) const;

		Cyclist*		FindCyclist(HOBJECT hObj) const;
		void			SendAdd(const Cyclist* pCyclist, HCLIENT hClient);
		void			SendPoint(uint8 nSubMsg, const Cyclist* pCyclist, const LTVector& vPoint);
		void			DeleteCyclist(uint32 i);
		// The body test of a move (retail 0x100bbba0). Returns true if the mover crashes.
		bool			TestBodies(Cyclist* pMover, const LTVector& vFrom, const LTVector& vTo);
		bool			IsInvulnerable(const Cyclist* pCyclist) const;
		// LT_DEBUG_LIGHTCYCLE: logs a rider move that crosses the trail of the player.
		void			LogPlayerTrailCrossing(const Cyclist* pRider, const LTVector& vTo) const;
		void			LogFirstMove(Cyclist* pCyclist, float fNow);
		HOBJECT			GetPlayerCyclist() const;
		HOBJECT			FindNearestAI(const LTVector& vPoint) const;

		struct Missile
		{
			uint16		nId;
			LTObjRef	hOwner;
			LTVector	vPos;
			LTVector	vStart;
			LTVector	vDir;
		};

		void			UpdateMissiles(float fFrameTime);
		void			SeverTrail(Cyclist* pCyclist, const LTVector& vPoint);
		// The shield of pMover took a hit on the trail of pHit at vPoint (retail 0x100bb805): the trail
		// breaks there and the shield is gone. The mover rides on.
		void			BreakTrailWithShield(Cyclist* pMover, Cyclist* pHit, const LTVector& vPoint);
		void			EndMissile(uint32 i, const LTVector& vPoint);

		std::vector<Cyclist*>	m_Cyclists;
		std::vector<Missile>	m_Missiles;
		uint16					m_nNextMissileId;
		CLightCycleLooseWalls	m_LooseWalls;
		CLightCycleDialog		m_Dialog;
		// ENABLELCDIALOG: the riders speak only when it is on (retail default: on).
		bool					m_bDialogEnabled;
		uint16					m_nNextId;
		uint32					m_nNextPiece;
		bool					m_bDebug;
		mutable HOBJECT			m_hLastHitOwner;
};

extern CLightCycleMgr* g_pLightCycleMgr;

#endif // _LIGHTCYCLEMGR_H_
