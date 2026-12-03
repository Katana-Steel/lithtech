// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectileDisc.cpp
//
// PURPOSE : Projectile Disc class - implementation
//
// CREATED : 12/12/2001
//
// (c) 1997-2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "ProjectileDisc.h"
#include "MsgIDs.h"
#include "WeaponFireInfo.h"
#include "TronPlayerObj.h"
#include "PlayerObj.h"
#include "AIStimulusMgr.h"
#include "CharacterMgr.h"
#include "ImpactType.h"
#include "FxDefs.h"
#include "FXButeMgr.h"
#include "CharacterHitBox.h"
#include "PowerArmor.h"
#ifdef _TRONBUILD
#include "CVarTrack.h"
#include <cmath>
#include "TeamMgr.h"
#include "VersionMgr.h"
#include "TestBotServer.h"
#include "TestBotThreats.h"
static void InitDiscHomingVars();
static bool DiscDebug();
static float DiscReturnVelocityScale();
#endif

//
// LithTech Macros
//
BEGIN_CLASS(CDisc)
END_CLASS_DEFAULT_FLAGS(CDisc, CProjectile, NULL, NULL, CF_HIDDEN)

//
// Defines
//
#define CDISC_UPDATE_DELTA            0.001f


//
// Globals
//
extern CAIStimulusMgr* g_pAIStimulusMgr;

//
// Enumerations
//

enum DISC_STATE
{
	// this state is invalid while the projectile disc exists
	DISC_STATE_NONE,

	// the disc is flying toward a target
	DISC_STATE_FLYING,

	// the disc has been deflected, it isn't obeying properly
	DISC_STATE_DEFLECTING,

	// the disc is returning to the owner
	DISC_STATE_RETURNING,

	// always last
	DISC_STATE_COUNT
};

// Disc tracking modes refer to how it adjusts its flight path
// when it flys toward its target.  Once in the "return" state,
// it always operates the same.
enum DISC_TRACKING_MODE
{
	// invalid state
	DISC_TRACKING_MODE_NONE,

	// disc flys straight with no special tracking
	DISC_TRACKING_MODE_STEADY,

	// disc will change its flight path to hit a point
	DISC_TRACKING_MODE_POINT_GUIDED,

	// disc will use a control line emitted from the owner
	DISC_TRACKING_MODE_CONTROL_LINE,

	// disc will change its flight path to hit an object
	DISC_TRACKING_MODE_HOMING,

	// always last
	DISC_TRACKING_MODE_COUNT
};


// This is the method is uses while flying through the air,
// for example, the disc can travel straight at the target
// no matter what, or it can curve in interesting ways.
enum DISC_TRACKING_STYLE
{
	// invalid tracking style
	DISC_TRACKING_STYLE_NONE,

	// disc flys straight, nothing exerts control over it
	DISC_TRACKING_STYLE_STRAIGHT,

	// disc flys straight towards its target at maximum velocity
	DISC_TRACKING_STYLE_STRAIGHT_FOR_TARGET,

	// disc flys toward a control line provided by the owner
	DISC_TRACKING_STYLE_CONTROL_LINE,
};


namespace
{
	// MATH_EPSILON is too tight
	float const DISC_EPSILON = 0.000001f;
}


//----------------------------------------------------------------------------
//              
//	ROUTINE:	CDisc::RemoveObject()
//              
//	PURPOSE:	Temp demo hack!!  This is here because the discs RemoveObject
//				can be called from TestInsideObject, meaning that the thrower
//				never recieves the RETURNED message, and is then stuck
//				discless.  Remove this once a true solution has been
//				implemented
//              
//----------------------------------------------------------------------------
void CDisc::RemoveObject()
{
#ifdef _TRONBUILD
	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC remove state=%d sent=%d t=%.3f", (int)m_eDiscState, m_bSentReturnedMsg ? 1 : 0, g_pLTServer->GetTime() );
	}
#endif
	// The engine removes a disc that leaves the world. Without this message
	// the thrower never gets the disc back.
	if ( m_bSentReturnedMsg == LTFALSE && m_hFiredFrom )
	{
		SendReturnedMessages();
	}

	CProjectile::RemoveObject();
}

#ifdef _TRONBUILD
// Retail 0x10038df0: a disc that touches the sky flies back to the owner.
void CDisc::HandleTouchSky( HOBJECT hObj )
{
	DISCCLASSDATA const *pDiscClassData = GetDiscClassData();
	if ( !pDiscClassData )
	{
		CProjectile::HandleTouchSky( hObj );
		return;
	}
	if ( !pDiscClassData->bReturnToOwner )
	{
		DestroyInFlight();
		return;
	}
	if ( DISC_STATE_RETURNING != m_eDiscState )
	{
		if ( DiscDebug() )
		{
			g_pLTServer->CPrint( "LTDISC sky t=%.3f", g_pLTServer->GetTime() );
		}
		EnterReturnMode( LTNULL );
	}
}

// Retail 0x1003cc50: the owner gets the disc back, and the disc goes away.
void CDisc::CatchDisc( char const *pszReason )
{
	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC caught (%s) t=%.3f", pszReason, g_pLTServer->GetTime() );
	}
	SendReturnedMessages();
	RemoveObject();
}

// Retail 0x1003b6d5: the AIs hear a block as a weapon fire of the blocker.
void CDisc::RegisterBlockStimuli( HOBJECT hBlocker, LTVector const &vPos )
{
	if ( !g_pAIStimulusMgr )
	{
		return;
	}
	EnumAIStimulusType const aeTypes[] = { kStim_EnemyWeaponFireSound, kStim_AllyWeaponFireSound, kStim_ProhibitedWeaponFireSound };
	int anIDs[3];
	for ( int i = 0; i < 3; ++i )
	{
		anIDs[i] = g_pAIStimulusMgr->RegisterStimulus( aeTypes[i], hBlocker, vPos, 2000.0f, 1.0f );
	}
	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC block stimuli source=%s pos=(%.0f %.0f %.0f) ids=%d %d %d", GetObjectName( hBlocker ), VEC_EXPAND( vPos ),
			anIDs[0], anIDs[1], anIDs[2] );
	}
}

// Retail 0x1003967a: the blocker gets the impact type of the block. Only a player uses it, for its view effect.
void CDisc::SendBlockedMessage( HOBJECT hBlocker, IMPACT_TYPE eImpactType )
{
	if ( !IsPlayer( hBlocker ) )
	{
		return;
	}
	CAutoMessage cMsg;
	cMsg.Writeuint32( MID_PROJECTILE );
	cMsg.Writeuint8( MPROJ_BLOCKED );
	cMsg.Writeuint8( static_cast< uint8 >( eImpactType ) );
	g_pLTServer->SendToObject( cMsg.Read(), m_hObject, hBlocker, MESSAGE_GUARANTEED );
}

void CDisc::Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags )
{
	CProjectile::Save( pMsg, dwSaveFlags );
	if ( !pMsg )
	{
		return;
	}

	SAVE_INT( m_eDiscState );
	SAVE_INT( m_eTrackingMode );
	SAVE_INT( m_eTrackingStyle );
	SAVE_bool( m_bNewTarget );
	SAVE_VECTOR( m_vPointTarget );
	SAVE_HOBJECT( m_hObjectTarget );
	SAVE_VECTOR( m_vControlDirection );
	SAVE_VECTOR( m_vControlPosition );
	SAVE_DWORD( m_hReturnToSocket );
	SAVE_bool( m_bReceivingMessages );
	SAVE_DWORD( m_eDiscCatchableStimID );
	SAVE_DWORD( m_eDiscBlockableStimID );
	SAVE_TIME( m_fLastUpdateTime );
	SAVE_FLOAT( m_fReturnVelocity );
	SAVE_FLOAT( m_fReturnHeightOffset );
	SAVE_FLOAT( m_fTurnRate );
	SAVE_FLOAT( m_fIncidentAngleToControlLine );
	SAVE_FLOAT( m_fIncidentAngleToControlLineDecay );
	SAVE_BOOL( m_bSentReturnedMsg );
	SAVE_INT( m_nDeflectServerTimeStart );
	SAVE_TIME( m_fDeflectStartTime );
	SAVE_FLOAT( m_fDeflectTotalTime );
	SAVE_HOBJECT( m_hDeflector );
	SAVE_FLOAT( m_fDeadlyDamage );
	SAVE_bool( m_bDeadlyDeflect );
	SAVE_INT( m_nDeflectUpdateNum );
	SAVE_bool( m_bAutoAim );
	SAVE_bool( m_bNearTarget );
	SAVE_VECTOR( m_vNearTargetDirection );
	SAVE_FLOAT( m_fCosTargetAngleTrack );
	SAVE_bool( m_bTestReturnPath );
	SAVE_VECTOR( m_vLastReturnPos );
}

void CDisc::Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags )
{
	CProjectile::Load( pMsg, dwLoadFlags );
	if ( !pMsg || g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronDiscFlight )
	{
		return;
	}

	LOAD_INT( m_eDiscState );
	LOAD_INT( m_eTrackingMode );
	LOAD_INT( m_eTrackingStyle );
	LOAD_bool( m_bNewTarget );
	LOAD_VECTOR( m_vPointTarget );
	LOAD_HOBJECT( m_hObjectTarget );
	LOAD_VECTOR( m_vControlDirection );
	LOAD_VECTOR( m_vControlPosition );
	LOAD_DWORD_CAST( m_hReturnToSocket, HMODELSOCKET );
	LOAD_bool( m_bReceivingMessages );
	LOAD_DWORD_CAST( m_eDiscCatchableStimID, EnumAIStimulusID );
	LOAD_DWORD_CAST( m_eDiscBlockableStimID, EnumAIStimulusID );
	LOAD_TIME( m_fLastUpdateTime );
	LOAD_FLOAT( m_fReturnVelocity );
	LOAD_FLOAT( m_fReturnHeightOffset );
	LOAD_FLOAT( m_fTurnRate );
	LOAD_FLOAT( m_fIncidentAngleToControlLine );
	LOAD_FLOAT( m_fIncidentAngleToControlLineDecay );
	LOAD_BOOL( m_bSentReturnedMsg );
	LOAD_INT( m_nDeflectServerTimeStart );
	LOAD_TIME( m_fDeflectStartTime );
	LOAD_FLOAT( m_fDeflectTotalTime );
	LOAD_HOBJECT( m_hDeflector );
	LOAD_FLOAT( m_fDeadlyDamage );
	LOAD_bool( m_bDeadlyDeflect );
	LOAD_INT( m_nDeflectUpdateNum );
	LOAD_bool( m_bAutoAim );
	LOAD_bool( m_bNearTarget );
	LOAD_VECTOR( m_vNearTargetDirection );
	LOAD_FLOAT( m_fCosTargetAngleTrack );
	LOAD_bool( m_bTestReturnPath );
	LOAD_VECTOR( m_vLastReturnPos );

	InitDiscHomingVars();
	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC load state=%d tracking=%d t=%.3f", m_eDiscState, m_eTrackingMode, g_pLTServer->GetTime() );
	}
}

// Retail 0x1003a140: the disc stops to be blockable and to hit the objects on its return path.
void CDisc::StopBlockable()
{
	m_bTestReturnPath = false;
	if ( m_eDiscBlockableStimID != kStimID_Unset )
	{
		g_pAIStimulusMgr->RemoveStimulus( m_eDiscBlockableStimID );
		m_eDiscBlockableStimID = kStimID_Unset;
	}
}

// Retail 0x1003d160: a disc that does not return plays DestroyedInFlightFXName and goes away.
void CDisc::DestroyInFlight()
{
	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC destroy in flight t=%.3f", g_pLTServer->GetTime() );
	}
	RequestStopSendingMessages();
	StopBlockable();
	m_bSentReturnedMsg = LTTRUE;

	DISCCLASSDATA const *pDiscData = GetDiscClassData();
	if ( pDiscData && pDiscData->szDestroyedInFlightFXName[0] )
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		LTRotation rRot;
		g_pLTServer->GetObjectRotation( m_hObject, &rRot );
		PlayClientFX( const_cast< char* >( pDiscData->szDestroyedInFlightFXName ), LTNULL, &vPos, &rRot );
	}

	RemoveObject();
}

void CDisc::SteerToward( LTVector const &vDiscPos, LTVector const &vDiscDir, LTVector const &vDesiredDir )
{
	// The step is an angle: TurnRate radians each second.
	float fDot = LTCLAMP( vDesiredDir.Dot( vDiscDir ), -1.0f, 1.0f );
	float fAngle = ltacosf( fDot );
	float fTurn = 1.0f;
	if ( fAngle > DISC_EPSILON )
	{
		fTurn = ( g_pLTServer->GetTime() - m_fLastUpdateTime ) * m_fTurnRate / fAngle;
		if ( fTurn > 1.0f )
		{
			fTurn = 1.0f;
		}
	}

	LTVector vNewDir = vDiscDir + ( vDesiredDir - vDiscDir ) * fTurn;
	if ( m_bNearTarget )
	{
		vNewDir = m_vNearTargetDirection;
	}
	if ( vNewDir.MagSqr() > DISC_EPSILON )
	{
		vNewDir.Normalize();
		LTVector vNewVelocity = vNewDir * m_fVelocity;
		g_pPhysicsLT->SetVelocity( m_hObject, &vNewVelocity );
		m_vFirePos = vDiscPos;
		m_vDir = vNewDir;
	}
}
#endif


// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::CDisc()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

CDisc::CDisc() :
	  m_eDiscState( DISC_STATE_NONE )
	, m_eTrackingMode( DISC_TRACKING_MODE_NONE )
	, m_eTrackingStyle( DISC_TRACKING_STYLE_NONE )
	, m_bNewTarget( false )
	, m_vPointTarget()
	, m_hObjectTarget( LTNULL )
	, m_vControlDirection()
	, m_vControlPosition()
	, m_bReceivingMessages( false )
	, m_hReturnToSocket( INVALID_MODEL_SOCKET )
	, m_eDiscCatchableStimID( kStimID_Unset )
	, m_eDiscBlockableStimID( kStimID_Unset )
	, m_fLastUpdateTime( 0.0f )
	, m_fReturnVelocity( 0.0f )
	, m_fReturnHeightOffset( 0.0f )
	, m_fTurnRate( 0.0f )
	, m_fIncidentAngleToControlLine( 0.0f )
	, m_fIncidentAngleToControlLineDecay( 0.0f )
	, m_bSentReturnedMsg( LTFALSE )
	, m_nDeflectServerTimeStart( 0 )
#ifdef _TRONBUILD
	, m_fDeflectStartTime( 0.0f )
	, m_fDeflectTotalTime( 0.0f )
	, m_hDeflector( LTNULL )
	, m_fDeadlyDamage( 0.0f )
	, m_bDeadlyDeflect( false )
	, m_nDeflectUpdateNum( -1 )
	, m_bAutoAim( false )
	, m_bNearTarget( false )
	, m_vNearTargetDirection()
	, m_fCosTargetAngleTrack( 1.0f )
	, m_bTestReturnPath( false )
	, m_vLastReturnPos()
#endif
{
	// Construct
}


// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::~CDisc()
//
//	PURPOSE:	Remove the stimulii from the stimulus mgr if the 
//				stimulusmgr still exists AND the stimulii are currently
//				set.
//
// ----------------------------------------------------------------------- //

