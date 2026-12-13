/****************************************************************************
;
;	MODULE:			TronPlayerObj.cpp
;
;	PURPOSE:		Tron-specific player object
;
;	HISTORY:		1/28/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/

#include "StdAfx.h"
#include "TronPlayerObj.h"
#include "Projectile.h"
#include "IONode.h"
#include "ConsoleVarRamp.h"
#include "CamFX.h"
#include "WeaponFireInfo.h"
#include "Attachments.h"
#include "ParsedMsg.h"
#include "Weapon.h"
#include "Weapons.h"
#include "ServerButeMgr.h"
#include "FXButeMgr.h"
#include "LightCycleMgr.h"
#include "VersionMgr.h"
#include "GameServerShell.h"
#include "MissionButeMgr.h"
#include "ServerMissionMgr.h"
#include <string>
#include <vector>

BEGIN_CLASS(CTronPlayerObj)
END_CLASS_DEFAULT_FLAGS(CTronPlayerObj, CPlayerObj, NULL, NULL, CF_HIDDEN)

#define TRIGGER_ACQUIRE_SUBROUTINE				"ACQUIRESUB"
#define TRIGGER_ACQUIRE_ADDITIVE				"ACQUIREADD"
#define TRIGGER_ACQUIRE_PROCEDURAL				"ACQUIREPROC"
#define TRIGGER_ACQUIRE_PRIMITIVE				"ACQUIREPRIM"
#define TRIGGER_ADD_BUILD_POINTS				"ADDBUILDPOINTS"
#define TRIGGER_ACQUIRE_PSET					"ACQUIREPSET"
#define TRIGGER_ACQUIRE_BUILD_POINTS			"ACQUIREBUILDPOINTS"
#define TRIGGER_ACQUIRE_NOTE					"ACQUIRENOTE"

namespace
{
	// The retail Attributes\Inventory.txt lists the notes that "acquirenote" names.
	// Type 0 is an email, type 1 is a build note and 2 or more is a help file.
	// A build note gives its Points to the player.
	class CTronNoteTable : public CGameButeMgr
	{
	public:
		struct Note { int nType; int nPoints; };

		Note const* Find(char const* pszName)
		{
			if (!m_bLoaded)
			{
				m_bLoaded = true;
				Init("Attributes\\Inventory.txt");
			}
			for (size_t i = 0; i < m_aNames.size(); ++i)
			{
				if (stricmp(m_aNames[i].c_str(), pszName) == 0)
					return &m_aNotes[i];
			}
			return LTNULL;
		}

		LTBOOL Init(const char* szAttributeFile) override
		{
			if (!Parse(szAttributeFile))
			{
				g_pLTServer->CPrint("ACQUIRENOTE: cannot read %s. Notes are ignored.", szAttributeFile);
				return LTFALSE;
			}
			char szTag[32];
			char szName[128];
			for (int i = 0; ; ++i)
			{
				sprintf(szTag, "Note%d", i);
				if (!m_buteMgr.Exist(szTag)) break;
				szName[0] = '\0';
				m_buteMgr.GetString(szTag, "Name", "", szName, sizeof(szName));
				m_aNames.push_back(szName);
				m_aNotes.push_back(Note{ m_buteMgr.GetInt(szTag, "Type", 2), m_buteMgr.GetInt(szTag, "Points", 0) });
			}
			m_buteMgr.Term();
			return LTTRUE;
		}

	private:
		bool m_bLoaded = false;
		std::vector<std::string> m_aNames;
		std::vector<Note> m_aNotes;
	};

	CTronNoteTable s_NoteTable;
}

CMDMGR_BEGIN_REGISTER_CLASS( CTronPlayerObj )
	CMDMGR_ADD_MSG( ACQUIRESUB,		-1,		NULL,			"ACQUIRESUB <Subroutine Name> [state] [condition]")
	CMDMGR_ADD_MSG( ACQUIREADD,		-1,		NULL,			"ACQUIREADD <Additive Name>")
	CMDMGR_ADD_MSG( ACQUIREPROC,	-1,		NULL,			"ACQUIREPROC <Procedural Name>")
	CMDMGR_ADD_MSG( ACQUIREPRIM,	-1,		NULL,			"ACQUIREPRIM <Primitive Name>")
	CMDMGR_ADD_MSG( STARTLIGHTCYCLE,	1,	NULL,			"STARTLIGHTCYCLE")
	CMDMGR_ADD_MSG( ENDLIGHTCYCLE,	1,		NULL,			"ENDLIGHTCYCLE")
	CMDMGR_ADD_MSG( STARTSUPERCYCLE,	1,	NULL,			"STARTSUPERCYCLE")
	CMDMGR_ADD_MSG( RACETRIGGER,	2,		NULL,			"RACETRIGGER <trigger>")
	CMDMGR_ADD_MSG( RACETRIGGERNO,	-1,		NULL,			"RACETRIGGERNO [trigger]")
	CMDMGR_ADD_MSG( ACQUIREPSET,	2,		NULL,			"ACQUIREPSET <1-8>")
	CMDMGR_ADD_MSG( SETHITPOINTS,	2,		NULL,			"SETHITPOINTS <hit points>")
	CMDMGR_ADD_MSG( SETENERGY,		2,		NULL,			"SETENERGY <energy>")
	CMDMGR_ADD_MSG( FULLENERGY,		1,		NULL,			"FULLENERGY")
	CMDMGR_ADD_MSG( LOCKWEAPON,		1,		NULL,			"LOCKWEAPON")
	CMDMGR_ADD_MSG( UNLOCKWEAPON,	1,		NULL,			"UNLOCKWEAPON")
	CMDMGR_ADD_MSG( DESTROYPROJECTILE,	1,	NULL,			"DESTROYPROJECTILE")
	CMDMGR_ADD_MSG( MANAGESUBS,		1,		NULL,			"MANAGESUBS")
	CMDMGR_ADD_MSG( SETSUBHELP,		2,		NULL,			"SETSUBHELP <note>")
	CMDMGR_ADD_MSG_ARG_RANGE( ANNOUNCEMENT,	2,	3,	NULL,	"ANNOUNCEMENT <string id> [build points]")
	CMDMGR_ADD_MSG( ANNOUNCEMENTFINALVERSIONNUMBER,	1,	NULL,	"ANNOUNCEMENTFINALVERSIONNUMBER")
	CMDMGR_ADD_MSG( WAVECOMPLETE,	1,		NULL,			"WAVECOMPLETE")
	CMDMGR_ADD_MSG( SPAWNAICYCLES,	1,		NULL,			"SPAWNAICYCLES")
	CMDMGR_ADD_MSG( KILLALLAILC,	1,		NULL,			"KILLALLAILC")
	CMDMGR_ADD_MSG( MAXZOOM,		2,		NULL,			"MAXZOOM <zoom>")
	CMDMGR_ADD_MSG( 3PCAM,			1,		NULL,			"3PCAM")
	CMDMGR_ADD_MSG( 1PCAM,			1,		NULL,			"1PCAM")
	CMDMGR_ADD_MSG( ENABLELCDIALOG,	-1,		NULL,			"ENABLELCDIALOG [0|1]")
CMDMGR_END_REGISTER_CLASS( CTronPlayerObj, CPlayerObj )

// Subroutine states
char *g_SubStates[] =
{
	"ALPHA",
	"BETA",
	"GOLD"
};
int g_nNumSubStates = (sizeof(g_SubStates) / sizeof(char *));

// The retail conditions. The archive bins and the levels send "Foreign".
char *g_SubConditions[] =
{
	"NORMAL",
	"INFECTED",
	"FOREIGN"
};
int g_nNumSubConditions = (sizeof(g_SubConditions) / sizeof(char *));


namespace
{
	int8 const TRONPLAYEROBJ_NO_DEFEND = -1;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::CTronPlayerObj()
//
//	PURPOSE:	Initialize
//
// ----------------------------------------------------------------------- //

CTronPlayerObj::CTronPlayerObj()
	: CPlayerObj()
	, m_nDefendClientTimeStarted( 0 )
	, m_nDefendServerTimeStarted( 0 )
	, m_nDefendDuration( 0 )
	, m_cDefendType( TRONPLAYEROBJ_NO_DEFEND )
	, m_cDefendAmmoId( WMGR_INVALID_ID )
	, m_cDefendWeaponId( WMGR_INVALID_ID )
	, m_pSwatWeapons( LTNULL )
	, m_bSwatWeaponMissing( false )
{
	// Default sheeyot
	memset(m_iPerformanceRatings,0,NUM_RATINGS*sizeof(uint8));
	// Retail Ratings.txt MaxValue. The client sends the maxima with each compile.
	memset(m_iPerformanceRatingMax,20,NUM_RATINGS*sizeof(uint8));
	m_iPermissionSet = 0;
	m_byOldPSets = 0;
	m_nArmorPercentage = 0;
	m_nBuildPoints = 100; // Start the player off with 100 of these, so sayeth Andy.
	m_nOldBuildPoints = 100;
	m_bSendPings = false;
	m_bSendPSets = false;
	m_bShieldPrismActive = false;
	m_nShieldPrismVersion = 0;
	m_bShieldPrismCorrupt = false;
	m_LightCyclePlayer.Init(this);
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::~CTronPlayerObj()
//
//	PURPOSE:	Deallocate
//
// ----------------------------------------------------------------------- //

CTronPlayerObj::~CTronPlayerObj()
{
	if ( m_pSwatWeapons )
	{
		debug_delete( m_pSwatWeapons );
		m_pSwatWeapons = LTNULL;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::ObjectMessageFn()
//
//	PURPOSE:	Handle object-to-object messages
//
// ----------------------------------------------------------------------- //

uint32 CTronPlayerObj::ObjectMessageFn( HOBJECT hSender,
                                        ILTMessage_Read *pMsg )
{
	pMsg->SeekTo(0);
	uint32 messageID = pMsg->Readuint32();

	switch ( messageID )
	{
		case MID_UTILITY_SUBROUTINE:
		{
			m_UtilitySubroutines.Read( pMsg );
			return 1;
		}

		case MID_CONTINUOUS_FIRE_RELEASE:
		{
			HandleContinuousFireRelease( (DamageType)pMsg->Readuint8() );
			return 1;
		}

		case MID_PROJECTILE:
		{
			bool bMessageHandled;
			bMessageHandled =
					HandleMessageProjectile( hSender, pMsg );
			if ( bMessageHandled )
			{
				return 1;
			}
		}
		break;
	}

	return CPlayerObj::ObjectMessageFn(hSender, pMsg);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleContinuousFireRelease()
//
//	PURPOSE:	Retail CContinuousFireHelper (OBJECT.LTO 0x101606d0) sends the
//				release to each AI that its fire damaged. The port fires from
//				the client, so the AIs are the ones that take the progressive
//				damage of this player.
//
// ----------------------------------------------------------------------- //

void CTronPlayerObj::HandleContinuousFireRelease( DamageType eDamageType )
{
	CTList<CCharacter*>* pAIs = g_pCharacterMgr->GetCharacterList( CCharacterMgr::kList_AIs );
	for ( CCharacter** ppChar = pAIs->GetItem( TLIT_FIRST ); ppChar; ppChar = pAIs->GetItem( TLIT_NEXT ) )
	{
		CDestructible* pDamage = (*ppChar)->GetDestructible();
		if ( pDamage && pDamage->IsTakingProgressiveDamageFrom( eDamageType, m_hObject ) )
		{
			SendTriggerMsgToObject( this, (*ppChar)->m_hObject, LTFALSE, "GOAL_SpecialDamage CONTINUOUSFIRERELEASE=0" );
		}
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleMessageProjectile()
//
//	PURPOSE:	Handle object-to-object messages
//
// ----------------------------------------------------------------------- //

bool CTronPlayerObj::HandleMessageProjectile( HOBJECT hSender,
                                              ILTMessage_Read *pMsg )
{
	// to check the results of engine functions
	LTRESULT ltResult;

	// get the projectile message's subtype
	uint8 nProjectileMessageSubType = pMsg->Readuint8();

	switch ( nProjectileMessageSubType )
	{
		//case MPROJ_RETURNED:
		// the place where the ammo gets incremented is in CWeapons


		case MPROJ_START_SWAT_BLOCK:
		{
			// Retail: the swat block gives no defence (only the hold block does).
			return true;
		}

		case MPROJ_BLOCKED:
		{
			// Retail 0x10062892: the disc gives the impact type of the block, and the client plays its view effect.
			uint8 nImpactType = pMsg->Readuint8();
			CAutoMessage cMsg;
			cMsg.Writeuint8( MID_PROJECTILE );
			cMsg.Writeuint8( MPROJ_BLOCKED );
			cMsg.Writeuint8( nImpactType );
			g_pLTServer->SendToClient( cMsg.Read(), m_hClient, MESSAGE_GUARANTEED );
			return true;
		}

		case MPROJ_START_HOLD_BLOCK:
		case MPROJ_END_HOLD_BLOCK:
		{
			// The client writes the ammo id, then its time and the animation length in ms.
			uint8 cAmmoId = pMsg->Readuint8();
			int32 nClientTime = static_cast< int32 >( pMsg->Readuint32() );
			int32 nDuration = static_cast< int32 >( pMsg->Readuint32() );

			CWeapon* pWeapon = m_pPlayerAttachments ? m_pPlayerAttachments->GetWeapon() : NULL;
			if ( !pWeapon || pWeapon->GetAmmoId() != cAmmoId )
			{
				g_pLTServer->CPrint( "TronPlayerObj: block message %d refused, ammo %d is not the current ammo", (int)nProjectileMessageSubType, (int)cAmmoId );
				return true;
			}

			if ( MPROJ_START_HOLD_BLOCK == nProjectileMessageSubType )
			{
				if ( ( TRONPLAYEROBJ_NO_DEFEND != m_cDefendType ) &&
				     ( ( m_nDefendClientTimeStarted + m_nDefendDuration ) > nClientTime ) )
				{
					g_pLTServer->CPrint( "TronPlayerObj: hold block refused, it starts before the end of the previous block animation" );
					return true;
				}
			}
			else if ( MPROJ_START_HOLD_BLOCK != m_cDefendType )
			{
				g_pLTServer->CPrint( "TronPlayerObj: end of hold block refused, no hold block started" );
				return true;
			}

			if ( MPROJ_START_HOLD_BLOCK == nProjectileMessageSubType )
			{
				m_bShieldPrismActive = ( pMsg->Readuint8() != 0 );
				m_nShieldPrismVersion = pMsg->Readuint8();
				m_bShieldPrismCorrupt = ( pMsg->Readuint8() != 0 );
			}

			m_cDefendType = nProjectileMessageSubType;
			m_nDefendClientTimeStarted = nClientTime;
			m_nDefendServerTimeStarted = static_cast< int >( g_pLTServer->GetTime() * 1000.0f );
			m_nDefendDuration = nDuration;
			m_cDefendAmmoId = cAmmoId;
			m_cDefendWeaponId = static_cast< uint8 >( pWeapon->GetId() );

			if ( getenv( "LT_DEBUG_DAMAGE" ) )
			{
				g_pLTServer->CPrint( "LTBLOCK %s weapon=%d duration=%dms prism=%d version=%d corrupt=%d", ( MPROJ_START_HOLD_BLOCK == m_cDefendType ) ? "start" : "end", (int)m_cDefendWeaponId, (int)nDuration,
					(int)m_bShieldPrismActive, (int)m_nShieldPrismVersion, (int)m_bShieldPrismCorrupt );
			}
			return true;
		}

		default:
		{
			// the message will be forwarded through the chain, eventually
			// to the CWeapon attachment where we want it to go

			// reset the message, we don't want to alter it
			pMsg->SeekTo(0);

			// return false, this did NOT handle the message
			return false;
		}
		break;
	};
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::Save
//
//	PURPOSE:	Load the object
//
// ----------------------------------------------------------------------- //
void CTronPlayerObj::Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags)
{
	if(!pMsg)
		return;

	for(int i=0;i<NUM_RATINGS;i++)
	{
		SAVE_BYTE(m_iPerformanceRatings[i]);
	}
	SAVE_BYTE(m_iPermissionSet);
	SAVE_BYTE(m_byOldPSets);
	SAVE_BYTE(m_nArmorPercentage);
	SAVE_WORD(m_nBuildPoints);
	SAVE_WORD(m_nOldBuildPoints);

	CPlayerObj::Save(pMsg, dwSaveFlags);

	m_LightCyclePlayer.Save(pMsg);

	for(int i=0;i<NUM_RATINGS;i++)
	{
		SAVE_BYTE(m_iPerformanceRatingMax[i]);
	}

	SAVE_BYTE((uint8)m_aPings.size());
	for (size_t i = 0; i < m_aPings.size(); ++i)
	{
		SAVE_CHARSTRING(m_aPings[i].c_str());
	}

	// Retail saves [player+0x2e78] (OBJECT.LTO 0x10080ec2, load 0x100812a3).
	SAVE_VECTOR(m_vClientCameraOffset);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::Load
//
//	PURPOSE:	Load the object
//
// ----------------------------------------------------------------------- //
void CTronPlayerObj::Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags)
{
	for(int i=0;i<NUM_RATINGS;i++)
	{
		LOAD_BYTE(m_iPerformanceRatings[i]);
	}
	LOAD_BYTE(m_iPermissionSet);
	LOAD_BYTE(m_byOldPSets);
	// A loaded game starts the client with no sets. Respawn keeps the sets only for a loaded game or a
	// transition area; a plain level exit clears them, as retail does (0x1007d94d).
	// Send the sets again, also if Respawn does not change them.
	m_bSendPSets = true;
	LOAD_BYTE(m_nArmorPercentage);
	// Before save version 8 this byte held a part of a float, not a percentage.
	if( g_pVersionMgr->GetCurrentSaveVersion( ) < CVersionMgr::kSaveVersion__TronCharacterItems )
	{
		g_pLTServer->CPrint("CTronPlayerObj: older save, the armor percentage %d is reset to 0 until the next compile.", (int)m_nArmorPercentage);
		m_nArmorPercentage = 0;
	}
	LOAD_WORD(m_nBuildPoints);
	LOAD_WORD(m_nOldBuildPoints);
	// The client starts a loaded game at version 1.0.0. Send the build points again.
	m_nOldBuildPoints = (uint16)~m_nBuildPoints;

	CPlayerObj::Load(pMsg, dwLoadFlags);

	if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronLightCycle )
	{
		m_LightCyclePlayer.Load(pMsg, dwLoadFlags);
	}

	if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronRatings )
	{
		for(int i=0;i<NUM_RATINGS;i++)
		{
			LOAD_BYTE(m_iPerformanceRatingMax[i]);
		}
	}
	else
	{
		// Older saves hold ratings of the 2002 scale (0 to 100).
		g_pLTServer->CPrint("CTronPlayerObj: older save, the performance ratings are reset to 0 of 20 until the next compile.");
		memset(m_iPerformanceRatings,0,NUM_RATINGS*sizeof(uint8));
		memset(m_iPerformanceRatingMax,20,NUM_RATINGS*sizeof(uint8));
	}

	m_aPings.clear();
	if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronPlayerPings )
	{
		uint8 nPings = 0;
		LOAD_BYTE(nPings);
		char szName[128];
		for (uint8 i = 0; i < nPings; ++i)
		{
			LOAD_CHARSTRING(szName, sizeof(szName));
			m_aPings.push_back(szName);
		}
	}
	else
	{
		g_pLTServer->CPrint("CTronPlayerObj: older save, no ping list. The character pings stay off until the next ADDPING.");
	}
	// Retail 10062d60: a load sends each ping to the client again, with no sound.
	m_bSendPings = !m_aPings.empty();

	if( g_pVersionMgr->GetCurrentSaveVersion( ) >= CVersionMgr::kSaveVersion__TronClientCameraOffset )
	{
		LOAD_VECTOR(m_vClientCameraOffset);
	}
}

// ----------------------------------------------------------------------- //
//
//	FUNCTION:	CTronPlayerObj::GetExtraFireMessageInfo()
//
//	PURPOSE:	
//
// ----------------------------------------------------------------------- //

// Retail 0x10062e00: the client option "Disc auto aims at enemies". In multiplayer, retail replaces a set
// option with the auto aim setting of the host game. The port host screen does not send that setting.
static bool ReadDiscAutoAim( ILTMessage_Read *pMsg )
{
	bool bAutoAim = pMsg->Readbool();
	static bool s_bLogged = false;
	if ( bAutoAim && IsMultiplayerGame() && !s_bLogged )
	{
		s_bLogged = true;
		g_pLTServer->CPrint( "Disc auto aim: the host game has no auto aim setting in the port. The client option is used." );
	}
	return bAutoAim;
}

void CTronPlayerObj::GetExtraFireMessageInfo( uint8 nWeaponType,
											  ILTMessage_Read *pMsg,
                                              WeaponFireInfo *pInfo )
{
	// 
	ASSERT( 0 != pInfo );

	// CClientWeapon::SendFireMessage writes the subroutine values first.
	pInfo->fDamageMultiplier = pMsg->Readfloat();
	pInfo->nVectorsPerRound = pMsg->Readuint8();
	pInfo->nSubroutineVersion = pMsg->Readuint8();
	pInfo->bSubroutineCorrupt = pMsg->Readbool();
	pInfo->fRange = pMsg->Readfloat();
	if ( !( pInfo->fDamageMultiplier >= 0.0f ) )
	{
		pInfo->fDamageMultiplier = 1.0f;
	}

	switch ( nWeaponType )
	{
		case MWEAPFIRE_VECTOR:
		case MWEAPFIRE_PROJECTILE:
		{
			// no extra information needed
		}
		break;

		case MWEAPFIRE_DISC:
		{
			// get the angle offset (from center) to fire disc
			pInfo->fDiscReleaseAngle = pMsg->Readfloat();

			// get the disc tracking type
			pInfo->nDiscTrackingType = pMsg->Readuint8();

			pInfo->bDiscAutoAim = ReadDiscAutoAim( pMsg );

			switch ( pInfo->nDiscTrackingType )
			{
				case MPROJ_DISC_TRACKING_HOMING:
				{
					// get the first object point
					pInfo->hObjectTarget = pMsg->ReadObject();
				}
				break;

				case MPROJ_DISC_TRACKING_STEADY:
				{
					// nothing more needed
				}
				break;

				case MPROJ_DISC_TRACKING_POINT_GUIDED:
				{
					// get the first target point
					pInfo->vPointTarget = pMsg->ReadLTVector();
				}
				break;

				case MPROJ_DISC_TRACKING_CONTROL_LINE:
				{
					// get the first control vector
					pInfo->vControlDirection = pMsg->ReadLTVector();

					// get the first target point
					pInfo->vControlPosition = pMsg->ReadLTVector();
				}
				break;

				default:
				{
					// An invalid DiscTracking type was encountered.
					// Check the construction of the message itself
					// (probably on the client).
					ASSERT( 0 );
				}
				break;
			};

			// is there extra cluster information?
			uint8 nIsCluster = pMsg->Readuint8();

			if ( nIsCluster )
			{
				//
				// get the cluster information from the message
				//

				// get the horizontal spread
				uint16 nTmp = pMsg->Readuint16();
				UncompressAngleFromShort( nTmp, &pInfo->fHorizontalSpread );

				// get the horizontal perturb
				uint8 nHorizontalPerturb = pMsg->Readuint8();
				UncompressAngleFromByte( nHorizontalPerturb, &pInfo->fHorizontalPerturb );

				// get the vertical spread
				uint8 nVerticalSpread = pMsg->Readuint8();
				UncompressAngleFromByte( nVerticalSpread, &pInfo->fVerticalSpread );

				// get the number of shards
				pInfo->nNumberOfShards = pMsg->Readuint8();
			}

		}
		break;

		case MWEAPFIRE_SUFFUSION:
		{
			// Retail 0x10062f27.
			pInfo->fChargeDamageMultiplier = pMsg->Readfloat() + 1.0f;
			pInfo->nVectorsPerRound = pMsg->Readuint8();
		}
		break;

		case MWEAPFIRE_BALL:
		{
			// Retail 0x10062f00. The client sends 0 when the ammo has no ball class data.
			float fThrowVelocity = pMsg->Readfloat();
			if ( fThrowVelocity > 0.0f )
			{
				pInfo->bOverrideVelocity = LTTRUE;
				pInfo->fOverrideVelocity = fThrowVelocity;
			}
		}
		break;

		default:
		{
			// An invalid weapon type was used, check
			// the creation of the WeaponFireInfo
			// struct, possibly the construction of the
			// message itself.
			ASSERT( 0 );
		}
		break;
	};

	// Retail 0x100822e7: the subroutine part comes after the weapon part.
	pInfo->subroutineFire.Read( pMsg );
	if ( getenv( "LT_DEBUG_DAMAGE" ) )
	{
		const SubroutineFireData &rData = pInfo->subroutineFire;
		char szFlags[kNumSubroutineFireSlots * 2 + 1];
		for ( int i = 0; i < kNumSubroutineFireSlots; ++i )
		{
			szFlags[i * 2] = rData.abActive[i] ? '1' : '0';
			szFlags[i * 2 + 1] = rData.abCorrupt[i] ? '1' : '0';
		}
		szFlags[kNumSubroutineFireSlots * 2] = '\0';
		g_pLTServer->CPrint( "LTFIRE damage=%.2f version=%d corrupt=%d subroutines=%s megahurtz=%.2f corrode=%.2f/%.2f primcharge=%.2f",
			pInfo->fDamageMultiplier, (int)pInfo->nSubroutineVersion, (int)pInfo->bSubroutineCorrupt, szFlags, rData.fMegaHurtzDamageMultiplier, rData.fCorrodeAmount, rData.fCorrodeDuration,
			rData.fPrimitiveChargeDamageMultiplier );
	}
}


// Retail 10066fb0 and 10067180: the player keeps the names of the pings that are on.
void CTronPlayerObj::SetPing(const char* pszName, bool bOn)
{
	for (std::vector<std::string>::iterator it = m_aPings.begin(); it != m_aPings.end(); ++it)
	{
		if (stricmp(it->c_str(), pszName) == 0)
		{
			if (!bOn)
				m_aPings.erase(it);
			return;
		}
	}
	if (bOn)
		m_aPings.push_back(pszName);
}

// Retail 10066fb0: the client shows or removes the portrait of the ping.
void CTronPlayerObj::SendPing(const char* pszName, bool bOn)
{
	CAutoMessage cPingMsg;
	cPingMsg.Writeuint8(MID_PING);
	cPingMsg.WriteString(pszName);
	cPingMsg.Writeuint8(bOn ? 1 : 0);
	g_pLTServer->SendToClient(cPingMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::UpdateInterface
//
//	PURPOSE:	Tell the client of about any changes
//
// ----------------------------------------------------------------------- //
void CTronPlayerObj::UpdateInterface( bool bForceUpdate )
{
	if ( !m_pPlayerAttachments ) return;
	if (!m_hClient || !g_pWeaponMgr) return;

	if (m_bSendPings)
	{
		m_bSendPings = false;
		for (size_t i = 0; i < m_aPings.size(); ++i)
			SendPing(m_aPings[i].c_str(), true);
		g_pLTServer->CPrint("CTronPlayerObj: %d ping(s) sent to the client again after the load.", (int)m_aPings.size());
	}

	// See if the psets have changed...
	if(m_iPermissionSet != m_byOldPSets || m_bSendPSets)
	{
		m_byOldPSets = m_iPermissionSet;
		m_bSendPSets = false;

		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_PLAYER_INFOCHANGE);
		cMsg.Writeuint8(IC_PSETS_ID);
		// Retail clients read the sets from the first byte. The native-macos
		// client reads them from the amount, so write them in both.
		cMsg.Writeuint8(m_iPermissionSet);
		cMsg.Writeuint8(0);
		cMsg.Writefloat((LTFLOAT)m_iPermissionSet);
		g_pLTServer->SendToClient(cMsg.Read(), m_hClient, MESSAGE_GUARANTEED);
	}

	// See if the build points have changed
	if(m_nBuildPoints != m_nOldBuildPoints)
	{
		m_nOldBuildPoints = m_nBuildPoints;

		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_PLAYER_INFOCHANGE);
		cMsg.Writeuint8(IC_BUILD_POINTS_ID);
		cMsg.Writeuint8(0);
		cMsg.Writeuint8(0);
		cMsg.Writefloat((LTFLOAT)m_nBuildPoints);
		g_pLTServer->SendToClient(cMsg.Read(), m_hClient, MESSAGE_GUARANTEED);
	}

	// Call the base class
	CPlayerObj::UpdateInterface(bForceUpdate);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::Update
//
//	PURPOSE:	Main update
//
// ----------------------------------------------------------------------- //
LTBOOL CTronPlayerObj::Update()
{
	LTBOOL bRet = CPlayerObj::Update();
	m_LightCyclePlayer.Update();
	return bRet;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleCompile
//
//	PURPOSE:	What to do when we get a compile message from the client
//
// ----------------------------------------------------------------------- //
void CTronPlayerObj::HandleCompile(ILTMessage_Read *pMsg)
{
	// The client sends the armor, virus and energy scalar fractions (CTronPlayerStats::Compile).
	float fArmor = LTCLAMP(pMsg->Readfloat(), 0.0f, 1.0f);
	pMsg->Readfloat();
	pMsg->Readfloat();
	m_nArmorPercentage = (uint8)(fArmor * 100.0f + 0.5f);

	for (int i = 0; i < NUM_RATINGS; i++)
	{
		m_iPerformanceRatings[i] = pMsg->Readuint8();
		m_iPerformanceRatingMax[i] = pMsg->Readuint8();
	}

	ApplyRatingMaxima();

	if( getenv("LT_DEBUG_DAMAGE") )
	{
		g_pLTServer->CPrint("LTCOMPILE armor=%d%% ratings=%d %d %d %d %d of %d max health=%.0f/%.0f energy=%.0f/%.0f", (int)m_nArmorPercentage,
			m_iPerformanceRatings[0], m_iPerformanceRatings[1], m_iPerformanceRatings[2], m_iPerformanceRatings[3], m_iPerformanceRatings[4],
			m_iPerformanceRatingMax[0], m_damage.GetHitPoints(), m_damage.GetMaxHitPoints(), m_damage.GetEnergy(), m_damage.GetMaxEnergy());
	}
}

// Retail OBJECT.LTO 10063560: the health rating sets the maximum health and the energy
// rating the maximum energy, from 100 at rating 0 to 200 at the top. A surge gives 300.
// The current value keeps its fraction of the maximum.
static float RatingMaximum(uint8 nRating, uint8 nMax)
{
	const float fFraction = nMax ? (float)nRating / (float)nMax : 1.0f;
	return fFraction >= 1.0f ? 300.0f : 100.0f + 100.0f * fFraction;
}

void CTronPlayerObj::ApplyRatingMaxima()
{
	const float fOldMaxHealth = m_damage.GetMaxHitPoints();
	const float fNewMaxHealth = RatingMaximum(m_iPerformanceRatings[Rating_Health], m_iPerformanceRatingMax[Rating_Health]);
	m_damage.SetMaxHitPoints(fNewMaxHealth);
	if (fOldMaxHealth > 0.0f)
		m_damage.SetHitPoints(m_damage.GetHitPoints() * fNewMaxHealth / fOldMaxHealth);

	const float fOldMaxEnergy = m_damage.GetMaxEnergy();
	const float fNewMaxEnergy = RatingMaximum(m_iPerformanceRatings[Rating_Energy], m_iPerformanceRatingMax[Rating_Energy]);
	m_damage.SetMaxEnergy(fNewMaxEnergy);
	if (fOldMaxEnergy > 0.0f)
		m_damage.SetEnergy(m_damage.GetEnergy() * fNewMaxEnergy / fOldMaxEnergy);

	if (!GetClient())
		return;

	const uint8 aIds[] = { IC_MAX_HEALTH_ID, IC_MAX_ENERGY_ID };
	const float aValues[] = { fNewMaxHealth, fNewMaxEnergy };
	for (int i = 0; i < 2; i++)
	{
		CAutoMessage cMsg;
		cMsg.Writeuint8(MID_PLAYER_INFOCHANGE);
		cMsg.Writeuint8(aIds[i]);
		cMsg.Writeuint8(0);
		cMsg.Writeuint8(0);
		cMsg.Writefloat(aValues[i]);
		g_pLTServer->SendToClient(cMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
	}
	m_bForceUpdateInterface = true;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleEnergyAndWeaponCommand
//
//	PURPOSE:	The retail player commands SETHITPOINTS, SETENERGY, FULLENERGY
//				(OBJECT.LTO 0x10079250, 0x1007934b, 0x10078596), LOCKWEAPON
//				and UNLOCKWEAPON (0x100655d0, 0x100656a0)
//
// ----------------------------------------------------------------------- //

bool CTronPlayerObj::HandleEnergyAndWeaponCommand(const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_SetHitPoints("SETHITPOINTS");
	static CParsedMsg::CToken s_cTok_SetEnergy("SETENERGY");
	static CParsedMsg::CToken s_cTok_FullEnergy("FULLENERGY");
	static CParsedMsg::CToken s_cTok_LockWeapon("LOCKWEAPON");
	static CParsedMsg::CToken s_cTok_UnlockWeapon("UNLOCKWEAPON");
	static CParsedMsg::CToken s_cTok_DestroyProjectile("DESTROYPROJECTILE");

	const CParsedMsg::CToken &cCommand = cMsg.GetArg(0);
	if (cCommand == s_cTok_SetHitPoints || cCommand == s_cTok_SetEnergy)
	{
		if (cMsg.GetArgCount() < 2)
		{
			g_pLTServer->CPrint("%s: no value. Ignoring the command.", cCommand.c_str());
			return true;
		}
		float fValue = (float)atof(cMsg.GetArg(1));
		if (cCommand == s_cTok_SetHitPoints)
		{
			if (fValue < 1.0f)
			{
				g_pLTServer->CPrint("Warning: Cannot set hit points to %.1f, minimal acceptable value is 1.0", fValue);
				g_pLTServer->CPrint("         Ignoring trigger \"SetHitPoints\"");
				return true;
			}
			m_damage.SetHitPoints(LTMIN(fValue, m_damage.GetMaxHitPoints()));
		}
		else
		{
			// Retail clamps the energy to the maximum hit points. The maximum energy is the limit that makes sense.
			m_damage.SetEnergy(LTCLAMP(fValue, 0.0f, m_damage.GetMaxEnergy()));
		}
		return true;
	}
	if (cCommand == s_cTok_FullEnergy)
	{
		m_damage.SetEnergy(m_damage.GetMaxEnergy());
		return true;
	}
	// Retail 0x100793fb.
	if (cCommand == s_cTok_DestroyProjectile)
	{
		DestroyProjectiles();
		return true;
	}
	if (cCommand == s_cTok_LockWeapon || cCommand == s_cTok_UnlockWeapon)
	{
		if (m_hClient)
		{
			CAutoMessage cLockMsg;
			cLockMsg.Writeuint8(MID_WEAPON_LOCK);
			cLockMsg.Writeuint8(cCommand == s_cTok_LockWeapon ? 1 : 0);
			g_pLTServer->SendToClient(cLockMsg.Read(), m_hClient, MESSAGE_GUARANTEED);
		}
		return true;
	}
	return false;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleAnnouncementCommand
//
//	PURPOSE:	The retail player commands ANNOUNCEMENT (OBJECT.LTO 0x10067c60)
//				and ANNOUNCEMENTFINALVERSIONNUMBER (0x1006526c)
//
// ----------------------------------------------------------------------- //

bool CTronPlayerObj::HandleAnnouncementCommand(const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Announcement("ANNOUNCEMENT");
	static CParsedMsg::CToken s_cTok_AnnouncementFinalVersion("ANNOUNCEMENTFINALVERSIONNUMBER");

	const CParsedMsg::CToken &cCommand = cMsg.GetArg(0);
	CAutoMessage cAnnounceMsg;
	if (cCommand == s_cTok_Announcement)
	{
		if (cMsg.GetArgCount() < 2)
		{
			g_pLTServer->CPrint("ANNOUNCEMENT: no string id. Ignoring the command.");
			return true;
		}
		cAnnounceMsg.Writeuint8(MID_ANNOUNCEMENT);
		cAnnounceMsg.Writeuint32((uint32)atoi(cMsg.GetArg(1)));
		cAnnounceMsg.Writeuint32(cMsg.GetArgCount() > 2 ? (uint32)atoi(cMsg.GetArg(2)) : 0);
	}
	else if (cCommand == s_cTok_AnnouncementFinalVersion)
	{
		cAnnounceMsg.Writeuint8(MID_ANNOUNCEMENT_FINAL_VERSION);
	}
	else
	{
		return false;
	}

	if (m_hClient)
	{
		g_pLTServer->SendToClient(cAnnounceMsg.Read(), m_hClient, MESSAGE_GUARANTEED);
	}
	return true;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::UseEnergy
//
//	PURPOSE:	Take the energy of a weapon shot from the player
//
// ----------------------------------------------------------------------- //

void CTronPlayerObj::UseEnergy(float fAmount)
{
	// A negative amount gives energy: the Energy Claw takes it from its target.
	if ( fAmount == 0.0f || fAmount != fAmount )
	{
		return;
	}

	const float fBefore = m_damage.GetEnergy();
	m_damage.SetEnergy( LTCLAMP( fBefore - fAmount, 0.0f, LTMAX( fBefore, m_damage.GetMaxEnergy() ) ) );

	if( getenv("LT_DEBUG_DAMAGE") )
	{
		g_pLTServer->CPrint("LTENERGY use=%.2f before=%.2f after=%.2f", fAmount, fBefore, m_damage.GetEnergy());
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::GetSwatWeapon
//
//	PURPOSE:	Get the fake melee weapon of the swat block (retail 0x10068180)
//
// ----------------------------------------------------------------------- //

CWeapon* CTronPlayerObj::GetSwatWeapon()
{
	if ( m_pSwatWeapons )
	{
		return m_pSwatWeapons->GetCurWeapon();
	}
	if ( m_bSwatWeaponMissing )
	{
		return LTNULL;
	}

	char szName[64] = "";
	g_pServerButeMgr->GetPlayerAttributeString( "SwatWeapon", szName, sizeof( szName ) );
	WEAPON const *pWeaponData = szName[0] ? g_pWeaponMgr->GetWeapon( szName ) : LTNULL;
	if ( !pWeaponData )
	{
		g_pLTServer->CPrint( "CTronPlayerObj: the SwatWeapon \"%s\" of SERVERBUTES.TXT is not a weapon. The swat block does no damage.", szName );
		m_bSwatWeaponMissing = true;
		return LTNULL;
	}

	m_pSwatWeapons = debug_new( CWeapons );
	m_pSwatWeapons->Init( m_hObject );
	m_pSwatWeapons->ObtainWeapon( pWeaponData->nId );
	m_pSwatWeapons->ChangeWeapon( pWeaponData->nId );
	return m_pSwatWeapons->GetCurWeapon();
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleSwatMeleeAttack
//
//	PURPOSE:	Fire the swat weapon from the fire position and path of the client (retail 0x10063d60)
//
// ----------------------------------------------------------------------- //

void CTronPlayerObj::HandleSwatMeleeAttack(ILTMessage_Read *pMsg)
{
	LTVector vFirePos = pMsg->ReadLTVector();
	LTVector vPath = pMsg->ReadLTVector();

	CWeapon *pWeapon = GetSwatWeapon();
	if ( !pWeapon )
	{
		return;
	}
	if ( vPath.MagSqr() <= 0.0f )
	{
		g_pLTServer->CPrint( "CTronPlayerObj: the swat attack has no direction. It is ignored." );
		return;
	}
	vPath.Normalize();

	WeaponFireInfo weaponFireInfo;
	weaponFireInfo.hFiredFrom = m_hObject;
	weaponFireInfo.vFirePos = vFirePos;
	weaponFireInfo.vFlashPos = vFirePos;
	weaponFireInfo.vPath = vPath;
	WeaponState eState = pWeapon->Fire( weaponFireInfo );
	if ( getenv( "LT_DEBUG_DAMAGE" ) )
	{
		g_pLTServer->CPrint( "LTSWAT fire from (%.0f %.0f %.0f) dir (%.2f %.2f %.2f) range=%d state=%d", VEC_EXPAND( vFirePos ), VEC_EXPAND( vPath ), pWeapon->GetWeaponData()->nRange, (int)eState );
	}
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::IsDefending()
//
//	PURPOSE:	Return if the player is attempting to defend.
//
// ----------------------------------------------------------------------- //
bool CTronPlayerObj::IsDefending() const
{
	switch ( m_cDefendType )
	{
		case MPROJ_START_HOLD_BLOCK:
			return true;

		case MPROJ_END_HOLD_BLOCK:
		{
			int32 nCurrentTime = static_cast< int >( g_pLTServer->GetTime() * 1000.0f );
			return ( ( m_nDefendServerTimeStarted + m_nDefendDuration ) > nCurrentTime );
		}

		default:
			return false;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::GetDefensePercentage()
//
//	PURPOSE:	Return the part of the damage that the hold block stops, as
//				retail (0x10063f00): a timing part plus an orientation part,
//				from the DefenseClassData of the block weapon.
//				pDamageDir is the travel direction of the damage. If it is
//				NULL, only the timing part is returned.
//
// ----------------------------------------------------------------------- //
float CTronPlayerObj::GetDefensePercentage( LTVector const *pDamageDir /*=0*/) const
{
	if ( TRONPLAYEROBJ_NO_DEFEND == m_cDefendType )
	{
		return 0.0f;
	}

	WEAPON const *pWeaponData = g_pWeaponMgr->GetWeapon( m_cDefendWeaponId );
	if ( !pWeaponData || !pWeaponData->Defense.bValid )
	{
		return 0.0f;
	}
	DEFENSECLASSDATA const &defense = pWeaponData->Defense;

	float fElapsed = g_pLTServer->GetTime() * 1000.0f - static_cast< float >( m_nDefendServerTimeStarted );
	float fDuration = static_cast< float >( m_nDefendDuration );
	float fTiming;

	switch ( m_cDefendType )
	{
		case MPROJ_START_HOLD_BLOCK:
		{
			if ( fElapsed < -MATH_EPSILON )
			{
				fTiming = 0.0f;
			}
			else if ( fElapsed <= fDuration && fDuration > 0.0f )
			{
				fTiming = defense.fStartDefendPercentage +
					( defense.fMaxDefendPercentage - defense.fStartDefendPercentage ) / fDuration * fElapsed;
			}
			else
			{
				fTiming = defense.fMaxDefendPercentage;
			}
		}
		break;

		case MPROJ_END_HOLD_BLOCK:
		{
			if ( fElapsed > fDuration || fDuration <= 0.0f )
			{
				return 0.0f;
			}
			fTiming = defense.fMaxDefendPercentage -
				( defense.fMaxDefendPercentage - defense.fEndDefendPercentage ) / fDuration * fElapsed;
		}
		break;

		default:
			return 0.0f;
	}

	if ( !pDamageDir )
	{
		return fTiming;
	}

	// Retail uses the reverse of the damage direction, in the horizontal plane.
	LTVector vToSource( -pDamageDir->x, 0.0f, -pDamageDir->z );
	LTRotation rRot;
	g_pLTServer->GetObjectRotation( m_hObject, &rRot );
	LTVector vForward = rRot.Forward();
	vForward.y = 0.0f;

	float fOrientation = defense.fOrientationMaxDefense;
	if ( vToSource.MagSqr() > MATH_EPSILON && vForward.MagSqr() > MATH_EPSILON )
	{
		vToSource.Normalize();
		vForward.Normalize();
		float fAngle = ltacosf( LTCLAMP( vForward.Dot( vToSource ), -1.0f, 1.0f ) );
		float fDeadZoneStart = MATH_PI - defense.fOrientationDeadZone;

		if ( fAngle <= defense.fOrientationMaxZone )
		{
			fOrientation = defense.fOrientationMaxDefense;
		}
		else if ( fAngle <= fDeadZoneStart )
		{
			fOrientation = defense.fOrientationMaxDefense +
				( fAngle - defense.fOrientationMaxZone ) *
				( defense.fOrientationMinDefense - defense.fOrientationMaxDefense ) /
				( fDeadZoneStart - defense.fOrientationMaxZone );
		}
		else
		{
			fOrientation = 0.0f;
		}
	}

	return fTiming + fOrientation;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::FilterDamage()
//
//	PURPOSE:	Change the damage struct before damage is dealt to the player
//
// ----------------------------------------------------------------------- //

// Retail damage type numbers (DAMAGETYPES.TXT) that a disc block can reduce:
// Disc, Sequencer, Cluster, EnemyDisc and ClusterAutoBurst.
static bool IsBlockableDamage( DamageType eType )
{
	switch ( (int)eType )
	{
		case 37: case 38: case 39: case 48: case 50:
			return true;
		default:
			return false;
	}
}

// Retail 0x10063f00: the damage types of infected ammo (Ball, BallLauncher, DrunkenDims, CorrupticDims).
static bool IsInfectedAmmoDamage( DamageType eType )
{
	switch ( (int)eType )
	{
		case 42: case 43: case 44: case 49:
			return true;
		default:
			return false;
	}
}

// Retail 0x10063d5d: a hit by infected ammo can corrupt the memory of the player.
void CTronPlayerObj::RollInfectedAmmoCorruption( DamageType eDamageType )
{
	static const char *s_aKeys[] =
	{
		"InventoryChanceToBeCorruptedByInfectedAmmoEasy",
		"InventoryChanceToBeCorruptedByInfectedAmmoNormal",
		"InventoryChanceToBeCorruptedByInfectedAmmoHard",
		"InventoryChanceToBeCorruptedByInfectedAmmoVeryHard",
	};
	if ( !IsInfectedAmmoDamage( eDamageType ) )
	{
		return;
	}
	int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
	nDifficulty = LTCLAMP( nDifficulty, 0, 3 );
	const float fChance = g_pServerButeMgr->GetPlayerAttributeFloat( s_aKeys[ nDifficulty ] );
	if ( GetRandom( 0.0f, 1.0f ) < fChance )
	{
		SendHitByCorruption();
	}
}

// Retail finds the projectiles by the name TronProjectile, which each fired projectile gets.
// Of these, only the disc handles MPROJ_DESTROY, so the port sends it only to discs.
void CTronPlayerObj::DestroyProjectiles()
{
	HCLASS hDiscClass = g_pLTServer->GetClass( "CDisc" );
	if ( !hDiscClass )
	{
		g_pLTServer->CPrint( "DESTROYPROJECTILE: no CDisc class." );
		return;
	}
	int nDiscs = 0;
	HOBJECT hObj = g_pLTServer->GetNextObject( LTNULL );
	while ( hObj )
	{
		HOBJECT hNext = g_pLTServer->GetNextObject( hObj );
		if ( g_pLTServer->IsKindOf( g_pLTServer->GetObjectClass( hObj ), hDiscClass ) )
		{
			CProjectile *pProjectile = dynamic_cast< CProjectile* >( g_pLTServer->HandleToObject( hObj ) );
			if ( pProjectile && pProjectile->GetFiredFrom() == m_hObject )
			{
				CAutoMessage cMsg;
				cMsg.Writeuint32( MID_PROJECTILE );
				cMsg.Writeuint8( MPROJ_DESTROY );
				g_pLTServer->SendToObject( cMsg.Read(), m_hObject, hObj, MESSAGE_GUARANTEED );
				++nDiscs;
			}
		}
		hObj = hNext;
	}
	g_pLTServer->CPrint( "DESTROYPROJECTILE: %d discs of the player go away.", nDiscs );
}

// Retail sends message 151 to the client of the player. The client rolls the antivirus and infects a memory sector.
void CTronPlayerObj::SendHitByCorruption()
{
	if ( !GetClient() )
	{
		return;
	}
	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_HIT_BY_CORRUPTION );
	g_pLTServer->SendToClient( cMsg.Read(), GetClient(), MESSAGE_GUARANTEED );
}

