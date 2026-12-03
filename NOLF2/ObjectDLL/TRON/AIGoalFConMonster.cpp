#include "StdAfx.h"
#include "AIGoalFConMonster.h"
#include "AI.h"
#include "AIUtils.h"
#include "ModelButeMgr.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalFConMonster, kGoal_FConMonster);

// Model pieces of the teamboss.ltb arms, as the retail goal names them.
static const char* const s_aszLeftArmPieces[]	= { "L_Arm_Shell", "Popoff", "Prankster" };
static const char* const s_aszRightArmPieces[]	= { "R_Arm_Shell", "Baza", "Mesh_Ring", "MeshGlow" };
static const char* const s_aszArmStumps[]		= { "Tentacles_Left", "Tentacles_Right" };
static const char* const s_aszArmWeaponPositions[]	= { "LeftHand", "RightHand" };
static const EnumAISoundType s_aeArmPainSounds[]	= { kAIS_FconPopoffPain, kAIS_FconBazaPain };
static const EnumAISoundType s_aeArmDeathSounds[]	= { kAIS_FconPopoffDeath, kAIS_FconBazaDeath };

CAIGoalFConMonster::CAIGoalFConMonster()
{
	m_afArmHitPoints[kArm_Left]			= 30.f;
	m_afArmHitPoints[kArm_Right]		= 30.f;
	m_astrCommandObject[kArm_Left]		= "fconleft";
	m_astrCommandObject[kArm_Right]		= "fconright";

	for( int iArm = 0; iArm < kArm_Count; ++iArm )
	{
		m_abArmDestroyed[iArm]	= false;
		m_abArmCannotHurt[iArm]	= false;
	}
}

void CAIGoalFConMonster::Save(ILTMessage_Write *pMsg)
{
	super::Save(pMsg);

	for( int iArm = 0; iArm < kArm_Count; ++iArm )
	{
		SAVE_FLOAT(m_afArmHitPoints[iArm]);
		SAVE_STDSTRING(m_astrCommandObject[iArm]);
		SAVE_bool(m_abArmDestroyed[iArm]);
		SAVE_bool(m_abArmCannotHurt[iArm]);
	}
}

void CAIGoalFConMonster::Load(ILTMessage_Read *pMsg)
{
	super::Load(pMsg);

	for( int iArm = 0; iArm < kArm_Count; ++iArm )
	{
		LOAD_FLOAT(m_afArmHitPoints[iArm]);
		char szCommandObject[128];
		pMsg->ReadString( szCommandObject, sizeof(szCommandObject) );
		m_astrCommandObject[iArm] = szCommandObject;
		LOAD_bool(m_abArmDestroyed[iArm]);
		LOAD_bool(m_abArmCannotHurt[iArm]);
	}

	// The engine does not save the hidden pieces of a model.
	for( int iArm = 0; iArm < kArm_Count; ++iArm )
	{
		if( m_abArmDestroyed[iArm] )
		{
			ShowArmPieces( (EnumArm)iArm );
		}
	}
}

LTBOOL CAIGoalFConMonster::HandleNameValuePair(const char *szName, const char *szValue)
{
	ASSERT(szName && szValue);

	if( !stricmp(szName, "LEFTCOMMANDOBJECT") )
	{
		m_astrCommandObject[kArm_Left] = szValue;
	}
	else if( !stricmp(szName, "RIGHTCOMMANDOBJECT") )
	{
		m_astrCommandObject[kArm_Right] = szValue;
	}
	else if( !stricmp(szName, "LEFTHITPOINTS") )
	{
		m_afArmHitPoints[kArm_Left] = (LTFLOAT)atof(szValue);
	}
	else if( !stricmp(szName, "RIGHTHITPOINTS") )
	{
		m_afArmHitPoints[kArm_Right] = (LTFLOAT)atof(szValue);
	}
	else if( !stricmp(szName, "LEFTCANHURT") )
	{
		m_abArmCannotHurt[kArm_Left] = ( atoi(szValue) != 1 );
	}
	else if( !stricmp(szName, "RIGHTCANHURT") )
	{
		m_abArmCannotHurt[kArm_Right] = ( atoi(szValue) != 1 );
	}
	else if( !stricmp(szName, "LEFTARMDESTROY") )
	{
		if( atoi(szValue) == 1 ) DestroyArm(kArm_Left);
	}
	else if( !stricmp(szName, "RIGHTARMDESTROY") )
	{
		if( atoi(szValue) == 1 ) DestroyArm(kArm_Right);
	}
	else
	{
		return LTFALSE;
	}

	return LTTRUE;
}

