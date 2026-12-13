// ----------------------------------------------------------------------- //
//
// MODULE  : KeyMgr.h
//
// PURPOSE : Attribute file manager for key item info
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

// TODO add code that other modules can use to determine what subroutines are
// active, maybe automatically hook functions or something.

// In alpha state a protection subroutine is a 1:1 draw from the energy bar.
// The higher the optimization level the less it draws from the energy changing the ratio.
// Lets say gold draws 50% of the protection subroutine's percentage.

#if !defined(_SUBROUTINE_MGR_H_)
#define _SUBROUTINE_MGR_H_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "GameButeMgr.h"
#include <map>
#include <string>
#include "ltbasetypes.h"
#include "ScreenSpriteMgr.h"
#include "ClientServerShared.h"

#define SUBROUTINE_DEFAULT_FILE		"Attributes\\Subroutines.txt"
#define SUBROUTINE_MAX_NAME			32
#define SUBROUTINE_MAX_FILE_PATH	64


class CSubroutineMgr;
extern CSubroutineMgr* g_pSubroutineMgr;


// the subroutinemgr needs to maintain two arrays of subroutines.
// the first list is all conceivable types of subroutines, and this
// contains the minimal information on that subroutine.  It's essentially
// the template for that subroutine.

// The second array is the list of subroutines that actually exist at
// any given point in time, in the player's inventory.  This second list
// contains a pointer to the actual subroutine in the first list, and
// adds the game/player-specific data that's required.

extern char * szRingTex[];

typedef enum
{
	VERSION_ALPHA = 0,
	VERSION_BETA,
	VERSION_GOLD,
	LAST_VERSION
} SubVersion;

typedef enum
{
	SUBSTATE_OKAY = 0,
	SUBSTATE_FOREIGN,
	SUBSTATE_CORRUPT,
	SUBSTATE_UNUSABLE,	// bad block or basecode
	SUBSTATE_DELETED,
	SUBSTATE_LAST
} SubState;

typedef enum
{
	FUNCTION_COMBAT = 0,
	FUNCTION_DEFENSE,
	FUNCTION_UTILITY,
	FUNCTION_BADBLOCK,
	FUNCTION_BASECODE,
	FUNCTION_LAST
} SubFunction;

struct TronSubroutine
{
	TronSubroutine();
	char		szName[SUBROUTINE_MAX_NAME];
	uint16		nNameId;
	uint16		nDescriptionId;
	uint16		nBuildDescriptionId[3];		// DescriptionAlpha, DescriptionBeta, DescriptionGold
	SubFunction	eFunction;			// combat, defense, utility, Bad sector, base code
	char		szSprite[SUBROUTINE_MAX_FILE_PATH];
	char		szIconModel[SUBROUTINE_MAX_FILE_PATH];	// model of the subroutines screen
	char		szIconSkin[SUBROUTINE_MAX_FILE_PATH];
	char		szHUDIcon[SUBROUTINE_MAX_FILE_PATH];	// retail HUDIcon: <path>_on.dtx on the utility HUD
	char		szCursorFX[SUBROUTINE_MAX_NAME];		// ClientFX on the cursor while the player carries it

	// defense-specific fields
	// One value for each version (alpha, beta, gold), as the retail data gives them.
	uint8		nDeflection[3];
	uint8		nAntivirus[3];
	uint8		nArmorPiece;
	char		szArmorTex[SUBROUTINE_MAX_FILE_PATH];	// HUD piece of a clean copy
	char		szCorruptTex[SUBROUTINE_MAX_FILE_PATH];	// HUD piece of a corrupt copy

	// utility-specific fields
	float		fContinuousEnergyDrain;		// steady drainage in units per second while active
	float		fBurstEnergyDrain;			// drainage in units if it's a utility that you USE.
};

struct PlayerSubroutine
{
	PlayerSubroutine();
	TronSubroutine * pTronSubroutine;
	SubVersion	eVersion;			// alpha,beta,gold
	bool		bErased;			// is this subroutine currently erased?
	int			nTempSlot;			// temp location until player compiles
	int			nSlot;				// slot in player's system memory, -1 for library
	float		fPercentDone;		// Amount of work that a procedural has done to fix a condition
	float		fPercentCorrupt;	// Percentage that a subroutine is corrupt
	SubState	eState;				// okay, foreign, corrupt, unusable, deleted
	bool		bWorking;			// is a procedural working on this subroutine?

	// Retail corruption cells (+0x1c), cell timer (+0x20) and spread direction (+0x24).
	int			nCorruptCells;
	float		fCellTimer;
	int			nSpreadDir;

	// HACK for Base code so that we know which model to use.
	bool		bPrevious;
	bool		bNext;

	bool		bActive;			// used by Utility Subroutines
};

