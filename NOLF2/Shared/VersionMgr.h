// ----------------------------------------------------------------------- //
//
// MODULE  : VersionMgr.h
//
// PURPOSE : Definition of versioning manager
//
// CREATED : 11/16/2000
//
// (c) 2000 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __VERSION_MGR_H__
#define __VERSION_MGR_H__

#include "ltbasetypes.h"
#include "regmgr.h"
#ifdef _TRONBUILD
#include "TRON/TronSaveVersions.h"
#endif

extern LTGUID GAMEGUID;

extern char const GAME_NAME[];
extern int const GAME_HANDSHAKE_VER_MAJOR;
extern int const GAME_HANDSHAKE_VER_MINOR;
extern int const GAME_HANDSHAKE_VER;



class CVersionMgr
{
	public :

		CVersionMgr();
		virtual ~CVersionMgr() {}

		virtual void UpdateCT() {}

		virtual const char* GetVersion() = 0;
		virtual const char* GetBuild() = 0;
		virtual const uint32 GetSaveVersion() = 0;
		virtual const char* GetNetGameName() = 0;
		virtual const char* GetNetVersion() = 0;
		virtual const char* GetNetRegion() { return m_szNetRegion; }

		virtual LTGUID const* GetBuildGuid() = 0;

		const char* GetLanguage()	const { return m_szLanguage; }

		//low violence needs to be implemented on clientside only
#ifdef _CLIENTBUILD
		inline bool	IsLowViolence() const { return m_bLowViolence; }
#endif

		CRegMgr*	GetRegMgr()		{ return &m_regMgr; }

		typedef uint32 TSaveVersion;

		// The SaveVersions should be set to the build number of the released version.  The CurrentBuild
		// should always be set to the curent development build number.  The latest save version should also
		// equal the CurrentBuild.