// As retail: the node location of the skeleton gives the arm (0 left, 1 right).
// Other locations are the body. The goal only plays sounds; the level counts the hits.
LTBOOL CAIGoalFConMonster::HandleDamage(const DamageStruct& damage)
{
	ModelNode eNode = m_pAI->GetModelNodeLastHit();
	int iLocation = ( eNode == eModelNodeInvalid ) ? kArm_Left : (int)g_pModelButeMgr->GetSkeletonNodeLocation( m_pAI->GetModelSkeleton(), eNode );

	if( iLocation >= kArm_Count )
	{
		m_pAI->PlaySound( kAIS_FconCrownPain, LTTRUE );
		return LTFALSE;
	}

	if( m_abArmDestroyed[iLocation] )
	{
		return LTFALSE;
	}

	m_pAI->PlaySound( ( m_afArmHitPoints[iLocation] > 0.f ) ? s_aeArmPainSounds[iLocation] : s_aeArmDeathSounds[iLocation], LTTRUE );
	return LTFALSE;
}

bool CAIGoalFConMonster::IsWeaponPositionDisabled(const char* szPosition) const
{
	for( int iArm = 0; iArm < kArm_Count; ++iArm )
	{
		if( m_abArmDestroyed[iArm] && !stricmp( szPosition, s_aszArmWeaponPositions[iArm] ) )
		{
			return true;
		}
	}
	return false;
}

void CAIGoalFConMonster::DestroyArm( EnumArm eArm )
{
	AITRACE( AIShowGoals, ( m_pAI->m_hObject, "CAIGoalFConMonster: %s arm destroyed", ( eArm == kArm_Left ) ? "left" : "right" ) );

	m_abArmDestroyed[eArm] = true;
	ShowArmPieces( eArm );
	m_pAI->PlaySound( s_aeArmDeathSounds[eArm], LTTRUE );

	// As retail: the AI leaves the side of the destroyed arm.
	m_pAI->GetAttackSideCheckPosition( false );
	m_pAI->SetCurrentWeapon( m_pAI->GetCurrentWeaponType() );
}

void CAIGoalFConMonster::ShowArmPieces( EnumArm eArm )
{
	const char* const* aszPieces	= ( eArm == kArm_Left ) ? s_aszLeftArmPieces : s_aszRightArmPieces;
	const int cPieces				= ( eArm == kArm_Left ) ? (int)( sizeof(s_aszLeftArmPieces) / sizeof(s_aszLeftArmPieces[0]) ) : (int)( sizeof(s_aszRightArmPieces) / sizeof(s_aszRightArmPieces[0]) );

	HMODELPIECE hPiece;
	for( int iPiece = 0; iPiece < cPieces; ++iPiece )
	{
		if( g_pModelLT->GetPiece( m_pAI->m_hObject, aszPieces[iPiece], hPiece ) == LT_OK )
		{
			g_pModelLT->SetPieceHideStatus( m_pAI->m_hObject, hPiece, LTTRUE );
		}
		else
		{
			g_pLTServer->CPrint( "AI %s: no model piece %s to hide.", m_pAI->GetName(), aszPieces[iPiece] );
		}
	}

	if( g_pModelLT->GetPiece( m_pAI->m_hObject, s_aszArmStumps[eArm], hPiece ) == LT_OK )
	{
		g_pModelLT->SetPieceHideStatus( m_pAI->m_hObject, hPiece, LTFALSE );
	}
}
