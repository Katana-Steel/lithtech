#include "StdAfx.h"
#include "LightCycleButeMgr.h"
#include <stdlib.h>

namespace
{
	CLightCycleButeMgr* s_pInstance = NULL;

	const char* const s_aDifficultyKeys[4] =
	{
		"LCDifficultyModifierEasy",
		"LCDifficultyModifierNormal",
		"LCDifficultyModifierHard",
		"LCDifficultyModifierVeryHard",
	};
}

CLightCycleButeMgr::CLightCycleButeMgr()
{
	memset(&m_Globals, 0, sizeof(m_Globals));
	m_nMissingKeys = 0;
	memset(m_aGameSpeedScalars, 0, sizeof(m_aGameSpeedScalars));
	memset(m_aTrailLengthValues, 0, sizeof(m_aTrailLengthValues));
	m_fSpeedScalar = 1.0f;
	m_bColorMods = false;
	m_fTrailLength = 0.0f;
}

CLightCycleButeMgr::~CLightCycleButeMgr()
{
	Term();
	if (s_pInstance == this)
	{
		s_pInstance = NULL;
	}
}

CLightCycleButeMgr* CLightCycleButeMgr::Instance()
{
	if (!s_pInstance)
	{
		s_pInstance = debug_new(CLightCycleButeMgr);
		if (!s_pInstance->Init())
		{
			g_pLTBase->CPrint("LightCycleButeMgr: cannot read %s. The light cycles have no data.", LIGHTCYCLE_BUTES_FILE);
		}
	}
	return s_pInstance;
}

void CLightCycleButeMgr::Term()
{
	for (uint32 i = 0; i < m_Types.size(); i++) debug_delete(m_Types[i]);
	for (uint32 i = 0; i < m_Mods.size(); i++) debug_delete(m_Mods[i]);
	for (uint32 i = 0; i < m_Colors.size(); i++) debug_delete(m_Colors[i]);
	for (uint32 i = 0; i < m_Dialogs.size(); i++) debug_delete(m_Dialogs[i]);
	m_Dialogs.clear();
	m_Shades.clear();
	m_Types.clear();
	m_Mods.clear();
	m_Colors.clear();
	CGameButeMgr::Term();
}

float CLightCycleButeMgr::ReadModFactor(const char* szTag, const char* szKey)
{
	return m_buteMgr.Exist(szTag, szKey) ? ReadFloat(szTag, szKey) : 1.0f;
}

float CLightCycleButeMgr::ReadFloat(const char* szTag, const char* szKey)
{
	if (!m_buteMgr.Exist(szTag, szKey))
	{
		g_pLTBase->CPrint("LightCycleButeMgr: [%s] has no %s. The value is 0.", szTag, szKey);
		m_nMissingKeys++;
		return 0.0f;
	}
	// The file writes floats as "1.0f" (float), "1.0" (double) or "1" (int).
	float fValue = m_buteMgr.GetFloat(szTag, szKey, 0.0f);
	if (m_buteMgr.Success())
	{
		return fValue;
	}
	return (float)m_buteMgr.GetDouble(szTag, szKey, 0.0);
}

void CLightCycleButeMgr::ReadString(const char* szTag, const char* szKey, char* szOut, uint32 nSize)
{
	szOut[0] = '\0';
	if (!m_buteMgr.Exist(szTag, szKey))
	{
		g_pLTBase->CPrint("LightCycleButeMgr: [%s] has no %s. The value is empty.", szTag, szKey);
		m_nMissingKeys++;
		return;
	}
	m_buteMgr.GetString(szTag, szKey, "", szOut, nSize);
}