bool CTronPlayerObj::FilterDamage( DamageStruct *pDamageStruct )
{
	// Retail 0x10063d10: no damage while the player has a light cycle (the cycle object that 0x10066e30 makes at the
	// start of a ride and 0x10067310 removes at its end). A crash, not the damage, ends a ride (m05-03 tank turrets).
	if ( m_ePPhysicsModel == PPM_LIGHTCYCLE )
	{
		return false;
	}

	RollInfectedAmmoCorruption( pDamageStruct->eType );

	if ( IsDefending() && IsBlockableDamage( pDamageStruct->eType ) )
	{
		float fDefense = GetDefensePercentage( &pDamageStruct->vDir );
		float fBefore = pDamageStruct->fDamage;
		pDamageStruct->fDamage *= ( 1.0f - fDefense );

		if ( getenv( "LT_DEBUG_DAMAGE" ) )
		{
			g_pLTServer->CPrint( "LTBLOCK type=%d defense=%.2f damage %.1f -> %.1f", (int)pDamageStruct->eType, fDefense, fBefore, LTMAX( pDamageStruct->fDamage, 0.0f ) );
		}

		// Retail: a block that stops all the damage cancels the hit.
		if ( pDamageStruct->fDamage <= 1.0e-11f )
		{
			return false;
		}
	}

	// Retail: the armor subroutines reduce all damage, except a crush that the player causes.
	bool bSelfCrush = ( pDamageStruct->eType == DT_CRUSH && pDamageStruct->hDamager == m_hObject );
	if ( !bSelfCrush )
	{
		float fBefore = pDamageStruct->fDamage;
		pDamageStruct->fDamage -= pDamageStruct->fDamage * ( LTMIN( m_nArmorPercentage, 100 ) / 100.0f );
		if ( m_nArmorPercentage && getenv( "LT_DEBUG_DAMAGE" ) )
		{
			g_pLTServer->CPrint( "LTARMOR type=%d armor=%d damage %.1f -> %.1f", (int)pDamageStruct->eType, (int)m_nArmorPercentage, fBefore, pDamageStruct->fDamage );
		}
	}

	// pass the filter up the hierarchy
	return CPlayerObj::FilterDamage( pDamageStruct );
}