		static const TSaveVersion	kSaveVersion__1_1;
		static const TSaveVersion	kSaveVersion__1_2;
		static const TSaveVersion	kSaveVersion__1_3;
#ifdef _TRONBUILD
		// Tron port saves from this version on store the AI talk icons.
		static const TSaveVersion	kSaveVersion__TronTalkIcons;
		// Tron port saves from this version on store the Direction animation prop group.
		static const TSaveVersion	kSaveVersion__TronAnimDirection;
		// Tron port saves from this version on store the PatchRoutine floor offset and effects.
		static const TSaveVersion	kSaveVersion__TronPatchRoutine;
		// Tron port saves from this version on store the subroutine inventory in the client data.
		static const TSaveVersion	kSaveVersion__TronSubroutines;
		// Tron port saves from this version on store the items of characters, bodies and core dumps.
		static const TSaveVersion	kSaveVersion__TronCharacterItems;
		// Tron port saves from this version on store the OnlyDamagedByPlayer flag of a destructible.
		static const TSaveVersion	kSaveVersion__TronOnlyDamagedByPlayer;
		// Tron port saves from this version on store the build notes.
		static const TSaveVersion	kSaveVersion__TronNotes;
		// Tron port saves from this version on store the InvalidPSetCommand of an archive bin.
		static const TSaveVersion	kSaveVersion__TronArchiveBinPSetCmd;
		// Tron port saves from this version on store the mission and level where the player got each note.
		static const TSaveVersion	kSaveVersion__TronNoteWhere;
		// Tron port saves from this version on store the damage scalar and the minimum hit points of a destructible.
		static const TSaveVersion	kSaveVersion__TronDamageScalar;
		// Tron port saves from this version on store the general inventory of a body.
		static const TSaveVersion	kSaveVersion__TronBodyInventory;
		// Tron port saves from this version on store the retail binary bit fields.
		static const TSaveVersion	kSaveVersion__TronBinaryBit;
		static const TSaveVersion	kSaveVersion__TronLightCycle;
		// Tron port saves from this version on store the console variable ramps of the client.
		static const TSaveVersion	kSaveVersion__TronConsoleVarRamps;
		// Tron port saves from this version on store the string id of the talk icon of an AI.
		static const TSaveVersion	kSaveVersion__TronTalkIconString;
		// Tron port saves from this version on store the read flag of each note.
		static const TSaveVersion	kSaveVersion__TronNoteRead;
		// Tron port saves from this version on store the corruption cells of each subroutine.
		static const TSaveVersion	kSaveVersion__TronCorruptCells;
		// Tron port saves from this version on store the Escapable flag and the window style of a DecisionObject.
		static const TSaveVersion	kSaveVersion__TronDecisionEscapable;
		// Tron port saves from this version on store the animation state of an IONode.
		static const TSaveVersion	kSaveVersion__TronIONodeState;
		// Tron port saves from this version on store the performance ratings and the Jet version of the client,
		// and the rating maxima of the server player.
		static const TSaveVersion	kSaveVersion__TronRatings;
		// Tron port saves from this version on store the hit box and the skeleton of Thorne.
		static const TSaveVersion	kSaveVersion__TronThorneHitBox;
		// Tron port saves from this version on store the attack side of an AI.
		static const TSaveVersion	kSaveVersion__TronAttackSide;
		// Tron port saves from this version on store the retail power armor fields and the volume lock of the AI movement.
		static const TSaveVersion	kSaveVersion__TronPowerArmor;
		// Tron port saves from this version on store the state of the Ball, Prankster and Suffusion client weapons.
		static const TSaveVersion	kSaveVersion__TronClientWeaponState;
		// Tron port saves from this version on store the ping list of the player.
		static const TSaveVersion	kSaveVersion__TronPlayerPings;
		// Tron port saves from this version on store the starting value of an EventCounter.
		static const TSaveVersion	kSaveVersion__TronCounterStart;
		// Tron port saves from this version on store the energy drain of the Suffusion client weapon.
		static const TSaveVersion	kSaveVersion__TronWeaponEnergyDrain;
		// Tron port saves from this version on store the discs in flight and the hit list of a projectile.
		static const TSaveVersion	kSaveVersion__TronDiscFlight;
		// Tron port saves from this version on store the false conditions of the items of an archive bin and a core dump.
		static const TSaveVersion	kSaveVersion__TronFalseConditions;
		// Tron port saves from this version on store the bad blocks and the base code of the system memory.
		static const TSaveVersion	kSaveVersion__TronSystemBlocks;
		// Tron port saves from this version on store the weapon lock of the client.
		static const TSaveVersion	kSaveVersion__TronWeaponLock;
		// Tron port saves from this version on store the Corrode damage of a projectile.
		static const TSaveVersion	kSaveVersion__TronProjectileCorrode;
		// Tron port saves from this version on store the fly time of an exploded body.
		static const TSaveVersion	kSaveVersion__TronBodyExplodeFlyTime;
		// Tron port saves from this version on store the touch queue of a projectile.
		static const TSaveVersion	kSaveVersion__TronProjectileCollisions;
		// Tron port saves from this version on store the NameId and TriviaId properties of a character.
		static const TSaveVersion	kSaveVersion__TronProfileIds;
		// Tron port saves from this version on have every player weapon in the arsenal.
		static const TSaveVersion	kSaveVersion__TronAllPlayerWeapons;
		// Tron port saves from this version on store the burst times of a cluster disc.
		static const TSaveVersion	kSaveVersion__TronClusterBurst;
		// The versions 1 to 71 above are frozen. Append new versions to TRON/TronSaveVersionList.h only.
#define TRON_SAVE_VERSION(Name) static constexpr TSaveVersion kSaveVersion__Tron##Name = kTronSaveVersion_##Name;
#include "TRON/TronSaveVersionList.h"
#undef TRON_SAVE_VERSION
#endif
	private:
		static const TSaveVersion	kSaveVersion__CurrentBuild;
	public:

		void			SetCurrentSaveVersion( TSaveVersion nCurrentSaveVersion ) { m_nCurrentSaveVersion = nCurrentSaveVersion; }
		TSaveVersion	GetCurrentSaveVersion( ) const;
#ifdef _TRONBUILD
		// The version that the last loaded object read from its save, for any load flags.
		TSaveVersion	GetLoadedSaveVersion( ) const { return m_nCurrentSaveVersion; }
#endif

		void			SetLGFlags( uint8 nLGFlags ) { m_nLastLGFlags = nLGFlags; }
		uint8			GetLGFlags( ) const { return m_nLastLGFlags; }

	protected :
		CRegMgr	m_regMgr;
		char	m_szLanguage[64];
		char	m_szNetRegion[64];
		bool	m_bLowViolence;

		// This is the save version of the currently loading save game.
		// This number is only valid during a ILTServer::RestoreObjects call.
		TSaveVersion	m_nCurrentSaveVersion;

		uint8			m_nLastLGFlags;
};

extern CVersionMgr* g_pVersionMgr;

#endif // __VERSION_MGR_H__