LTBOOL CLightCycleButeMgr::Init(const char* szAttributeFile)
{
	Term();
	m_nMissingKeys = 0;

	if (!szAttributeFile || !Parse(szAttributeFile))
	{
		return LTFALSE;
	}
	m_strAttributeFile = szAttributeFile;

	const char* szGlobal = "Global";
	m_Globals.fGridSize				= ReadFloat(szGlobal, "GridSize");
	m_Globals.fWallExtenderAdd		= ReadFloat(szGlobal, "WallExtenderAdd");
	m_Globals.fMaxTurboCurseSpeed	= ReadFloat(szGlobal, "MaxTurboCurseSpeed");
	m_Globals.fTurboCurseAccelRate	= ReadFloat(szGlobal, "TurboCurseAccelRate");
	m_Globals.fTurboTime			= ReadFloat(szGlobal, "TurboTime");
	m_Globals.fTurboCurseTime		= ReadFloat(szGlobal, "TurboCurseTime");
	m_Globals.fTrailSpikeSpeed		= ReadFloat(szGlobal, "TrailSpikeSpeed");
	m_Globals.fTrailSpikeDist		= ReadFloat(szGlobal, "TrailSpikeDist");
	m_Globals.fTrailSpikeDelay		= ReadFloat(szGlobal, "TrailSpikeDelay");
	m_Globals.fTrailDerezTime		= ReadFloat(szGlobal, "TrailDerezTime");
	m_Globals.fTrailDerezDelay		= ReadFloat(szGlobal, "TrailDerezDelay");
	m_Globals.fSpeedZoneAccelRate	= ReadFloat(szGlobal, "SpeedZoneAccelRate");
	m_Globals.fMaxSpeedZoneSpeed	= ReadFloat(szGlobal, "MaxSpeedZoneSpeed");
	m_Globals.fSlowZoneDecelRate	= ReadFloat(szGlobal, "SlowZoneDecelRate");
	m_Globals.fMinSlowZoneSpeed		= ReadFloat(szGlobal, "MinSlowZoneSpeed");
	m_Globals.fMissileSpeed			= ReadFloat(szGlobal, "MissileSpeed");
	for (int i = 0; i < 4; i++)
	{
		m_Globals.fDifficultyModifier[i] = ReadFloat(szGlobal, s_aDifficultyKeys[i]);
	}

	char szTag[32];
	for (int i = 0; ; i++)
	{
		sprintf(szTag, "CycleType%d", i);
		if (!m_buteMgr.Exist(szTag)) break;

		LIGHTCYCLE_TYPE* pType = debug_new(LIGHTCYCLE_TYPE);
		memset(pType, 0, sizeof(*pType));
		ReadString(szTag, "Name", pType->szName, sizeof(pType->szName));
		pType->fDerezTime			= ReadFloat(szTag, "DerezTime");
		pType->fMaxTrailLength		= ReadFloat(szTag, "MaxTrailLength");
		pType->fBaseSpeed			= ReadFloat(szTag, "BaseSpeed");
		pType->fMinSpeed			= ReadFloat(szTag, "MinSpeed");
		pType->fMaxManualSpeedAdd	= ReadFloat(szTag, "MaxManualSpeedAdd");
		pType->fMaxExternalSpeedAdd	= ReadFloat(szTag, "MaxExternalSpeedAdd");
		pType->fMaxTurboSpeed		= ReadFloat(szTag, "MaxTurboSpeed");
		pType->fTurboAccelRate		= ReadFloat(szTag, "TurboAccelRate");
		pType->fBrakeDecelRate		= ReadFloat(szTag, "BrakeDecelRate");
		pType->fNormalAccelRate		= ReadFloat(szTag, "NormalAccelRate");
		pType->fNormalDecelRate		= ReadFloat(szTag, "NormalDecelRate");
		pType->fMaxWallAccelRate	= ReadFloat(szTag, "MaxWallAccelRate");
		pType->fTurnSpeedLossPercent = ReadFloat(szTag, "TurnSpeedLossPercent");
		pType->fMaxWallDist			= ReadFloat(szTag, "MaxWallDist");
		pType->fPlayerNoticeDist	= ReadFloat(szTag, "PlayerNoticeDist");
		pType->fRightSensorDist		= ReadFloat(szTag, "RightSensorDist");
		pType->fLeftSensorDist		= ReadFloat(szTag, "LeftSensorDist");
		pType->fFrontSensorDist		= ReadFloat(szTag, "FrontSensorDist");
		ReadString(szTag, "IntroSound", pType->szIntroSound, sizeof(pType->szIntroSound));
		ReadString(szTag, "TurnSound", pType->szTurnSound, sizeof(pType->szTurnSound));
		ReadString(szTag, "CruiseSound", pType->szCruiseSound, sizeof(pType->szCruiseSound));
		ReadString(szTag, "AltCruiseSound", pType->szAltCruiseSound, sizeof(pType->szAltCruiseSound));
		m_Types.push_back(pType);
	}

	for (int i = 0; ; i++)
	{
		sprintf(szTag, "CycleMod%d", i);
		if (!m_buteMgr.Exist(szTag)) break;

		LIGHTCYCLE_MOD* pMod = debug_new(LIGHTCYCLE_MOD);
		pMod->fBaseSpeed			= ReadModFactor(szTag, "BaseSpeed");
		pMod->fMinSpeed				= ReadModFactor(szTag, "MinSpeed");
		pMod->fMaxManualSpeedAdd	= ReadModFactor(szTag, "MaxManualSpeedAdd");
		pMod->fMaxExternalSpeedAdd	= ReadModFactor(szTag, "MaxExternalSpeedAdd");
		pMod->fMaxTurboSpeed		= ReadModFactor(szTag, "MaxTurboSpeed");
		pMod->fTurboAccelRate		= ReadModFactor(szTag, "TurboAccelRate");
		pMod->fBrakeDecelRate		= ReadModFactor(szTag, "BrakeDecelRate");
		pMod->fNormalAccelRate		= ReadModFactor(szTag, "NormalAccelRate");
		pMod->fNormalDecelRate		= ReadModFactor(szTag, "NormalDecelRate");
		pMod->fMaxWallAccelRate		= ReadModFactor(szTag, "MaxWallAccelRate");
		pMod->fTurnSpeedLossPercent	= ReadModFactor(szTag, "TurnSpeedLossPercent");
		m_Mods.push_back(pMod);
	}

	for (int i = 0; i < 256; i++)
	{
		sprintf(szTag, "CycleColor%d", i);
		if (!m_buteMgr.Exist(szTag)) break;

		LIGHTCYCLE_COLOR* pColor = debug_new(LIGHTCYCLE_COLOR);
		memset(pColor, 0, sizeof(*pColor));
		pColor->nId = (uint8)i;
		ReadString(szTag, "Name", pColor->szName, sizeof(pColor->szName));
		ReadString(szTag, "ModelFile", pColor->szModelFile, sizeof(pColor->szModelFile));

		char szKey[32];
		for (int n = 0; n < LIGHTCYCLE_MAX_SKINS; n++)
		{
			sprintf(szKey, "Skin%d", n);
			if (!m_buteMgr.Exist(szTag, szKey)) break;
			m_buteMgr.GetString(szTag, szKey, "", pColor->szSkins[n], LIGHTCYCLE_MAX_PATH);
			pColor->nNumSkins++;
		}
		for (int n = 0; n < LIGHTCYCLE_MAX_RENDERSTYLES; n++)
		{
			sprintf(szKey, "RenderStyle%d", n);
			if (!m_buteMgr.Exist(szTag, szKey)) break;
			m_buteMgr.GetString(szTag, szKey, "", pColor->szRenderStyles[n], LIGHTCYCLE_MAX_PATH);
			pColor->nNumRenderStyles++;
		}
		for (int n = 0; n < LIGHTCYCLE_MAX_DEATHFX; n++)
		{
			sprintf(szKey, "DeathFX%d", n);
			if (!m_buteMgr.Exist(szTag, szKey)) break;
			m_buteMgr.GetString(szTag, szKey, "", pColor->szDeathFX[n], LIGHTCYCLE_MAX_NAME);
			pColor->nNumDeathFX++;
		}

		pColor->nRed	= (uint8)Clamp((int)ReadFloat(szTag, "Red"), 0, 255);
		pColor->nGreen	= (uint8)Clamp((int)ReadFloat(szTag, "Green"), 0, 255);
		pColor->nBlue	= (uint8)Clamp((int)ReadFloat(szTag, "Blue"), 0, 255);
		ReadString(szTag, "IntroFX", pColor->szIntroFX, sizeof(pColor->szIntroFX));
		m_buteMgr.GetString(szTag, "RiderFX", "", pColor->szRiderFX, sizeof(pColor->szRiderFX));
		pColor->nCycleDialog	= (int)ReadFloat(szTag, "CycleDialog");
		pColor->nCycleMod		= (int)ReadFloat(szTag, "CycleMod");
		pColor->nCycleType		= (int)ReadFloat(szTag, "CycleType");
		ReadString(szTag, "HUDLivesIconTex", pColor->szHUDLivesIconTex, sizeof(pColor->szHUDLivesIconTex));
		ReadString(szTag, "HUDRosterIconTex", pColor->szHUDRosterIconTex, sizeof(pColor->szHUDRosterIconTex));
		pColor->bValidAIToSpawn = m_buteMgr.Exist(szTag, "ValidAIToSpawn") && m_buteMgr.GetBool(szTag, "ValidAIToSpawn");
		m_Colors.push_back(pColor);
	}

	ReadDialogs();
	ReadGameValues();
	ReadTextIds();

	if (getenv("LT_DEBUG_LIGHTCYCLE"))
	{
		const LIGHTCYCLE_COLOR* pBlue = GetColor("LightCycleBlue");
		LIGHTCYCLE_SPEEDS speeds;
		g_pLTBase->CPrint("LTCYCLE butes: %d types, %d mods, %d colors, %d missing keys", (int)m_Types.size(),
			(int)m_Mods.size(), (int)m_Colors.size(), m_nMissingKeys);
		if (pBlue && GetSpeeds(pBlue, speeds))
		{
			g_pLTBase->CPrint("LTCYCLE butes: LightCycleBlue base=%.0f min=%.0f manual=%.0f turn loss=%.2f trail=%.0f",
				speeds.fBaseSpeed, speeds.fMinSpeed, speeds.fMaxManualSpeedAdd, speeds.fTurnSpeedLossPercent,
				GetType(pBlue->nCycleType)->fMaxTrailLength);
		}
	}

	return LTTRUE;
}

