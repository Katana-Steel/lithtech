// ----------------------------------------------------------------------- //
//
// MODULE  : TronVersionMgr.cpp
//
// PURPOSE : Implementation of versioning manager
//
// CREATED : 11/16/2000
//
// (c) 2000-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "TronVersionMgr.h"
#include "TronGitCommit.h"

// The retail 1.042 update shows these strings (its client module in gamep5.rez).
static const char* s_szVersion		= "v1.042";
static const char* s_szBuild		= "Build 76";
static const uint32 s_nSaveVersion  = kTronSaveVersion_Current;
static const char* s_szNetVersion	= "1.0.0.0";
// The retail game uses this name for the GameSpy server list.
static const char* s_szNetGameName	= "tron20";

// The retail Tron GUIDs are unknown. These values were generated for this port.
LTGUID GAMEGUID =
{ 0xacb3518e, 0x27e8, 0x4fec, { 0x97, 0x05, 0x4e, 0x22, 0xe5, 0xfa, 0x6b, 0x9a } };

static const LTGUID s_BuildGuid =
{ 0x7b0b6a70, 0x60ba, 0x40b3, { 0x98, 0xec, 0xdc, 0xb3, 0x8c, 0x5a, 0x59, 0x2f } };

// The retail game keeps its registry keys and save files under this name.
char const GAME_NAME[] = "Tron 2.0";

int const GAME_HANDSHAKE_VER_MAJOR = 1;
int const GAME_HANDSHAKE_VER_MINOR = 0;
int const GAME_HANDSHAKE_VER = ((GAME_HANDSHAKE_VER_MAJOR << 8) + GAME_HANDSHAKE_VER_MINOR);

// The shared load code reads newer fields only if the save version is above
// the NOLF2 patch versions. Tron saves always use the newest NOLF2 layout.
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__1_1 = 1;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__1_2 = 2;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__1_3 = 3;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronTalkIcons = 4;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronAnimDirection = 5;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronPatchRoutine = 6;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronSubroutines = 7;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronCharacterItems = 8;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronOnlyDamagedByPlayer = 8;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronNotes = 9;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronArchiveBinPSetCmd = 10;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronNoteWhere = 12;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronDamageScalar = 13;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronBodyInventory = 13;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronBinaryBit = 14;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronLightCycle = 15;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronConsoleVarRamps = 16;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronTalkIconString = 17;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronNoteRead = 17;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronCorruptCells = 17;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronDecisionEscapable = 18;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronIONodeState = 19;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronRatings = 20;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronThorneHitBox = 21;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronAttackSide = 22;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronPowerArmor = 23;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronClientWeaponState = 24;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronCounterStart = 25;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronPlayerPings = 26;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronWeaponEnergyDrain = 27;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronDiscFlight = 28;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronFalseConditions = 29;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronSystemBlocks = 30;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronWeaponLock = 31;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronProjectileCorrode = 32;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronBodyExplodeFlyTime = 33;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronProjectileCollisions = 34;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronProfileIds = 50;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronAllPlayerWeapons = 70;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__TronClusterBurst = 71;
const CVersionMgr::TSaveVersion CVersionMgr::kSaveVersion__CurrentBuild = s_nSaveVersion;

