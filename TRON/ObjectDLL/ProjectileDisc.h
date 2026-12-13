// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectileDisc.h
//
// PURPOSE : TRON Disc class - definition
//
// CREATED : 12/10/01
//
// (c) 1997-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#ifndef  _ProjectileDisc_INCLUDED_
#define  _ProjectileDisc_INCLUDED_

//
// Includes
//
#include "Projectile.h"


// forward define to reduce header dependancies
struct WeaponFireInfo;
struct DISCCLASSDATA;


///
// class CDisc
//
class CDisc : public CProjectile
{
public:
	CDisc();
	~CDisc();

protected:
	// setup the disc (called externally)
	virtual LTBOOL      Setup( CWeapon const*, WeaponFireInfo const& );
	void                ApplyDiscResponsiveness( CWeapon const *pWeapon, WeaponFireInfo const &info );

	// message functions
	virtual uint32      EngineMessageFn( uint32, void*, LTFLOAT );
	virtual uint32      ObjectMessageFn( HOBJECT, ILTMessage_Read* );

	virtual void        HandleImpact( HOBJECT );
	virtual void        HandleTouch( HOBJECT );
	virtual void		HandleOwnerDeath();

	virtual void RemoveObject();
	virtual void HandleTouchSky( HOBJECT hObj );
	void         CatchDisc( char const *pszReason );
	virtual void AddImpact( HOBJECT hObj, const LTVector &vFirePos, const LTVector &vImpactPos,
	                        const LTVector &vNormal, SurfaceType eSurfaceType = ST_UNKNOWN,
	                        IMPACT_TYPE eImpactType = IMPACT_TYPE_IMPACT, bool bDeflected = false );
	void         RestartClientFX();
	void         TestReturnPath();
	void         StopBlockable();
	virtual void Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags );
	virtual void Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags );
	void         SendBlockedMessage( HOBJECT hBlocker, IMPACT_TYPE eImpactType );
	void         RegisterBlockStimuli( HOBJECT hBlocker, LTVector const &vPos );
	void         DestroyInFlight();
	// Retail 0x1003bf41..0x1003c14f: the turn step and the new direction of a steered disc.
	void         SteerToward( LTVector const &vDiscPos, LTVector const &vDiscDir, LTVector const &vDesiredDir );
	bool         ApplyMagneticPull( LTVector &vDir ) const;

	virtual bool        UpdateDisc();

	virtual void        Detonate( HOBJECT );
	virtual bool        CanCollide( HOBJECT hObj );
	virtual void        ProcessCollisions();
	virtual bool        HandleCollision( CollisionRecord const& rec );
	bool                DeadlyHit( HOBJECT hObj );

	LTVector			GetReturnToPosition(const LTVector& vOffset);

	// specific update routines
	bool                UpdateStateFlying();
	bool                UpdateStateDeflecting();
	bool                UpdateStateReturning();

	// State query methods:
	bool				IsDiscReturning();

	// code to handle state changing information on ReturnMode
	virtual void        EnterReturnMode( HOBJECT hObj );

	// handles everything necessary to send request to the owner
	// to stop or start sending projectile messages
	void                RequestStartSendingMessages();
	void                RequestStopSendingMessages();

	void                SendReturnedMessages();

	// current state...what is the disc doing?
	// NOTE: these are enumerated states, the enumerations
	// defined in the .cpp file
	int                 m_eDiscState;
	int                 m_eTrackingMode;
	int                 m_eTrackingStyle;

	// TRUE between the time we receive a new target point
	// and the disc recomputes its flight based on the new info.
	bool                m_bNewTarget;

	// The target the disc is trying to hit (it will use one or the
	// other, not both, depending on the tracking state).
	LTVector            m_vPointTarget;
	LTObjRef            m_hObjectTarget;

	// variables for the control line method of tracking
	LTVector            m_vControlDirection;
	LTVector            m_vControlPosition;

	// Socket the Disc should return to, valid if the valid
	// is not INVALID_MODEL_SOCKET
	HMODELSOCKET		m_hReturnToSocket;

	// keep track if we've requested messages or not
	// (to cut down no message traffic)
	bool                m_bReceivingMessages;

	// Store the ID of the Catch enabling stimulus so that it can
	// be turned off when the disc is caught.  Currently set if the
	// value is not kStimID_Unset
	EnumAIStimulusID	m_eDiscCatchableStimID;

	// Store the ID of the Block enabling stimulus so that it can
	// be turned off when the disc enters return mode.  Currently 
	// set if the value is not kStimID_Unset
	EnumAIStimulusID	m_eDiscBlockableStimID;

	// last time the projectile was updated
	LTFLOAT             m_fLastUpdateTime;

	// the disc's return velocity
	LTFLOAT             m_fReturnVelocity;

	// if the disc is not returning to a node, it will return
	// to the owner's position plus this offset in the Y
	// direction
	LTFLOAT             m_fReturnHeightOffset;

	// rate (in RADIANS/SEC) at which the disc can turn
	LTFLOAT             m_fTurnRate;

	// angle (in RADIANS) the disc will attempt in aim for the control line
	LTFLOAT             m_fIncidentAngleToControlLine;

	// the decay (in RADIANS/SEC) of the previously mentioned angle
	LTFLOAT             m_fIncidentAngleToControlLineDecay;

	//	Temp demo hack!!  This is here because the discs RemoveObject
	//	can be called from TestInsideObject, meaning that the thrower
	//	never recieves the RETURNED message, and is then stuck
	//	discless.  Remove this once a true solution has been
	//	implemented
	LTBOOL				m_bSentReturnedMsg;

	// time at which the deflection started
	int                 m_nDeflectServerTimeStart;

	// Retail deflection after a blocked hit (a normal block, or a deadly block with Shield_prism).
	enum EDiscBlock
	{
		kDiscBlock_None,
		kDiscBlock_Blocked,
		kDiscBlock_Deadly,
	};

	EDiscBlock          GetBlockType( HOBJECT hObj, float &fDamage, float &fVelocity, LTVector &vDir ) const;
	DISCCLASSDATA*      GetDiscClassData() const;
	void                EnterDeflectMode( HOBJECT hBlocker );
	void                EnterDeadlyDeflectMode( HOBJECT hBlocker, float fDamage, float fVelocity, LTVector const &vDir );
	void                SmiteObject( HOBJECT hObj );

	float               m_fDeflectStartTime;
	float               m_fDeflectTotalTime;
	LTObjRef            m_hDeflector;
	float               m_fDeadlyDamage;
	bool                m_bDeadlyDeflect;
	int                 m_nDeflectUpdateNum;
	// Retail auto aim of a player disc (0x1003a500) and homing flight (0x1003bab8).
	bool                IsAutoAimTarget( HOBJECT hObj ) const;
	void                UpdateAutoAimTarget();
	LTVector            GetHomingControlPosition() const;
	LTVector            GetHomingTargetPosition() const;
	bool                UpdateHoming();
	bool                m_bAutoAim;
	bool                m_bNearTarget;
	LTVector            m_vNearTargetDirection;
	float               m_fCosTargetAngleTrack;
	// Retail +0x989: during the return, the disc hits the objects on its path.
	bool                m_bTestReturnPath;
	// Retail +0xa14: the disc position at the end of the last return update.
	LTVector            m_vLastReturnPos;
};


#endif //_ProjectileDisc_INCLUDED_