// Retail reads each kind as "<Kind>0", "<Kind>1"... and stops at the first missing number
// (OBJECT.LTO 0x10026d70). The line names are keys of [Sounds], whose first value is the dialogue sound id.
void CLightCycleButeMgr::ReadDialogs()
{
	static const char* s_aKindNames[kLCDialog_Count] =
	{
		"AIStart", "AICrash", "AISpeedBoost", "PlayerCrash", "PlayerSpeedBoost", "StartWallFollow",
		"WallFollowingPlayerInSight", "WallFollowPlayerClose", "JustPassedPlayer", "HuntingPlayer",
		"LostPlayerStillChasing", "LostPlayer", "Stuck", "GoingBetweenWalls", "PlayerTurnsAway",
		"PlayerCloseBehind", "PlayerCloseInFront"
	};

	const char* szParams = "CycleDialogParams";
	CARange rDefault(15.0, 30.0);
	CARange rInterval = m_buteMgr.GetRange(szParams, "TimeRangeBetweenCycleDialog", rDefault);
	m_DialogParams.fMinInterval = (float)rInterval.GetMin();
	m_DialogParams.fMaxInterval = (float)rInterval.GetMax();
	m_DialogParams.bLocalToPlayer = m_buteMgr.GetBool(szParams, "SoundLocalToPlayer", true);
	m_DialogParams.bPriorityWithDist = m_buteMgr.GetBool(szParams, "ModifyPriorityWithDist", false);
	m_DialogParams.fMaxDist = ReadFloat(szParams, "MaxDist");
	m_DialogParams.fSoundRadius = ReadFloat(szParams, "SoundRadius");

	char szTag[32];
	char szKey[64];
	char szLine[64];
	for (int i = 0; ; i++)
	{
		sprintf(szTag, "CycleDialog%d", i);
		if (!m_buteMgr.Exist(szTag)) break;
		LIGHTCYCLE_DIALOG* pDialog = debug_new(LIGHTCYCLE_DIALOG);
		for (int k = 0; k < kLCDialog_Count; k++)
		{
			LIGHTCYCLE_DIALOG_KIND& kind = pDialog->kinds[k];
			sprintf(szKey, "%sPriority", s_aKindNames[k]);
			// Retail default priority: 1.0. The CycleDialog sets give it only for the kinds with lines.
			kind.fPriority = m_buteMgr.Exist(szTag, szKey) ? ReadFloat(szTag, szKey) : 1.0f;
			for (int n = 0; ; n++)
			{
				sprintf(szKey, "%s%d", s_aKindNames[k], n);
				if (!m_buteMgr.Exist(szTag, szKey)) break;
				m_buteMgr.GetString(szTag, szKey, "", szLine, sizeof(szLine));
				if (!m_buteMgr.Exist("Sounds", szLine))
				{
					g_pLTBase->CPrint("LightCycleButeMgr: [%s] %s names %s, which [Sounds] does not have. The line is skipped.",
						szTag, szKey, szLine);
					m_nMissingKeys++;
					continue;
				}
				CARange rIds = m_buteMgr.GetRange("Sounds", szLine, rDefault);
				kind.sounds.push_back((uint32)rIds.GetMin());
			}
		}
		m_Dialogs.push_back(pDialog);
	}
}