constexpr CVersionMgr::TSaveVersion s_aFrozenSaveVersions[] =
{
	CVersionMgr::kSaveVersion__1_1,
	CVersionMgr::kSaveVersion__1_2,
	CVersionMgr::kSaveVersion__1_3,
	CVersionMgr::kSaveVersion__TronTalkIcons,
	CVersionMgr::kSaveVersion__TronAnimDirection,
	CVersionMgr::kSaveVersion__TronPatchRoutine,
	CVersionMgr::kSaveVersion__TronSubroutines,
	CVersionMgr::kSaveVersion__TronCharacterItems,
	CVersionMgr::kSaveVersion__TronOnlyDamagedByPlayer,
	CVersionMgr::kSaveVersion__TronNotes,
	CVersionMgr::kSaveVersion__TronArchiveBinPSetCmd,
	CVersionMgr::kSaveVersion__TronNoteWhere,
	CVersionMgr::kSaveVersion__TronDamageScalar,
	CVersionMgr::kSaveVersion__TronBodyInventory,
	CVersionMgr::kSaveVersion__TronBinaryBit,
	CVersionMgr::kSaveVersion__TronLightCycle,
	CVersionMgr::kSaveVersion__TronConsoleVarRamps,
	CVersionMgr::kSaveVersion__TronTalkIconString,
	CVersionMgr::kSaveVersion__TronNoteRead,
	CVersionMgr::kSaveVersion__TronCorruptCells,
	CVersionMgr::kSaveVersion__TronDecisionEscapable,
	CVersionMgr::kSaveVersion__TronIONodeState,
	CVersionMgr::kSaveVersion__TronRatings,
	CVersionMgr::kSaveVersion__TronThorneHitBox,
	CVersionMgr::kSaveVersion__TronAttackSide,
	CVersionMgr::kSaveVersion__TronPowerArmor,
	CVersionMgr::kSaveVersion__TronClientWeaponState,
	CVersionMgr::kSaveVersion__TronCounterStart,
	CVersionMgr::kSaveVersion__TronPlayerPings,
	CVersionMgr::kSaveVersion__TronWeaponEnergyDrain,
	CVersionMgr::kSaveVersion__TronDiscFlight,
	CVersionMgr::kSaveVersion__TronFalseConditions,
	CVersionMgr::kSaveVersion__TronSystemBlocks,
	CVersionMgr::kSaveVersion__TronWeaponLock,
	CVersionMgr::kSaveVersion__TronProjectileCorrode,
	CVersionMgr::kSaveVersion__TronBodyExplodeFlyTime,
	CVersionMgr::kSaveVersion__TronProjectileCollisions,
	CVersionMgr::kSaveVersion__TronProfileIds,
	CVersionMgr::kSaveVersion__TronAllPlayerWeapons,
	CVersionMgr::kSaveVersion__TronClusterBurst,
};

constexpr bool AreFrozenSaveVersionsBelow( CVersionMgr::TSaveVersion nLimit )
{
	for( CVersionMgr::TSaveVersion nVersion : s_aFrozenSaveVersions )
	{
		if( nVersion >= nLimit )
			return false;
	}
	return true;
}

static_assert( AreFrozenSaveVersionsBelow( kTronSaveVersion_FirstListed ),
	"A frozen save version is not below the first version of TronSaveVersionList.h" );
static_assert( AreFrozenSaveVersionsBelow( s_nSaveVersion + 1 ), "s_nSaveVersion must be the highest save version" );
#define TRON_SAVE_VERSION(Name) \
	static_assert( CVersionMgr::kSaveVersion__Tron##Name > kTronSaveVersion_LastFrozen && \
		CVersionMgr::kSaveVersion__Tron##Name <= s_nSaveVersion, "Bad number for kSaveVersion__Tron" #Name );
#include "TronSaveVersionList.h"
#undef TRON_SAVE_VERSION

CVersionMgr* g_pVersionMgr = NULL;

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronVersionMgr::CTronVersionMgr()
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CTronVersionMgr::CTronVersionMgr() : CVersionMgr()
{
	g_pVersionMgr = this;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronVersionMgr::GetVersion()
//
//	PURPOSE:	Get the current version string
//
// ----------------------------------------------------------------------- //

const char* CTronVersionMgr::GetVersion()
{
	return s_szVersion;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronVersionMgr::GetSaveVersion()
//
//	PURPOSE:	Get the current save version 
//
// ----------------------------------------------------------------------- //

const uint32 CTronVersionMgr::GetSaveVersion()
{
	return s_nSaveVersion;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronVersionMgr::GetBuild()
//
//	PURPOSE:	Get the current build string
//
// ----------------------------------------------------------------------- //

const char* CTronVersionMgr::GetBuild()
{
	return s_szBuild;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronVersionMgr:GetNetVersion()
//
//	PURPOSE:	Get the current net version 
//
// ----------------------------------------------------------------------- //

const char* CTronVersionMgr::GetNetVersion()
{
	return s_szNetVersion;
}

const char* CTronVersionMgr::GetNetGameName()
{
	return s_szNetGameName;
}

const LTGUID* CTronVersionMgr::GetBuildGuid()
{
	return &s_BuildGuid;
}

const char* CTronVersionMgr::GetBuildCommit()
{
	return LT_GIT_COMMIT;
}
