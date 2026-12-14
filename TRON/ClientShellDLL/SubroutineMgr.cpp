// ----------------------------------------------------------------------- //
//
// MODULE  : SubroutineMgr.cpp
//
// PURPOSE : Attribute file manager for but-related subroutine info
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

// TODO
// Set up code to create a concatenated string detailing everything about a subroutine.
// to be used in the popup box
// load and save code.


#include "Stdafx.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include "SubroutineMgr.h"
#include "ScreenSubroutines.h"
#include "ScreenRatings.h"
#include "InterfaceMgr.h"
#include "TRONPlayerStats.h"
#include "UtilitySubroutines.h"
#include "TronMissionButeMgr.h"
#include "VersionMgr.h"
#include "GameClientShell.h"
#include "MissionMgr.h"
#include "HUDMgr.h"
#include "TronHUDMgr.h"
#include "ClientSoundMgr.h"
#include "RetailStrings.h"
#include "RatingMgr.h"
#include "ClientUtilities.h"

#define SUBROUTINE_TAG				"Subroutine"

#define SUBROUTINE_NAME				"Name"
#define SUBROUTINE_NAME_ID			"NameId"
#define SUBROUTINE_DESC				"DescriptionId"
#define SUBROUTINE_SPRITE			"Sprite"
#define SUBROUTINE_ICON_MODEL		"IconModel"
#define SUBROUTINE_ICON_SKIN		"IconSkin"
#define SUBROUTINE_CURSOR_FX		"CursorFX"
#define SUBROUTINE_FUNCTION			"Function"

// defense-specific fields
#define SUBROUTINE_DEFLECTION		"Deflection"
#define SUBROUTINE_ANTIVIRUS		"Antivirus"
#define SUBROUTINE_ARMORPIECE		"ArmorPiece"

// utility-specific fields
#define SUBROUTINE_CONTINUOUS_DRAIN "ContinuousDrain"
#define SUBROUTINE_BURST_DRAIN		"BurstDrain"

#define PROCEDURAL_TAG				"Procedural"

#define PROCEDURAL_NAME				"Name"
#define PROCEDURAL_NAME_ID			"NameId"
#define PROCEDURAL_DESC				"DescriptionId"
#define PROCEDURAL_EFFECT			"Effect" // corresponds to subroutine "Status"
#define PROCEDURAL_TIME				"Time" // seconds to work
#define PROCEDURAL_SLOT				"Slot" // which of the 5 empty spots does it go in?
#define PROCEDURAL_INTROFX			"IntroFX"
#define PROCEDURAL_COMPLETION		"CompletionId" // string to use when procedural is done

#define PROCEDURAL_RADIUS			"Radius"
#define PROCEDURAL_CENTERPOS		"CenterPos"

#define PROCEDURAL_IDLESKIN			"IdleSkin"
#define PROCEDURAL_WORKSKIN			"WorkSkin"
#define PROCEDURAL_CONDITIONSKIN	"ConditionSkin"
#define PROCEDURAL_PROGRESSSKIN		"ProgressSkin"

#define PRIMITIVE_TAG				"Primitive"
#define PRIMITIVE_NAME				"Name"
#define PRIMITIVE_NAME_ID			"NameId"
           
CSubroutineMgr* g_pSubroutineMgr = LTNULL;

static char s_aTagName[30];
static char s_aAttName[30];

char * szRingTex[] =
{
	"Interface\\Subroutines\\Sprtex\\sub_optring_alpha.dtx",
	"Interface\\Subroutines\\Sprtex\\sub_optring_beta.dtx",
	"Interface\\Subroutines\\Sprtex\\sub_optring_gold.dtx",
};

// Default constructors
TronSubroutine::TronSubroutine()
{
	szName[0]		= 0;
	nNameId			= 0;
	nDescriptionId	= 0;
	nBuildDescriptionId[0] = nBuildDescriptionId[1] = nBuildDescriptionId[2] = 0;
	szSprite[0]		= 0;
	szIconModel[0]	= 0;
	szIconSkin[0]	= 0;
	szHUDIcon[0]	= 0;
	szCursorFX[0]	= 0;

	eFunction		= FUNCTION_COMBAT;

	// Defensive-only fields
	memset(nDeflection, 0, sizeof(nDeflection));
	memset(nAntivirus, 0, sizeof(nAntivirus));
	nArmorPiece		= -1;
	szArmorTex[0]	= 0;
	szCorruptTex[0]	= 0;

	// Utility-only fields
	fContinuousEnergyDrain = 0.0f;
	fBurstEnergyDrain = 0.0f;
}

PlayerSubroutine::PlayerSubroutine()
{
	pTronSubroutine = LTNULL;
	eVersion		= VERSION_ALPHA;
	nSlot			= -1;
	nTempSlot		= -1;
	fPercentCorrupt = 0.0f;
	fPercentDone	= 0.0f;
	eState			= SUBSTATE_OKAY;
	bWorking		= false;
	nCorruptCells	= 0;
	fCellTimer		= 0.0f;
	nSpreadDir		= 0;

	// field for utility subroutine
	// TODO set this back to false when we have the mechanism for activating!
	bActive			= true;

	// hack for base code
	bPrevious		= false;
	bNext			= false;
}

Procedural::Procedural()
{
	szName[0]		= 0;
	nNameId			= 0;
	nDescriptionId	= 0;
	nCompletionId	= 0;
	nVerbId			= 0;
	szIndicatorIcon[0] = 0;
	iProcSlot		= 0;
	bPlayerHasThis	= false;
	vTime.Init(1.0f, 1.0f, 1.0f);
	vAdditionalTime.Init(0.0f, 0.0f, 0.0f);
	szIntroFX[0]	= 0;
	szWorkSound[0]	= 0;

	CenterPos.x		= 320;
	CenterPos.y		= 240;
	iRadius			= 16;

	szIdleSkin[0]		= 0;
	szWorkSkin[0]		= 0;
	szConditionSkin[0]	= 0;
	szProgressSkin[0]	= 0;

	eAffectState	= SUBSTATE_OKAY;
	pSub			= LTNULL;
}

float Procedural::GetTimeRequired() const
{
	return InterpolateRating<float>(Rating_Processor, vTime.x, vTime.y, vTime.z);
}

float Procedural::GetAdditionalTime() const
{
	return InterpolateRating<float>(Rating_Processor, vAdditionalTime.x, vAdditionalTime.y, vAdditionalTime.z);
}