const LIGHTCYCLE_DIALOG* CLightCycleButeMgr::GetDialog(int nId) const
{
	if (nId < 0 || nId >= (int)m_Dialogs.size()) return NULL;
	return m_Dialogs[nId];
}

const LIGHTCYCLE_COLOR* CLightCycleButeMgr::GetColor(const char* szName) const
{
	if (!szName) return NULL;
	for (uint32 i = 0; i < m_Colors.size(); i++)
	{
		if (stricmp(m_Colors[i]->szName, szName) == 0)
		{
			return m_Colors[i];
		}
	}
	return NULL;
}

const LIGHTCYCLE_COLOR* CLightCycleButeMgr::GetColor(uint8 nId) const
{
	return nId < m_Colors.size() ? m_Colors[nId] : NULL;
}

const LIGHTCYCLE_TYPE* CLightCycleButeMgr::GetType(int nId) const
{
	return (nId >= 0 && nId < (int)m_Types.size()) ? m_Types[nId] : NULL;
}

const LIGHTCYCLE_MOD* CLightCycleButeMgr::GetMod(int nId) const
{
	return (nId >= 0 && nId < (int)m_Mods.size()) ? m_Mods[nId] : NULL;
}

bool CLightCycleButeMgr::GetSpeeds(const LIGHTCYCLE_COLOR* pColor, LIGHTCYCLE_SPEEDS& speeds) const
{
	const LIGHTCYCLE_TYPE* pType = pColor ? GetType(pColor->nCycleType) : NULL;
	const LIGHTCYCLE_MOD* pMod = pColor ? GetMod(m_bColorMods ? pColor->nCycleMod : LIGHTCYCLE_CAMPAIGN_MOD) : NULL;
	if (!pType || !pMod)
	{
		g_pLTBase->CPrint("LightCycleButeMgr: the color %s names a missing cycle type or mod.", pColor ? pColor->szName : "(none)");
		return false;
	}

	speeds.fBaseSpeed			= pType->fBaseSpeed * pMod->fBaseSpeed * m_fSpeedScalar;
	speeds.fMinSpeed			= pType->fMinSpeed * pMod->fMinSpeed * m_fSpeedScalar;
	speeds.fMaxManualSpeedAdd	= pType->fMaxManualSpeedAdd * pMod->fMaxManualSpeedAdd;
	speeds.fMaxExternalSpeedAdd	= pType->fMaxExternalSpeedAdd * pMod->fMaxExternalSpeedAdd;
	speeds.fMaxTurboSpeed		= pType->fMaxTurboSpeed * pMod->fMaxTurboSpeed * m_fSpeedScalar;
	speeds.fTurboAccelRate		= pType->fTurboAccelRate * pMod->fTurboAccelRate;
	speeds.fBrakeDecelRate		= pType->fBrakeDecelRate * pMod->fBrakeDecelRate;
	speeds.fNormalAccelRate		= pType->fNormalAccelRate * pMod->fNormalAccelRate;
	speeds.fNormalDecelRate		= pType->fNormalDecelRate * pMod->fNormalDecelRate;
	speeds.fMaxWallAccelRate	= pType->fMaxWallAccelRate * pMod->fMaxWallAccelRate;
	speeds.fTurnSpeedLossPercent = pType->fTurnSpeedLossPercent * pMod->fTurnSpeedLossPercent;
	speeds.fMaxWallDist			= pType->fMaxWallDist;
	return true;
}