namespace
{
	// The retail server reads the Shield_prism values from the subroutine attributes.
	class CShieldPrismButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "TronPlayerObj: cannot read %s, the Shield_prism deadly block is off", szAttributeFile );
				return LTFALSE;
			}
			char szTag[32];
			for ( int i = 0; ; ++i )
			{
				LTSNPrintF( szTag, sizeof( szTag ), "Subroutine%d", i );
				if ( !m_buteMgr.Exist( szTag ) )
				{
					break;
				}
				char szName[64];
				m_buteMgr.GetString( szTag, "Name", "", szName, sizeof( szName ) );
				if ( !stricmp( szName, "Shield_prism" ) )
				{
					m_strTag = szTag;
					return LTTRUE;
				}
			}
			g_pLTServer->CPrint( "TronPlayerObj: no Shield_prism record in %s, the deadly block is off", szAttributeFile );
			return LTFALSE;
		}

		float GetValue( const char *pszKey, bool bCorrupt, uint8 nVersion )
		{
			static const char *s_aDifficulty[] = { "Easy", "Normal", "Hard", "VeryHard" };
			int nDifficulty = g_pGameServerShell ? (int)g_pGameServerShell->GetDifficulty() : (int)GD_NORMAL;
			nDifficulty = LTCLAMP( nDifficulty, 0, 3 );
			char szKey[64];
			LTSNPrintF( szKey, sizeof( szKey ), "%s%s%s", pszKey, bCorrupt ? "Corrupt" : "", s_aDifficulty[nDifficulty] );
			CAVector vValue = m_buteMgr.GetVector( m_strTag.c_str(), szKey, CAVector( 0.0, 0.0, 0.0 ) );
			switch ( nVersion )
			{
				case 0: return (float)vValue.Geti();
				case 1: return (float)vValue.Getj();
				default: return (float)vValue.Getk();
			}
		}

		bool IsValid() const { return !m_strTag.empty(); }

	private:
		std::string m_strTag;
	};
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::GetShieldPrism()
//
//	PURPOSE:	Values of the retail deadly block (Shield_prism subroutine):
//				a random damage between DamageMin and DamageMax, and the
//				velocity of the deflected disc.
//
// ----------------------------------------------------------------------- //

