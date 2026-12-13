#ifndef __LIGHT_CYCLE_CLIENT_MGR_H__
#define __LIGHT_CYCLE_CLIENT_MGR_H__

#include "LightCycleTrail.h"
#include "LightCycleLooseWalls.h"
#include "LightCycleButeMgr.h"
#include "LightCycleSpeed.h"
#include "LightCycleAutopilot.h"
#include "LightCyclePlanner.h"
#include "iltclient.h"
#include "ClientFXMgr.h"
#include <vector>

class CLightCycleClientMgr
{
	public :

		static CLightCycleClientMgr& Instance();

		void	OnMessage(ILTMessage_Read* pMsg);
		void	OnEnterWorld();
		void	OnExitWorld();

		// Called once each frame, after the player update.
		void	Update();

		// The player physics model changes to or from PPM_LIGHTCYCLE.
		void	OnLocalCycleOn(bool bOn);

		// Puts the camera on the retail orbit around the local cycle. Called after the player camera update.
		void	UpdateCamera(HOBJECT hCamera);

		// The retail actions ManualLCCam (70) and ToggleLightCycleCamera (192) switch the camera options.
		void	ToggleManualCamera();
		void	ToggleCameraView();

		bool	IsLocalRiding() const { return m_bLocalOn; }
		bool	IsLocalCrashed() const { return m_bLocalCrashed; }
		// Retail CSHELL 0x1011c3c0 and 0x1011cb50: from the change to the cycle physics to the end of the IntroFX of the
		// player, the local cycle does not move or turn.
		bool	IsLocalHeld() const { return m_fLocalHoldLimit >= 0.0f || m_fLocalAddLimit >= 0.0f; }
		// The test bot: a route given during the hold of a ride starts at once.
		void	RestartAutopilot() { m_Autopilot.Reset(); }

		// The start time of the countdown of the ride start, or -1. Retail CSHELL interface +0xf98c.
		float	GetCountdownStart() const { return m_fCountdownStart; }
		void	StopCountdown() { m_fCountdownStart = -1.0f; }

		// Speed of the local cycle in units per second. The vehicle manager moves the player at this speed.
		float	GetLocalSpeed() const { return m_bLocalCrashed ? 0.0f : m_Speed.GetSpeed(); }
		const LIGHTCYCLE_SPEEDS&	GetLocalSpeedValues() const { return m_Speed.GetValues(); }
		// The local cycle is within MaxWallDist of a trail or a loose wall: the speed add of LightCycles.txt grows.
		bool	IsLocalNearTrail() const { return m_bLocalNearTrail; }
		// The trail add of the local cycle now, the speed that its last turns cut, and its gap to the nearest parallel trail (-1: none).
		float	GetLocalWallAdd() const { return m_Speed.GetWallAdd(); }
		float	GetLocalTurnSub() const { return m_Speed.GetTurnSub(); }
		float	GetLocalZoneAdd() const { return m_Speed.GetZoneAdd(); }
		LightCycleZone	GetLocalZone() const { return m_Speed.GetZone(); }
		int		GetLocalWallGap() const { return m_nLocalWallGap; }
		bool	IsLocalShield() const { return !m_bLocalCrashed && m_bLocalShield; }
		bool	IsLocalTurbo() const { return !m_bLocalCrashed && m_Speed.IsTurbo(); }
		// Retail OBJECT.LTO 0x100bd027 and 0x100bd0e7: the record flags bit 1 (Turbo) and bit 5 (Turbo Curse).
		bool	IsLocalTurboOrCursed() const { return !m_bLocalCrashed && (m_Speed.IsTurbo() || m_Speed.IsTurboCursed()); }

		// Updates the speed of the local cycle by the keys of this frame.
		void	UpdateLocalSpeed(float fFrameTime, bool bAccel, bool bBrake);

		// The local cycle turns at vFloorPoint, the point under the cycle before the move of this frame.
		void	OnLocalTurn(const LTVector& vFloorPoint);

		// The local cycle moved from vFrom to vTo (object positions) and wanted to go to vWanted.
		// Returns true if the cycle crashed.
		bool	OnLocalMove(const LTVector& vFrom, const LTVector& vTo, const LTVector& vWanted);

		// Puts the cycle model and the trail head on the player after the move of this frame.
		void	OnLocalMoved();

		// The fire key uses the powerup of the local cycle.
		void	ActivatePowerup();
		uint8	GetLocalPowerup() const { return m_nLocalPowerup; }

		// The riders of the HUD roster, in the order of their add.
		uint32	GetNumCyclists() const { return (uint32)m_Cyclists.size(); }
		void	GetCyclistInfo(uint32 i, uint8& nColorId, uint32& nNameId, bool& bCrashed) const
		{
			nColorId = m_Cyclists[i]->nColorId;
			nNameId = m_Cyclists[i]->nNameId;
			bCrashed = m_Cyclists[i]->bCrashed;
		}