typedef std::vector<PlayerSubroutine *> PlayerSubroutineArray;

struct Procedural
{
	Procedural();
	char				szName[SUBROUTINE_MAX_NAME];
	uint16				nNameId;
	uint16				nDescriptionId;
	uint16				nCompletionId;	// string to display when a procedural finishes
	uint16				nVerbId;		// text of the procedural HUD, for example "Port Progress"
	char				szIndicatorIcon[SUBROUTINE_MAX_FILE_PATH];	// icon of the procedural HUD
	int					iProcSlot;	// 1-5 (6?)
	bool				bPlayerHasThis;
	// Retail Time and AdditionalTimeRequired: <lowest rating, highest rating, surge> in seconds.
	// Retail 100928a0 picks the time by the processor rating.
	LTVector			vTime;
	LTVector			vAdditionalTime;	// times the corruption factor
	float				GetTimeRequired() const;
	float				GetAdditionalTime() const;

	LTIntPt				CenterPos;		// centerpoint of procedural
	int					iRadius;		// size (radius) of control on screen

	char				szIntroFX[SUBROUTINE_MAX_NAME];
	char				szWorkSound[SUBROUTINE_MAX_NAME];	// sound record that loops while the procedural works

	// Various skins needed for visual representation
	char				szIdleSkin[SUBROUTINE_MAX_FILE_PATH];	// skin to use for idle anim
	char				szWorkSkin[SUBROUTINE_MAX_FILE_PATH];	// skin to use while working
	char				szConditionSkin[SUBROUTINE_MAX_FILE_PATH]; // skin to show condition
	char				szProgressSkin[SUBROUTINE_MAX_FILE_PATH];	// skin to show condition removed

	SubState			eAffectState;	// what kinds of subroutines does this affect?
	// other vars having to do with the specifics of how the proc works
	PlayerSubroutine * pSub;
};

typedef std::vector<Procedural *> ProceduralArray;

struct Primitive
{
	Primitive();
	char				szName[SUBROUTINE_MAX_NAME];
	uint16				nNameId;
	bool				bPlayerHasThis;
};
typedef std::vector<Primitive *> PrimitiveArray;

class CSubroutineMgr : public CGameButeMgr
{
public:
	CSubroutineMgr();
	virtual ~CSubroutineMgr();

    LTBOOL      Init(const char* szAttributeFile=SUBROUTINE_DEFAULT_FILE);
	void		Term();

	void		Pause(LTBOOL bPause); // pause and unpause the game
	void		Update();	// advance all timers

	uint16		GetNumSubroutines() {return m_SubroutineArray.size();}
	const TronSubroutine*	GetSubroutineByIndex(uint16 i) const {return i < m_SubroutineArray.size() ? m_SubroutineArray[i] : LTNULL;}

	// Search functions
	TronSubroutine*		GetSubroutine(const char *pszName);
	Procedural *		GetProcedural(const char * name);
	Procedural *		GetProcedural(int iProcNum) {return m_ProceduralArray[iProcNum];}
	int					GetNumProcedurals() const {return (int)m_ProceduralArray.size();}
	const PrimitiveArray &	GetPrimitives() const {return m_PrimitiveArray;}
	
	// Subroutine functions
	void				ClearPlayerSubroutines();
	void				AddPlayerSubroutine(PlayerSubroutine *pSub);
	void				GivePlayerSubroutine(char * name, char * state, char * condition);
	void				RemoveOwnedCopy(const TronSubroutine *pTemplate, bool bForeign, int &nSlot, SubVersion &eVersion);
	void				RemoveDuplicateCopies();
	void				RemoveSubroutine(PlayerSubroutine *pSub);
	void				PopulateSubroutineScreen();

	// Utility Subroutine Functions
	bool				IsUtilitySubroutineActive(char * name);
	SubVersion			GetActiveSubroutineVersion(char * name);
	float				GetActiveSubroutineCorruption(char * name);
	// The first subroutine of the player with this name, installed or in a library. Foreign ones do not count.
	const PlayerSubroutine*	FindOwnedSubroutine(const char *pszName) const;
	const PlayerSubroutineArray&	GetPlayerSubroutines() const { return m_PlayerSubroutineArray; }
	// The installed subroutine with that name (slot 0 to 99), or LTNULL.
	const PlayerSubroutine*	FindInstalledSubroutine(const char *pszName) const;

	// A weapon value of the record pszName: <Key>[Corrupt]<Difficulty>, the x, y
	// or z of the vector for the installed version. Without the installed
	// subroutine, the alpha value that is not corrupt.
	float				GetInstalledSubroutineValue(const char *pszName, const char *pszKey, float fDefault);