Primitive::Primitive()
{
	szName[0]		= 0;
	nNameId			= 0;
	bPlayerHasThis	= false;
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CSubroutineMgr::CSubroutineMgr()
{
	m_SystemMemoryArray = LTNULL;
	m_eSaveDataState = eSaveDataStateNone;
	m_fLastUpdateTime = 0.0f;
	for (int i = 0; i < 4; ++i)
		m_afSpreadTime[i] = 1.0f;
	memset(m_abSlotDone, 0, sizeof(m_abSlotDone));
}

CSubroutineMgr::~CSubroutineMgr()
{
	Term();
}



// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::Init()
//
//	PURPOSE:	Init mgr
//
// ----------------------------------------------------------------------- //

// The retail data gives a percent for each version: <alpha, beta, gold>.
static void ReadVersionPercents(CButeMgr& bute, const char* szTag, const char* szAtt, uint8 aPercents[3])
{
	CAVector vDefault(0.0f, 0.0f, 0.0f);
	CAVector vValues = bute.GetVector(szTag, szAtt, vDefault);
	const float afValues[3] = { (float)vValues.Geti(), (float)vValues.Getj(), (float)vValues.Getk() };
	for (int i = 0; i < 3; i++)
	{
		if (afValues[i] < 0.0f || afValues[i] > 100.0f)
		{
			g_pLTClient->CPrint("SubroutineMgr: %s %s value %.1f is out of 0..100, 0 is used.", szTag, szAtt, afValues[i]);
			aPercents[i] = 0;
			continue;
		}
		aPercents[i] = (uint8)(afValues[i] + 0.5f);
	}
}

LTBOOL CSubroutineMgr::Init(const char* szAttributeFile)
{
	int iTemp;
	float fTemp;

	if (g_pSubroutineMgr)
		return LTFALSE;

	// Set up global pointer...
	g_pSubroutineMgr = this;

	m_PlayerSubroutineArray.clear();
	m_SubroutineArray.clear();
	m_ProceduralArray.clear();
	m_PrimitiveArray.clear();

    if (!szAttributeFile) return LTFALSE;
    if (!Parse(szAttributeFile))
	{
		// If you broke on this assert,
		// you need to grab "attributes/subroutines.txt" out of SourceSafe
		ASSERT(LTFALSE);
		return LTFALSE;
	}


	// Read in all of the Subroutine descriptions
	uint16 nNumSubroutines = 0;

	while (nNumSubroutines < 100)
	{
		sprintf(s_aTagName, "%s%d", SUBROUTINE_TAG, nNumSubroutines);
		if (m_buteMgr.Exist(s_aTagName))
		{
			TronSubroutine* pNew = debug_new(TronSubroutine);
			m_buteMgr.GetString(s_aTagName, SUBROUTINE_NAME, "", pNew->szName, sizeof(pNew->szName));
			ReadWeaponValues(s_aTagName, pNew->szName);
			pNew->nNameId = (uint16)m_buteMgr.GetInt(s_aTagName, SUBROUTINE_NAME_ID, 0);
			pNew->nDescriptionId = (uint16)m_buteMgr.GetInt(s_aTagName, SUBROUTINE_DESC, 0);
			pNew->nBuildDescriptionId[VERSION_ALPHA] = (uint16)m_buteMgr.GetInt(s_aTagName, "DescriptionAlpha", 0);
			pNew->nBuildDescriptionId[VERSION_BETA] = (uint16)m_buteMgr.GetInt(s_aTagName, "DescriptionBeta", 0);
			pNew->nBuildDescriptionId[VERSION_GOLD] = (uint16)m_buteMgr.GetInt(s_aTagName, "DescriptionGold", 0);
			m_buteMgr.GetString(s_aTagName, SUBROUTINE_SPRITE, "", pNew->szSprite, sizeof(pNew->szSprite));
			m_buteMgr.GetString(s_aTagName, SUBROUTINE_ICON_MODEL, "", pNew->szIconModel, sizeof(pNew->szIconModel));
			m_buteMgr.GetString(s_aTagName, SUBROUTINE_ICON_SKIN, "", pNew->szIconSkin, sizeof(pNew->szIconSkin));
			m_buteMgr.GetString(s_aTagName, "HUDIcon", "", pNew->szHUDIcon, sizeof(pNew->szHUDIcon));
			m_buteMgr.GetString(s_aTagName, SUBROUTINE_CURSOR_FX, "", pNew->szCursorFX, sizeof(pNew->szCursorFX));

			// Combat/defense/util/Unusable
			iTemp = m_buteMgr.GetInt(s_aTagName, SUBROUTINE_FUNCTION, 0);
			if (iTemp >= (int)FUNCTION_COMBAT && iTemp < (int)FUNCTION_LAST)
				pNew->eFunction = (SubFunction)iTemp;

			// Defense-specific fields
			if (pNew->eFunction == FUNCTION_DEFENSE)
			{
				ReadVersionPercents(m_buteMgr, s_aTagName, SUBROUTINE_DEFLECTION, pNew->nDeflection);
				ReadVersionPercents(m_buteMgr, s_aTagName, SUBROUTINE_ANTIVIRUS, pNew->nAntivirus);

				iTemp = m_buteMgr.GetInt(s_aTagName, SUBROUTINE_ARMORPIECE, 0);
				if (iTemp >= 0 && iTemp <= 100)
					pNew->nArmorPiece = (uint8)iTemp;
				m_buteMgr.GetString(s_aTagName, "ArmorTex", "", pNew->szArmorTex, sizeof(pNew->szArmorTex));
				m_buteMgr.GetString(s_aTagName, "CorruptTex", "", pNew->szCorruptTex, sizeof(pNew->szCorruptTex));
			}
			else if (pNew->eFunction == FUNCTION_UTILITY)
			{
				fTemp = m_buteMgr.GetFloat(s_aTagName, SUBROUTINE_CONTINUOUS_DRAIN, 0.0f);
				if (fTemp >= 0.0f && fTemp < 100.0f)
					pNew->fContinuousEnergyDrain = fTemp;

				fTemp = m_buteMgr.GetFloat(s_aTagName, SUBROUTINE_BURST_DRAIN, 0.0f);
				if (fTemp >= 0.0f && fTemp < 100.0f)
					pNew->fBurstEnergyDrain = fTemp;
			}

			m_SubroutineArray.push_back(pNew);

		}
		nNumSubroutines++;
	}
	uint16 nNumProcedurals = 0;
	sprintf(s_aTagName, "%s0", PROCEDURAL_TAG);
	while (m_buteMgr.Exist(s_aTagName))
	{
		Procedural* pNew = debug_new(Procedural);

		m_buteMgr.GetString(s_aTagName, PROCEDURAL_NAME, "", pNew->szName, sizeof(pNew->szName));
		pNew->nNameId = (uint16)m_buteMgr.GetInt(s_aTagName, PROCEDURAL_NAME_ID, 0);
		pNew->nDescriptionId = (uint16)m_buteMgr.GetInt(s_aTagName, PROCEDURAL_DESC, 0);
		pNew->nCompletionId = (uint16)m_buteMgr.GetInt(s_aTagName, PROCEDURAL_COMPLETION, 0);
		pNew->nVerbId = (uint16)m_buteMgr.GetInt(s_aTagName, "VerbId", 0);
		m_buteMgr.GetString(s_aTagName, "IndicatorIcon", "", pNew->szIndicatorIcon, sizeof(pNew->szIndicatorIcon));
		m_buteMgr.GetString(s_aTagName, PROCEDURAL_INTROFX, "", pNew->szIntroFX, sizeof(pNew->szIntroFX));
		m_buteMgr.GetString(s_aTagName, "WorkSound", "", pNew->szWorkSound, sizeof(pNew->szWorkSound));

		CPoint pos = m_buteMgr.GetPoint(s_aTagName, PROCEDURAL_CENTERPOS);
		pNew->CenterPos.x = pos.x;
		pNew->CenterPos.y = pos.y;

		pNew->iRadius = (uint16)m_buteMgr.GetInt(s_aTagName, PROCEDURAL_RADIUS, 16);

		m_buteMgr.GetString(s_aTagName, PROCEDURAL_IDLESKIN,		"", pNew->szIdleSkin,		sizeof(pNew->szIdleSkin));
		m_buteMgr.GetString(s_aTagName, PROCEDURAL_WORKSKIN,		"", pNew->szWorkSkin,		sizeof(pNew->szWorkSkin));
		m_buteMgr.GetString(s_aTagName, PROCEDURAL_CONDITIONSKIN,	"", pNew->szConditionSkin,	sizeof(pNew->szConditionSkin));
		m_buteMgr.GetString(s_aTagName, PROCEDURAL_PROGRESSSKIN,	"", pNew->szProgressSkin,	sizeof(pNew->szProgressSkin));
		
		// What kind of sub does it work on
		iTemp = m_buteMgr.GetInt(s_aTagName, PROCEDURAL_EFFECT, 0);
		if (iTemp >= (int)SUBSTATE_OKAY && iTemp < (int)SUBSTATE_LAST)
			pNew->eAffectState = (SubState)iTemp;

		// Retail Time is <lowest rating, highest rating, surge>, by the processor rating.
		CAVector vTime = m_buteMgr.GetVector(s_aTagName, PROCEDURAL_TIME, CAVector(1.0f, 1.0f, 1.0f));
		if (vTime.Geti() >= 1.0 && vTime.Geti() < 10000.0)
			pNew->vTime.Init((float)vTime.Geti(), (float)vTime.Getj(), (float)vTime.Getk());
		else
			g_pLTClient->CPrint("CSubroutineMgr: procedural %s has no valid Time. It takes %.0f s.", pNew->szName, pNew->vTime.x);

		if (m_buteMgr.Exist(s_aTagName, "AdditionalTimeRequired"))
		{
			CAVector vAdditional = m_buteMgr.GetVector(s_aTagName, "AdditionalTimeRequired");
			pNew->vAdditionalTime.Init((float)vAdditional.Geti(), (float)vAdditional.Getj(), (float)vAdditional.Getk());
		}

		// Slot on the sub screen
		iTemp = m_buteMgr.GetInt(s_aTagName, PROCEDURAL_SLOT, 1);
		if (iTemp >= 1 && iTemp <= 5)
			pNew->iProcSlot = iTemp;

		m_ProceduralArray.push_back(pNew);

		nNumProcedurals++;
		sprintf(s_aTagName, "%s%d", PROCEDURAL_TAG, nNumProcedurals);
	}

	if (m_buteMgr.Exist("Corruption", "SpreadTime"))
	{
		CRect rcSpread = m_buteMgr.GetRect("Corruption", "SpreadTime");
		m_afSpreadTime[GD_EASY] = (float)rcSpread.left;
		m_afSpreadTime[GD_NORMAL] = (float)rcSpread.top;
		m_afSpreadTime[GD_HARD] = (float)rcSpread.right;
		m_afSpreadTime[GD_VERYHARD] = (float)rcSpread.bottom;
	}
	else
	{
		g_pLTClient->CPrint("CSubroutineMgr: no [Corruption] SpreadTime. Corruption grows one cell each second.");
	}

	// Read all the primitives available
	uint16 nNumPrimitives = 0;
	sprintf(s_aTagName, "%s0", PRIMITIVE_TAG);
	while (m_buteMgr.Exist(s_aTagName))
	{
		Primitive * pNewPrim = debug_new(Primitive);

		m_buteMgr.GetString(s_aTagName, PRIMITIVE_NAME, "", pNewPrim->szName, sizeof(pNewPrim->szName));
		pNewPrim->nNameId = (uint16)m_buteMgr.GetInt(s_aTagName, PRIMITIVE_NAME_ID, 0);

		m_PrimitiveArray.push_back(pNewPrim);
		nNumPrimitives++;
		sprintf(s_aTagName, "%s%d", PRIMITIVE_TAG, nNumPrimitives);
	}

	// clean up memory used for parsing the bute file
	m_buteMgr.Term();
	return LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::Term()
//
//	PURPOSE:	Clean up.
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::Term()
{
    g_pSubroutineMgr = LTNULL;
	CleanArrays();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::Pause()
//
//	PURPOSE:	Note the pausing and unpausing of the game.
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::Pause(LTBOOL bPause)
{
	m_bPause = bPause;
	if (!m_bPause)
	{
		m_fLastUpdateTime = g_pLTClient->GetTime();
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::Update()
//
//	PURPOSE:	Note the passage of time when the game is not paused
//				Advance the progress on any active procedurals and handle
//				completion of any procedural events
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::Update()
{
	if (m_bPause)
		return;

	m_bProceduralActive = false;

	float fNow = g_pLTClient->GetTime();

	// advance any timers.
	float fDeltaTime = fNow - m_fLastUpdateTime;
	m_fLastUpdateTime = fNow;

	ProceduralArray::iterator iter = m_ProceduralArray.begin();
	while (iter != m_ProceduralArray.end())
	{
		Procedural *pProc = *iter;
		if (pProc->bPlayerHasThis)
		{
			PlayerSubroutine * pSub = pProc->pSub;
			if (pSub)
			{
				m_bProceduralActive = true;
				// Retail (100928a0) does not scale the time by the Jet version.
				float fTime = pProc->GetTimeRequired() + pProc->GetAdditionalTime() * GetCorruptionFactor(pSub);
				pSub->fPercentDone += fDeltaTime / fTime;

				if (pSub->fPercentDone >= 1.0f)
				{
					ProceduralFinished(pProc);
				}
			}
		}
		iter++;
	}
	if (m_bProceduralActive)
	{
		g_pHUDMgr->QueueUpdate(kHUDProcedurals);
	}
	UpdateCorruption(fDeltaTime);
	// TODO subtract any energy for continuously draining subroutines
	// TODO write a function for burst-style energy drainage
}

// Retail 10094fd0: seconds per corruption cell at the game difficulty, at least 1.
float CSubroutineMgr::GetCellTime() const
{
	int nDifficulty = (int)g_pGameClientShell->GetDifficulty();
	if (nDifficulty < 0 || nDifficulty > 3)
		nDifficulty = 0;
	return LTMAX(m_afSpreadTime[nDifficulty], 1.0f);
}

// Retail 10094780: the corrupt part of a subroutine, 0 to 1. The cell that grows counts in part.
float CSubroutineMgr::GetCorruptionFactor(const PlayerSubroutine *pSub) const
{
	if (!pSub || pSub->nCorruptCells <= 0)
		return 0.0f;
	int nMax = GetMaxCells(pSub->eVersion);
	if (pSub->nCorruptCells >= nMax)
		return 1.0f;
	float fCellTime = GetCellTime();
	return ((float)pSub->nCorruptCells + (fCellTime - pSub->fCellTimer) / fCellTime) / (float)nMax;
}

// Retail 10093160: the installed subroutine that covers this memory slot. An Alpha takes
// three slots, a Beta two and a Gold one.
PlayerSubroutine* CSubroutineMgr::FindSubroutineAtSlot(int nSlot) const
{
	for (PlayerSubroutine *pSub : m_PlayerSubroutineArray)
	{
		if (pSub->nSlot < 0 || pSub->nSlot >= kMemorySlots)
			continue;
		for (int i = 0; i < GetSlotCount(pSub->eVersion); ++i)
		{
			if ((pSub->nSlot + i) % kMemorySlots == nSlot)
				return pSub;
		}
	}
	return LTNULL;
}

// Retail 10092a6f: a corrupt installed subroutine that no procedural works on grows one cell
// each cell time. When it is full, it infects the subroutines next to it.
void CSubroutineMgr::UpdateCorruption(float fDeltaTime)
{
	memset(m_abSlotDone, 0, sizeof(m_abSlotDone));
	for (uint32 i = 0; i < m_PlayerSubroutineArray.size(); ++i)
	{
		PlayerSubroutine *pSub = m_PlayerSubroutineArray[i];
		if (pSub->nSlot < 0 || pSub->nSlot >= kMemorySlots || pSub->eState != SUBSTATE_CORRUPT ||
			pSub->bWorking || m_abSlotDone[pSub->nSlot])
			continue;

		int nMax = GetMaxCells(pSub->eVersion);
		if (pSub->nCorruptCells < nMax)
		{
			pSub->fCellTimer -= fDeltaTime;
			if (pSub->fCellTimer <= 0.0f)
			{
				++pSub->nCorruptCells;
				pSub->fCellTimer += GetCellTime();
			}
		}
		if (pSub->nCorruptCells >= nMax)
		{
			InfectSlot((pSub->nSlot + GetSlotCount(pSub->eVersion)) % kMemorySlots, 3, pSub);
			InfectSlot((pSub->nSlot + kMemorySlots - 1) % kMemorySlots, 2, pSub);
		}
	}
}

// Retail 10092ec0, from the spread: corrupt the healthy subroutine at this slot.
void CSubroutineMgr::InfectSlot(int nSlot, int nDir, const PlayerSubroutine *pSource)
{
	if (m_abSlotDone[nSlot])
		return;
	m_abSlotDone[nSlot] = true;

	PlayerSubroutine *pSub = FindSubroutineAtSlot(nSlot);
	if (!pSub || pSub->eState != SUBSTATE_OKAY)
		return;
	Procedural *pProc = WhoHookedToSub(pSub);
	if (pProc && pProc->eAffectState == SUBSTATE_CORRUPT)
		return;

	m_abSlotDone[pSub->nSlot] = true;
	pSub->nSpreadDir = nDir;
	pSub->fCellTimer = GetCellTime();
	pSub->nCorruptCells = LTMIN(pSub->nCorruptCells + GetSlotCount(pSub->eVersion), GetMaxCells(pSub->eVersion));
	pSub->eState = SUBSTATE_CORRUPT;

	TronSubroutine *pTron = pSub->pTronSubroutine;
	if (pTron)
	{
		// Retail HUD flags: 0x1080 for a combat subroutine, 4 for a defense one. The retail
		// utility flag 0x80000 has no port HUD item, so the chooser updates.
		if (pTron->eFunction == FUNCTION_COMBAT)
			g_pHUDMgr->QueueUpdate(kHUDWeapons | kHUDChooser);
		else if (pTron->eFunction == FUNCTION_DEFENSE)
			g_pHUDMgr->QueueUpdate(kHUDArmor);
		else if (pTron->eFunction == FUNCTION_UTILITY)
		{
			g_pHUDMgr->QueueUpdate(kHUDChooser);
			// Retail 10093064: the server gets the new corrupt state of the utility.
			UtilitySubroutines::MarkDirty();
		}
	}

	char szTarget[128] = "";
	char szSource[128] = "";
	if (pTron)
		LoadString(pTron->nNameId, szTarget, sizeof(szTarget));
	char szMsg[512] = "";
	if (pSource && pSource->pTronSubroutine)
	{
		LoadString(pSource->pTronSubroutine->nNameId, szSource, sizeof(szSource));
		FormatString(3299, szMsg, sizeof(szMsg), szSource, szTarget);
	}
	else
	{
		FormatString(3298, szMsg, sizeof(szMsg), szTarget);
		g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\corruptedsub.wav");
	}
	TextColorRuns runs;
	g_pChatMsgs->AddMessage(StripTextColorTags(szMsg, runs).c_str());
	g_pLTClient->CPrint("CSubroutineMgr: %s infects %s at slot %d (%d of %d cells).",
		pSource && pSource->pTronSubroutine ? pSource->pTronSubroutine->szName : "a hit by corruption",
		pTron ? pTron->szName : "?", nSlot, pSub->nCorruptCells, GetMaxCells(pSub->eVersion));
}

// Retail 10092df0: the Antivirus percent of each installed viral_shield.
float CSubroutineMgr::GetViralShieldProtection() const
{
	float fProtection = 0.0f;
	for (const PlayerSubroutine *pSub : m_PlayerSubroutineArray)
	{
		const TronSubroutine *pTron = pSub->pTronSubroutine;
		if (pTron && pSub->nSlot >= 0 && pSub->nSlot < kMemorySlots && !stricmp(pTron->szName, "viral_shield"))
			fProtection += (float)pTron->nAntivirus[pSub->eVersion] * 0.01f;
	}
	return fProtection;
}

void CSubroutineMgr::HitByCorruption()
{
	const float fProtection = GetViralShieldProtection();
	if (GetRandom(0.0f, 1.0f) < fProtection)
	{
		g_pLTClient->CPrint("CSubroutineMgr: the viral shield (%.2f) stops a hit by corruption.", fProtection);
		return;
	}

	// The base code and the bad blocks cannot take the corruption.
	int anSectors[kMemorySlots];
	int nSectors = 0;
	for (int nSector = 0; nSector < kMemorySlots; ++nSector)
	{
		const PlayerSubroutine *pSub = FindSubroutineAtSlot(nSector);
		const TronSubroutine *pTron = pSub ? pSub->pTronSubroutine : LTNULL;
		if (pTron && (pTron->eFunction == FUNCTION_BADBLOCK || pTron->eFunction == FUNCTION_BASECODE))
			continue;
		anSectors[nSectors++] = nSector;
	}
	if (nSectors == 0)
		return;

	const int nSector = anSectors[GetRandom(0, nSectors - 1)];
	// Retail calls 10092ec0 with the spread direction 1 for a hit.
	if (FindSubroutineAtSlot(nSector))
	{
		InfectSlot(nSector, 1, LTNULL);
		return;
	}
	if (m_abSlotDone[nSector])
		return;
	m_abSlotDone[nSector] = true;

	TronSubroutine *pBadBlock = GetSubroutine("bad_block");
	if (!pBadBlock)
	{
		g_pLTClient->CPrint("CSubroutineMgr: no bad_block record. The hit by corruption in sector %d has no effect.", nSector);
		return;
	}
	PlayerSubroutine *pPlayerSub = debug_new(PlayerSubroutine);
	pPlayerSub->pTronSubroutine = pBadBlock;
	pPlayerSub->eVersion = VERSION_GOLD;
	pPlayerSub->eState = SUBSTATE_UNUSABLE;
	pPlayerSub->nSlot = nSector;
	m_PlayerSubroutineArray.push_back(pPlayerSub);

	// Retail shows the sector number of the subroutine screen.
	char szMsg[512] = "";
	FormatString(3297, szMsg, sizeof(szMsg), (29 - nSector) % kMemorySlots);
	TextColorRuns runs;
	g_pChatMsgs->AddMessage(StripTextColorTags(szMsg, runs).c_str());
	g_pLTClient->CPrint("CSubroutineMgr: a hit by corruption makes a bad block in sector %d.", nSector);
}

bool CSubroutineMgr::TestInfectInstalled(const char *pszName)
{
	const PlayerSubroutine *pSub = FindInstalledSubroutine(pszName);
	if (!pSub)
		return false;
	m_abSlotDone[pSub->nSlot] = false;
	InfectSlot(pSub->nSlot, 1, LTNULL);
	return pSub->eState == SUBSTATE_CORRUPT;
}

bool CSubroutineMgr::TestDisinfectInstalled(const char *pszName)
{
	PlayerSubroutine *pSub = const_cast<PlayerSubroutine*>(FindInstalledSubroutine(pszName));
	Procedural *pProc = GetProcedural("disinfect");
	if (!pSub || !pProc || pSub->eState != SUBSTATE_CORRUPT)
		return false;
	HookProcToSub(pProc, pSub);
	ProceduralFinished(pProc);
	return pSub->eState == SUBSTATE_OKAY;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::ProceduralFinished()
//
//	PURPOSE:	Handle the specific details of a procedural's completion
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::ProceduralFinished(Procedural * pProc)
{
	PlayerSubroutine * pSub = pProc->pSub;
	g_pLTClient->CPrint("Procedural '%s' finished on subroutine '%s'", pProc->szName,
		pSub->pTronSubroutine ? pSub->pTronSubroutine->szName : "?");
	pSub->bWorking = false;

	// Detach the subroutine from this procedural
	pProc->pSub = LTNULL;

	switch (pProc->eAffectState)
	{
	case SUBSTATE_FOREIGN:			// port
		{
			pSub->eState = SUBSTATE_OKAY;
			// put up a message that this subroutine has been successfully ported
		}
		break;

	case SUBSTATE_CORRUPT:			// disinfect
		{
			pSub->eState = SUBSTATE_OKAY;
			pSub->fPercentCorrupt = 0.0f;
			pSub->nCorruptCells = 0;
			pSub->fCellTimer = 0.0f;
			pSub->nSpreadDir = 0;
			// put up a message that this subroutine has been successfully disinfected
		}
		break;

	case SUBSTATE_UNUSABLE:			// bad block
		{
			g_pLTClient->CPrint("Bad Block Removed\n");
			// REMOVE the subroutine from system memory
			PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
			while (iter != m_PlayerSubroutineArray.end())
			{
				if (*iter == pSub)
				{
					m_PlayerSubroutineArray.erase(iter);
					break;
				}
				++iter;
			}
			// put up a message that this block has been repaired
		}
		break;

	case SUBSTATE_DELETED:			// undeleter
		{
			pSub->eState = SUBSTATE_OKAY;
			// put up a message that this subroutine has been restored
		}
		break;

	case SUBSTATE_OKAY:				// this was a "shredder", and should never happen
	default:
		break;
	}

	ShowProceduralNotice(pProc, pSub);
}

// Retail 10092c40: after a disinfect, the HUD of the subroutine function updates. After each
// procedural, the completion string goes to the pickup messages and actioncomplete.wav plays.
void CSubroutineMgr::ShowProceduralNotice(const Procedural * pProc, const PlayerSubroutine * pSub)
{
	g_pHUDMgr->QueueUpdate(kHUDProcedurals);

	const TronSubroutine * pTron = pSub ? pSub->pTronSubroutine : LTNULL;
	if (pProc->eAffectState == SUBSTATE_CORRUPT && pTron)
	{
		// The retail utility flag 0x80000 has no port HUD item, so the chooser updates.
		if (pTron->eFunction == FUNCTION_COMBAT)
			g_pHUDMgr->QueueUpdate(kHUDWeapons | kHUDChooser);
		else if (pTron->eFunction == FUNCTION_DEFENSE)
			g_pHUDMgr->QueueUpdate(kHUDArmor);
		else if (pTron->eFunction == FUNCTION_UTILITY)
		{
			g_pHUDMgr->QueueUpdate(kHUDChooser);
			// Retail 100a6e30: the server gets the utility state again, now without corruption.
			UtilitySubroutines::MarkDirty();
		}
	}

	char szMsg[512] = "";
	if (pProc->nCompletionId)
	{
		char szName[128] = "";
		if (pTron && !LoadRetailString(pTron->nNameId, szName, sizeof(szName)))
			LoadString(pTron->nNameId, szName, sizeof(szName));
		// The port CRes has 2002 texts with %s for these ids. Retail uses its own CRES.
		FormatRetailText(pProc->nCompletionId, szMsg, sizeof(szMsg), szName);
	}
	if (szMsg[0])
	{
		// Retail 0x1026b72c is the pickup message queue (HUD manager +0x40, 100f2934).
		// The port queue draws one colour, so the colour tags go.
		TextColorRuns runs;
		g_pPickupMsgs->AddMessage(StripTextColorTags(szMsg, runs).c_str(), "");
	}
	else
		g_pLTClient->CPrint("CSubroutineMgr: procedural %s has no completion string %u.", pProc->szName, pProc->nCompletionId);

	g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\actioncomplete.wav");
}

void CSubroutineMgr::CleanArrays()
{
	SubroutineArray::iterator iter = m_SubroutineArray.begin();

	while (iter != m_SubroutineArray.end())
	{
		debug_delete(*iter);
		iter++;
	}

	m_SubroutineArray.clear();

	PlayerSubroutineArray::iterator iter2 = m_PlayerSubroutineArray.begin();

	while (iter2 != m_PlayerSubroutineArray.end())
	{
		debug_delete(*iter2);
		iter2++;
	}

	m_PlayerSubroutineArray.clear();

	ProceduralArray::iterator iter3 = m_ProceduralArray.begin();

	while (iter3 != m_ProceduralArray.end())
	{
		debug_delete(*iter3);
		iter3++;
	}

	m_ProceduralArray.clear();

	PrimitiveArray::iterator iter4 = m_PrimitiveArray.begin();

	while (iter4 != m_PrimitiveArray.end())
	{
		debug_delete(*iter4);
		iter4++;
	}
}

TronSubroutine* CSubroutineMgr::GetSubroutine(const char *pszName)
{
	if (!pszName || !pszName[0]) return LTNULL;
	SubroutineArray::iterator iter = m_SubroutineArray.begin();
	while (iter != m_SubroutineArray.end() && stricmp(pszName,(*iter)->szName) != 0)
	{
		iter++;
	}

	if (iter != m_SubroutineArray.end())
		return (*iter);

	return LTNULL;
}

void CSubroutineMgr::ClearPlayerSubroutines()
{
/*
	// Wipe the array of player subroutines, because the Subroutine Screen is about to spit a new list back
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();

	while (iter != m_PlayerSubroutineArray.end())
	{
		debug_delete(*iter);
		iter++;
	}
*/
	m_PlayerSubroutineArray.clear();
}

void CSubroutineMgr::AddPlayerSubroutine(PlayerSubroutine * pSub)
{
	// assume that all duplicates have been removed
	if (pSub)
		m_PlayerSubroutineArray.push_back(pSub);
}


// Retail 10094245: the player keeps one copy of a subroutine. A foreign copy only replaces a foreign copy.
void CSubroutineMgr::RemoveOwnedCopy(const TronSubroutine *pTemplate, bool bForeign, int &nSlot, SubVersion &eVersion)
{
	for (PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin(); iter != m_PlayerSubroutineArray.end(); ++iter)
	{
		PlayerSubroutine *pOld = *iter;
		if (pOld->pTronSubroutine != pTemplate || (pOld->eState == SUBSTATE_FOREIGN) != bForeign)
			continue;

		if (Procedural *pProc = WhoHookedToSub(pOld))
			pProc->pSub = LTNULL;
		if (pOld->nSlot >= 0 && pOld->nSlot < 100)
		{
			nSlot = pOld->nSlot;
			eVersion = pOld->eVersion;
		}
		g_pLTClient->CPrint("CSubroutineMgr: the new copy of %s replaces the owned copy (build %d, slot %d).",
			pTemplate->szName, pOld->eVersion, pOld->nSlot);
		debug_delete(pOld);
		m_PlayerSubroutineArray.erase(iter);
		g_pHUDMgr->QueueUpdate(kHUDChooser);
		return;
	}
}

// Retail 10094500: the duplicate dialog of the subroutines screen drops the copy that the player does not keep.
void CSubroutineMgr::RemoveSubroutine(PlayerSubroutine *pSub)
{
	PlayerSubroutineArray::iterator iter = std::find(m_PlayerSubroutineArray.begin(), m_PlayerSubroutineArray.end(), pSub);
	if (iter == m_PlayerSubroutineArray.end())
	{
		g_pLTClient->CPrint("CSubroutineMgr: RemoveSubroutine gets a subroutine that the player does not have. Nothing changes.");
		return;
	}
	if (Procedural *pProc = WhoHookedToSub(pSub))
		pProc->pSub = LTNULL;
	m_PlayerSubroutineArray.erase(iter);
	debug_delete(pSub);
	g_pHUDMgr->QueueUpdate(kHUDChooser);
}

namespace
{
	// The copy that the duplicate rule keeps: a clean copy before an infected one, then the highest build, then the installed one.
	bool IsBetterCopy(const PlayerSubroutine *pA, const PlayerSubroutine *pB)
	{
		const bool bCleanA = pA->eState != SUBSTATE_CORRUPT;
		const bool bCleanB = pB->eState != SUBSTATE_CORRUPT;
		if (bCleanA != bCleanB)
			return bCleanA;
		if (pA->eVersion != pB->eVersion)
			return pA->eVersion > pB->eVersion;
		const bool bInstalledA = pA->nSlot >= 0 && pA->nSlot < 100;
		const bool bInstalledB = pB->nSlot >= 0 && pB->nSlot < 100;
		return bInstalledA && !bInstalledB;
	}
}

// Saves made before the duplicate rule of 0x1009e960 can hold several copies of one subroutine.
// Retail never holds two, so the load keeps one copy of each subroutine and foreign class. A deleted copy stays.
void CSubroutineMgr::RemoveDuplicateCopies()
{
	static const char* const s_aBuilds[] = { "alpha", "beta", "gold" };
	for (size_t i = 0; i < m_PlayerSubroutineArray.size(); ++i)
	{
		PlayerSubroutine *const pFirst = m_PlayerSubroutineArray[i];
		PlayerSubroutine *pKeep = pFirst;
		if (pKeep->eState == SUBSTATE_UNUSABLE || pKeep->eState == SUBSTATE_DELETED)
			continue;
		const bool bForeign = pKeep->eState == SUBSTATE_FOREIGN;
		std::vector<PlayerSubroutine*> copies;
		for (size_t j = i; j < m_PlayerSubroutineArray.size(); ++j)
		{
			PlayerSubroutine *pOther = m_PlayerSubroutineArray[j];
			if (pOther->pTronSubroutine == pKeep->pTronSubroutine && pOther->eState != SUBSTATE_DELETED && (pOther->eState == SUBSTATE_FOREIGN) == bForeign)
				copies.push_back(pOther);
		}
		if (copies.size() < 2)
			continue;
		for (PlayerSubroutine *pCopy : copies)
		{
			if (IsBetterCopy(pCopy, pKeep))
				pKeep = pCopy;
		}
		const bool bKeepInstalled = pKeep->nSlot >= 0 && pKeep->nSlot < 100;
		for (PlayerSubroutine *pDrop : copies)
		{
			if (pDrop == pKeep)
				continue;
			// Retail 100943b9: a clean copy of the same or a higher build takes the slot of the installed copy.
			if (!bKeepInstalled && pDrop->nSlot >= 0 && pDrop->nSlot < 100 && pKeep->eState != SUBSTATE_CORRUPT && pKeep->eVersion >= pDrop->eVersion)
			{
				pKeep->nSlot = pDrop->nSlot;
				pKeep->bActive = pDrop->bActive;
			}
			if (Procedural *pProc = WhoHookedToSub(pDrop))
				pProc->pSub = LTNULL;
			g_pLTClient->CPrint("CSubroutineMgr: the save is older than save version %d and holds more than one copy of %s. The load drops the copy %s %s slot %d and keeps %s %s slot %d.",
				(int)CVersionMgr::kSaveVersion__TronSubDuplicates, pDrop->pTronSubroutine->szName,
				s_aBuilds[pDrop->eVersion], pDrop->eState == SUBSTATE_CORRUPT ? "corrupt" : "clean", pDrop->nSlot,
				s_aBuilds[pKeep->eVersion], pKeep->eState == SUBSTATE_CORRUPT ? "corrupt" : "clean", pKeep->nSlot);
			m_PlayerSubroutineArray.erase(std::find(m_PlayerSubroutineArray.begin(), m_PlayerSubroutineArray.end(), pDrop));
			debug_delete(pDrop);
		}
		// The copies come from index i on. If the copy at i is gone, look at its new occupant.
		if (pKeep != pFirst)
			--i;
	}
}

void CSubroutineMgr::GivePlayerSubroutine(char * name, char * state, char * condition)
{
	// Get a pointer to the subroutine template, if any
	TronSubroutine * pSub = GetSubroutine(name);
	if (pSub == LTNULL)
	{
		g_pLTClient->CPrint("CSubroutineMgr: unknown subroutine %s. The player does not get it.", name);
		return;
	}
	// Retail 100941f9.
	if (pSub->eFunction == FUNCTION_BADBLOCK || pSub->eFunction == FUNCTION_BASECODE)
	{
		g_pLTClient->CPrint("CSubroutineMgr: %s is a system block. The player does not get it.", name);
		return;
	}

	const bool bNewForeign = !stricmp(condition, "foreign") || !stricmp(condition, "noncompatible");
	int nReplacedSlot = -1;
	SubVersion eReplacedVersion = VERSION_ALPHA;
	RemoveOwnedCopy(pSub, bNewForeign, nReplacedSlot, eReplacedVersion);

	// Create a new PlayerSubroutine and link it to the TronSubroutine
	PlayerSubroutine *pPlayerSub = debug_new(PlayerSubroutine);
	pPlayerSub->pTronSubroutine		= pSub;

	// Set the state based on parameters passed to this function
	pPlayerSub->eVersion			= VERSION_ALPHA;

	if (!stricmp(state,"beta"))
		pPlayerSub->eVersion = VERSION_BETA;
	else if (!stricmp(state, "gold"))
		pPlayerSub->eVersion = VERSION_GOLD;

	pPlayerSub->eState				= SUBSTATE_OKAY;

	// Retail 100943a1: an infected subroutine comes fully corrupt.
	if (!stricmp(condition,"infected"))
	{
		pPlayerSub->eState = SUBSTATE_CORRUPT;
		pPlayerSub->nCorruptCells = GetMaxCells(pPlayerSub->eVersion);
	}
	else if (!stricmp(condition,"foreign") || !stricmp(condition,"noncompatible"))
		pPlayerSub->eState = SUBSTATE_FOREIGN;
	else if (stricmp(condition,"normal"))
		g_pLTClient->CPrint("CSubroutineMgr: unknown condition %s of subroutine %s. It is normal.", condition, name);

	pPlayerSub->nSlot				= -1;
	// Retail 100943b9: a clean copy of the same or a higher build takes the slot of the installed copy.
	if (nReplacedSlot >= 0 && pPlayerSub->eState != SUBSTATE_CORRUPT && pPlayerSub->eVersion >= eReplacedVersion)
		pPlayerSub->nSlot = nReplacedSlot;

	m_PlayerSubroutineArray.push_back(pPlayerSub);

	// send a message that this subroutine has been successfully acquired
	g_pLTClient->CPrint("Acquired %s subroutine '%s' (%s)", state, name, condition);

	// Retail 10094438: the pickup message (3249 for a foreign subroutine, else 3247 with
	// the name), then the "subroutines" ping.
	if (!IsMultiplayerGame())
	{
		const int kAcquiredId = 3247;
		const int kAcquiredUnknownId = 3249;
		char szMsg[512] = "";
		if (pPlayerSub->eState == SUBSTATE_FOREIGN)
			LoadRetailString(kAcquiredUnknownId, szMsg, sizeof(szMsg));
		else
		{
			char szName[128] = "";
			if (!LoadRetailString(pSub->nNameId, szName, sizeof(szName)))
				SAFE_STRCPY(szName, pSub->szName);
			FormatRetailText(kAcquiredId, szMsg, sizeof(szMsg), szName);
		}
		TextColorRuns runs;
		g_pPickupMsgs->AddMessage(StripTextColorTags(szMsg, runs).c_str(), "");
		((CTronHUDMgr*)g_pHUDMgr)->GetPings()->AddPing("subroutines");

		// Retail 100944e1: the change of the installed set takes effect at once.
		Compile();
	}
/*
	char szName[64];
	LoadString(nNameId,szName,sizeof(szName));
	if (!strlen(szName)) return;

	char szMsg[128];
	FormatString(IDS_GEARPICKUP,szMsg,sizeof(szMsg),szName);
	g_pPickupMsgs->AddMessage(szMsg,pGear->szIcon);
*/
}

void CSubroutineMgr::PopulateSubroutineScreen()
{
	// Wipe the subroutine screen
	CScreenSubroutines *pSubScreen = (CScreenSubroutines *)g_pInterfaceMgr->GetScreenMgr()->GetScreenFromID(SCREEN_ID_SUBROUTINES);
	pSubScreen->ClearScreen();

	ProceduralArray::iterator iter = m_ProceduralArray.begin();
	while (iter != m_ProceduralArray.end())
	{
			pSubScreen->AddProcedural(*iter);
		iter++;
	}

	if (m_PlayerSubroutineArray.size())
	{
		PlayerSubroutineArray::iterator playerIter = m_PlayerSubroutineArray.begin();
		while (playerIter != m_PlayerSubroutineArray.end())
		{
			pSubScreen->AddSubroutine(*playerIter);
			playerIter++;
		}
	}
}

bool CSubroutineMgr::IsUtilitySubroutineActive(char * name)
{
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		PlayerSubroutine * pSub = *iter;
		// Look at installed subs
		if (pSub->nSlot >= 0 && pSub->nSlot < 100)
		{
			// look for a name match.  Should only be one.
			if (!stricmp(name, pSub->pTronSubroutine->szName))
			{
				if (pSub->bActive)
					return true;
			}
		}
		iter++;
	}
	return false;
}

const PlayerSubroutine* CSubroutineMgr::FindOwnedSubroutine(const char *pszName) const
{
	for (const PlayerSubroutine *pSub : m_PlayerSubroutineArray)
	{
		if (pSub->pTronSubroutine && pSub->eState != SUBSTATE_FOREIGN && pSub->eState != SUBSTATE_DELETED &&
			!stricmp(pszName, pSub->pTronSubroutine->szName))
			return pSub;
	}
	return LTNULL;
}

namespace
{
	// The weapon values of SUBROUTINES.TXT that the retail weapons read.
	const char* const s_aWeaponValueKeys[] =
	{
		"VectorsPerRound", "PerturbMultiplier", "DamageMultiplier", "EnergyUseMultiplier",
		"FireAnimationRateMultiplier", "RandomnessMultiplier", "ExplosionDamageMultiplier",
		"Range", "RechargeRate", "MaxAmmoOverride", "DiscResponsivenessMultiplier", "Lifetime",
		"AISoundVolumeScalar", "SwayAmountMultiplier", "SwaySpeedMultiplier", "InRangePVAttachFX",
		"CorrodeDuration", "CorrodeAmount",
	};
	const char* const s_aDifficultyNames[] = { "Easy", "Normal", "Hard", "VeryHard" };

	std::string WeaponValueId(const char *pszName, const char *pszKey)
	{
		std::string strId = std::string(pszName) + "." + pszKey;
		std::transform(strId.begin(), strId.end(), strId.begin(), ::tolower);
		return strId;
	}
}

void CSubroutineMgr::ReadWeaponValues(const char *pszTag, const char *pszName)
{
	if (m_buteMgr.Exist(pszTag, "Distance"))
	{
		CAVector v = m_buteMgr.GetVector(pszTag, "Distance");
		m_WeaponValues[WeaponValueId(pszName, "Distance")] = LTVector((float)v.Geti(), (float)v.Getj(), (float)v.Getk());
	}
	for (const char *pszKey : s_aWeaponValueKeys)
	{
		for (int bCorrupt = 0; bCorrupt < 2; ++bCorrupt)
		{
			for (const char *pszDifficulty : s_aDifficultyNames)
			{
				char szKey[64];
				LTSNPrintF(szKey, sizeof(szKey), "%s%s%s", pszKey, bCorrupt ? "Corrupt" : "", pszDifficulty);
				if (m_buteMgr.Exist(pszTag, szKey))
				{
					CAVector v = m_buteMgr.GetVector(pszTag, szKey);
					m_WeaponValues[WeaponValueId(pszName, szKey)] = LTVector((float)v.Geti(), (float)v.Getj(), (float)v.Getk());
				}
			}
		}
	}
}

float CSubroutineMgr::GetInstalledSubroutineValue(const char *pszName, const char *pszKey, float fDefault)
{
	// Each missing value is logged once: a weapon reads its values at each shot.
	static std::set<std::string> s_LoggedMissing;

	const PlayerSubroutine *pSub = FindInstalledSubroutine(pszName);
	SubVersion eVersion = pSub ? pSub->eVersion : VERSION_ALPHA;
	bool bCorrupt = pSub && (pSub->eState == SUBSTATE_CORRUPT);

	int nDifficulty = LTCLAMP((int)g_pGameClientShell->GetDifficulty(), 0, 3);
	char szKey[64];
	LTSNPrintF(szKey, sizeof(szKey), "%s%s%s", pszKey, bCorrupt ? "Corrupt" : "", s_aDifficultyNames[nDifficulty]);
	const std::string strId = WeaponValueId(pszName, szKey);
	std::map<std::string, LTVector>::const_iterator it = m_WeaponValues.find(strId);
	if (it == m_WeaponValues.end())
	{
		if (s_LoggedMissing.insert(strId).second)
		{
			g_pLTClient->CPrint("CSubroutineMgr: no %s in subroutine %s, the weapon uses %.2f", szKey, pszName, fDefault);
		}
		return fDefault;
	}
	switch (eVersion)
	{
		case VERSION_ALPHA: return it->second.x;
		case VERSION_BETA: return it->second.y;
		default: return it->second.z;
	}
}

bool CSubroutineMgr::GetVersionValue(const char *pszName, const char *pszKey, SubVersion eVersion, float &fValue) const
{
	std::map<std::string, LTVector>::const_iterator it = m_WeaponValues.find(WeaponValueId(pszName, pszKey));
	if (it == m_WeaponValues.end())
		return false;
	fValue = (eVersion == VERSION_ALPHA) ? it->second.x : (eVersion == VERSION_BETA) ? it->second.y : it->second.z;
	return true;
}

const PlayerSubroutine* CSubroutineMgr::FindInstalledSubroutine(const char *pszName) const
{
	for (const PlayerSubroutine *pSub : m_PlayerSubroutineArray)
	{
		if (pSub->pTronSubroutine && pSub->nSlot >= 0 && pSub->nSlot < 100 &&
			!stricmp(pszName, pSub->pTronSubroutine->szName))
			return pSub;
	}
	return LTNULL;
}

SubVersion CSubroutineMgr::GetActiveSubroutineVersion(char * name)
{
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		PlayerSubroutine * pSub = *iter;
		// Look at installed subs
		if (pSub->nSlot >= 0 && pSub->nSlot < 100)
		{
			// look for a name match.  Should only be one.
			if (!stricmp(name, pSub->pTronSubroutine->szName))
			{
				if (pSub->bActive)
				{
					return (pSub->eVersion);
				}
			}
		}
		iter++;
	}
	return VERSION_ALPHA;
}

float CSubroutineMgr::GetActiveSubroutineCorruption(char * name)
{
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		PlayerSubroutine * pSub = *iter;
		// Look at installed subs
		if (pSub->nSlot >= 0 && pSub->nSlot < 100)
		{
			// look for a name match.  Should only be one.
			if (!stricmp(name, pSub->pTronSubroutine->szName))
			{
				if (pSub->bActive)
				{
					if (pSub->eState == SUBSTATE_CORRUPT)
					{
						return (pSub->fPercentCorrupt);
					}
					else
					{
						return 0.0f;
					}
				}
			}
		}
		iter++;
	}
	return 0.0f;
}

Procedural* CSubroutineMgr::GetProcedural(const char *pszName)
{
	if (!pszName || !pszName[0]) return LTNULL;
	ProceduralArray::iterator iter = m_ProceduralArray.begin();
	while (iter != m_ProceduralArray.end() && stricmp(pszName,(*iter)->szName) != 0)
	{
		iter++;
	}

	if (iter != m_ProceduralArray.end())
		return (*iter);

	return LTNULL;
}

void CSubroutineMgr::GivePlayerProcedural(char * name)
{
	// Get a pointer to the procedural, if any
	Procedural * pProc = GetProcedural(name);
	if (pProc == LTNULL)
	{
		g_pLTClient->CPrint("CSubroutineMgr: unknown procedural %s.", name);
		return;
	}
	// see if we have this proc already
	if (pProc->bPlayerHasThis)
	{
		// Put up a message that the player already has this procedural
		return;
	}

	pProc->bPlayerHasThis = true;
	g_pLTClient->CPrint("Acquired procedural '%s'", name);
	// Put up a message that the player has acquired the procedural
}

bool CSubroutineMgr::CanProcHookSub(Procedural *pProc, PlayerSubroutine *pSub)
{
	// Each procedural can fix one kind of effect.
	// Each subroutine can suffer from one kind of effect.
	// When we have a match, then we're good.
	if (pProc->eAffectState == pSub->eState)
		return true;

	return false;
}

void CSubroutineMgr::HookProcToSub(Procedural *pProc, PlayerSubroutine *pSub)
{
	// Clear out any previous hook
	if (pProc->pSub)
	{
		pProc->pSub->bWorking = false;
		pProc->pSub = LTNULL;
	}

	if (pSub)
	{
		pSub->bWorking = pProc ? true : false;

		if (!CanProcHookSub(pProc, pSub))
			return;
	}

	pProc->pSub = pSub;
}

Procedural * CSubroutineMgr::WhoHookedToSub(PlayerSubroutine *pSub)
{
	// Iterate through the array of procs and determine who, if anyone, is hooked
	// to this sub
	ProceduralArray::iterator iter = m_ProceduralArray.begin();
	while (iter != m_ProceduralArray.end())
	{
		if ((*iter)->pSub == pSub)
			return (*iter);
		iter++;
	}
	return LTNULL;
}

void CSubroutineMgr::ComputeArmorCoverage()
{
	float fArmorCoverage	= 0.0f;
	float fVirusCoverage	= 0.0f;
	float fArmorScalar		= 0.0f;

	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		// For each installed subroutine
		if ((*iter)->nSlot >= 0 && (*iter)->nSlot < 100)
		{
			// For each installed subroutine that's DEFENSE
			TronSubroutine *pTronSub = (*iter)->pTronSubroutine;
			if (pTronSub->eFunction == FUNCTION_DEFENSE)
			{
//---------------------------------
				float fWeight = 0.0f;
				int nVersion = LTCLAMP((int)(*iter)->eVersion, (int)VERSION_ALPHA, (int)VERSION_GOLD);
				// Retail 10094980: a corrupt piece gives half its Deflection and Antivirus.
				const float fCondition = ((*iter)->eState == SUBSTATE_CORRUPT) ? 0.5f : 1.0f;
				float fDeflect = fCondition * (float)pTronSub->nDeflection[nVersion] / 100.0f;

				// Percentage of damage converted to energy drain
				fArmorCoverage += fDeflect;

				// Computation of scalar to energy cost
				if ((*iter)->eVersion == VERSION_ALPHA)
					fWeight = 1.0f;
				else if ((*iter)->eVersion == VERSION_BETA)
					fWeight = 0.75f;
				else if ((*iter)->eVersion == VERSION_GOLD)
					fWeight = 0.5f;

				fArmorScalar += fDeflect * fWeight;

				// Virus coverage
				fVirusCoverage += fCondition * (float)pTronSub->nAntivirus[nVersion] / 100.0f;
//---------------------------------
			}
		}
		iter++;
	}
	if (fArmorCoverage > 0.0f)
		fArmorScalar /= fArmorCoverage;

	g_pTronPlayerStats->UpdateSubroutineArmor(fArmorCoverage, fVirusCoverage, fArmorScalar);
}

bool CSubroutineMgr::HaveArmorPiece(int iPiece)
{
	return FindInstalledArmorPiece(iPiece) != LTNULL;
}

const PlayerSubroutine* CSubroutineMgr::FindInstalledArmorPiece(int iPiece) const
{
	for (const PlayerSubroutine *pSub : m_PlayerSubroutineArray)
	{
		const TronSubroutine *pTronSub = pSub->pTronSubroutine;
		if (pSub->nSlot >= 0 && pSub->nSlot < 100 && pTronSub && pTronSub->eFunction == FUNCTION_DEFENSE &&
			pTronSub->nArmorPiece == iPiece)
			return pSub;
	}
	return LTNULL;
}

const TronSubroutine* CSubroutineMgr::GetArmorPieceRecord(int iPiece) const
{
	for (const TronSubroutine *pTronSub : m_SubroutineArray)
	{
		if (pTronSub->eFunction == FUNCTION_DEFENSE && pTronSub->nArmorPiece == iPiece)
			return pTronSub;
	}
	return LTNULL;
}

void CSubroutineMgr::GivePlayerPrimitive(char * name)
{
	if (!name)
		return;
	if (!name[0])
		return;

	PrimitiveArray::iterator iter = m_PrimitiveArray.begin();
	while (iter != m_PrimitiveArray.end())
	{
		if (!stricmp((*iter)->szName, name))
		{
			if ((*iter)->bPlayerHasThis)
			{
				g_pLTClient->CPrint("Player already has primitive: %s\n",(*iter)->szName);
			}
			else
			{
				(*iter)->bPlayerHasThis = true;
				g_pLTClient->CPrint("Player acquired primitive: %s\n",(*iter)->szName);
			}
			return;
		}
		iter++;
	}
}

// Retail 0x10094140: the level command RESETINVENTORY leaves only the hands primitive.
void CSubroutineMgr::ResetPrimitives()
{
	for (PrimitiveArray::iterator iter = m_PrimitiveArray.begin(); iter != m_PrimitiveArray.end(); ++iter)
	{
		(*iter)->bPlayerHasThis = !stricmp((*iter)->szName, "hands");
	}
	g_pLTClient->CPrint("ResetPrimitives: the player keeps only the hands primitive.");
}

bool CSubroutineMgr::DoesPlayerHavePrimitive(char * name)
{
	PrimitiveArray::iterator iter = m_PrimitiveArray.begin();
	while (iter != m_PrimitiveArray.end())
	{
		if (!stricmp((*iter)->szName, name) && (*iter)->bPlayerHasThis)
		{
			return true;
		}
		iter++;
	}
	return false;
}

void CSubroutineMgr::Compile()
{
	// Compute armor, armor efficiency and sent to PlayerStats
	ComputeArmorCoverage();

	UtilitySubroutines::MarkDirty();

	g_pTronPlayerStats->Compile();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::SetSystemMemoryConfiguration
//
//	PURPOSE:	To set the system memory configuration
//				(bad blocks, base code, etc...)
//
//	   NOTE:	The pSystemMemoryConfig is made up of:
//				'.'			= a normal block
//				'b' or 'B'	= a bad block
//				'c' or 'C'	= a base code block
//
// ----------------------------------------------------------------------- //
bool CSubroutineMgr::SetSystemMemoryConfiguration(const char* pSystemMemoryConfig)
{
	if (m_SystemMemoryArray)
		free(m_SystemMemoryArray);

	RemoveSystemBlocks();
	MoveUserSubroutinesToLibrary();

	int iLen = 0;

	if(pSystemMemoryConfig)
	{
		m_SystemMemoryArray = strdup(pSystemMemoryConfig);
		iLen = strlen(pSystemMemoryConfig);
	}
	else
	{
		m_SystemMemoryArray = LTNULL;
	}

	// loop through the string and create the bad blocks.
	if (iLen > 24) iLen = 24;
	
	for (int i = 0; i < iLen; i++)
	{
		char c = pSystemMemoryConfig[i];

		if (c == 'b' || c == 'B')
		{
			AddBadBlock(i);
		}
		else if (c == 'C' || c == 'c')
		{
			char cPrev = pSystemMemoryConfig[(i+23) % 24];
			char cNext = pSystemMemoryConfig[(i+1) % 24];

			bool bPrev = (cPrev == 'c' || cPrev == 'C');
			bool bNext = (cNext == 'c' || cNext == 'C');

			AddBaseCodeBlock(i, bPrev, bNext);
		}
	}
	return true;
}

void CSubroutineMgr::OnEnterWorld(const char* pSystemMemoryConfig, bool bNewMission)
{
	if (!bNewMission)
	{
		g_pLTClient->CPrint("CSubroutineMgr: the mission goes on. The system memory keeps its bad blocks and base code.");
		return;
	}
	g_pLTClient->CPrint("CSubroutineMgr: a new mission sets the system memory to %s.", pSystemMemoryConfig ? pSystemMemoryConfig : "");
	SetSystemMemoryConfiguration(pSystemMemoryConfig);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::AddBadBlock
//
//	PURPOSE:	Create a new subroutine that's just a Bad Block
// ----------------------------------------------------------------------- //

void CSubroutineMgr::AddBadBlock(int iSectorNumber)
{
	// Get a pointer to the subroutine template, if any
	TronSubroutine * pSub = GetSubroutine("bad_block");

	if (pSub == LTNULL)
		return;

	// Create a new PlayerSubroutine and link it to the TronSubroutine
	PlayerSubroutine *pPlayerSub = debug_new(PlayerSubroutine);

	pPlayerSub->pTronSubroutine		= pSub;
	pPlayerSub->eVersion			= VERSION_GOLD;
	pPlayerSub->eState				= SUBSTATE_UNUSABLE;

	int iRealSector = ((5 - iSectorNumber) + 24) % 24;
	pPlayerSub->nSlot				= iRealSector;

	m_PlayerSubroutineArray.push_back(pPlayerSub);

	// send a message that this subroutine has been successfully acquired
//	g_pLTClient->CPrint("Acquired bad block on sector (%d)", iSectorNumber);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::AddBaseCodeBlock
//
//	PURPOSE:	Create a new subroutine that's Base Code
// ----------------------------------------------------------------------- //

void CSubroutineMgr::AddBaseCodeBlock(int iSectorNumber, bool bPrev, bool bNext)
{
	// Get a pointer to the subroutine template for base code
	TronSubroutine * pSub = GetSubroutine("base_code");

	if (pSub == LTNULL)
		return;

	// Create a new PlayerSubroutine and link it to the TronSubroutine
	PlayerSubroutine *pPlayerSub = debug_new(PlayerSubroutine);

	pPlayerSub->pTronSubroutine		= pSub;
	pPlayerSub->eVersion			= VERSION_GOLD;
	pPlayerSub->eState				= SUBSTATE_UNUSABLE;

	int iRealSector = ((5 - iSectorNumber) + 24) % 24;
	pPlayerSub->nSlot				= iRealSector;

	pPlayerSub->bPrevious = bPrev;
	pPlayerSub->bNext = bNext;

	m_PlayerSubroutineArray.push_back(pPlayerSub);

	// send a message that this subroutine has been successfully acquired
//	g_pLTClient->CPrint("Acquired base code on sector (%d)", iSectorNumber);
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::IsSystemBlock
//
//	PURPOSE:	Bad blocks and base code come from the mission, not from the player
//
// ----------------------------------------------------------------------- //

bool CSubroutineMgr::IsSystemBlock(const PlayerSubroutine *pSub)
{
	SubFunction eFunction = pSub->pTronSubroutine->eFunction;
	return (eFunction == FUNCTION_BADBLOCK || eFunction == FUNCTION_BASECODE);
}

void CSubroutineMgr::RemoveSystemBlocks()
{
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		if (IsSystemBlock(*iter))
		{
			debug_delete(*iter);
			iter = m_PlayerSubroutineArray.erase(iter);
		}
		else
		{
			++iter;
		}
	}
}

// Retail 10094d20: a new system memory puts each user subroutine back in the library.
void CSubroutineMgr::MoveUserSubroutinesToLibrary()
{
	for (PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin(); iter != m_PlayerSubroutineArray.end(); ++iter)
	{
		if (!IsSystemBlock(*iter))
			(*iter)->nSlot = -1;
	}
}

void CSubroutineMgr::RemoveUserSubroutines()
{
	ProceduralArray::iterator procIter = m_ProceduralArray.begin();
	while (procIter != m_ProceduralArray.end())
	{
		(*procIter)->pSub = LTNULL;
		++procIter;
	}

	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		if (!IsSystemBlock(*iter))
		{
			debug_delete(*iter);
			iter = m_PlayerSubroutineArray.erase(iter);
		}
		else
		{
			++iter;
		}
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::ResetPlayerInventory
//
//	PURPOSE:	A new game or a load starts with no subroutines, procedurals
//				or primitives
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::ResetPlayerInventory()
{
	RemoveUserSubroutines();

	ProceduralArray::iterator procIter = m_ProceduralArray.begin();
	while (procIter != m_ProceduralArray.end())
	{
		(*procIter)->bPlayerHasThis = false;
		++procIter;
	}

	PrimitiveArray::iterator primIter = m_PrimitiveArray.begin();
	while (primIter != m_PrimitiveArray.end())
	{
		(*primIter)->bPlayerHasThis = false;
		++primIter;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CSubroutineMgr::SaveInventory / LoadInventory
//
//	PURPOSE:	The client keeps the inventory, so the client save data
//				must hold it. The system blocks come after the primitives,
//				so the procedural hooks keep their indexes.
//
// ----------------------------------------------------------------------- //

void CSubroutineMgr::SaveInventory(ILTMessage_Write *pMsg)
{
	PlayerSubroutineArray userSubs;
	PlayerSubroutineArray::iterator iter = m_PlayerSubroutineArray.begin();
	while (iter != m_PlayerSubroutineArray.end())
	{
		if (!IsSystemBlock(*iter))
			userSubs.push_back(*iter);
		++iter;
	}

	pMsg->Writeuint16((uint16)userSubs.size());
	for (iter = userSubs.begin(); iter != userSubs.end(); ++iter)
	{
		PlayerSubroutine *pSub = *iter;
		pMsg->WriteString(pSub->pTronSubroutine->szName);
		pMsg->Writeuint8((uint8)pSub->eVersion);
		pMsg->Writeuint8((uint8)pSub->eState);
		pMsg->Writeint16((int16)pSub->nSlot);
		pMsg->Writefloat(pSub->fPercentCorrupt);
		pMsg->Writefloat(pSub->fPercentDone);
		pMsg->Writebool(pSub->bActive);
		pMsg->Writeuint8((uint8)pSub->nCorruptCells);
		pMsg->Writefloat(pSub->fCellTimer);
		pMsg->Writeuint8((uint8)pSub->nSpreadDir);
	}

	pMsg->Writeuint16((uint16)m_ProceduralArray.size());
	ProceduralArray::iterator procIter = m_ProceduralArray.begin();
	while (procIter != m_ProceduralArray.end())
	{
		Procedural *pProc = *procIter;
		pMsg->Writebool(pProc->bPlayerHasThis);

		int16 nHooked = -1;
		for (uint16 i = 0; i < userSubs.size(); ++i)
		{
			if (userSubs[i] == pProc->pSub)
				nHooked = (int16)i;
		}
		pMsg->Writeint16(nHooked);
		++procIter;
	}

	pMsg->Writeuint16((uint16)m_PrimitiveArray.size());
	PrimitiveArray::iterator primIter = m_PrimitiveArray.begin();
	while (primIter != m_PrimitiveArray.end())
	{
		pMsg->Writebool((*primIter)->bPlayerHasThis);
		++primIter;
	}

	// Retail 1009e640: a level change that starts a new mission resets the system memory at the load.
	const bool bNewWorldState = m_eSaveDataState == eSaveDataStateSwitchLevels ||
		m_eSaveDataState == eSaveDataStateTransitionLevels || m_eSaveDataState == eSaveDataAutoSave;
	pMsg->Writebool(bNewWorldState && g_pMissionMgr->IsNewMission());

	PlayerSubroutineArray systemSubs;
	for (iter = m_PlayerSubroutineArray.begin(); iter != m_PlayerSubroutineArray.end(); ++iter)
	{
		if (IsSystemBlock(*iter))
			systemSubs.push_back(*iter);
	}
	pMsg->Writeuint8((uint8)systemSubs.size());
	for (iter = systemSubs.begin(); iter != systemSubs.end(); ++iter)
	{
		PlayerSubroutine *pSub = *iter;
		pMsg->WriteString(pSub->pTronSubroutine->szName);
		pMsg->Writeint16((int16)pSub->nSlot);
		pMsg->Writebool(pSub->bPrevious);
		pMsg->Writebool(pSub->bNext);
	}
}

void CSubroutineMgr::LoadInventory(ILTMessage_Read *pMsg)
{
	ResetPlayerInventory();

	bool bHasCells = g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronCorruptCells;
	bool bOldCorrupt = false;
	PlayerSubroutineArray userSubs;
	uint16 nSubs = pMsg->Readuint16();
	for (uint16 i = 0; i < nSubs; ++i)
	{
		char szName[SUBROUTINE_MAX_NAME];
		pMsg->ReadString(szName, sizeof(szName));

		PlayerSubroutine *pSub = debug_new(PlayerSubroutine);
		pSub->eVersion			= (SubVersion)pMsg->Readuint8();
		pSub->eState			= (SubState)pMsg->Readuint8();
		pSub->nSlot				= pMsg->Readint16();
		pSub->fPercentCorrupt	= pMsg->Readfloat();
		pSub->fPercentDone		= pMsg->Readfloat();
		pSub->bActive			= pMsg->Readbool();
		if (bHasCells)
		{
			pSub->nCorruptCells	= pMsg->Readuint8();
			pSub->fCellTimer	= pMsg->Readfloat();
			pSub->nSpreadDir	= pMsg->Readuint8();
		}
		else if (pSub->eState == SUBSTATE_CORRUPT && pSub->eVersion < LAST_VERSION)
		{
			pSub->nCorruptCells = GetMaxCells(pSub->eVersion);
			bOldCorrupt = true;
		}
		pSub->pTronSubroutine	= GetSubroutine(szName);

		if (!pSub->pTronSubroutine || pSub->eVersion >= LAST_VERSION || pSub->eState >= SUBSTATE_LAST)
		{
			g_pLTClient->CPrint("ERROR CSubroutineMgr::LoadInventory: saved subroutine '%s' (version %d, state %d) is not valid. It is dropped.",
				szName, (int)pSub->eVersion, (int)pSub->eState);
			debug_delete(pSub);
			userSubs.push_back(LTNULL);
			continue;
		}

		m_PlayerSubroutineArray.push_back(pSub);
		userSubs.push_back(pSub);
	}

	uint16 nProcs = pMsg->Readuint16();
	for (uint16 i = 0; i < nProcs; ++i)
	{
		bool bHas = pMsg->Readbool();
		int16 nHooked = pMsg->Readint16();
		if (i >= m_ProceduralArray.size())
			continue;

		Procedural *pProc = m_ProceduralArray[i];
		pProc->bPlayerHasThis = bHas;
		if (nHooked >= 0 && nHooked < (int16)userSubs.size() && userSubs[nHooked])
		{
			pProc->pSub = userSubs[nHooked];
			pProc->pSub->bWorking = true;
		}
	}
	if (nProcs != m_ProceduralArray.size())
	{
		g_pLTClient->CPrint("ERROR CSubroutineMgr::LoadInventory: the save has %d procedurals, the attributes have %d.",
			(int)nProcs, (int)m_ProceduralArray.size());
	}

	uint16 nPrims = pMsg->Readuint16();
	for (uint16 i = 0; i < nPrims; ++i)
	{
		bool bHas = pMsg->Readbool();
		if (i < m_PrimitiveArray.size())
			m_PrimitiveArray[i]->bPlayerHasThis = bHas;
	}
	if (nPrims != m_PrimitiveArray.size())
	{
		g_pLTClient->CPrint("ERROR CSubroutineMgr::LoadInventory: the save has %d primitives, the attributes have %d.",
			(int)nPrims, (int)m_PrimitiveArray.size());
	}
	if (g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronSystemBlocks)
	{
		// The port loads the client data after the world entry. For a new mission, the world entry
		// already set the system memory of that mission, so the saved blocks are not used.
		const bool bNewMission = pMsg->Readbool();
		if (bNewMission)
			MoveUserSubroutinesToLibrary();
		else
			RemoveSystemBlocks();
		uint8 nSystem = pMsg->Readuint8();
		for (uint8 i = 0; i < nSystem; ++i)
		{
			char szName[SUBROUTINE_MAX_NAME];
			pMsg->ReadString(szName, sizeof(szName));
			const int16 nSlot = pMsg->Readint16();
			const bool bPrevious = pMsg->Readbool();
			const bool bNext = pMsg->Readbool();

			TronSubroutine *pTron = GetSubroutine(szName);
			if (!pTron || (pTron->eFunction != FUNCTION_BADBLOCK && pTron->eFunction != FUNCTION_BASECODE) ||
				nSlot < 0 || nSlot >= kMemorySlots)
			{
				g_pLTClient->CPrint("ERROR CSubroutineMgr::LoadInventory: saved system block %s at slot %d is not valid. It is dropped.",
					szName, (int)nSlot);
				continue;
			}
			if (bNewMission)
				continue;
			PlayerSubroutine *pSub = debug_new(PlayerSubroutine);
			pSub->pTronSubroutine	= pTron;
			pSub->eVersion			= VERSION_GOLD;
			pSub->eState			= SUBSTATE_UNUSABLE;
			pSub->nSlot				= nSlot;
			pSub->bPrevious			= bPrevious;
			pSub->bNext				= bNext;
			m_PlayerSubroutineArray.push_back(pSub);
		}
		g_pLTClient->CPrint("CSubroutineMgr::LoadInventory: the save has %d system blocks, new mission %d.", (int)nSystem, (int)bNewMission);
	}
	else
	{
		g_pLTClient->CPrint("CSubroutineMgr::LoadInventory: the save is older than save version %d and has no system blocks. The mission sets them again.",
			(int)CVersionMgr::kSaveVersion__TronSystemBlocks);
	}
	if (g_pVersionMgr->GetCurrentSaveVersion() < CVersionMgr::kSaveVersion__TronSubDuplicates)
		RemoveDuplicateCopies();
	if (bOldCorrupt)
		g_pLTClient->CPrint("CSubroutineMgr::LoadInventory: the save is older than save version 16 and has no corruption cells. Its corrupt subroutines are fully corrupt.");

	ComputeArmorCoverage();
	UtilitySubroutines::MarkDirty();
}