void CLightCycleButeMgr::ReadTextIds()
{
	static const char* const s_aszKinds[kLCText_Count] =
	{
		"ActivateGrabFromCyclist", "ActivateGrabFromSelf", "ActivateGrabFromFloor", "ActivateForceUse",
		"ActivateTrailReset", "ActivateTurboCurse", "AnnouncePowerupGrab", "AnnounceWallReset",
		"AnnounceTurboCurse", "DerezzLocalCyclist", "DerezzGenericCyclist", "AcquireTurboCurse",
		"AcquireMissileBlaster", "AcquireWallReset", "AcquirePowerupGrab", "AcquireWallSpike",
		"AcquireTurboBoost", "AcquireWallExtender", "AcquireShieldBreak", "AcquireForceUse",
		"ActivateShieldBreak", "ActivateTurboBoost", "ActivateMissileBlaster", "ActivateWallSpike",
		"ActivateWallExtender",
	};
	for (int k = 0; k < kLCText_Count; k++)
	{
		m_TextIds[k].clear();
		for (int i = 0; ; i++)
		{
			char szKey[64];
			sprintf(szKey, "%s%d", s_aszKinds[k], i);
			if (!m_buteMgr.Exist("TextIds", szKey)) break;
			m_TextIds[k].push_back(m_buteMgr.GetInt("TextIds", szKey));
		}
	}
}

