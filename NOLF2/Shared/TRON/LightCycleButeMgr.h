#ifndef __LIGHT_CYCLE_BUTE_MGR_H__
#define __LIGHT_CYCLE_BUTE_MGR_H__

#include "GameButeMgr.h"
#include <vector>

#define LIGHTCYCLE_BUTES_FILE		"Attributes\\LightCycles.txt"
#define LIGHTCYCLE_MAX_NAME			64
#define LIGHTCYCLE_MAX_PATH			128
#define LIGHTCYCLE_MAX_SKINS		4
#define LIGHTCYCLE_MAX_RENDERSTYLES	4
#define LIGHTCYCLE_MAX_DEATHFX		3

struct LIGHTCYCLE_TYPE
{
	char	szName[LIGHTCYCLE_MAX_NAME];
	float	fDerezTime;
	float	fMaxTrailLength;
	float	fBaseSpeed;
	float	fMinSpeed;
	float	fMaxManualSpeedAdd;
	float	fMaxExternalSpeedAdd;
	float	fMaxTurboSpeed;
	float	fTurboAccelRate;
	float	fBrakeDecelRate;
	float	fNormalAccelRate;
	float	fNormalDecelRate;
	float	fMaxWallAccelRate;
	float	fTurnSpeedLossPercent;
	float	fMaxWallDist;
	float	fPlayerNoticeDist;
	float	fRightSensorDist;
	float	fLeftSensorDist;
	float	fFrontSensorDist;
	char	szIntroSound[LIGHTCYCLE_MAX_NAME];
	char	szTurnSound[LIGHTCYCLE_MAX_NAME];
	char	szCruiseSound[LIGHTCYCLE_MAX_NAME];
	char	szAltCruiseSound[LIGHTCYCLE_MAX_NAME];
};

// Factors on the LIGHTCYCLE_TYPE values of the same name (retail OBJECT.LTO 0x10025b9c). A missing key is 1.
struct LIGHTCYCLE_MOD
{
	float	fBaseSpeed;
	float	fMinSpeed;
	float	fMaxManualSpeedAdd;
	float	fMaxExternalSpeedAdd;
	float	fMaxTurboSpeed;
	float	fTurboAccelRate;
	float	fBrakeDecelRate;
	float	fNormalAccelRate;
	float	fNormalDecelRate;
	float	fMaxWallAccelRate;
	float	fTurnSpeedLossPercent;
};

// Retail uses this mod for every cycle in the campaign and in multiplayer light cycles (OBJECT.LTO 0x100bb06f,
// CSHELL.DLL 0x100fd84f). Only the light cycle circuits and custom play use the CycleMod of the color.
#define LIGHTCYCLE_CAMPAIGN_MOD	5

struct LIGHTCYCLE_COLOR
{
	uint8	nId;
	char	szName[LIGHTCYCLE_MAX_NAME];
	char	szModelFile[LIGHTCYCLE_MAX_PATH];
	uint8	nNumSkins;
	char	szSkins[LIGHTCYCLE_MAX_SKINS][LIGHTCYCLE_MAX_PATH];
	uint8	nNumRenderStyles;
	char	szRenderStyles[LIGHTCYCLE_MAX_RENDERSTYLES][LIGHTCYCLE_MAX_PATH];
	uint8	nRed, nGreen, nBlue;
	char	szIntroFX[LIGHTCYCLE_MAX_NAME];
	uint8	nNumDeathFX;
	char	szDeathFX[LIGHTCYCLE_MAX_DEATHFX][LIGHTCYCLE_MAX_NAME];
	char	szRiderFX[LIGHTCYCLE_MAX_NAME];
	int		nCycleDialog;
	int		nCycleMod;
	int		nCycleType;
	char	szHUDLivesIconTex[LIGHTCYCLE_MAX_PATH];
	char	szHUDRosterIconTex[LIGHTCYCLE_MAX_PATH];
	bool	bValidAIToSpawn;
};

