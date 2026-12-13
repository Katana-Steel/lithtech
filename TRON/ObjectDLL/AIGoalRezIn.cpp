// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalRezIn.cpp
//
// PURPOSE : The Tron AI goal that plays the rez-in animation of a new AI,
//           then chases the player.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalRezIn.h"
#include "AIHumanState.h"
#include "AIGoalMgr.h"
#include "AIHuman.h"
#include "AIUtils.h"
#include "AnimationMgr.h"
#include "VersionMgr.h"
#include "CharacterMgr.h"
#include "PlayerObj.h"
#include "RelationMgr.h"

DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalRezIn, kGoal_RezIn);

// The retail animation files name the rez-in animation of some models only.
// The other models have an animation with this name and a REZINFX key.
static const char* const s_szRezInAnim = "RezIn";

// Retail importance of the goal after the rez-in, above the Chase template (20).
static const LTFLOAT s_fChaseImportance = 21.f;

CAIGoalRezIn::CAIGoalRezIn()
{
	m_bSeekTarget = LTTRUE;
	m_bStarted = false;
	m_bHidAI = false;
	m_hstrAnim = LTNULL;
}

CAIGoalRezIn::~CAIGoalRezIn()
{
	FREE_HSTRING( m_hstrAnim );
}

void CAIGoalRezIn::Save(ILTMessage_Write *pMsg)
{
	super::Save(pMsg);
	SAVE_BOOL( m_bStarted );
	SAVE_BOOL( m_bHidAI );
}

void CAIGoalRezIn::Load(ILTMessage_Read *pMsg)
{
	// Before this version, the goal was not a chase goal and saved no chase data.
	if( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronRezInChase )
	{
		super::Load(pMsg);
	}
	else
	{
		CAIGoalAbstract::Load(pMsg);
	}
	LOAD_BOOL( m_bStarted );
	LOAD_BOOL( m_bHidAI );
}

void CAIGoalRezIn::ActivateGoal()
{
	CAIGoalAbstractSearch::ActivateGoal();

	m_pGoalMgr->LockGoal(this);

	// Retail 0x101f3e40: without relation data for the player, the goal stays locked at importance 0.
	CPlayerObj* pPlayer = g_pCharacterMgr->FindRandomPlayer();
	if( pPlayer && !CRelationMgr::GetGlobalRelationMgr()->GetObjectRelationMgr( pPlayer->m_hObject ) )
	{
		g_pLTServer->CPrint("AI %s: the player has no relation data. The rez-in goal stops at importance 0.", m_pAI->GetName());
		m_fCurImportance = 0.f;
		return;
	}

	m_pAI->SetState( kState_HumanAnimate );
	m_bStarted = false;
	m_bHidAI = false;
	m_pAI->SetAwareness( kAware_Alert );
}

void CAIGoalRezIn::DeactivateGoal()
{
	ShowAI();
	super::DeactivateGoal();
}

void CAIGoalRezIn::UpdateGoal()
{
	m_pAI->SetAwareness( kAware_Alert );

	if( m_pAI->GetState()->GetStateType() == kState_HumanAnimate )
	{
		HandleStateRezIn();
		return;
	}

	super::UpdateGoal();
}

void CAIGoalRezIn::HandleStateRezIn()
{
	switch( m_pAI->GetState()->GetStateStatus() )
	{
		case kSStat_Initialized:
			if( !m_bStarted )
			{
				StartRezIn();
			}
			break;

		case kSStat_StateComplete:
			FinishRezIn();
			break;

		default:
			break;
	}
}

void CAIGoalRezIn::StartRezIn()
{
	m_bStarted = true;

	CAIHumanStateAnimate* pStateAnimate = (CAIHumanStateAnimate*)m_pAI->GetState();

	CAnimationProps animProps;
	animProps.Set( kAPG_Posture, kAP_Stand );
	animProps.Set( kAPG_Action, kAP_RezIn );
	if( m_pAI->GetAnimationContext()->AnimationExists( animProps ) )
	{
		// The retail RezIn animations show the AI with a "CMD MSG <CCharacter> (HIDDEN 0)" key.
		SendTriggerMsgToObject( m_pAI, m_pAI->m_hObject, LTFALSE, "HIDDEN 1" );
		m_bHidAI = true;
		pStateAnimate->SetAnimation( animProps, LTFALSE );
		return;
	}

	if( g_pLTServer->GetAnimIndex( m_pAI->m_hObject, s_szRezInAnim ) != INVALID_ANI )
	{
		// The animate state keeps this string. The goal frees it.
		FREE_HSTRING( m_hstrAnim );
		m_hstrAnim = g_pLTServer->CreateString( s_szRezInAnim );
		pStateAnimate->SetAnimation( m_hstrAnim, LTFALSE );
		return;
	}

	g_pLTServer->CPrint("AI %s: the model has no rez-in animation. Only the rez-in effect plays.", m_pAI->GetName());
	m_pAI->PlayRezInFX();
	FinishRezIn();
}

void CAIGoalRezIn::FinishRezIn()
{
	// After the first call, the goal is unlocked. Retail then keeps importance 1 for an AI without a weapon.
	if( !m_pGoalMgr->IsGoalLocked(this) )
	{
		return;
	}

	ShowAI();
	m_pGoalMgr->UnlockGoal(this);

	if( !m_pAI->GetPrimaryWeapon() && !m_pAI->HasHolsterString() )
	{
		g_pLTServer->CPrint("AI %s: no weapon after the rez-in. The AI does not chase.", m_pAI->GetName());
		m_fCurImportance = 1.f;
		return;
	}

	m_fCurImportance = s_fChaseImportance;
	AITRACE( AIShowGoals, ( m_pAI->m_hObject, "RezIn done: chase (%.2f)", m_fCurImportance ) );
	ActivateChase();
}

void CAIGoalRezIn::ShowAI()
{
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags( m_pAI->m_hObject, OFT_Flags, dwFlags );
	if( m_bHidAI && !(dwFlags & FLAG_VISIBLE) )
	{
		g_pLTServer->CPrint("AI %s: the rez-in animation did not show the AI. The goal shows it.", m_pAI->GetName());
		SendTriggerMsgToObject( m_pAI, m_pAI->m_hObject, LTFALSE, "HIDDEN 0" );
	}
	m_bHidAI = false;
}