CDisc::~CDisc()
{
	// Destruct
	
	UBER_ASSERT( m_bSentReturnedMsg == LTTRUE, "Failed to send return msg!!" );

	if ( g_pAIStimulusMgr )
	{
		if ( m_eDiscCatchableStimID != kStimID_Unset )
		{
			g_pAIStimulusMgr->RemoveStimulus( m_eDiscCatchableStimID );
			m_eDiscCatchableStimID = kStimID_Unset;
		}
		if ( m_eDiscBlockableStimID != kStimID_Unset )
		{
			g_pAIStimulusMgr->RemoveStimulus( m_eDiscBlockableStimID );
			m_eDiscBlockableStimID = kStimID_Unset;
		}
	}
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::Setup()
//
//	PURPOSE:	Specialize the projectile disc setup (called externally)...
//
// ----------------------------------------------------------------------- //

LTBOOL CDisc::Setup( CWeapon const *pWeapon, WeaponFireInfo const &info )
{
	// setup the base class
	LTBOOL bResult = CProjectile::Setup( pWeapon, info );
#ifdef _TRONBUILD
	if ( bResult && TestBotServer::IsEnabled() )
	{
		TestBotThreats::NoteDiscThrow( info.hFiredFrom, m_hObject );
	}
#endif

	// get the ammo data
	AMMO const *pAmmo = g_pWeaponMgr->GetAmmo( m_nAmmoId );
	ASSERT( 0 != pAmmo );

	// get the projectile
	PROJECTILEFX *pProjectileFX = pAmmo->pProjectileFX;
	ASSERT( 0 != pProjectileFX );

	// get the projectile class data
	DISCCLASSDATA *pDiscClassData =
		dynamic_cast< DISCCLASSDATA* >( pProjectileFX->pClassData );
	ASSERT( 0 != pDiscClassData );

	// bail if we have bad data
	if ( !pAmmo || !pProjectileFX || !pDiscClassData )
	{
		return LTFALSE;
	}

	// Save the socket the disc came from and will be returning to.
	m_hReturnToSocket = info.hSocket;

	// keep track of the disc's return velocity
	m_fReturnVelocity = pDiscClassData->fReturnVelocity;

	// keep track of the disc's return offset
	m_fReturnHeightOffset = pDiscClassData->fReturnHeightOffset;

	// if there is an angle offset specified, set the velocity
	// to start at that initial angle
	if ( DISC_EPSILON < info.fDiscReleaseAngle )
	{
		// get the fire direction
		LTRotation rFireRot( info.vPath, LTVector( 0.0f, 1.0f, 0.0f ) );
		rFireRot.Rotate( LTVector( 0.0f, 1.0f, 0.0f ), info.fDiscReleaseAngle );
		
		// scale to the velocity
		LTVector vOffsetVelocity;
		vOffsetVelocity = rFireRot.Forward();
		vOffsetVelocity *= static_cast< LTFLOAT >( pProjectileFX->nVelocity );

		// set the new offset velocity
		LTRESULT ltResult;
		ltResult = g_pPhysicsLT->SetVelocity( m_hObject, &vOffsetVelocity );
		ASSERT( LT_OK == ltResult );
	}

	switch ( info.nDiscTrackingType )
	{
		case MPROJ_DISC_TRACKING_STEADY:
		{
			//
			// disc flys straight with no special tracking
			//

			// start assuming the disc is flying towards a target
			m_eDiscState = DISC_STATE_FLYING;

			// set the tracking state
			m_eTrackingMode = DISC_TRACKING_MODE_STEADY;

			// style doesn't apply
			m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT;
		}
		break;

		case MPROJ_DISC_TRACKING_POINT_GUIDED:
		{
			//
			// disc will change its flight path to hit a point
			//

			// start assuming the disc is flying towards a target
			m_eDiscState = DISC_STATE_FLYING;

			// set the tracking state
			m_eTrackingMode = DISC_TRACKING_MODE_POINT_GUIDED;

			// get the initial target
			m_vPointTarget = info.vPointTarget;

			// remember to use it during our next update
			m_bNewTarget = true;

			// style is straight for point
			m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT_FOR_TARGET;
		}
		break;

		case MPROJ_DISC_TRACKING_CONTROL_LINE:
		{
			//
			// disc will try to get to a control line specified by owner
			//

			// start assuming the disc is flying towards a target
			m_eDiscState = DISC_STATE_FLYING;

			// set the tracking state
			m_eTrackingMode = DISC_TRACKING_MODE_CONTROL_LINE;

			// get the initial control direction
			m_vControlDirection = info.vControlDirection;

			// get the initial target
			m_vControlPosition = info.vControlPosition;

			// normalize the control direction
			m_vControlDirection.Normalize();

			// remember to use it during our next update
			m_bNewTarget = true;

			// get the player object
			CTronPlayerObj const *pPlayer =
				dynamic_cast< CTronPlayerObj* >( g_pCharacterMgr->FindPlayer() );

			// set the style of disc tracking
			m_eTrackingStyle = DISC_TRACKING_STYLE_CONTROL_LINE;

			// determine the turn rate based on perfomance ratings
			m_fTurnRate =
				InterpolatePerformanceRating(
					Rating_Accuracy,
					pDiscClassData->fTurnRateMin,
					pDiscClassData->fTurnRateMax,
					pDiscClassData->fTurnRateSurge
				);

			// determine incident angle based on perfomance ratings
			m_fIncidentAngleToControlLine =
				InterpolatePerformanceRating(
					Rating_Accuracy,
					pDiscClassData->fIncidentAngleToControlLineMin,
					pDiscClassData->fIncidentAngleToControlLineMax,
					pDiscClassData->fIncidentAngleToControlLineSurge
				);

			// determine incident angle decay based on perfomance ratings
			m_fIncidentAngleToControlLineDecay =
				InterpolatePerformanceRating(
					Rating_Accuracy,
					pDiscClassData->fIncidentAngleToControlLineDecayMin,
					pDiscClassData->fIncidentAngleToControlLineDecayMax,
					pDiscClassData->fIncidentAngleToControlLineDecaySurge
				);
		}
		break;

		case MPROJ_DISC_TRACKING_HOMING:
		{
			//
			// disc will change its flight path to hit an object
			//

			// start assuming the disc is flying towards a target
			m_eDiscState = DISC_STATE_FLYING;

			// set the tracking state
			m_eTrackingMode = DISC_TRACKING_MODE_HOMING;

			// get the initial target
			m_hObjectTarget = info.hObjectTarget;

			// remember to use it during our next update
			m_bNewTarget = true;

			// style is straight for the target
			m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT_FOR_TARGET;
		}
		break;

		default:
		{
			// The disc needs to be initialized in some type of mode,
			// check the WeaponFireInfo structure to be sure it has
			// been initialized properly.
			ASSERT( 0 );
		};

	};

#ifdef _TRONBUILD
	InitDiscHomingVars();
	m_fReturnVelocity = DiscReturnVelocityScale() * pDiscClassData->fReturnVelocity;
	m_bAutoAim = info.bDiscAutoAim;
	m_fCosTargetAngleTrack = ltcosf( pDiscClassData->fTargetAngleTrackThreshold );
	// Retail 0x100373c2: the owner of a disc that does not return gets no returned message.
	if ( !pDiscClassData->bReturnToOwner )
	{
		m_bSentReturnedMsg = LTTRUE;
	}
#endif

	// we want messages, tell who shot us to send them along
	RequestStartSendingMessages();

	// Turn on the discs blockablity, but save the ID of the stimulus so that
	// when the disc starts to return this can be disabled

	ASSERT( m_eDiscBlockableStimID == kStimID_Unset );
	m_eDiscBlockableStimID = g_pAIStimulusMgr->RegisterStimulus(kStim_ProjectileVisible,
		m_hFiredFrom, m_hObject, CAIStimulusRecord::kDynamicPos_TrackTarget, LTVector(0,0,0), 1.0f );
#ifdef _TRONBUILD
	m_bTestReturnPath = true;
#endif

	return bResult;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::EngineMessageFn()
//
//	PURPOSE:	Override the default projecile engine message behaviour...
//
// ----------------------------------------------------------------------- //

uint32 CDisc::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch( messageID )
	{
		case MID_UPDATE:
		{
			// update the update counter manually since we don't call the base class
			++m_nUpdateNum;

#ifdef _TRONBUILD
			// Retail 0x100379e0: the base update handles the touches and stores the last move, then UpdateDisc runs.
			if ( CollisionQueueOn() )
			{
				RunCollisionQueue();
				StoreLastMove();
			}
#endif

			if ( true == UpdateDisc() )
			{
				// we handled the message, keep it away from the CProjectile base
				return LT_OK;
			}
		}
		break;

		case MID_INITIALUPDATE:
		{
			// turn off ray hit so it doesn't intersect with the rays
			// the player casts to find a point for the disc to hit
			g_pCommonLT->SetObjectFlags( m_hObject,
			                             OFT_Flags,
			                             FLAG_FULLPOSITIONRES,
			                             ( FLAG_RAYHIT |
			                               FLAG_FULLPOSITIONRES ) );

			// record the start time so we know its life
			m_fStartTime = g_pLTServer->GetTime();

			// record the update time
			m_fLastUpdateTime = g_pLTServer->GetTime();

			// DANO: temp! hardcoded
			m_fLifeTime = 1000.0f;
		}
		break;

		default : break;
	}

	// pass the message to the base class
	return CProjectile::EngineMessageFn(messageID, pData, fData);
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::ObjectMessageFn()
//
//	PURPOSE:	Override the default projecile object message behaviour...
//
//	NOTE:		The messageID parameter is the projectile's message subtype.
//				This isn't an official ObjectMessageFn that the engine
//				calls, but instead a slave to the CWeapons class.
//				This has been done because it dosen't look like its 
//				possible to copy a message, or "peek" at its data, so it
//				is not possible to reroute using the "subtype" (1st byte)
//				of MID_PROJECTILE.
//
// ----------------------------------------------------------------------- //

uint32 CDisc::ObjectMessageFn( HOBJECT hSender, ILTMessage_Read *pMsg )
{
	ASSERT( 0 != pMsg );

	pMsg->SeekTo(0);
	uint32 mesasgeID = pMsg->Readuint32();

	LTRESULT ltResult;

	// get the projectile message subtype
	uint8 nProjectileMessageType = pMsg->Readuint8();

	switch ( nProjectileMessageType )
	{
		case MPROJ_UPDATE_POINT_TARGET:
		{
			// get the new target
			m_vPointTarget = pMsg->ReadLTVector();

			// remember to use it during our next update
			m_bNewTarget = true;
		}
		break;

		case MPROJ_UPDATE_OBJECT_TARGET:
		{
			// get the new target
			m_hObjectTarget = pMsg->ReadObject();

			// remember to use it during our next update
			m_bNewTarget = true;
		}
		break;

		case MPROJ_UPDATE_CONTROL_LINE:
		{
			// get the new control vector
			m_vControlDirection = pMsg->ReadLTVector();

			// get the new target
			m_vControlPosition = pMsg->ReadLTVector();

			// normalize the control direction
			m_vControlDirection.Normalize();

			// remember to use it during our next update
			m_bNewTarget = true;
		}
		break;

		case MPROJ_RETURNED:
		case MPROJ_RETURNING_DISTANCE_THRESHOLD:
		{
			// This should NOT be received by the disc.
			ASSERT( 0 );
		}
		break;

		case MPROJ_STOP_CONTROL:
		{
#ifdef _TRONBUILD
			if ( getenv( "LT_DEBUG_DISC" ) )
			{
				g_pLTServer->CPrint( "LTDISC stop control received state=%d t=%.2f", (int)m_eDiscState, g_pLTServer->GetTime() );
			}
#endif
			// Retail: the disc stops following the control line and flies straight.
			if ( DISC_STATE_RETURNING != m_eDiscState )
			{
				m_eTrackingMode = DISC_TRACKING_MODE_STEADY;
				m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT;
			}
		}
		break;

		case MPROJ_RETURN:
		{
			if ( DISC_STATE_RETURNING != m_eDiscState )
			{
				EnterReturnMode( LTNULL );
			}
		}
		break;

#ifdef _TRONBUILD
		// Retail 0x10037cb7: 0x1003d160, then 0x1003cc50.
		case MPROJ_DESTROY:
		{
			DestroyInFlight();
			SendReturnedMessages();
		}
		break;
#endif

		default:
		{
			ASSERT( 0 );
		}
		break;
	};

	// pass the message to the base class
	return CProjectile::ObjectMessageFn( hSender, pMsg );
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::HandleTouch()
//
//	PURPOSE:	Override the default projecile touch notify behaviour...
//
// ----------------------------------------------------------------------- //

void CDisc::HandleTouch( HOBJECT hObj )
{
	switch ( m_eDiscState )
	{
		case DISC_STATE_FLYING:
		{
#ifdef _TRONBUILD
			// After a ricochet, our engine touches the same wall again in the same update.
			// Retail queues the touches of a move and handles only the earliest one; a handled touch drops the others (0x1011ee60).
			// Without this test, the second touch after the last ricochet turns the disc back at that wall.
			if ( m_nLastRicochetUpdateNum == m_nUpdateNum &&
				 ( IsMainWorld( hObj ) || OT_WORLDMODEL == GetObjectType( hObj ) ) )
			{
				break;
			}
			if ( TestBotServer::IsEnabled() && ( IsMainWorld( hObj ) || OT_WORLDMODEL == GetObjectType( hObj ) ) )
			{
				TestBotThreats::NoteDiscImpact( m_hFiredFrom, m_hObject, hObj );
			}
#endif
			CProjectile::HandleTouch( hObj );

			// base class will call our HandleImpact
			//HandleImpact( hObj );
		};
		break;

		case DISC_STATE_DEFLECTING:
		{
#ifdef _TRONBUILD
			// Retail (0x100387d8): ignore the touches of the update that started the deflection, and the blocker.
			if ( m_nUpdateNum == m_nDeflectUpdateNum )
			{
				break;
			}

			HOBJECT hTarget = hObj;
			if ( IsCharacterHitBox( hTarget ) )
			{
				CCharacterHitBox *pHitBox = dynamic_cast< CCharacterHitBox* >( g_pLTServer->HandleToObject( hTarget ) );
				if ( pHitBox )
				{
					hTarget = pHitBox->GetModelObject();
				}
			}
			if ( hTarget == m_hDeflector )
			{
				break;
			}

			if ( m_bDeadlyDeflect && IsCharacter( hTarget ) )
			{
				SmiteObject( hTarget );
				break;
			}

			// A deflected disc hits other objects with an impact effect only.
			CProjectile::HandleTouch( hObj );
#endif
		};
		break;

		case DISC_STATE_RETURNING:
		{
			// check if we have returned to the owner
			if ( hObj == m_hFiredFrom )
			{
#ifdef _TRONBUILD
				if ( DiscDebug() )
				{
					g_pLTServer->CPrint( "LTDISC caught (owner touch) t=%.3f", g_pLTServer->GetTime() );
				}
#endif
				SendReturnedMessages();

//				// play a sound saying that it was caught
//				// ??? - no spiffy sounds :(
	
				// we have returned to the owner
				RemoveObject();
			}
		};
		break;

		case DISC_STATE_NONE:
		default:
		{
			// invalid disc state
			ASSERT( 0 );
		}
		break;
	};
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::SendReturnedMessages()
//
//	PURPOSE:	Tell the owner and its client that the disc is back
//
// ----------------------------------------------------------------------- //

void CDisc::SendReturnedMessages()
{
	LTRESULT ltResult;

	// tell owner we don't need message updates anymore
	RequestStopSendingMessages();

	// send a message to the owner saying the disc returned
	CAutoMessage cMsg;

	cMsg.Writeuint32( MID_PROJECTILE );

	// write the projectile message subtype
	cMsg.Writeuint8( MPROJ_RETURNED );

	// write the weapon id
	cMsg.Writeuint8( m_nWeaponId );

	// write the ammo id
	cMsg.Writeuint8( m_nAmmoId );

	// write the ammo amount
	cMsg.Writeuint8( 1 );

	// send the return message to the owner
	ltResult = g_pLTServer->SendToObject( 
			cMsg.Read(),
			m_hObject,
			m_hFiredFrom,
			MESSAGE_GUARANTEED
		);
	ASSERT( LT_OK == ltResult );

	// Recognize that the message was sent
	m_bSentReturnedMsg = LTTRUE;

	// Send the appropriate message to the client...
	if ( IsPlayer( m_hFiredFrom ) )
	{
		// send the owner a "returned" message
		CAutoMessage cMsg;

		cMsg.Writeuint8( MID_PROJECTILE );

		// write the projectile message subtype
		cMsg.Writeuint8( MPROJ_RETURNED );

		// write the weapon id
		cMsg.Writeuint8( m_nWeaponId );

		// write the ammo id
		cMsg.Writeuint8( m_nAmmoId );

		// write the ammo amount
		cMsg.Writeuint8( 1 );

		CPlayerObj* pPlayer = static_cast< CPlayerObj* >( 
				g_pLTServer->HandleToObject( m_hFiredFrom ) );
		if ( pPlayer )
		{
			HCLIENT hClient = pPlayer->GetClient();
			if ( hClient )
			{
				ltResult = g_pLTServer->SendToClient( 
						cMsg.Read(),
						hClient,
						MESSAGE_GUARANTEED
					);
				ASSERT( LT_OK == ltResult );
			}
		}
	}
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::UpdateDisc()
//
//	PURPOSE:	Override the default projecile update behavior...
//
// ----------------------------------------------------------------------- //

bool CDisc::UpdateDisc()
{
	// Check to see if the owner is still in existance.  If the owner is
	// not still around, clean up the disc.  
	if ( m_hFiredFrom == NULL )
	{
		HandleOwnerDeath();
		return false;
	}

	// Process moving us through an invisible object if necessary.  This is
	// done here since the position/velocity can't be updated in the touch
	// notify (since the engine is in the process of updating it)...
	if (m_bProcessInvImpact)
	{
		m_bProcessInvImpact = LTFALSE;
		g_pPhysicsLT->SetVelocity(m_hObject, &m_vInvisVel);
		g_pLTServer->SetObjectPos(m_hObject, &m_vInvisNewPos);
	}

	// setup the next update
	g_pLTServer->SetNextUpdate( m_hObject, CDISC_UPDATE_DELTA );

#ifdef _TRONBUILD
	if ( DiscDebug() )
	{
		LTVector vPos, vVel;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		g_pPhysicsLT->GetVelocity( m_hObject, &vVel );
		LTVector vOwner;
		g_pLTServer->GetObjectPos( m_hFiredFrom, &vOwner );
		g_pLTServer->CPrint( "LTDISC pos state=%d p=(%.0f %.0f %.0f) v=%.0f owner=%.0f t=%.3f", (int)m_eDiscState,
			vPos.x, vPos.y, vPos.z, vVel.Mag(), ( vOwner - vPos ).Mag(), g_pLTServer->GetTime() );
	}
#endif

#ifdef _TRONBUILD
	// Retail 0x10038d34: a disc with a position that is not finite goes back to the owner.
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		if ( DISC_STATE_RETURNING != m_eDiscState &&
			 !( std::isfinite( vPos.x ) && std::isfinite( vPos.y ) && std::isfinite( vPos.z ) ) )
		{
			EnterReturnMode( LTNULL );
		}
	}
#endif

	// the disc does very different things depending on its state
	switch ( m_eDiscState )
	{
		case DISC_STATE_FLYING:
		{
			return UpdateStateFlying();
		}
		break;

		case DISC_STATE_DEFLECTING:
		{
			return UpdateStateDeflecting();
		}
		break;

		case DISC_STATE_RETURNING:
		{
			return UpdateStateReturning();
		}
		break;

		case DISC_STATE_NONE:
		default:
		{
			// we shouldn't be in this state
			ASSERT( 0 );
		}
		break;
	};

	// this function did NOT handle the update
	return false;
}


//----------------------------------------------------------------------------
//              
//	ROUTINE:	CDisc::HandleOwnerDeath()
//              
//	PURPOSE:	Do something when the owner dies (probably delete the disc and 
//				launch off some sort of effect).  Currently simply removes the
//				the disk.
//              
//----------------------------------------------------------------------------

void CDisc::HandleOwnerDeath()
{
	// We have no owner, but do we need to notify that we don't need
	// accurate updates anymore??
	// RequestStopSendingMessages();

	// Delete the disk

	// No owner, so no message needs to be sent
	m_bSentReturnedMsg = LTTRUE;
	
#ifdef _TRONBUILD
	DestroyInFlight();
#else
	RemoveObject();
#endif
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::HandleImpact()
//
//	PURPOSE:	Override the default projecile impact behaviour...
//
// ----------------------------------------------------------------------- //

void CDisc::HandleImpact( HOBJECT hObj )
{
	// Check to see if our creator is still here before doing this -- we
	// don't want to run HandleImpact if we have no owner!
	if( m_hFiredFrom == NULL )
	{
		return;
	}

	// eventually we will determine the surface type
	SurfaceType eSurfaceType = ST_UNKNOWN;

	// get the object's position
	LTVector vPos;
	g_pLTServer->GetObjectPos(m_hObject, &vPos);

	// Determine the normal of the surface we are impacting on...
	LTVector vNormal(0.0f, 1.0f, 0.0f);

	// setup the default impact type
	IMPACT_TYPE eImpactType = IMPACT_TYPE_IMPACT;

#ifdef _TRONBUILD
	// Retail (0x10038e10): only a flying disc can be blocked, and a blocked disc hurts only a player, whose filter cancels the damage.
	bool const bBlockable = ( DISC_STATE_FLYING == m_eDiscState );
	EDiscBlock eBlock = kDiscBlock_None;
	float fDeadlyDamage = 0.0f;
	float fDeadlyVelocity = 0.0f;
	LTVector vDeadlyDir( 0.0f, 0.0f, 1.0f );
	if ( hObj && bBlockable )
	{
		eBlock = GetBlockType( hObj, fDeadlyDamage, fDeadlyVelocity, vDeadlyDir );
	}
	if ( hObj && bBlockable && TestBotServer::IsEnabled() )
	{
		TestBotThreats::NoteDiscImpact( m_hFiredFrom, m_hObject, hObj );
	}
	if ( kDiscBlock_None != eBlock )
	{
		eImpactType = ( kDiscBlock_Deadly == eBlock ) ? IMPACT_TYPE_DEADLY_BLOCKED : IMPACT_TYPE_BLOCKED;
		g_pPhysicsLT->GetVelocity( m_hObject, &vNormal );
		vNormal.Normalize();
		vNormal = -vNormal;
	}
#endif

	// if hObj in non-null, it is detonating on something
	if (hObj)
	{
		// projectile is impacting against something

#ifndef _TRONBUILD
		if ( IsCharacter( hObj ) )
		{
			// determine if the character is defending
			CCharacter *pCharacter = dynamic_cast< CCharacter * >(
					g_pLTServer->HandleToObject( hObj )
				);
			ASSERT( 0 != pCharacter );

			if ( pCharacter->IsDefending() )
			{
				eImpactType = IMPACT_TYPE_BLOCKED;

				// make the normal go contrary to the velocity
				g_pPhysicsLT->GetVelocity( m_hObject, &vNormal );
				vNormal.Normalize();
				vNormal = -vNormal;
			}
		}
#endif

		if (IsMainWorld(hObj) || GetObjectType(hObj) == OT_WORLDMODEL)
		{
			// get the collision info for this impact
			CollisionInfo info;
			g_pLTServer->GetLastCollision(&info);

			// check if we have a valid polygon
			if (info.m_hPoly != INVALID_HPOLY)
			{
				// get the surface type
				eSurfaceType = GetSurfaceType(info.m_hPoly);
			}

			// get the normal of the plane we impacted with
			LTPlane plane = info.m_Plane;
			vNormal = plane.m_Normal;

			//
			// Calculate where we really hit the plane
			// and make sure we don't tunnel through an object
			//

			LTVector vVel, vP0, vP1, vDir;
			// get the velocity of the projectile
			g_pPhysicsLT->GetVelocity(m_hObject, &vVel);

			// get the direction of the projectile
			vDir = vVel;
			vDir.Normalize();

			// determine how much we've travelled this frame
			vVel *= g_pLTServer->GetFrameTime();

			// get a point just a little in front and behind the impact point
			vP0 = vPos - vVel;  // a little "behind" of the impact point
			vP1 = vPos + vVel;  // a littel "forward" of the impact point

			// throw an intersect segment to determine where we really hit
			IntersectInfo iInfo;
			IntersectQuery qInfo;

			// fill out the info for this test
			qInfo.m_Flags = INTERSECT_HPOLY | INTERSECT_OBJECTS | IGNORE_NONSOLID;
			qInfo.m_From	  = vP0;
			qInfo.m_To		  = vPos;
			qInfo.m_FilterFn  = SpecificObjectFilterFn;
			qInfo.m_pUserData = m_hObject;

			if (g_pLTServer->IntersectSegment(&qInfo, &iInfo))
			{
				// we did hit the plane
				
				// get the intersect information
				vPos    = iInfo.m_Point - vDir;
				eSurfaceType   = GetSurfaceType(iInfo);
				vNormal = iInfo.m_Plane.m_Normal;
			}
			else
			{
				// plane was NOT hit

				// fake the impact position
				LTFLOAT fDot1 = VEC_DOT(vNormal, vP0) - info.m_Plane.m_Dist;
				LTFLOAT fDot2 = VEC_DOT(vNormal, vP1) - info.m_Plane.m_Dist;

				if ( ( ( fDot1 < 0.0f ) && ( fDot2 < 0.0f ) ) ||
				     ( ( fDot1 > 0.0f ) && ( fDot2 > 0.0f ) ) )
				{
					vPos = vP1;
				}
				else
				{
					LTFLOAT fPercent = -fDot1 / (fDot2 - fDot1);
					VEC_LERP(vPos, vP0, vP1, fPercent);
				}
			}

			// reset the projectile's rotation
			LTRotation rRot(vNormal, LTVector(0.0f, 1.0f, 0.0f));
			g_pLTServer->SetObjectRotation(m_hObject, &rRot);
		}
	}
	else
	{
		// Since hObj was null, this means the projectile's lifetime was up,
		// so we just blew-up in the air.
		eSurfaceType = ST_AIR;
	}

	// if the surface type has not been determined, try one more time
	if (eSurfaceType == ST_UNKNOWN)
	{
		// get the object's surface type
		eSurfaceType = GetSurfaceType(hObj);
	}

	// do all the impact work
	AddImpact(hObj, m_vFlashPos, vPos, vNormal, eSurfaceType, eImpactType);

	// Handle impact damage...
#ifdef _TRONBUILD
	if ( hObj && bBlockable && ( kDiscBlock_None == eBlock || IsPlayer( hObj ) ) )
#else
	if (hObj)
#endif
	{
		HOBJECT hDamager = m_hFiredFrom ? (HOBJECT)m_hFiredFrom : m_hObject;
		ImpactDamageObject(hDamager, hObj);
	}

#ifdef _TRONBUILD
	if ( !bBlockable )
	{
		return;
	}
	if ( kDiscBlock_Blocked == eBlock )
	{
		EnterDeflectMode( hObj );
		SendBlockedMessage( hObj, eImpactType );
		return;
	}
	if ( kDiscBlock_Deadly == eBlock )
	{
		EnterDeadlyDeflectMode( hObj, fDeadlyDamage, fDeadlyVelocity, vDeadlyDir );
		SendBlockedMessage( hObj, eImpactType );
		return;
	}
#endif

#ifdef _TRONBUILD
	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		g_pLTServer->CPrint( "LTDISC impact obj=%s", hObj ? GetObjectName( hObj ) : "none" );
	}
#endif
#ifdef _TRONBUILD
	// Retail 0x100395f9: a disc that does not return goes away. Only a disc that hits nothing plays its effect.
	DISCCLASSDATA const *pDiscData = GetDiscClassData();
	if ( pDiscData && !pDiscData->bReturnToOwner )
	{
		if ( hObj )
		{
			RemoveObject();
		}
		else
		{
			DestroyInFlight();
		}
		return;
	}
	EnterReturnMode( hObj );
#else
	// Do the state change to the Disc's returning state
	EnterReturnMode( hObj );
#endif
}

#ifdef _TRONBUILD
// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::GetDiscClassData()
//
// ----------------------------------------------------------------------- //

DISCCLASSDATA* CDisc::GetDiscClassData() const
{
	if ( !m_pAmmoData || !m_pAmmoData->pProjectileFX )
	{
		return LTNULL;
	}
	return dynamic_cast< DISCCLASSDATA* >( m_pAmmoData->pProjectileFX->pClassData );
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::GetBlockType()
//
//	PURPOSE:	Retail block rule (0x10038e7e): a defending AI blocks the
//				disc. A player blocks it only if the defence for the disc
//				direction is above 0.95. With Shield_prism the block is deadly.
//
// ----------------------------------------------------------------------- //

CDisc::EDiscBlock CDisc::GetBlockType( HOBJECT hObj, float &fDamage, float &fVelocity, LTVector &vDir ) const
{
	if ( !IsCharacter( hObj ) )
	{
		return kDiscBlock_None;
	}

	CCharacter *pCharacter = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) );
	if ( !pCharacter || !pCharacter->IsDefending() )
	{
		return kDiscBlock_None;
	}

	if ( !IsPlayer( hObj ) )
	{
		return kDiscBlock_Blocked;
	}

	CTronPlayerObj *pPlayer = dynamic_cast< CTronPlayerObj* >( pCharacter );
	if ( !pPlayer )
	{
		return kDiscBlock_None;
	}

	LTVector vDiscDir;
	g_pPhysicsLT->GetVelocity( m_hObject, &vDiscDir );
	if ( vDiscDir.MagSqr() > MATH_EPSILON )
	{
		vDiscDir.Normalize();
	}
	if ( pPlayer->GetDefensePercentage( &vDiscDir ) <= 0.95f )
	{
		return kDiscBlock_None;
	}

	if ( pPlayer->GetShieldPrism( fDamage, fVelocity, vDir ) )
	{
		return kDiscBlock_Deadly;
	}
	return kDiscBlock_Blocked;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::EnterDeflectMode()
//
//	PURPOSE:	Retail normal block (0x10039e20): the disc flies back along
//				its path for DeflectTotalTime, then it returns to its owner.
//
// ----------------------------------------------------------------------- //

void CDisc::EnterDeflectMode( HOBJECT hBlocker )
{
	StopBlockable();

	DISCCLASSDATA const *pDiscData = GetDiscClassData();

	m_eDiscState = DISC_STATE_DEFLECTING;
	m_bDeadlyDeflect = false;
	m_hDeflector = hBlocker;
	m_nDeflectUpdateNum = m_nUpdateNum;
	m_fDeflectStartTime = g_pLTServer->GetTime();
	m_fDeflectTotalTime = pDiscData ? ( IsMultiplayerGame() ? pDiscData->fMPDeflectTotalTime : pDiscData->fDeflectTotalTime ) : 0.0f;

	LTVector vVel;
	g_pPhysicsLT->GetVelocity( m_hObject, &vVel );
	vVel = -vVel;
	g_pPhysicsLT->SetVelocity( m_hObject, &vVel );

	if ( pDiscData && pDiscData->szDeflectAttachedFXName[0] )
	{
		PlayClientFX( const_cast< char* >( pDiscData->szDeflectAttachedFXName ), m_hObject );
	}

	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		g_pLTServer->CPrint( "LTDISC deflect t=%.2f time=%.2f vel=(%.0f %.0f %.0f)", m_fDeflectStartTime, m_fDeflectTotalTime, vVel.x, vVel.y, vVel.z );
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::EnterDeadlyDeflectMode()
//
//	PURPOSE:	Retail deadly block (0x100399b0): the disc flies in the view
//				direction of the blocker and damages the first character it
//				touches.
//
// ----------------------------------------------------------------------- //

void CDisc::EnterDeadlyDeflectMode( HOBJECT hBlocker, float fDamage, float fVelocity, LTVector const &vDir )
{
	EnterDeflectMode( hBlocker );

	m_bDeadlyDeflect = true;
	m_fDeadlyDamage = fDamage;
	// Retail 0x10039a43: the deflected disc can hit the character that threw it. Retail never clears this flag.
	m_bCanTouchFiredFromObj = LTTRUE;

	LTVector vVel = vDir;
	if ( vVel.MagSqr() > MATH_EPSILON )
	{
		vVel.Normalize();
	}
	m_vDir = vVel;
	vVel *= fVelocity;
	g_pPhysicsLT->SetVelocity( m_hObject, &vVel );

	CTronPlayerObj *pPlayer = dynamic_cast< CTronPlayerObj* >( g_pLTServer->HandleToObject( hBlocker ) );
	if ( pPlayer )
	{
		LTVector const vStart = pPlayer->GetShieldPrismStartPos();
		g_pLTServer->TeleportObject( m_hObject, const_cast< LTVector* >( &vStart ) );
		m_vFirePos = vStart;
	}

	DISCCLASSDATA const *pDiscData = GetDiscClassData();
	if ( pDiscData && pDiscData->szDeadlyDeflectAttachedFXName[0] )
	{
		PlayClientFX( const_cast< char* >( pDiscData->szDeadlyDeflectAttachedFXName ), m_hObject );
	}

	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		LTVector vPos;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		g_pLTServer->CPrint( "LTDISC deadly damage=%.1f vel=(%.0f %.0f %.0f) pos=(%.0f %.0f %.0f)", fDamage, vVel.x, vVel.y, vVel.z, vPos.x, vPos.y, vPos.z );
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::SmiteObject()
//
//	PURPOSE:	Retail deadly hit (0x1003ceb0): the blocker damages the
//				character, the smite effect plays, and the disc goes on
//				with a normal deflection.
//
// ----------------------------------------------------------------------- //

void CDisc::SmiteObject( HOBJECT hObj )
{
	DamageStruct damage;
	damage.hDamager = m_hDeflector ? (HOBJECT)m_hDeflector : m_hObject;
	damage.vDir     = m_vDir;
	damage.nAmmoId  = m_nAmmoId;
	damage.eType    = DT_POWERBLOCK;
	damage.fDamage  = m_fDeadlyDamage;
	CCharacter *pTarget = IsCharacter( hObj ) ? dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) ) : LTNULL;
	float const fHealthBefore = pTarget ? pTarget->GetDestructible()->GetHitPoints() : 0.0f;
	damage.DoDamage( this, hObj );

	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	LTRotation rRot;
	g_pLTServer->GetObjectRotation( m_hObject, &rRot );
	DISCCLASSDATA const *pDiscData = GetDiscClassData();
	if ( pDiscData && pDiscData->szDeadlyDeflectSmiteFXName[0] )
	{
		PlayClientFX( const_cast< char* >( pDiscData->szDeadlyDeflectSmiteFXName ), LTNULL, &vPos, &rRot );
	}

	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		g_pLTServer->CPrint( "LTDISC smite type=%d damage=%.1f target=%s health %.1f -> %.1f", (int)damage.eType, m_fDeadlyDamage, GetObjectName( hObj ),
			fHealthBefore, pTarget ? pTarget->GetDestructible()->GetHitPoints() : 0.0f );
	}

	m_bDeadlyDeflect = false;
	m_hDeflector = LTNULL;
}
#endif


//----------------------------------------------------------------------------
//
//	ROUTINE:	CDisc::EnterReturnMode()
//
//	PURPOSE:	State change keyed off of the Return state transition
//
//----------------------------------------------------------------------------

void CDisc::EnterReturnMode( HOBJECT hObj )
{
	bool const bImpact = ( LTNULL != hObj );
	UBER_ASSERT( m_eDiscState!=DISC_STATE_RETURNING, "Disc already entered return mode." );
#ifdef _TRONBUILD
	// Retail 0x10039759: a disc that does not return goes away in flight.
	DISCCLASSDATA const *pReturnDiscData = GetDiscClassData();
	if ( pReturnDiscData && !pReturnDiscData->bReturnToOwner )
	{
		DestroyInFlight();
		return;
	}
	if ( getenv( "LT_DEBUG_DISC" ) )
	{
		g_pLTServer->CPrint( "LTDISC return impact=%d ricochets=%d flight=%.2f t=%.2f", bImpact ? 1 : 0,
			m_nTotalRicochets, g_pLTServer->GetTime() - m_fStartTime, g_pLTServer->GetTime() );
	}
#endif

	// Add the catchable stimulus so that if thrown by an AI, it will attempt 
	// to catch it.
	if ( m_eDiscCatchableStimID == kStimID_Unset )
	{
		m_eDiscCatchableStimID = g_pAIStimulusMgr->RegisterStimulus(kStim_CatchableProjectileVisible,
			m_hFiredFrom, m_hObject, CAIStimulusRecord::kDynamicPos_TrackTarget, LTVector(0,0,0), 1.0f );
	}

#ifndef _TRONBUILD
	// Remove the discs blockability (it flies through walls and all.. 
	// blocking wouldn't be effective!) 
	if ( m_eDiscBlockableStimID != kStimID_Unset )
	{
		g_pAIStimulusMgr->RemoveStimulus( m_eDiscBlockableStimID );
		m_eDiscBlockableStimID = kStimID_Unset;
	}
#endif

	// Retail logs "Invalid position specified for FX" here: PlayClientFX gets no rotation, so disc_return never plays.
	// if we didn't impact anything, play the return effect
	if ( !bImpact )
	{
		// get the projectile
		PROJECTILEFX *pProjectileFX = m_pAmmoData->pProjectileFX;
		ASSERT( 0 != pProjectileFX );

		// get the disc data
		DISCCLASSDATA *pDiscData = 
			dynamic_cast< DISCCLASSDATA* >( pProjectileFX->pClassData );
		ASSERT( 0 != pDiscData );

		// pass the position to the client
		LTVector vPos;
		g_pLTServer->GetObjectPos( m_hObject, &vPos );

		// if there is an effect to spawn...
		if ( '\0' != pDiscData->szReturnFXName[ 0 ] )
		{
			// spawn the return effect
			PlayClientFX( pDiscData->szReturnFXName, 0, &vPos );
		}
	}

	// change the physics, let it pass through all geometry.
	g_pCommonLT->SetObjectFlags( m_hObject,
	                             OFT_Flags,
	                             ( FLAG_GOTHRUWORLD |
	                               FLAG_FULLPOSITIONRES ),
	                             ( FLAG_GRAVITY |
	                               FLAG_SOLID | 
	                               FLAG_REMOVEIFOUTSIDE |
	                               FLAG_STAIRSTEP |
	                               FLAG_GOTHRUWORLD |
	                               FLAG_FULLPOSITIONRES ) );

#ifdef _TRONBUILD
	RestartClientFX();
#endif

	// let owner know that we don't want any messages anymore
	RequestStopSendingMessages();

	// Mark the disc as returning
	m_eDiscState = DISC_STATE_RETURNING;

#ifdef _TRONBUILD
	g_pLTServer->GetObjectPos( m_hObject, &m_vLastReturnPos );

	// Retail 0x1003a140: only the disc of an AI stops to be blockable and to hit the objects on its return path.
	if ( IsCharacter( m_hFiredFrom ) && !IsPlayer( m_hFiredFrom ) )
	{
		StopBlockable();
	}
#endif
}

#ifdef _TRONBUILD
// Retail 0x10039844: the clients start the trail effect of the projectile again.
void CDisc::RestartClientFX()
{
	if ( DISC_STATE_FLYING != m_eDiscState && DISC_STATE_DEFLECTING != m_eDiscState )
	{
		return;
	}
	PROJECTILEFX const *pProjectileFX = m_pAmmoData ? m_pAmmoData->pProjectileFX : LTNULL;
	if ( !pProjectileFX || '\0' == pProjectileFX->szFXName[ 0 ] )
	{
		return;
	}
	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_SFX_MESSAGE );
	cMsg.Writeuint8( SFX_PROJECTILE_ID );
	cMsg.WriteObject( m_hObject );
	cMsg.Writeuint8( PFX_RESTART_CLIENTFX );
	cMsg.WriteString( pProjectileFX->szFXName );
	g_pLTServer->SendToClient( cMsg.Read(), LTNULL, MESSAGE_GUARANTEED );
}

// Retail 0x1003cb87: in single player, the disc hits the objects between its last and its new position.
void CDisc::TestReturnPath()
{
	if ( !m_bTestReturnPath || IsMultiplayerGame() )
	{
		return;
	}
	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	if ( std::isfinite( vPos.x ) && std::isfinite( vPos.y ) && std::isfinite( vPos.z ) )
	{
		DoVector( m_vLastReturnPos, vPos );
	}
	m_vLastReturnPos = vPos;
}

// Retail 0x10037d90: the disc makes no impact on an object that it already hit.
// UpdateDisc replaces CProjectile::Update, so the hit list does not expire during a throw.
void CDisc::AddImpact( HOBJECT hObj, const LTVector &vFirePos, const LTVector &vImpactPos, const LTVector &vNormal,
                       SurfaceType eSurfaceType, IMPACT_TYPE eImpactType, bool bDeflected )
{
	bool const bHit = IsHitObject( hObj );
	if ( DiscDebug() && DISC_STATE_RETURNING == m_eDiscState )
	{
		g_pLTServer->CPrint( "LTDISC return path impact obj=%s hit before=%d t=%.3f", hObj ? GetObjectName( hObj ) : "none", bHit ? 1 : 0, g_pLTServer->GetTime() );
	}
	if ( !m_bSetup || bHit )
	{
		return;
	}
	CProjectile::AddImpact( hObj, vFirePos, vImpactPos, vNormal, eSurfaceType, eImpactType, bDeflected );
}
#endif


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::Detonate()
//
//	PURPOSE:	Override the default projecile detonate behaviour...
//
// ----------------------------------------------------------------------- //

void CDisc::Detonate( HOBJECT hObj )
{
//	HandleImpact( hObj );
}

#ifdef _TRONBUILD
// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::CanCollide()
//
//	PURPOSE:	Retail 0x10038ce0: a deadly deflected disc touches every character.
//
// ----------------------------------------------------------------------- //

bool CDisc::CanCollide( HOBJECT hObj )
{
	if ( DISC_STATE_DEFLECTING == m_eDiscState && m_bDeadlyDeflect )
	{
		return true;
	}
	return CProjectile::CanCollide( hObj );
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::ProcessCollisions()
//
//	PURPOSE:	Retail 0x1003abb0: a touch without a point and without a
//				missed hit box sends the disc back.
//
// ----------------------------------------------------------------------- //

void CDisc::ProcessCollisions()
{
	if ( m_Collisions.empty() && !m_bHitBoxMissed && m_bTouchWithoutPoint )
	{
		// Retail EnterReturnMode (0x1003974c) does nothing for a disc that returns.
		if ( DISC_STATE_RETURNING != m_eDiscState )
		{
			EnterReturnMode( LTNULL );
		}
		return;
	}
	CProjectile::ProcessCollisions();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::DeadlyHit()
//
//	PURPOSE:	Retail 0x1003abf0: a deadly deflected disc smites the first
//				character, hit box or Finder that it touches. A touch of
//				another solid object ends the deadly deflection.
//
// ----------------------------------------------------------------------- //

bool CDisc::DeadlyHit( HOBJECT hObj )
{
	// Retail 0x1003abfe: a record of a character becomes its hit box. The hit box test gives the model, and a model can be non-solid.
	if ( IsCharacter( hObj ) )
	{
		CCharacter *pCharacter = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) );
		if ( pCharacter && pCharacter->GetHitBox() )
		{
			hObj = pCharacter->GetHitBox();
		}
	}
	HOBJECT hTarget = hObj;
	if ( IsCharacterHitBox( hObj ) )
	{
		CCharacterHitBox *pHitBox = dynamic_cast< CCharacterHitBox* >( g_pLTServer->HandleToObject( hObj ) );
		if ( pHitBox )
		{
			hTarget = pHitBox->GetModelObject();
		}
	}
	if ( !hTarget || hTarget == m_hDeflector )
	{
		return false;
	}

	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( hObj, OFT_Flags, dwFlags );
	bool const bHitBox = !!IsCharacterHitBox( hObj );
	bool bSmite = bHitBox;
	if ( !bSmite && ( dwFlags & FLAG_SOLID ) )
	{
		bSmite = IsCharacter( hTarget ) || IsKindOf( hTarget, "Finder" );
		if ( !bSmite )
		{
			m_bDeadlyDeflect = false;
			return false;
		}
	}
	if ( !bSmite )
	{
		return false;
	}
	SmiteObject( hTarget );
	return true;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CDisc::HandleCollision()
//
//	PURPOSE:	Retail 0x1003ad60: the disc handles the nearest touch of
//				its last move. The ricochet uses the point, the normal and
//				the velocity of the record.
//
// ----------------------------------------------------------------------- //

bool CDisc::HandleCollision( CollisionRecord const& rec )
{
	bool const bFlying = ( DISC_STATE_FLYING == m_eDiscState );
	bool const bResult = CProjectile::HandleCollision( rec );
	if ( !m_hFiredFrom )
	{
		return bResult;
	}

	HOBJECT hObj = rec.hObject;
	CollisionInfo cInfo = rec.cInfo;
	SurfaceType eSurface = GetSurfaceType( cInfo );
	if ( ST_INVISIBLE == eSurface )
	{
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags( hObj, OFT_Flags, dwFlags );
		if ( dwFlags & FLAG_SOLID )
		{
			return bResult;
		}
	}

	bool bDeadlyHit = false;
	if ( DISC_STATE_RETURNING == m_eDiscState )
	{
		if ( hObj == m_hFiredFrom )
		{
			CatchDisc( "owner touch" );
			return true;
		}
		if ( IsCharacter( hObj ) )
		{
			CCharacter *pCharacter = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) );
			if ( pCharacter && pCharacter->IsDefending() )
			{
				EnterDeflectMode( hObj );
				SendBlockedMessage( hObj, IMPACT_TYPE_BLOCKED );
			}
		}
	}
	else if ( DISC_STATE_DEFLECTING == m_eDiscState && m_bDeadlyDeflect )
	{
		bDeadlyHit = DeadlyHit( hObj );
	}

	LTVector vPoint = rec.iInfo.m_Point;
	LTVector vNormal( 0.0f, 1.0f, 0.0f );
	IMPACT_TYPE eImpactType = IMPACT_TYPE_IMPACT;
	float fDeadlyDamage = 0.0f;
	float fDeadlyVelocity = 0.0f;
	LTVector vDeadlyDir( 0.0f, 0.0f, 1.0f );

	if ( !hObj )
	{
		eSurface = ST_AIR;
	}
	else
	{
		if ( IsCharacter( hObj ) )
		{
			CCharacter *pCharacter = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) );
			if ( pCharacter && pCharacter->IsDefending() && m_bTestReturnPath )
			{
				CTronPlayerObj *pPlayer = IsPlayer( hObj ) ? dynamic_cast< CTronPlayerObj* >( pCharacter ) : LTNULL;
				if ( !IsPlayer( hObj ) )
				{
					eImpactType = IMPACT_TYPE_BLOCKED;
				}
				else if ( pPlayer && pPlayer->GetDefensePercentage( &m_vDir ) > 0.95f )
				{
					eImpactType = pPlayer->GetShieldPrism( fDeadlyDamage, fDeadlyVelocity, vDeadlyDir )
						? IMPACT_TYPE_DEADLY_BLOCKED : IMPACT_TYPE_BLOCKED;
				}
			}
		}
		else if ( dynamic_cast< ShellArmor* >( g_pLTServer->HandleToObject( hObj ) ) )
		{
			eImpactType = IMPACT_TYPE_BLOCKED;
		}

		AMMO const *pAmmo = m_pAmmoData;
		bool const bWorld = IsMainWorld( hObj ) || OT_WORLDMODEL == GetObjectType( hObj );
		// Retail 0x10039a29: after a deadly deflection, the disc ricochets at each angle, with no limit.
		bool const bAfterDeadlyDeflect = !!m_bCanTouchFiredFromObj;
		LTFLOAT const fMaxRicochetAngle = bAfterDeadlyDeflect ? MATH_PI : ( pAmmo && pAmmo->pProjectileFX ? pAmmo->pProjectileFX->fMaxRicochetAngle : 0.0f );
		if ( bWorld && pAmmo && pAmmo->pProjectileFX &&
		     fMaxRicochetAngle > 0.0f &&
		     ( bAfterDeadlyDeflect || pAmmo->pProjectileFX->nMaxRicochets > m_nTotalRicochets ) )
		{
			LTVector vDir = rec.vLastVel;
			vDir.Normalize();
			LTVector const vImpact = rec.iInfo.m_Point - vDir;
			IntersectInfo iInfo = rec.iInfo;
			SurfaceType const eRicochetSurface = GetSurfaceType( iInfo );
			LTVector const vPlaneNormal = rec.iInfo.m_Plane.m_Normal;
			LTFLOAT const fAngleFromNormal = ltacosf( VEC_DOT( -vPlaneNormal, vDir ) );
			if ( ( MATH_HALFPI - fAngleFromNormal ) < fMaxRicochetAngle )
			{
				++m_nTotalRicochets;

				LTVector vReflected = vDir - vPlaneNormal * ( 2.0f * VEC_DOT( vDir, vPlaneNormal ) );
				LTVector vNewVel = vReflected * static_cast< LTFLOAT >( pAmmo->pProjectileFX->nVelocity );
				m_nLastRicochetUpdateNum = m_nUpdateNum;
				g_pPhysicsLT->SetVelocity( m_hObject, &vNewVel );

				if ( bFlying && TestBotServer::IsEnabled() )
				{
					TestBotThreats::NoteDiscCollision( m_hFiredFrom, m_hObject, hObj, false, false );
				}
				m_vFirePos = vImpact;
				m_vDir = vReflected;
				AddImpact( hObj, m_vFlashPos, vImpact, vPlaneNormal, eRicochetSurface, IMPACT_TYPE_RICOCHET );

				if ( !bDeadlyHit && m_bTestReturnPath )
				{
					ImpactDamageObject( m_hFiredFrom, hObj );
				}

				// Retail 0x1003b51a: the disc goes back out of the surface by the length of its dims.
				LTVector vDims;
				g_pPhysicsLT->GetObjectDims( m_hObject, &vDims );
				LTVector vNewPos = rec.iInfo.m_Point - vDir * vDims.Mag();
				g_pLTServer->TeleportObject( m_hObject, &vNewPos );
				return bResult;
			}
		}

		if ( ST_UNKNOWN == eSurface )
		{
			eSurface = GetSurfaceType( hObj );
		}
	}

	AddImpact( hObj, m_vFlashPos, vPoint, vNormal, eSurface, eImpactType );

	bool const bBlocked = ( IMPACT_TYPE_BLOCKED == eImpactType || IMPACT_TYPE_DEADLY_BLOCKED == eImpactType );
	if ( bFlying && hObj && TestBotServer::IsEnabled() )
	{
		TestBotThreats::NoteDiscCollision( m_hFiredFrom, m_hObject, hObj, ST_INVISIBLE == eSurface, bBlocked );
	}
	if ( hObj && m_bTestReturnPath && !bDeadlyHit && ( !bBlocked || IsPlayer( hObj ) ) )
	{
		HOBJECT hDamager = m_hFiredFrom ? (HOBJECT)m_hFiredFrom : m_hObject;
		ImpactDamageObject( hDamager, hObj );
	}

	if ( DISC_STATE_RETURNING == m_eDiscState || DISC_STATE_DEFLECTING == m_eDiscState )
	{
		return bResult;
	}

	if ( !bBlocked )
	{
		if ( DiscDebug() )
		{
			g_pLTServer->CPrint( "LTDISC impact obj=%s", hObj ? GetObjectName( hObj ) : "none" );
		}
		DISCCLASSDATA const *pDiscData = GetDiscClassData();
		if ( pDiscData && pDiscData->bReturnToOwner )
		{
			EnterReturnMode( hObj );
		}
		else if ( !hObj )
		{
			DestroyInFlight();
		}
		else
		{
			RemoveObject();
		}
		return bResult;
	}

	if ( IsCharacter( hObj ) )
	{
		RegisterBlockStimuli( hObj, rec.vLastPos );
	}
	if ( IMPACT_TYPE_DEADLY_BLOCKED == eImpactType )
	{
		EnterDeadlyDeflectMode( hObj, fDeadlyDamage, fDeadlyVelocity, vDeadlyDir );
	}
	else
	{
		EnterDeflectMode( hObj );
	}
	SendBlockedMessage( hObj, eImpactType );
	return bResult;
}
#endif