struct LIGHTCYCLE_GLOBALS
{
	float	fGridSize;
	float	fWallExtenderAdd;
	float	fMaxTurboCurseSpeed;
	float	fTurboCurseAccelRate;
	float	fTurboTime;
	float	fTurboCurseTime;
	float	fTrailSpikeSpeed;
	float	fTrailSpikeDist;
	float	fTrailSpikeDelay;
	float	fTrailDerezTime;
	float	fTrailDerezDelay;
	float	fSpeedZoneAccelRate;
	float	fMaxSpeedZoneSpeed;
	float	fSlowZoneDecelRate;
	float	fMinSlowZoneSpeed;
	float	fMissileSpeed;
	float	fDifficultyModifier[4];	// Easy, Normal, Hard, VeryHard
};

// The speed values of one cycle: the type values times the factors of the color mod.
struct LIGHTCYCLE_SPEEDS
{
	float	fBaseSpeed;
	float	fMinSpeed;
	float	fMaxManualSpeedAdd;
	float	fMaxExternalSpeedAdd;
	float	fMaxTurboSpeed;
	float	fTurboAccelRate;
	float	fBrakeDecelRate;
	float	fNormalAccelRate;
	float	fNormalDecelRate;
	float	fMaxWallAccelRate;
	float	fTurnSpeedLossPercent;
	float	fMaxWallDist;
};

// The voice line kinds of the riders, in the order of the retail name table (OBJECT.LTO 0x102d5a04).
enum ELightCycleDialog
{
	kLCDialog_AIStart = 0,
	kLCDialog_AICrash,
	kLCDialog_AISpeedBoost,
	kLCDialog_PlayerCrash,
	kLCDialog_PlayerSpeedBoost,
	kLCDialog_StartWallFollow,
	kLCDialog_WallFollowingPlayerInSight,
	kLCDialog_WallFollowPlayerClose,
	kLCDialog_JustPassedPlayer,
	kLCDialog_HuntingPlayer,
	kLCDialog_LostPlayerStillChasing,
	kLCDialog_LostPlayer,
	kLCDialog_Stuck,
	kLCDialog_GoingBetweenWalls,
	kLCDialog_PlayerTurnsAway,
	kLCDialog_PlayerCloseBehind,
	kLCDialog_PlayerCloseInFront,
	kLCDialog_Count
};

struct LIGHTCYCLE_DIALOG_KIND
{
	std::vector<uint32>	sounds;		// dialogue sound ids
	float				fPriority;
};

// [CycleDialogN]: one set of voice lines.
struct LIGHTCYCLE_DIALOG
{
	LIGHTCYCLE_DIALOG_KIND	kinds[kLCDialog_Count];
};

// [CycleDialogParams]
struct LIGHTCYCLE_DIALOG_PARAMS
{
	float	fMinInterval;
	float	fMaxInterval;
	bool	bLocalToPlayer;
	bool	bPriorityWithDist;
	float	fMaxDist;
	float	fSoundRadius;
};

// [ShadeN]: a cycle that the player can choose in the light cycle game.
struct LIGHTCYCLE_SHADE
{
	int		nNameId;
	int		nLockedNameId;
	char	szRegular[LIGHTCYCLE_MAX_NAME];
	char	szSuper[LIGHTCYCLE_MAX_NAME];
};

#define LIGHTCYCLE_NUM_GAME_VALUES	4

// The kinds of [TextIds], in the order of the retail key table (CSHELL.DLL 0x101e32b4).
enum ELightCycleTextKind
{
	kLCText_ActivateGrabFromCyclist = 0,
	kLCText_ActivateGrabFromSelf,
	kLCText_ActivateGrabFromFloor,
	kLCText_ActivateForceUse,
	kLCText_ActivateTrailReset,
	kLCText_ActivateTurboCurse,
	kLCText_AnnouncePowerupGrab,
	kLCText_AnnounceWallReset,
	kLCText_AnnounceTurboCurse,
	kLCText_DerezzLocalCyclist,
	kLCText_DerezzGenericCyclist,
	kLCText_AcquireTurboCurse,
	kLCText_AcquireMissileBlaster,
	kLCText_AcquireWallReset,
	kLCText_AcquirePowerupGrab,
	kLCText_AcquireWallSpike,
	kLCText_AcquireTurboBoost,
	kLCText_AcquireWallExtender,
	kLCText_AcquireShieldBreak,
	kLCText_AcquireForceUse,
	kLCText_ActivateShieldBreak,
	kLCText_ActivateTurboBoost,
	kLCText_ActivateMissileBlaster,
	kLCText_ActivateWallSpike,
	kLCText_ActivateWallExtender,
	kLCText_Count,
	kLCText_None = kLCText_Count,
};