int CLightCycleButeMgr::GetTextId(ELightCycleTextKind eKind) const
{
	if (eKind >= kLCText_Count || m_TextIds[eKind].empty()) return 0;
	return m_TextIds[eKind][GetRandom(0, (int)m_TextIds[eKind].size() - 1)];
}

void CLightCycleButeMgr::ReadGameValues()
{
	char szKey[32];
	for (int i = 0; i < LIGHTCYCLE_NUM_GAME_VALUES; i++)
	{
		sprintf(szKey, "Value%d", i);
		m_aGameSpeedScalars[i] = ReadFloat("GameSpeedScalars", szKey);
		m_aTrailLengthValues[i] = ReadFloat("TrailLengthValues", szKey);
	}

	char szTag[32];
	for (int i = 0; ; i++)
	{
		sprintf(szTag, "Shade%d", i);
		if (!m_buteMgr.Exist(szTag)) break;
		LIGHTCYCLE_SHADE shade;
		shade.nNameId = (int)ReadFloat(szTag, "NameId");
		shade.nLockedNameId = (int)ReadFloat(szTag, "LockedNameId");
		ReadString(szTag, "Regular", shade.szRegular, sizeof(shade.szRegular));
		ReadString(szTag, "Super", shade.szSuper, sizeof(shade.szSuper));
		m_Shades.push_back(shade);
	}
}

float CLightCycleButeMgr::GetGameSpeedScalar(int nId) const
{
	if (nId < 0 || nId >= LIGHTCYCLE_NUM_GAME_VALUES)
	{
		g_pLTBase->CPrint("LightCycleButeMgr: game speed %d does not exist. The scalar is 1.", nId);
		return 1.0f;
	}
	return m_aGameSpeedScalars[nId];
}

float CLightCycleButeMgr::GetTrailLengthValue(int nId) const
{
	if (nId < 0 || nId >= LIGHTCYCLE_NUM_GAME_VALUES)
	{
		g_pLTBase->CPrint("LightCycleButeMgr: trail length %d does not exist. The cycle type gives the length.", nId);
		return 0.0f;
	}
	return m_aTrailLengthValues[nId];
}

float CLightCycleButeMgr::GetMaxTrailLength(const LIGHTCYCLE_TYPE* pType) const
{
	if (m_fTrailLength > 0.0f) return m_fTrailLength;
	return pType ? pType->fMaxTrailLength : 0.0f;
}

const LIGHTCYCLE_SHADE* CLightCycleButeMgr::GetShade(int nIndex) const
{
	if (nIndex < 0 || nIndex >= (int)m_Shades.size()) return NULL;
	return &m_Shades[nIndex];
}