#ifdef _TRONBUILD

// Retail server console variables (0x10036b70).
static CVarTrack g_vtDiscAutoAimRadius;
static CVarTrack g_vtDiscAutoAimTurnMult;
static CVarTrack g_vtDiscAutoAimAngleMult;
static CVarTrack g_vtDiscAutoAimAngleDecayMult;
static CVarTrack g_vtDiscAutoAimTargetHeadOffset;
static CVarTrack g_vtDiscAutoAimTargetFeetOffset;
static CVarTrack g_vtDiscHomingControlYOffsetPercent;
static CVarTrack g_vtDiscHomingTargetYOffsetPercent;
static CVarTrack g_vtDiscVelocityReturn;
static CVarTrack g_vtDiscMagneticHoming;

static void InitDiscHomingVars()
{
	if ( g_vtDiscAutoAimRadius.IsInitted() )
	{
		return;
	}
	g_vtDiscAutoAimRadius.Init( g_pLTServer, "DiscAutoAimRadius", LTNULL, 125.0f );
	g_vtDiscAutoAimTurnMult.Init( g_pLTServer, "DiscAutoAimTurnMult", LTNULL, 10.0f );
	g_vtDiscAutoAimAngleMult.Init( g_pLTServer, "DiscAutoAimAngleMult", LTNULL, 10.0f );
	g_vtDiscAutoAimAngleDecayMult.Init( g_pLTServer, "DiscAutoAimAngleDecayMult", LTNULL, 1.0f );
	g_vtDiscAutoAimTargetHeadOffset.Init( g_pLTServer, "DiscAutoAimTargetHeadOffset", LTNULL, 0.0f );
	g_vtDiscAutoAimTargetFeetOffset.Init( g_pLTServer, "DiscAutoAimTargetFeetOffset", LTNULL, 0.0f );
	g_vtDiscHomingControlYOffsetPercent.Init( g_pLTServer, "DiscHomingControlYOffsetPercent", LTNULL, 0.8f );
	g_vtDiscHomingTargetYOffsetPercent.Init( g_pLTServer, "DiscHomingTargetYOffsetPercent", LTNULL, 0.6f );
	g_vtDiscVelocityReturn.Init( g_pLTServer, "DiscVelocityReturn", LTNULL, 1.0f );
	g_vtDiscMagneticHoming.Init( g_pLTServer, "DiscMagneticHoming", LTNULL, 0.0f );
}