class CLightCycleButeMgr : public CGameButeMgr
{
	public :

		CLightCycleButeMgr();
		~CLightCycleButeMgr();

		// Returns the manager. The first call reads the file.
		static CLightCycleButeMgr* Instance();

		LTBOOL	Init(const char* szAttributeFile = LIGHTCYCLE_BUTES_FILE);
		void	Term();

		const LIGHTCYCLE_GLOBALS&	GetGlobals() const { return m_Globals; }

		// The name compare ignores the case: the levels and the shades do not use the case of the file.
		const LIGHTCYCLE_COLOR*	GetColor(const char* szName) const;
		const LIGHTCYCLE_COLOR*	GetColor(uint8 nId) const;
		const LIGHTCYCLE_TYPE*	GetType(int nId) const;
		const LIGHTCYCLE_MOD*	GetMod(int nId) const;

		// Returns false and logs if the color names a missing type or mod.
		// Retail multiplies the base, min and max turbo speeds by the game speed scalar (OBJECT.LTO 0x100bb0fa).
		bool	GetSpeeds(const LIGHTCYCLE_COLOR* pColor, LIGHTCYCLE_SPEEDS& speeds) const;

		// [GameSpeedScalars] and [TrailLengthValues]: the values of the light cycle game, slow to fast.
		float	GetGameSpeedScalar(int nId) const;
		float	GetTrailLengthValue(int nId) const;

		// The light cycle game sets these for each wave. Default: scalar 1, the trail length of the cycle type.
		void	SetGameSettings(float fSpeedScalar, float fTrailLength) { m_fSpeedScalar = fSpeedScalar; m_fTrailLength = fTrailLength; }
		float	GetSpeedScalar() const { return m_fSpeedScalar; }
		// True in the light cycle circuits and custom play: the cycles use the CycleMod of their color.
		void	SetColorMods(bool bColorMods) { m_bColorMods = bColorMods; }
		float	GetMaxTrailLength(const LIGHTCYCLE_TYPE* pType) const;

		int		GetNumShades() const { return (int)m_Shades.size(); }
		const LIGHTCYCLE_SHADE*	GetShade(int nIndex) const;

		int		GetNumColors() const { return (int)m_Colors.size(); }

		const LIGHTCYCLE_DIALOG_PARAMS&	GetDialogParams() const { return m_DialogParams; }
		const LIGHTCYCLE_DIALOG*		GetDialog(int nId) const;

		// A random string id of the [TextIds] keys <Kind>0..N, as retail (CSHELL.DLL 0x100453e0). 0: none.
		int		GetTextId(ELightCycleTextKind eKind) const;

	private :

		float	ReadFloat(const char* szTag, const char* szKey);
		float	ReadModFactor(const char* szTag, const char* szKey);
		void	ReadString(const char* szTag, const char* szKey, char* szOut, uint32 nSize);
		void	ReadDialogs();
		void	ReadGameValues();
		void	ReadTextIds();

		LIGHTCYCLE_GLOBALS					m_Globals;
		std::vector<LIGHTCYCLE_TYPE*>		m_Types;
		std::vector<LIGHTCYCLE_MOD*>		m_Mods;
		std::vector<LIGHTCYCLE_COLOR*>		m_Colors;
		std::vector<LIGHTCYCLE_DIALOG*>		m_Dialogs;
		std::vector<LIGHTCYCLE_SHADE>		m_Shades;
		float								m_aGameSpeedScalars[LIGHTCYCLE_NUM_GAME_VALUES];
		float								m_aTrailLengthValues[LIGHTCYCLE_NUM_GAME_VALUES];
		float								m_fSpeedScalar;
		float								m_fTrailLength;
		bool								m_bColorMods;
		LIGHTCYCLE_DIALOG_PARAMS			m_DialogParams;
		std::vector<int>					m_TextIds[kLCText_Count];
		int									m_nMissingKeys;
};

#endif // __LIGHT_CYCLE_BUTE_MGR_H__