		// Free distance from the local cycle along vDir, up to fDist: the trails, the loose walls and the world stop it.
		float	SenseLocal(const LTVector& vDir, float fDist) const;
		const LIGHTCYCLE_TYPE*	GetLocalType() const;
		// Floor point of the nearest rider that rides, other than the local cycle. Returns false if there is none.
		bool	GetNearestRider(LTVector& vPoint) const;
		LTVector	GetLocalFloorPoint() const;
		// The live walls for the autopilot planner: the trails, the loose walls, and the paths of the riders for
		// fRiderTime seconds at their speed. The newest fOwnSkip units of the local trail are left out: they are
		// behind the cycle. aRiders gets the rider heads.
		void	GetPlanWalls(float fRiderTime, float fOwnSkip, std::vector<LCPlanWall>& aWalls, std::vector<LCPlanRider>& aRiders, const CLightCyclePlanner& planner);
		bool	IsDebug() const { return m_bDebug; }
		// The test autopilot (LightCycleArena): the cycles that ride (head, flat heading, local or not) and the walls as point
		// lists (the trails that do not derez, the loose walls).
		struct ArenaCycle
		{
			uint16		nId;
			LTVector	vHead;
			LTVector	vDir;
			bool		bLocal;
			bool		bShield;	// a rider that uses a shield: its body crashes the other cycle
			float		fTrailMax;	// the length of the trail behind the cycle (0: no limit)
			int			nWall;		// the index of its trail in aWalls, or -1
			uint8		nColorId;
		};
		// paWallOwner: the cyclist id of each wall (its trail, or a loose wall that it owns), -1 for none. paWallSensed: the AI sensors
		// see the wall (CLightCycleMgr::GetSensedPiece: one piece for each cyclist, the oldest; no wall without an owner).
		void	GetArenaInfo(std::vector<ArenaCycle>& aCycles, std::vector< std::vector<LTVector> >& aWalls, std::vector<int>* paWallOwner = LTNULL,
			std::vector<char>* paWallSensed = LTNULL) const;
		struct ArenaPowerup
		{
			LTVector	vPos;
			uint8		nType;
		};
		void	GetShownPowerups(std::vector<ArenaPowerup>& aPowerups) const;
		// The XZ boxes of the AI volumes (LCI_AI_VOLUMES, test bot only): the walls that the AI riders see.
		struct AIBox
		{
			float	x0, z0, x1, z1;
			bool	bOn;
		};
		const std::vector<AIBox>&	GetAIBoxes() const { return m_aAIBoxes; }
		// Changes at each new list of boxes.
		uint32	GetAIBoxStamp() const { return m_nAIBoxStamp; }

	private :

		CLightCycleClientMgr();
		~CLightCycleClientMgr();

		struct Cyclist
		{
			uint16				nId;
			HOBJECT				hObject;
			uint8				nColorId;
			uint32				nNameId;
			CLightCycleTrail	Trail;
			bool				bLocal;
			bool				bCrashed;
			LTVector			vLastHead;		// for the speed estimate of the autopilot
			float				fSpeed;
			// The FX of a powerup that this cycle uses. The shield FX loops until the shield is gone.
			CLIENTFX_LINK		ActiveFX;
			bool				bShield;
			// LCI_REZ_IN: the IntroFX of the colour. At its end the client sends LCI_REZ_IN_DONE.
			CLIENTFX_LINK		IntroFX;
			bool				bRezIn;
			// The order of the trail in the pieces of all cyclists, as the server keeps it: a cut and a new trail take a new number.
			uint32				nTrailPiece;
		};

		Cyclist*	FindCyclist(HOBJECT hObj);
		Cyclist*	FindCyclistById(uint16 nId);
		void		RemoveCyclist(uint16 nId);
		void		ClearCyclists();

		// LT_DEBUG_LIGHTCYCLE: logs a rider move that crosses the local trail as this client draws it.
		void		LogLocalTrailCrossing(const Cyclist& rider, const LTVector& vTo) const;
		void		HandleAdd(ILTMessage_Read* pMsg);
		void		HandleCorner(ILTMessage_Read* pMsg);
		void		HandleDerez(ILTMessage_Read* pMsg);
		void		HandlePowerupShow(ILTMessage_Read* pMsg);
		void		HandlePowerupGive(ILTMessage_Read* pMsg);
		void		HandleCyclePowerup(ILTMessage_Read* pMsg);
		void		HandleShieldOff(ILTMessage_Read* pMsg);
		void		HandleRezIn(ILTMessage_Read* pMsg);
		void		UpdateRezIn();
		void		StopIntroFX(Cyclist& cyclist);
		void		HoldLocalForRezIn();
		void		ReleaseLocalAfterRezIn();
		void		StopActiveFX(Cyclist& cyclist);
		void		ClearPowerupFX();
		void		ShowRetailText(int nStringId, uint32 nNameId = 0);
		void		ShowKindText(ELightCycleTextKind eKind, uint32 nNameId = 0);
		void		PlayVoiceLine(ELightCycleTextKind eKind);