bool CTronPlayerObj::GetShieldPrism( float &fDamage, float &fVelocity, LTVector &vDir ) const
{
	if ( !m_bShieldPrismActive || MPROJ_START_HOLD_BLOCK != m_cDefendType )
	{
		return false;
	}

	static CShieldPrismButes s_Butes;
	static bool s_bLoaded = false;
	if ( !s_bLoaded )
	{
		s_bLoaded = true;
		s_Butes.Init( "Attributes\\Subroutines.txt" );
	}
	if ( !s_Butes.IsValid() )
	{
		return false;
	}

	float fMin = s_Butes.GetValue( "DamageMin", m_bShieldPrismCorrupt, m_nShieldPrismVersion );
	float fMax = s_Butes.GetValue( "DamageMax", m_bShieldPrismCorrupt, m_nShieldPrismVersion );
	fDamage = GetRandom( fMin, fMax );
	fVelocity = s_Butes.GetValue( "Velocity", m_bShieldPrismCorrupt, m_nShieldPrismVersion );
	// Retail 0x1008d900: the rotation of the object, then the pitch of the view about its right axis.
	LTRotation rRot;
	g_pLTServer->GetObjectRotation( m_hObject, &rRot );
	rRot.Rotate( rRot.Right(), m_fPitch );
	vDir = rRot.Forward();
	return true;
}