static float DiscReturnVelocityScale()
{
	return g_vtDiscVelocityReturn.GetFloat();
}

static bool DiscDebug()
{
	static const bool s_bDebug = getenv( "LT_DEBUG_DISC" ) != LTNULL;
	return s_bDebug;
}

// Retail 0x1003a9b0: only a solid object outside the list blocks the view of a target.
static bool AutoAimSightFilterFn( HOBJECT hTest, void *pUserData )
{
	if ( !ObjListFilterFn( hTest, pUserData ) )
	{
		return false;
	}
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( hTest, OFT_Flags, dwFlags );
	return ( dwFlags & FLAG_SOLID ) != 0;
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::ApplyMagneticPull()
//
//	PURPOSE:	Retail 0x1003a170: a character in front of the disc pulls
//				the desired direction toward it. The DiscMagneticHoming
//				console variable must not be 0. Its retail default is 0.
//
// ----------------------------------------------------------------------- //

bool CDisc::ApplyMagneticPull( LTVector &vDir ) const
{
	if ( 0.0f == g_vtDiscMagneticHoming.GetFloat() )
	{
		return false;
	}

	DISCCLASSDATA const *pDiscData = GetDiscClassData();
	if ( !pDiscData || pDiscData->fMagneticRadius <= 0.0f || pDiscData->fMagneticAngleMax <= 0.0f )
	{
		return false;
	}
	float const fRadius = pDiscData->fMagneticRadius;
	float const fAngleMax = pDiscData->fMagneticAngleMax;

	LTVector vDiscPos;
	g_pLTServer->GetObjectPos( m_hObject, &vDiscPos );

	LTVector vVel;
	g_pPhysicsLT->GetVelocity( m_hObject, &vVel );
	vVel.y = 0.0f;
	if ( vVel.MagSqr() < MATH_EPSILON )
	{
		return false;
	}
	vVel.Normalize();

	ObjectList *pList = g_pLTServer->FindObjectsTouchingSphere( &vDiscPos, fRadius );
	if ( !pList )
	{
		return false;
	}

	// Retail keeps the target with the lowest score.
	HOBJECT hTarget = LTNULL;
	float fBestScore = 1000000.0f;
	for ( ObjectLink *pLink = pList->m_pFirstLink; pLink; pLink = pLink->m_pNext )
	{
		HOBJECT hObj = pLink->m_hObject;
		if ( hObj == m_hFiredFrom || !IsCharacter( hObj ) )
		{
			continue;
		}

		LTVector vObjPos;
		g_pLTServer->GetObjectPos( hObj, &vObjPos );
		LTVector vToObj = vObjPos - vDiscPos;
		LTVector vFlatToObj( vToObj.x, 0.0f, vToObj.z );
		if ( vFlatToObj.MagSqr() < MATH_EPSILON )
		{
			continue;
		}
		vFlatToObj.Normalize();

		float const fCos = vFlatToObj.Dot( vVel );
		float const fAngle = ltacosf( LTCLAMP( fCos, -1.0f, 1.0f ) );
		if ( fAngle > fAngleMax || fCos < 0.0f )
		{
			continue;
		}

		float const fScore = ( fRadius - vToObj.Mag() ) / fRadius + ( fAngleMax - fAngle ) / fAngleMax;
		if ( fScore < fBestScore )
		{
			fBestScore = fScore;
			hTarget = hObj;
		}
	}
	g_pLTServer->RelinquishList( pList );

	if ( !hTarget )
	{
		return false;
	}

	LTVector vTargetPos;
	g_pLTServer->GetObjectPos( hTarget, &vTargetPos );
	LTVector vToTarget = vTargetPos - vDiscPos;
	float const fDist = vToTarget.Mag();
	if ( fDist < MATH_EPSILON )
	{
		return false;
	}
	vToTarget /= fDist;

	float const fInfluence = pDiscData->fMagneticEdgeInfluence +
		( pDiscData->fMagneticMiddleInfluence - pDiscData->fMagneticEdgeInfluence ) * ( 1.0f - fDist / fRadius );
	LTVector vNewDir = vDir + ( vToTarget - vDir ) * fInfluence;
	if ( vNewDir.MagSqr() < MATH_EPSILON )
	{
		return false;
	}
	vNewDir.Normalize();
	vDir = vNewDir;

	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC magnetic target=%s influence=%.2f", GetObjectName( hTarget ), fInfluence );
	}
	return true;
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::IsAutoAimTarget()
//
//	PURPOSE:	Retail 0x1003a9f0: an enemy of the player who threw the disc.
//
// ----------------------------------------------------------------------- //

bool CDisc::IsAutoAimTarget( HOBJECT hObj ) const
{
	if ( !hObj || hObj == m_hFiredFrom || !IsPlayer( m_hFiredFrom ) )
	{
		return false;
	}

	if ( IsMultiplayerGame() && IsPlayer( hObj ) )
	{
		CPlayerObj const *pThrower = dynamic_cast< CPlayerObj* >( g_pLTServer->HandleToObject( m_hFiredFrom ) );
		CPlayerObj const *pTarget = dynamic_cast< CPlayerObj* >( g_pLTServer->HandleToObject( hObj ) );
		if ( !pThrower || !pTarget )
		{
			return false;
		}
		uint8 nThrowerTeam = pThrower->GetTeamID();
		uint8 nTargetTeam = pTarget->GetTeamID();
		if ( INVALID_TEAM == nThrowerTeam || INVALID_TEAM == nTargetTeam )
		{
			return true;
		}
		return nThrowerTeam != nTargetTeam;
	}

	if ( IsCharacter( hObj ) )
	{
		CCharacter const *pThrower = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( m_hFiredFrom ) );
		CCharacter const *pTarget = dynamic_cast< CCharacter* >( g_pLTServer->HandleToObject( hObj ) );
		if ( !pThrower || !pTarget )
		{
			return false;
		}
		return HATE == GetAlignment( pThrower->GetRelationSet(), pTarget->GetRelationData() );
	}

	return IsKindOf( hObj, "Finder" ) != LTFALSE;
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::UpdateAutoAimTarget()
//
//	PURPOSE:	Retail 0x1003a500: after the disc leaves the auto aim radius
//				around the thrower, it homes on the nearest enemy in that
//				radius that it can see.
//
// ----------------------------------------------------------------------- //

void CDisc::UpdateAutoAimTarget()
{
	if ( m_hObjectTarget )
	{
		return;
	}

	LTVector vDiscPos;
	LTVector vThrowerPos;
	g_pLTServer->GetObjectPos( m_hObject, &vDiscPos );
	g_pLTServer->GetObjectPos( m_hFiredFrom, &vThrowerPos );

	float fRadius = g_vtDiscAutoAimRadius.GetFloat();
	if ( vDiscPos.Dist( vThrowerPos ) <= fRadius )
	{
		return;
	}

	ObjectList *pList = g_pLTServer->FindObjectsTouchingSphere( &vDiscPos, fRadius );
	if ( !pList )
	{
		return;
	}

	HOBJECT hBest = LTNULL;
	float fBestDist = fRadius;
	for ( ObjectLink *pLink = pList->m_pFirstLink; pLink; pLink = pLink->m_pNext )
	{
		HOBJECT hObj = pLink->m_hObject;
		if ( !IsAutoAimTarget( hObj ) )
		{
			continue;
		}

		LTVector vObjPos;
		g_pLTServer->GetObjectPos( hObj, &vObjPos );
		float fDist = vDiscPos.Dist( vObjPos );
		if ( fDist >= fBestDist )
		{
			continue;
		}

		HOBJECT hFilterList[] = { m_hObject, m_hFiredFrom, hObj, LTNULL };
		IntersectQuery iQuery;
		IntersectInfo iInfo;
		iQuery.m_From = vDiscPos;
		iQuery.m_To = vObjPos;
		iQuery.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		iQuery.m_FilterFn = AutoAimSightFilterFn;
		iQuery.m_pUserData = hFilterList;
		if ( !g_pLTServer->IntersectSegment( &iQuery, &iInfo ) )
		{
			hBest = hObj;
			fBestDist = fDist;
		}
	}
	g_pLTServer->RelinquishList( pList );

	if ( !hBest )
	{
		return;
	}

	DISCCLASSDATA const *pDiscClassData = GetDiscClassData();
	if ( !pDiscClassData )
	{
		g_pLTServer->CPrint( "CDisc: no disc class data for the auto aim of ammo %d.", (int)m_nAmmoId );
		return;
	}

	m_eDiscState = DISC_STATE_FLYING;
	m_eTrackingMode = DISC_TRACKING_MODE_HOMING;
	m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT_FOR_TARGET;
	m_hObjectTarget = hBest;
	m_bNewTarget = true;
	m_bNearTarget = false;
	m_fLastUpdateTime = g_pLTServer->GetTime();

	// Retail data gives one value per key; ReadDiscRatingDegrees copies it to Min, Max and Surge.
	m_fTurnRate = g_vtDiscAutoAimTurnMult.GetFloat() * pDiscClassData->fTurnRateMin;
	m_fIncidentAngleToControlLine = g_vtDiscAutoAimAngleMult.GetFloat() * pDiscClassData->fIncidentAngleToControlLineMin;
	m_fIncidentAngleToControlLineDecay = g_vtDiscAutoAimAngleDecayMult.GetFloat() * pDiscClassData->fIncidentAngleToControlLineDecayMin;

	if ( DiscDebug() )
	{
		g_pLTServer->CPrint( "LTDISC autoaim target=%s dist=%.1f turn=%.2f angle=%.2f decay=%.2f t=%.2f",
			GetObjectName( hBest ), fBestDist, m_fTurnRate, m_fIncidentAngleToControlLine,
			m_fIncidentAngleToControlLineDecay, g_pLTServer->GetTime() );
	}
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::GetHomingControlPosition()
//
//	PURPOSE:	Retail 0x1003c270: the start of the control line, at the
//				upper body of the thrower.
//
// ----------------------------------------------------------------------- //

LTVector CDisc::GetHomingControlPosition() const
{
	LTVector vPos;
	LTVector vDims;
	g_pLTServer->GetObjectPos( m_hFiredFrom, &vPos );
	g_pPhysicsLT->GetObjectDims( m_hFiredFrom, &vDims );
	vPos.y += vDims.y * g_vtDiscHomingControlYOffsetPercent.GetFloat();
	return vPos;
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::GetHomingTargetPosition()
//
//	PURPOSE:	Retail 0x1003c2f0: the point of the target that the disc
//				flies to. For a player disc, the height of the disc inside
//				the box of the target.
//
// ----------------------------------------------------------------------- //

LTVector CDisc::GetHomingTargetPosition() const
{
	LTVector vPos;
	LTVector vDims;
	LTVector vDiscPos;
	g_pLTServer->GetObjectPos( m_hObjectTarget, &vPos );
	g_pPhysicsLT->GetObjectDims( m_hObjectTarget, &vDims );
	g_pLTServer->GetObjectPos( m_hObject, &vDiscPos );

	if ( !IsPlayer( m_hFiredFrom ) )
	{
		vPos.y += vDims.y * g_vtDiscHomingTargetYOffsetPercent.GetFloat();
		return vPos;
	}

	if ( IsKindOf( m_hObjectTarget, "Finder" ) )
	{
		return vPos;
	}

	float fTop = vPos.y + vDims.y;
	float fBottom = vPos.y - vDims.y;
	if ( vDiscPos.y < fBottom )
	{
		vPos.y = fBottom + g_vtDiscAutoAimTargetFeetOffset.GetFloat();
	}
	else if ( vDiscPos.y > fTop )
	{
		vPos.y = fTop + g_vtDiscAutoAimTargetHeadOffset.GetFloat();
	}
	else
	{
		vPos.y = vDiscPos.y;
	}
	return vPos;
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::UpdateHoming()
//
//	PURPOSE:	Retail 0x1003bab8: the disc follows a control line from the
//				thrower to the target. If the target leaves the cone of
//				TargetAngleTrackThreshold, the disc flies straight on.
//				Near the target, a player disc flies straight at it.
//
// ----------------------------------------------------------------------- //

bool CDisc::UpdateHoming()
{
	if ( !m_hObjectTarget )
	{
		m_eTrackingMode = DISC_TRACKING_MODE_STEADY;
		m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT;
		return true;
	}

	LTVector vControlPos = GetHomingControlPosition();
	LTVector vTargetPos = GetHomingTargetPosition();
	LTVector vControlDir = vTargetPos - vControlPos;
	if ( vControlDir.MagSqr() > DISC_EPSILON )
	{
		vControlDir.Normalize();
	}

	LTVector vDiscPos;
	g_pLTServer->GetObjectPos( m_hObject, &vDiscPos );
	LTVector vToTarget = vTargetPos - vDiscPos;

	if ( m_bAutoAim && IsPlayer( m_hFiredFrom ) &&
		vToTarget.Mag() < g_vtDiscAutoAimRadius.GetFloat() * 0.5f )
	{
		m_bNearTarget = true;
		m_vNearTargetDirection = vToTarget;
	}

	LTVector vDiscDir;
	g_pPhysicsLT->GetVelocity( m_hObject, &vDiscDir );
	if ( vDiscDir.MagSqr() > DISC_EPSILON )
	{
		vDiscDir.Normalize();
	}
	LTVector vToTargetDir = vToTarget;
	if ( vToTargetDir.MagSqr() > DISC_EPSILON )
	{
		vToTargetDir.Normalize();
	}

	if ( vDiscDir.Dot( vToTargetDir ) < m_fCosTargetAngleTrack )
	{
		// Retail gives an AI disc LostTargetFlightTime more life here. Port discs have no life time.
		m_eTrackingMode = DISC_TRACKING_MODE_STEADY;
		m_eTrackingStyle = DISC_TRACKING_STYLE_STRAIGHT;
		if ( DiscDebug() )
		{
			g_pLTServer->CPrint( "LTDISC autoaim lost target=%s t=%.2f", GetObjectName( m_hObjectTarget ),
				g_pLTServer->GetTime() );
		}
		return true;
	}

	LTVector vToLine;
	GetVectorToLine( vControlPos, vControlDir, vDiscPos, &vToLine );
	if ( vToLine.MagSqr() > DISC_EPSILON )
	{
		vToLine.Normalize();
	}
	else
	{
		vToLine = vControlDir;
	}

	float fIncidentAngle = m_fIncidentAngleToControlLine -
		( g_pLTServer->GetTime() - m_fStartTime ) * m_fIncidentAngleToControlLineDecay;
	if ( !( fIncidentAngle > DISC_EPSILON ) )
	{
		fIncidentAngle = 0.0f;
	}

	LTVector vDesiredDir = vControlDir + ( vToLine - vControlDir ) * ( fIncidentAngle / MATH_HALFPI );
	vDesiredDir.Normalize();

	SteerToward( vDiscPos, vDiscDir, vDesiredDir );

	m_fLastUpdateTime = g_pLTServer->GetTime();
	return true;
}

#endif // _TRONBUILD

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::UpdateStateFlying()
//
//	PURPOSE:	Update the disc's movement when the disc is flying towards
//				a target
//
// ----------------------------------------------------------------------- //

bool CDisc::UpdateStateFlying()
{
	// pointer check
	ASSERT( 0 != g_pLTServer );
	ASSERT( 0 != g_pPhysicsLT );

#ifdef _TRONBUILD
	if ( m_bAutoAim && IsPlayer( m_hFiredFrom ) && DISC_TRACKING_MODE_STEADY == m_eTrackingMode )
	{
		UpdateAutoAimTarget();
	}
	if ( DISC_TRACKING_MODE_HOMING == m_eTrackingMode && m_bNewTarget )
	{
		return UpdateHoming();
	}
#endif

	// this will become more refined as time progresses
	// for now, only compute this stuff if the point is new
	if ( !m_bNewTarget || ( DISC_TRACKING_MODE_STEADY == m_eTrackingMode ) )
	{
		// just update "normally"
		return true;
	}

	switch ( m_eTrackingStyle )
	{
		case DISC_TRACKING_STYLE_STRAIGHT_FOR_TARGET:
		{
			//
			// Simple basic easy disc tracking method
			//

			// get the current velocity, it will probably change
			LTVector vVel;
			g_pPhysicsLT->GetVelocity( m_hObject, &vVel );

			// Figure out a new velocity
			LTVector vTarget;
			LTVector vSelfPos;
			LTVector vSelfToTarget;

			// trying to hit a target, figure out where the target is
			vTarget = m_vPointTarget;

			// get the disc's location
			g_pLTServer->GetObjectPos( m_hObject, &vSelfPos );

			// find a vector from the disc and its target
			vSelfToTarget = vTarget - vSelfPos;

			// get the ammo data
			AMMO const *pAmmo = g_pWeaponMgr->GetAmmo( m_nAmmoId );
			ASSERT( 0 != pAmmo );

			// get the projectile
			PROJECTILEFX *pProjectileFX = pAmmo->pProjectileFX;
			ASSERT( 0 != pProjectileFX );

			// get the disc class data
			DISCCLASSDATA *pDiscClassData = 
				dynamic_cast< DISCCLASSDATA* >( pProjectileFX->pClassData );
			ASSERT( 0 != pDiscClassData );

			// bail if we have bad data
			if ( !pAmmo || !pProjectileFX || !pDiscClassData )
			{
				return false;
			}

			// get the direction
			vSelfToTarget.Normalize();

			// scale the direction to the desired velocity
			vVel = vSelfToTarget;
			vVel *= m_fVelocity;

			// set the velocity
			g_pPhysicsLT->SetVelocity( m_hObject, &vVel );

			// orient the disc along the path of travel
			LTRESULT ltResult;
			LTRotation rotDiscRotation;
			ltResult = g_pLTServer->GetObjectRotation( m_hObject, &rotDiscRotation );
			LTVector vUp = rotDiscRotation.Up();
			LTRotation rotNewDiscRotation( vSelfToTarget, vUp );
			g_pLTServer->SetObjectRotation( m_hObject, &rotNewDiscRotation );

			// keep track that we updated the target
			m_bNewTarget = false;
		}
		break;

		case DISC_TRACKING_STYLE_CONTROL_LINE:
		{
			//
			// Disc tracking, pass2
			//

			LTRESULT ltResult;

			//
			// find a normalized vector pointing from the disc to the
			// closest point on a line extending from the control point
			// in the direction of the control direction
			//

			// get the disc position
			LTVector vDiscPos;
			ltResult = g_pLTServer->GetObjectPos( m_hObject, &vDiscPos );
			ASSERT( LT_OK == ltResult );

			// get the disc's current direction
			LTVector vDiscDirection;
			ltResult = g_pPhysicsLT->GetVelocity( m_hObject, &vDiscDirection );
			ASSERT( LT_OK == ltResult );
			vDiscDirection.Normalize();

			// using the direction, get the point on that line that is
			// closest to the current location of the disc
			LTVector vVectorToControlLine;
			LTVector vVectorToControlLineNormalized;
			GetVectorToLine( m_vControlPosition,
							 m_vControlDirection,
							 vDiscPos,
							 &vVectorToControlLine );
			// On the control line the vector is zero, and Normalize would give NaN.
			if ( vVectorToControlLine.MagSqr() > DISC_EPSILON )
			{
				vVectorToControlLineNormalized = vVectorToControlLine;
				vVectorToControlLineNormalized.Normalize();
			}
			else
			{
				vVectorToControlLineNormalized = m_vControlDirection;
			}

			//
			// determine the incident angle
			//

			// get the elapsed time
			LTFLOAT fLifeElapsed = g_pLTServer->GetTime() - m_fStartTime;

			// find the incident angle, which is the initial angle
			// minus the decay times the time elapsed
			LTFLOAT fIncidentAngle;
			fIncidentAngle = m_fIncidentAngleToControlLine -
				m_fIncidentAngleToControlLineDecay * fLifeElapsed;

			// make sure the angle is not less than 0
			if ( DISC_EPSILON > fIncidentAngle )
			{
				fIncidentAngle = 0.0f;
			}

			//
			// determine the desired direction of the disc
			//

			// convert the angle to a percentage (of 90 degrees)
			// and linearly interpolate it
			LTVector vDesiredDirection;
			VEC_LERP(
					vDesiredDirection,
					m_vControlDirection,
					vVectorToControlLineNormalized,
					( ( fIncidentAngle ) / MATH_HALFPI )
				);

			// renormalize the result to eliminate the skew
			vDesiredDirection.Normalize();
#ifdef _TRONBUILD
			ApplyMagneticPull( vDesiredDirection );
#endif

#ifdef _TRONBUILD
			SteerToward( vDiscPos, vDiscDirection, vDesiredDirection );
#else
			//
			// determine the angle between the disc's current direction
			// and the desired direction
			//

			// change the dot product equation around to get the angle
			// NOTE: these should both be unit vectors
			LTFLOAT vDirectionAngle;
			ASSERT( DISC_EPSILON > ( 1.0f - vDesiredDirection.Mag() ) );
			ASSERT( DISC_EPSILON > ( 1.0f - vDiscDirection.Mag() ) );
			vDirectionAngle = ltacosf( vDesiredDirection.Dot( vDiscDirection ) );

			//
			// determine how much time has passed since the last update
			//
			LTFLOAT fTimeSinceLastUpdate;
			fTimeSinceLastUpdate = g_pLTServer->GetTime() - m_fLastUpdateTime;

			//
			// interpolate the vector's current direction toward the
			// desired direction
			//

			// determine how much to interpolate
			LTFLOAT fInterpolation = m_fTurnRate * fTimeSinceLastUpdate;

			// don't interpolate more that we're supposed to
			if ( 1.0f < fInterpolation )
			{
				fInterpolation = 1.0f;
			}

			// interpolate the current and desired directions to
			// determine the new direction to go
			LTVector vNewDirection;
			VEC_LERP(
					vNewDirection,
					vDiscDirection,
					vDesiredDirection,
					( m_fTurnRate * fTimeSinceLastUpdate )
				);

			// scale the new direction to the disc's travelling velocity
			vNewDirection.Normalize();
			LTVector vNewVelocity = vNewDirection;
			vNewVelocity *= m_fVelocity;

			// set the new velocity
			g_pPhysicsLT->SetVelocity( m_hObject, &vNewVelocity );
#endif

			//
			// orient the disc 
			//
			// not currently implemented

			// keep track of the update time
			m_fLastUpdateTime = g_pLTServer->GetTime();
		}
		break;

		default:
		{
			ASSERT( !"Invalid tracking style" );
		}
		break;
	};

	/*
	//DANO: hardcoded lifetime
	if ( g_pLTServer->GetTime() >= ( m_fStartTime + 10.0f ) )
	{
		Detonate(LTNULL);
	}
	*/

	// we handled it
	return true;
}


// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::UpdateStateDeflecting()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

bool CDisc::UpdateStateDeflecting()
{
#ifdef _TRONBUILD
	// Retail (0x1003c490): at the end of the deflection, the disc returns.
	if ( g_pLTServer->GetTime() - m_fDeflectStartTime >= m_fDeflectTotalTime )
	{
		if ( getenv( "LT_DEBUG_DISC" ) )
		{
			g_pLTServer->CPrint( "LTDISC deflect end t=%.2f", g_pLTServer->GetTime() );
		}
		EnterReturnMode( LTNULL );
	}
	return true;
#else

	// [kml] 4/2/02 Commenting this out as per DanO's request
	// get the current time
	/*int nCurrentServerTime =
		static_cast< int >( g_pLTServer->GetTime() * 1000.0f );

	// get the length of the deflection
	int nDeflectDuration = 1000;

	if ( nCurrentServerTime > ( m_nDeflectServerTimeStart + nDeflectDuration ) )
	{
		EnterReturnMode();
		return true;
	}*/

	return true;
#endif
}


//----------------------------------------------------------------------------
//              
//	ROUTINE:	CDisc::GetReturnToPosition()
//              
//	PURPOSE:	Returns the location the Disc should try to return to. 
//				Attempts to use the specified node if it exists and is
//				accessable.
//              
//----------------------------------------------------------------------------
LTVector CDisc::GetReturnToPosition(const LTVector& vOffset)
{
	// pointer check
	ASSERT( 0 != g_pLTServer );
	ASSERT( 0 != g_pPhysicsLT );
	ASSERT( 0 != g_pModelLT );

	// Get the position of the owner
	LTRESULT ltResult;
	LTVector vOwnerOrigin;
	ltResult = g_pLTServer->GetObjectPos( m_hFiredFrom, &vOwnerOrigin );
	ASSERT( LT_OK == ltResult );

	// Get the default position to return to
	LTVector vDefaultPosition = vOwnerOrigin + vOffset;

	// If we have a node to return to, then try going there
	if ( m_hReturnToSocket != INVALID_MODEL_SOCKET)
	{
		// Get the position of the Socket
		LTransform transform;
		LTRESULT SocketTransform = g_pModelLT->GetSocketTransform(m_hFiredFrom, m_hReturnToSocket, transform, LTTRUE);
		ASSERT( SocketTransform == LT_OK );
		LTVector vSocketPos = transform.m_Pos;

		// Get the name of the currently playing animation
		ANIMTRACKERID nTracker;
		g_pModelLT->GetMainTracker(m_hFiredFrom, nTracker);
		HMODELANIM hAnim;
		g_pModelLT->GetCurAnim(m_hFiredFrom, nTracker, hAnim );

		LTVector vDims;
		g_pCommonLT->GetModelAnimUserDims(m_hFiredFrom, &vDims, hAnim );
		ASSERT( ltResult == LT_OK );

		// See if the socket position is inside the touch box.
		// If it is not, then we have a problem as the return may fail, so if
		// the position is outside the box, then attempt to return to the
		// default position instead
		if (vSocketPos.x > vOwnerOrigin.x+vDims.x || 
			vSocketPos.x < vOwnerOrigin.x-vDims.x ||
			vSocketPos.y > vOwnerOrigin.y+vDims.y ||
			vSocketPos.y < vOwnerOrigin.y-vDims.y ||
			vSocketPos.z > vOwnerOrigin.z+vDims.z ||
			vSocketPos.z < vOwnerOrigin.z-vDims.z )
		{
			// Get the name of the model
			const int MODEL_LEN = 128;
			char szFileName[MODEL_LEN];
			char szSkinName[MODEL_LEN];
			g_pModelLT->GetFilenames(m_hFiredFrom, szFileName, MODEL_LEN, szSkinName, MODEL_LEN);

			// Get the name of the currently playing animation
			ANIMTRACKERID nTracker;
			g_pModelLT->GetMainTracker(m_hFiredFrom, nTracker);
			HMODELANIM hAnim;
			g_pModelLT->GetCurAnim(m_hFiredFrom, nTracker, hAnim );

			// Print out an error so that it can be corrected.
			char szError[1024];
			sprintf( szError, "Return to node outside dims: Model: %s Anim: %d", szFileName, hAnim );
			g_pLTServer->CPrint( szError );
		
			// Set the position we are going to be returning to back to a 
			// known safe location -- the owners position if this happens
			vSocketPos = vDefaultPosition;
		}
	
		// Okay, lets go with the socket position...
		return vSocketPos;
	}

	// If There is no node to return to, then to the deault
	return vDefaultPosition;
}


// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::UpdateStateReturning()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

bool CDisc::UpdateStateReturning()
{
	// pointer check
	ASSERT( 0 != g_pLTServer );
	ASSERT( 0 != g_pPhysicsLT );

	// state check
	ASSERT( DISC_STATE_RETURNING == m_eDiscState );

	// for checking return values
	LTRESULT ltResult;

	// get the current velocity, it will probably change
	LTVector vVel;
	ltResult = g_pPhysicsLT->GetVelocity( m_hObject, &vVel );
	ASSERT( LT_OK == ltResult );

	// get the ammo data
	AMMO const *pAmmo = g_pWeaponMgr->GetAmmo( m_nAmmoId );
	ASSERT( 0 != pAmmo );

	// get the projectile
	PROJECTILEFX *pProjectileFX = pAmmo->pProjectileFX;
	ASSERT( 0 != pProjectileFX );

	// get the projectile class data
	DISCCLASSDATA *pDiscClassData =
		dynamic_cast< DISCCLASSDATA* >( pProjectileFX->pClassData );
	ASSERT( 0 != pDiscClassData );

	// bail if we have bad data
	if ( !pAmmo || !pProjectileFX || !pDiscClassData )
	{
		return false;
	}

	// Figure out a new velocity, make the disc
	// return straight to the player
	LTVector vReturnToPos;
	LTVector vSelfPos;
	LTVector vSelfToTarget;

	// return to the owner, figure out where the owner is
	LTVector vOffset = LTVector(0,pDiscClassData->fReturnHeightOffset,0);
	vReturnToPos = GetReturnToPosition( vOffset );
	
	// get the disc's location
	ltResult = g_pLTServer->GetObjectPos( m_hObject, &vSelfPos );
	ASSERT( LT_OK == ltResult );

	// find a vector from the disc and its target
	vSelfToTarget = vReturnToPos - vSelfPos;

#ifdef _TRONBUILD
	LTVector const vOldVel = vVel;
	LTFLOAT const fDist = vSelfToTarget.Mag();
	if ( fDist < DISC_EPSILON )
	{
		CatchDisc( "at the return position" );
		return true;
	}
	vSelfToTarget /= fDist;
	vVel = vSelfToTarget * m_fReturnVelocity;
#else
	// get the direction
	vSelfToTarget.Normalize();

	// scale the direction to the desired velocity
	vVel = vSelfToTarget;
	vVel *= pDiscClassData->fReturnVelocity;
#endif

	// set the velocity
	ltResult = g_pPhysicsLT->SetVelocity( m_hObject, &vVel );
	ASSERT( LT_OK == ltResult );

	// orient the disc along the path of travel
	LTRotation rotDiscRotation;
	ltResult = g_pLTServer->GetObjectRotation( m_hObject, &rotDiscRotation );
	LTVector vUp = rotDiscRotation.Up();
	LTRotation rotNewDiscRotation( vSelfToTarget, vUp );
	g_pLTServer->SetObjectRotation( m_hObject, &rotNewDiscRotation );

#ifdef _TRONBUILD
	// Retail 0x1003cad9: the disc is caught if it is too far to come back in
	// 10 seconds, or if it passes the return position in this frame.
	if ( !std::isfinite( fDist ) )
	{
		CatchDisc( "position not finite" );
	}
	else if ( m_fReturnVelocity > 0.0f && fDist / m_fReturnVelocity > 10.0f )
	{
		CatchDisc( "too far away from the owner" );
	}
	else if ( ( vVel * ( g_pLTServer->GetFrameTime() * 1.5f ) ).Mag() > fDist && vOldVel.Dot( vVel ) < 0.0f )
	{
		CatchDisc( "passed the return position" );
	}

	TestReturnPath();
#endif

	// we handled it
	return true;
}

//----------------------------------------------------------------------------
//              
//	ROUTINE:	CDisc::IsDiscReturning()
//              
//	PURPOSE:	Returns true if the disc is returning, false if it is not.
//				This allows us to keep the enumeration in the disc itself
//				instead of spreading it out over all derived classes as well.
//              
//----------------------------------------------------------------------------
bool CDisc::IsDiscReturning()
{
	return ( m_eDiscState == DISC_STATE_RETURNING );
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::RequestStartSendingMessages()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

void CDisc::RequestStartSendingMessages()
{
	if ( false == m_bReceivingMessages )
	{
		//
		// tell owner we want messages
		//

		ASSERT( 0 != m_hObject );
		ASSERT( m_hFiredFrom );

		CAutoMessage cMsg;
		LTRESULT ltResult;

		cMsg.Writeuint32( MID_PROJECTILE );

		// write the mesasge subtype
		cMsg.Writeuint8( MPROJ_START_SENDING_MESSAGES );

		// write the number of objects that want messages
		cMsg.Writeuint8( 1 );

		// write the hobject that wants updates
		cMsg.WriteObject( m_hObject );

		// send to the owner
		ltResult = g_pLTServer->SendToObject(
				cMsg.Read(),
				m_hObject,
				m_hFiredFrom,
				MESSAGE_GUARANTEED
			);
		ASSERT( LT_OK == ltResult );

		// keep track that we want messages
		m_bReceivingMessages = true;
	}
}


// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CDisc::RequestStopSendingMessages()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

void CDisc::RequestStopSendingMessages()
{
	if ( true == m_bReceivingMessages )
	{
		//
		// tell owner we don't want messages
		//

		ASSERT( 0 != m_hObject );
		ASSERT( m_hFiredFrom );

		CAutoMessage cMsg;
		LTRESULT ltResult;

		cMsg.Writeuint32( MID_PROJECTILE );

		// write the mesasge subtype
		cMsg.Writeuint8( MPROJ_STOP_SENDING_MESSAGES );

		// write the number of objects that don't need messages anymore
		cMsg.Writeuint8( 1 );

		// write the hobject to remove from getting updates
		cMsg.WriteObject( m_hObject );

		// send to the owner
		ltResult = g_pLTServer->SendToObject(
				cMsg.Read(),
				m_hObject,
				m_hFiredFrom,
				MESSAGE_GUARANTEED
			);
		ASSERT( LT_OK == ltResult );

		// keep track that we don't want messages
		m_bReceivingMessages = false;
	}
}