		void		StartLocalTrail();
		void		SaveCameraToProfile();
		void		UpdateLocalModel();
		void		CreateLocalModel(const LIGHTCYCLE_COLOR* pColor);
		void		CreateRiderFX();
		void		SetRiderDims();
		void		RemoveLocalModel();
		void		LocalCrash(const LTVector& vPoint);
		void		ShowRetryQuestion();
		void		SendPoint(uint8 nSubMsg, const LTVector& vPoint);

		void		HandleMissileFire(ILTMessage_Read* pMsg);
		void		HandleMissileEnd(ILTMessage_Read* pMsg);
		void		HandleSever(ILTMessage_Read* pMsg);
		void		HandleDialog(ILTMessage_Read* pMsg);
		void		UpdateMissiles(float fFrameTime);
		void		RemoveMissile(uint32 i);
		void		ClearMissiles();

		void		CreateCanvas();
		void		Draw(ILTDrawPrim* pDraw);
		void		DrawTrail(ILTDrawPrim* pDraw, const CLightCycleTrail& trail, uint8 nColorId, float fNow);
		static void	DrawCanvas(HLOCALOBJ hObj, void* pUser);
		static void	OnRetryAnswer(LTBOOL bReturn, void* pData);
		static void	OnEndOfLine(LTBOOL bReturn, void* pData);

		std::vector<Cyclist*>	m_Cyclists;
		HOBJECT					m_hCanvas;

		// The cycle of the local player
		bool					m_bLocalOn;
		bool					m_bLocalTrailStarted;
		bool					m_bLocalCrashed;
		uint8					m_nLocalColorId;
		CLightCycleSpeed		m_Speed;
		LTVector				m_vLastFloorPoint;
		// The retail wall gap of the last local move (CLightCycleTrail::SideGap), or -1.
		int						m_nLocalWallGap;
		HOBJECT					m_hLocalModel;
		CLIENTFX_LINK			m_RiderFX;
		// The time limit of the hold for the IntroFX, or -1 if the local cycle is not held.
		float					m_fLocalHoldLimit;
		// The time limit of the hold until the add message of the local cycle, or -1. The IntroFX message comes with it.
		float					m_fLocalAddLimit;
		float					m_fCountdownStart;
		float					m_fRetryTime;
		bool					m_bRaceSkip;
		std::vector<AIBox>		m_aAIBoxes;
		uint32					m_nAIBoxStamp;
		uint32					m_nAIBoxOn;
		float					m_fCamYaw;
		float					m_fCamGlideStart;
		LTVector				m_vCamPos;
		bool					m_bCamThirdPerson;
		// MAXZOOM of the level.
		float					m_fCamMaxZoom;
		float					m_fCamLookTime;
		float					m_fCamPitchOffset;	// degrees, manual camera only
		float					m_fCamLogTime;		// LT_DEBUG_LIGHTCYCLE: the last camera log

		// Powerups: the pickup FX of each powerup object, and the powerup of the local cycle.
		struct PowerupFX
		{
			HOBJECT			hObject;
			CLIENTFX_LINK	Link;
			uint8			nType;
			bool			bShown;
		};
		std::vector<PowerupFX*>	m_PowerupFX;
		uint8					m_nLocalPowerup;
		bool					m_bLocalShield;
		bool					m_bLocalNearTrail;
		CLIENTFX_LINK			m_ActiveFX;
		// The trails that the local shield broke before the server tells it: the sever message of the server skips them.
		struct LocalSever
		{
			uint16		nId;
			LTVector	vPoint;
		};
		std::vector<LocalSever>	m_LocalSevers;

		// Missiles in flight: the server decides the hits, the client moves the FX.
		struct ClientMissile
		{
			uint16			nId;
			HOBJECT			hObject;
			CLIENTFX_LINK	FX;
			LTVector		vPos;
			LTVector		vDir;
		};
		std::vector<ClientMissile*>	m_Missiles;
		CLightCycleLooseWalls		m_LooseWalls;
		uint32						m_nNextPiece;
		// A new trail of the cyclist: a new piece, and its loose walls have no owner (retail 0x100baef0).
		void		NewTrailPiece(Cyclist& cyclist);
		void		SeverOwned(Cyclist& cyclist, const std::vector<LTVector>& cut);
		bool					m_bDebug;
		CLightCycleAutopilot	m_Autopilot;
};

#endif // __LIGHT_CYCLE_CLIENT_MGR_H__