LTVector CTronPlayerObj::GetShieldPrismStartPos() const
{
	LTVector vPos;
	g_pLTServer->GetObjectPos( m_hObject, &vPos );
	return vPos + m_vClientCameraOffset;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::GetFootstepStimulusScale
//
//	PURPOSE:	Retail 0x1008f8c0: Fuzzy_signature scales the footstep
//				stimulus of the player by AISoundVolumeScalar.
//
// ----------------------------------------------------------------------- //

float CTronPlayerObj::GetFootstepStimulusScale() const
{
	float fScale = 1.0f;
	if ( !m_UtilitySubroutines.GetValue( "Fuzzy_signature", "AISoundVolumeScalar", fScale ) )
	{
		return 1.0f;
	}
	if ( getenv( "LT_DEBUG_UTILITY" ) )
	{
		g_pLTServer->CPrint( "LTUTIL footstep stimulus scale %.3f", fScale );
	}
	return fScale;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::HandleDamage
//
//	PURPOSE:	Handles getting damaged
//
// ----------------------------------------------------------------------- //

void CTronPlayerObj::HandleDamage(const DamageStruct& damage)
{
	CPlayerObj::HandleDamage( damage );
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::OnTrigger
//
//	PURPOSE:	Process a trigger message
//
// ----------------------------------------------------------------------- //
bool CTronPlayerObj::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Acquire_Subroutine(TRIGGER_ACQUIRE_SUBROUTINE);
	static CParsedMsg::CToken s_cTok_Acquire_Additive(TRIGGER_ACQUIRE_ADDITIVE);
	static CParsedMsg::CToken s_cTok_Acquire_Procedural(TRIGGER_ACQUIRE_PROCEDURAL);
	static CParsedMsg::CToken s_cTok_Acquire_Primitive(TRIGGER_ACQUIRE_PRIMITIVE);
	static CParsedMsg::CToken s_cTok_Add_Build_Points(TRIGGER_ADD_BUILD_POINTS);
	static CParsedMsg::CToken s_cTok_Acquire_PSet(TRIGGER_ACQUIRE_PSET);

	if (HandleEnergyAndWeaponCommand(cMsg) || HandleAnnouncementCommand(cMsg))
	{
		return true;
	}

	// Retail 0x10078d1a: ACQUIREWEAPON calls slot 126 with true, which also gives the
	// primitive of the weapon. CPlayerObj::OnTrigger then gives the weapon itself.
	static CParsedMsg::CToken s_cTok_AcquireWeapon("ACQUIREWEAPON");
	if (cMsg.GetArg(0) == s_cTok_AcquireWeapon && cMsg.GetArgCount() > 1)
	{
		std::string sWeapon = cMsg.GetArg(1).c_str();
		for (uint32 i = 2; i < cMsg.GetArgCount(); ++i)
		{
			sWeapon += " ";
			sWeapon += cMsg.GetArg(i).c_str();
		}
		AcquireWeaponPrerequisites(sWeapon.c_str());
	}

	// The retail levels send these player commands. This source has no code for them.
	static CParsedMsg::CToken s_cTok_Acquire_Build_Points(TRIGGER_ACQUIRE_BUILD_POINTS);
	static CParsedMsg::CToken s_cTok_Acquire_Note(TRIGGER_ACQUIRE_NOTE);
	if (HandleConsoleVarRampCommand(GetClient(), cMsg))
		return true;
	if (HandleCamFXCommand(GetClient(), cMsg))
		return true;
	// Retail player message 0x10064a4e.
	if (stricmp(cMsg.GetArg(0), "SETBUILDPOINTS") == 0)
	{
		if (cMsg.GetArgCount() > 1)
		{
			m_nBuildPoints = (uint16)atoi(cMsg.GetArg(1));
		}
		return true;
	}
	// Port addition for tests: retail gives the Ideal loadout only with the cheat codes 49 to 53.
	if (stricmp(cMsg.GetArg(0), "IDEALLOADOUT") == 0)
	{
		uint32 nParts = kIdeal_All;
		if (cMsg.GetArgCount() > 1)
		{
			char const* pszPart = cMsg.GetArg(1);
			if (stricmp(pszPart, "WEAPONS") == 0) nParts = kIdeal_Weapons;
			else if (stricmp(pszPart, "SUBROUTINES") == 0) nParts = kIdeal_Subroutines;
			else if (stricmp(pszPart, "PROCEDURALS") == 0) nParts = kIdeal_Procedurals;
			else if (stricmp(pszPart, "BUILDPOINTS") == 0) nParts = kIdeal_BuildPoints;
			else
			{
				g_pLTServer->CPrint("IDEALLOADOUT: unknown part %s.", pszPart);
				return true;
			}
		}
		GiveIdealLoadout(nParts);
		return true;
	}
	if (stricmp(cMsg.GetArg(0), "TESTHITBYCORRUPTION") == 0)
	{
		SendHitByCorruption();
		return true;
	}
	if (stricmp(cMsg.GetArg(0), "IOCAM") == 0)
	{
		IONode::SendIOCamera(GetClient(), cMsg);
		return true;
	}
	static CParsedMsg::CToken s_cTok_Add_Ping("ADDPING");
	static CParsedMsg::CToken s_cTok_Remove_Ping("REMOVEPING");
	if (cMsg.GetArg(0) == s_cTok_Add_Ping || cMsg.GetArg(0) == s_cTok_Remove_Ping)
	{
		if (cMsg.GetArgCount() < 2)
		{
			g_pLTServer->CPrint("%s: no ping name.", cMsg.GetArg(0).c_str());
			return true;
		}
		bool bOn = (cMsg.GetArg(0) == s_cTok_Add_Ping);
		int nNodes = IONode::SetPing(cMsg.GetArg(1), bOn);
		g_pLTServer->CPrint("Ping %s is %s on %d I/O node(s).", cMsg.GetArg(1).c_str(), bOn ? "on" : "off", nNodes);
		SetPing(cMsg.GetArg(1).c_str(), bOn);
		SendPing(cMsg.GetArg(1).c_str(), bOn);
		return true;
	}
	// Retail 10065b77: MANAGESUBS opens the subroutines screen of the client with its help.
	if (stricmp(cMsg.GetArg(0), "MANAGESUBS") == 0)
	{
		CAutoMessage cSubsMsg;
		cSubsMsg.Writeuint8(MID_MANAGE_SUBS);
		g_pLTServer->SendToClient(cSubsMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
		return true;
	}
	// Retail 100665a0: SETSUBHELP gives the help note without its ping and makes it the next
	// help of the subroutines screen.
	if (stricmp(cMsg.GetArg(0), "SETSUBHELP") == 0)
	{
		if (cMsg.GetArgCount() < 2 || !s_NoteTable.Find(cMsg.GetArg(1)))
		{
			g_pLTServer->CPrint("SETSUBHELP: unknown note %s.", cMsg.GetArgCount() < 2 ? "" : cMsg.GetArg(1).c_str());
			return true;
		}
		CAutoMessage cHelpMsg;
		cHelpMsg.Writeuint8(MID_SET_SUB_HELP);
		cHelpMsg.WriteString(cMsg.GetArg(1));
		g_pLTServer->SendToClient(cHelpMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
		return true;
	}

	if(cMsg.GetArg(0) == s_cTok_Acquire_Note)
	{
		if (cMsg.GetArgCount() < 2)
		{
			g_pLTServer->CPrint("ACQUIRENOTE: no note name.");
			return true;
		}
		CTronNoteTable::Note const* pNote = s_NoteTable.Find(cMsg.GetArg(1));
		if (!pNote)
		{
			g_pLTServer->CPrint("ACQUIRENOTE: unknown note %s.", cMsg.GetArg(1).c_str());
			return true;
		}
		if (pNote->nType == 1 && pNote->nPoints > 0)
			m_nBuildPoints += pNote->nPoints;
		g_pLTServer->CPrint("Player acquired note %s (type %d). Build points: %d.", cMsg.GetArg(1).c_str(), pNote->nType, m_nBuildPoints);

		// The client lists the note in the Help Files or Emails menu.
		CAutoMessage cNoteMsg;
		cNoteMsg.Writeuint8(MID_NOTE_OBTAINED);
		cNoteMsg.WriteString(cMsg.GetArg(1));
		g_pLTServer->SendToClient(cNoteMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
		return true;
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_Build_Points)
	{
		if (cMsg.GetArgCount() > 1)
		{
			m_nBuildPoints += atoi(cMsg.GetArg(1));
			g_pLTServer->CPrint("Player acquired %s build points. Total is %d.", cMsg.GetArg(1).c_str(), m_nBuildPoints);
		}
		return true;
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_PSet)
	{
		int nPSet = atoi(cMsg.GetArg(1));
		if (nPSet < 1 || nPSet > 8)
		{
			g_pLTServer->CPrint("ACQUIREPSET: permission set %s is not in 1-8.", cMsg.GetArg(1).c_str());
			return true;
		}
		AddPSets((uint8)(1 << (nPSet - 1)));
		return true;
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_Subroutine)
	{
		char const* pSub = cMsg.GetArg(1);
		char const* pState = NULL;
		char const* pCondition = NULL;

		// Check for a 3rd and/or 4th parameter
		if(cMsg.GetArgCount() > 2)
		{
			// Check for a 3rd param
			if(CheckSubState(cMsg.GetArg(2)))
			{
				pState = cMsg.GetArg(2);
			}
			else if(CheckSubCondition(cMsg.GetArg(2)))
			{
				pCondition = cMsg.GetArg(2);
			}
			else
			{
				g_pLTServer->CPrint("ERROR - Could not give subroutine to the player with bad 2nd param = (%s). Bad level designer. BAD!!!\n",cMsg.GetArg(2).c_str());
				ASSERT(FALSE);
				return false;
			}
			
			// Check for a 4th param
			if(cMsg.GetArgCount() > 3)
			{
				if(CheckSubState(cMsg.GetArg(3)))
				{
					pState = cMsg.GetArg(3);
				}
				else if(CheckSubCondition(cMsg.GetArg(3)))
				{
					pCondition = cMsg.GetArg(3);
				}
				else
				{
					g_pLTServer->CPrint("ERROR - Could not give subroutine to the player with bad 3rd param = (%s). Bad level designer. BAD!!!\n",cMsg.GetArg(3).c_str());
					ASSERT(FALSE);
					return false;
				}
			}
		}

		return AcquireSubroutine(pSub,pState,pCondition);
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_Additive)
	{
		return AcquireAdditive(cMsg.GetArg(1));
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_Procedural)
	{
		return AcquireProcedural(cMsg.GetArg(1));
	}
	else if(cMsg.GetArg(0) == s_cTok_Acquire_Primitive)
	{
		return AcquirePrimitive(cMsg.GetArg(1));
	}
	else if(cMsg.GetArg(0) == s_cTok_Add_Build_Points)
	{
		if(cMsg.GetArgCount() > 1)
		{
			int nBuildPoints = atoi(cMsg.GetArg(1));
			m_nBuildPoints += nBuildPoints;
#ifdef _DEBUG
			g_pLTServer->CPrint("%d Build Points added to player. Total is now %d\n",nBuildPoints,m_nBuildPoints);
#endif
		}

		return true;
	}
	else if(m_LightCyclePlayer.OnTrigger(cMsg))
	{
		return true;
	}
	
	// Base-class it
	return(CPlayerObj::OnTrigger(hSender, cMsg));
}

// --------------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::AcquireSubroutine
//
//	PURPOSE:	A message came telling us to acquire this
//
// --------------------------------------------------------------------------- //
bool CTronPlayerObj::AcquireSubroutine(char const* pName, char const* pState, char const* pCondition)
{
	// Send a message to the client
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_SUBROUTINE_OBTAINED);
	cMsg.WriteString(pName);
	
	if(pState)
	{
		// Sanity check
		if(CheckSubState(pState))
		{
			cMsg.WriteString(pState);
		}
		else
		{
			// We have a bad subroutine state!
			// Bad level deisgner... BAD!!!
			g_pLTServer->CPrint("ERROR - Could not give subroutine to the player with alpha/beta/gold state = (%s). Bad level designer. BAD!!!\n",pState);
			ASSERT(FALSE);
			return false;
		}
	}
	else
	{
		cMsg.WriteString("ALPHA");
	}
	
	if(pCondition)
	{
		// Sanity check
		if(CheckSubCondition(pCondition))
		{
			cMsg.WriteString(pCondition);
		}
		else
		{
			// We have a bad subroutine condition!
			// Bad level deisgner... BAD!!!
			g_pLTServer->CPrint("ERROR - Could not give subroutine to the player with condition = (%s). Bad level designer. BAD!!!\n",pCondition);
			ASSERT(FALSE);
			return false;
		}
	}
	else
	{
		cMsg.WriteString("NORMAL");
	}
	
	g_pLTServer->SendToClient(cMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
	return true;
}

// --------------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::AcquireAdditive
//
//	PURPOSE:	A message came telling us to acquire this
//
// --------------------------------------------------------------------------- //
bool CTronPlayerObj::AcquireAdditive(char const* pName)
{
	// Send a message to the client
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_ADDITIVE_OBTAINED);
	cMsg.WriteString(pName);
	g_pLTServer->SendToClient(cMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
	return true;
}

// --------------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::AcquireProcedural
//
//	PURPOSE:	A message came telling us to acquire this
//
// --------------------------------------------------------------------------- //
bool CTronPlayerObj::AcquireProcedural(char const* pName)
{
	// Send a message to the client
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_PROCEDURAL_OBTAINED);
	cMsg.WriteString(pName);
	g_pLTServer->SendToClient(cMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
	return true;
}

// --------------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::AcquirePrimitive
//
//	PURPOSE:	A message came telling us to acquire this
//
// --------------------------------------------------------------------------- //
bool CTronPlayerObj::AcquirePrimitive(char const* pName)
{
	// The arsenal already has the weapons of the primitive (CPlayerObj::ObtainAllPlayerWeapons).
	SendPrimitiveObtained(pName);
	return true;
}

// Retail 0x10066340: the server only tells the client that the player has the primitive.
void CTronPlayerObj::SendPrimitiveObtained(char const* pName)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_PRIMITIVE_OBTAINED);
	cMsg.WriteString(pName);
	g_pLTServer->SendToClient(cMsg.Read(), GetClient(), MESSAGE_GUARANTEED);
}

// Retail 0x100668d0 (slot 128): a weapon comes with its primitive, and with the subroutine
// that it needs if the player does not have it. The client cannot select a weapon without
// its primitive (CClientWeapon::IsWeaponAvailable).
void CTronPlayerObj::AcquireWeaponPrerequisites(char const* pWeaponName)
{
	WEAPON const* pWeapon = g_pWeaponMgr->GetWeapon(pWeaponName);
	if (!pWeapon)
	{
		return;
	}
	if (pWeapon->szPrimitiveType && pWeapon->szPrimitiveType[0])
	{
		SendPrimitiveObtained(pWeapon->szPrimitiveType);
	}
	if (pWeapon->szSubroutineNeeded && pWeapon->szSubroutineNeeded[0])
	{
		// Retail gives the subroutine only if the player does not have it (0x100859d0).
		// The port server does not know the subroutines of the player.
		g_pLTServer->CPrint("ACQUIREWEAPON %s: the subroutine %s is not given (no server list of player subroutines).",
			pWeapon->szName, pWeapon->szSubroutineNeeded);
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::CheckSubState
//
//	PURPOSE:	Verifies whether or not a subroutine state is valid
//
// ----------------------------------------------------------------------- //
bool CTronPlayerObj::CheckSubState(char const* pState)
{
	for(int i=0;i<g_nNumSubStates;i++)
	{
		if(stricmp(pState, g_SubStates[i]) == 0)
		{
			return true;
		}
	}

	return false;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::CheckSubCondition
//
//	PURPOSE:	Verifies whether or not a subroutine condition is valid
//
// ----------------------------------------------------------------------- //
bool CTronPlayerObj::CheckSubCondition(char const* pCondition)
{
	for(int i=0;i<g_nNumSubConditions;i++)
	{
		if(stricmp(pCondition, g_SubConditions[i]) == 0)
		{
			return true;
		}
	}

	return false;
}


// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerObj::ResetDefend
//
//	PURPOSE:	Reset the variables related to defense
//
// ----------------------------------------------------------------------- //

void CTronPlayerObj::ResetDefend()
{
	m_nDefendClientTimeStarted = 0;
	m_nDefendServerTimeStarted = 0;
	m_nDefendDuration = 0;
	m_cDefendType = TRONPLAYEROBJ_NO_DEFEND;
	m_cDefendAmmoId = 0;
	m_cDefendWeaponId = WMGR_INVALID_ID;

}


void CTronPlayerObj::SetVehiclePhysicsModel(PlayerPhysicsModel eModel)
{
	if(eModel == PPM_LIGHTCYCLE)
	{
		// The cycle is not the PlayerVehicle of the base class: that is the snowmobile.
		return;
	}

	CPlayerObj::SetVehiclePhysicsModel(eModel);
}

void CTronPlayerObj::SetNormalPhysicsModel()
{
	if(m_ePPhysicsModel == PPM_LIGHTCYCLE && g_pLightCycleMgr)
	{
		g_pLightCycleMgr->RemoveCyclist(m_hObject);
	}

	CPlayerObj::SetNormalPhysicsModel();
}
namespace
{
	// One item of an Ideal* list: "name [version] [condition]".
	struct IdealItem
	{
		std::string sName;
		std::string sVersion;
		std::string sCondition;
	};

	std::vector<IdealItem> ParseIdealList( std::string const& sList )
	{
		std::vector<IdealItem> aItems;
		size_t nStart = 0;
		while ( nStart <= sList.size() )
		{
			size_t nEnd = sList.find( ',', nStart );
			if ( std::string::npos == nEnd )
			{
				nEnd = sList.size();
			}
			std::string sItem = sList.substr( nStart, nEnd - nStart );
			std::vector<std::string> aWords;
			size_t nPos = 0;
			while ( nPos < sItem.size() )
			{
				size_t nWordStart = sItem.find_first_not_of( " \t", nPos );
				if ( std::string::npos == nWordStart )
				{
					break;
				}
				size_t nWordEnd = sItem.find_first_of( " \t", nWordStart );
				if ( std::string::npos == nWordEnd )
				{
					nWordEnd = sItem.size();
				}
				aWords.push_back( sItem.substr( nWordStart, nWordEnd - nWordStart ) );
				nPos = nWordEnd;
			}
			if ( !aWords.empty() )
			{
				IdealItem cItem;
				cItem.sName = aWords[0];
				if ( aWords.size() > 1 ) cItem.sVersion = aWords[1];
				if ( aWords.size() > 2 ) cItem.sCondition = aWords[2];
				aItems.push_back( cItem );
			}
			nStart = nEnd + 1;
		}
		return aItems;
	}

	char const* EmptyToNull( std::string const& s )
	{
		return s.empty() ? NULL : s.c_str();
	}
}

// Retail 0x10066930: a weapon comes with its primitive and with the subroutine that it needs.
void CTronPlayerObj::GiveIdealWeapons( std::string const& sList )
{
	std::vector<IdealItem> aItems = ParseIdealList( sList );
	for ( size_t i = 0; i < aItems.size(); ++i )
	{
		WEAPON const* pWeapon = g_pWeaponMgr->GetWeapon( aItems[i].sName.c_str() );
		if ( !pWeapon )
		{
			g_pLTServer->CPrint( "Ideal loadout: unknown weapon %s.", aItems[i].sName.c_str() );
			continue;
		}
		if ( pWeapon->szPrimitiveType && pWeapon->szPrimitiveType[0] )
		{
			AcquirePrimitive( pWeapon->szPrimitiveType );
		}
		if ( pWeapon->szSubroutineNeeded && pWeapon->szSubroutineNeeded[0] )
		{
			AcquireSubroutine( pWeapon->szSubroutineNeeded, EmptyToNull( aItems[i].sVersion ), EmptyToNull( aItems[i].sCondition ) );
		}
		AcquireWeapon( const_cast< char* >( pWeapon->szName ) );
		g_pLTServer->CPrint( "Ideal loadout: weapon %s.", pWeapon->szName );
	}
}

// Retail 0x10084f20 sends "acquiresub name version condition" for each item.
void CTronPlayerObj::GiveIdealSubroutines( std::string const& sList )
{
	std::vector<IdealItem> aItems = ParseIdealList( sList );
	for ( size_t i = 0; i < aItems.size(); ++i )
	{
		AcquireSubroutine( aItems[i].sName.c_str(), EmptyToNull( aItems[i].sVersion ), EmptyToNull( aItems[i].sCondition ) );
	}
}

// Retail 0x100850c0 sends "acquireproc name" for each item.
void CTronPlayerObj::GiveIdealProcedurals( std::string const& sList )
{
	std::vector<IdealItem> aItems = ParseIdealList( sList );
	for ( size_t i = 0; i < aItems.size(); ++i )
	{
		AcquireProcedural( aItems[i].sName.c_str() );
	}
}

// Retail gives the lists of the mission, then the lists of the level. The build points of
// the level win if they are more than 0 (0x10085272). Retail does nothing in multiplayer.
void CTronPlayerObj::GiveIdealLoadout( uint32 nParts )
{
	if ( IsMultiplayerGame() )
	{
		g_pLTServer->CPrint( "Ideal loadout: retail gives it in single player only." );
		return;
	}
	MISSION* pMission = g_pMissionButeMgr->GetMission( g_pServerMissionMgr->GetCurrentMission() );
	LEVEL* pLevel = g_pMissionButeMgr->GetLevel( g_pServerMissionMgr->GetCurrentMission(), g_pServerMissionMgr->GetCurrentLevel() );
	if ( !pMission || !pLevel )
	{
		g_pLTServer->CPrint( "Ideal loadout: no data for mission %d level %d.", g_pServerMissionMgr->GetCurrentMission(), g_pServerMissionMgr->GetCurrentLevel() );
		return;
	}
	g_pLTServer->CPrint( "Ideal loadout of mission %d level %d (parts %u).", g_pServerMissionMgr->GetCurrentMission(), g_pServerMissionMgr->GetCurrentLevel(), nParts );

	if ( nParts & kIdeal_Weapons )
	{
		GiveIdealWeapons( pMission->cIdeal.sWeapons );
		GiveIdealWeapons( pLevel->cIdeal.sWeapons );
	}
	if ( nParts & kIdeal_Subroutines )
	{
		GiveIdealSubroutines( pMission->cIdeal.sSubroutines );
		GiveIdealSubroutines( pLevel->cIdeal.sSubroutines );
	}
	if ( nParts & kIdeal_Procedurals )
	{
		GiveIdealProcedurals( pMission->cIdeal.sProcedurals );
		GiveIdealProcedurals( pLevel->cIdeal.sProcedurals );
	}
	if ( nParts & kIdeal_BuildPoints )
	{
		int nBuildPoints = ( pLevel->cIdeal.nBuildPoints > 0 ) ? pLevel->cIdeal.nBuildPoints : pMission->cIdeal.nBuildPoints;
		if ( nBuildPoints > 0 )
		{
			m_nBuildPoints = (uint16)nBuildPoints;
			g_pLTServer->CPrint( "Ideal loadout: %d build points.", nBuildPoints );
		}
	}
}