	// A value <Key> of the record pszName that has no difficulty and no corrupt
	// suffix (the Distance of Profiler), for a version. False if the record has no such key.
	bool				GetVersionValue(const char *pszName, const char *pszKey, SubVersion eVersion, float &fValue) const;

private:
	void				ReadWeaponValues(const char *pszTag, const char *pszName);

	// <name>.<key><Corrupt><Difficulty> in lower case: alpha, beta and gold values.
	std::map<std::string, LTVector>	m_WeaponValues;

public:

	// Procedural functions
	void				GivePlayerProcedural(char * name);
	bool				CanProcHookSub(Procedural *pProc, PlayerSubroutine *pSub);
	void				HookProcToSub(Procedural *pProc, PlayerSubroutine *pSub);
	Procedural *		WhoHookedToSub(PlayerSubroutine *pSub);
	bool				IsProceduralActive() {return m_bProceduralActive;}

	// Primitive functions
	void				GivePlayerPrimitive(char * name);
	void				ResetPrimitives();
	bool				DoesPlayerHavePrimitive(char * name);

	// Gameplay-specific functions
	void				ComputeArmorCoverage();
	bool				HaveArmorPiece(int iPiece);
	// Retail 10094a30: the first installed defense copy for this armor piece.
	const PlayerSubroutine*	FindInstalledArmorPiece(int iPiece) const;
	// Retail 10094a80: the first defense record for this armor piece. Its textures draw the piece.
	const TronSubroutine*	GetArmorPieceRecord(int iPiece) const;

	void				Compile();

	// To set the system memory configuration (bad blocks, base code, etc...)
	bool				SetSystemMemoryConfiguration(const char* pSystemMemoryConfig);
	void				AddBadBlock(int iSectorNumber);
	// Retail 10092df0: infected ammo hits the player (message MID_HIT_BY_CORRUPTION).
	void				HitByCorruption();	// create a subroutine that's unusable
	// Test bot only: a hit by corruption on the sector of the installed copy, and an instant
	// disinfect through the completion of the disinfect procedural.
	bool				TestInfectInstalled(const char *pszName);
	bool				TestDisinfectInstalled(const char *pszName);
	void				AddBaseCodeBlock(int iSectorNumber, bool bPrev, bool bNext); // create a subroutine that's unusable

	// Inventory of the player: subroutines, procedurals and primitives.
	void				ResetPlayerInventory();
	void				SaveInventory(ILTMessage_Write *pMsg);
	void				LoadInventory(ILTMessage_Read *pMsg);

	// Retail 1009e640, 1009e735 and 1009ddc4: only a new mission resets the system memory.
	void				SetSaveDataState(SaveDataState eState) { m_eSaveDataState = eState; }
	void				OnEnterWorld(const char* pSystemMemoryConfig, bool bNewMission);

	// Retail 10094780: the filled part of the corruption cells, 0 to 1.
	float				GetCorruptionFactor(const PlayerSubroutine *pSub) const;

protected:
	void				CleanArrays();
	void				RemoveSystemBlocks();
	void				RemoveUserSubroutines();
	void				MoveUserSubroutinesToLibrary();
	static bool			IsSystemBlock(const PlayerSubroutine *pSub);

	void				ProceduralFinished(Procedural * pProc); // clean up a procedural operation
	void				ShowProceduralNotice(const Procedural * pProc, const PlayerSubroutine * pSub);

	// Retail corruption spread (100928a0, 10092ec0, 10093160, 10094780, 10094fd0).
	enum { kMemorySlots = 24 };
	static int			GetSlotCount(SubVersion eVersion) { return 3 - (int)eVersion; }
	static int			GetMaxCells(SubVersion eVersion) { return 3 * GetSlotCount(eVersion); }
	float				GetCellTime() const;
	PlayerSubroutine*	FindSubroutineAtSlot(int nSlot) const;
	void				UpdateCorruption(float fDeltaTime);
	void				InfectSlot(int nSlot, int nDir, const PlayerSubroutine *pSource);
	float				GetViralShieldProtection() const;

	float				m_afSpreadTime[4];	// [Corruption] SpreadTime, seconds per cell by difficulty
	bool				m_abSlotDone[kMemorySlots];

	char				* m_SystemMemoryArray;
	SaveDataState		m_eSaveDataState;

	typedef std::vector<TronSubroutine *> SubroutineArray;
	SubroutineArray m_SubroutineArray;

	PlayerSubroutineArray m_PlayerSubroutineArray;

	ProceduralArray m_ProceduralArray;

	PrimitiveArray m_PrimitiveArray;

	LTBOOL				m_bPause;
	float				m_fLastUpdateTime;
	bool				m_bProceduralActive;
};

#endif // !defined(_SUBROUTINE_MGR_H_)
