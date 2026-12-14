// ----------------------------------------------------------------------- //
//
// MODULE  : AIGoalExitLevelByRezOut.cpp
//
// PURPOSE : The Tron AI goal that walks to an exit node, plays the
//           animation of the node's SmartObject, and removes the AI.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AIGoalExitLevelByRezOut.h"
#include "AIGoalButeMgr.h"
#include "AIGoalMgr.h"
#include "AIHuman.h"
#include "AIHumanState.h"
#include "AIUtils.h"
#include "AnimationMgr.h"

BEGIN_CLASS(AINodeExitLevelByRezOut)
	ADD_STRINGPROP_FLAG(SmartObject, "RezOut", PF_STATICLIST)
END_CLASS_DEFAULT(AINodeExitLevelByRezOut, AINodeExitLevel, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS(AINodeExitLevelByRezOut)
CMDMGR_END_REGISTER_CLASS(AINodeExitLevelByRezOut, AINodeExitLevel)

static const uint32 s_nNoSmartObject = (uint32)-1;

AINodeExitLevelByRezOut::AINodeExitLevelByRezOut()
{
	m_nSmartObjectID = s_nNoSmartObject;
}

void AINodeExitLevelByRezOut::ReadProp(ObjectCreateStruct *pocs)
{
	super::ReadProp(pocs);

	GenericProp gp;
	if( g_pLTServer->GetPropGeneric( "SmartObject", &gp ) == LT_OK && gp.m_String[0] )
	{
		AIGBM_SmartObjectTemplate* pSmartObject = g_pAIGoalButeMgr->GetSmartObjectTemplate( gp.m_String );
		if( pSmartObject )
		{
			m_nSmartObjectID = pSmartObject->nID;
		}
		else
		{
			g_pLTServer->CPrint( "AINodeExitLevelByRezOut %s: unknown SmartObject %s.", ::ToString( GetName() ), gp.m_String );
		}
	}
}

void AINodeExitLevelByRezOut::Save(ILTMessage_Write *pMsg)
{
	super::Save(pMsg);
	SAVE_DWORD( m_nSmartObjectID );
}

void AINodeExitLevelByRezOut::Load(ILTMessage_Read *pMsg)
{
	super::Load(pMsg);
	LOAD_DWORD( m_nSmartObjectID );
}

const char* AINodeExitLevelByRezOut::GetRezOutCommand()
{
	if( m_nSmartObjectID == s_nNoSmartObject )
	{
		return LTNULL;
	}

	AIGBM_SmartObjectTemplate* pSmartObject = g_pAIGoalButeMgr->GetSmartObjectTemplate( m_nSmartObjectID );
	if( !pSmartObject )
	{
		return LTNULL;
	}

	SMART_OBJECT_CMD_MAP::iterator it = pSmartObject->mapCmds.find( kNode_ExitLevelByRezOut );
	if( it == pSmartObject->mapCmds.end() || !it->second )
	{
		return LTNULL;
	}

	return g_pLTServer->GetStringData( it->second );
}


DEFINE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalExitLevelByRezOut, kGoal_ExitLevelByRezOut);

CAIGoalExitLevelByRezOut::CAIGoalExitLevelByRezOut()
{
	m_eNodeType = kNode_ExitLevelByRezOut;
	m_bRezOut = false;
}

void CAIGoalExitLevelByRezOut::Save(ILTMessage_Write *pMsg)
{
	super::Save(pMsg);
	SAVE_BOOL( m_bRezOut );
}

void CAIGoalExitLevelByRezOut::Load(ILTMessage_Read *pMsg)
{
	super::Load(pMsg);
	LOAD_BOOL( m_bRezOut );
}

void CAIGoalExitLevelByRezOut::RecalcImportance()
{
	if( m_bRezOut )
	{
		return;
	}

	super::RecalcImportance();
}

void CAIGoalExitLevelByRezOut::UpdateGoal()
{
	CAIState* pState = m_pAI->GetState();
	if( m_bRezOut )
	{
		if( pState->GetStateType() != kState_HumanAnimate ||
			pState->GetStateStatus() == kSStat_StateComplete )
		{
			RemoveAI();
		}
		return;
	}

	super::UpdateGoal();
}

void CAIGoalExitLevelByRezOut::HandleStateGoto()
{
	if( m_pAI->GetState()->GetStateStatus() == kSStat_StateComplete )
	{
		StartRezOut();
		return;
	}

	CAIGoalGuard::HandleStateGoto();
}

// The SmartObject command has the form "HumanUseObject Action=KnockOnDoor LockNode=FALSE".
static EnumAnimProp GetCommandAction( const char* szCmd )
{
	static const char s_szKey[] = "ACTION=";
	const size_t nKeyLen = sizeof(s_szKey) - 1;

	for( const char* p = szCmd; p && *p; ++p )
	{
		if( strnicmp( p, s_szKey, nKeyLen ) == 0 )
		{
			char szValue[64];
			size_t i = 0;
			p += nKeyLen;
			while( *p && *p != ' ' && *p != '\t' && i < sizeof(szValue) - 1 )
			{
				szValue[i++] = *p++;
			}
			szValue[i] = '\0';
			return CAnimationMgrList::GetPropFromName( szValue );
		}
	}

	return kAP_None;
}

void CAIGoalExitLevelByRezOut::StartRezOut()
{
	m_bRezOut = true;
	m_pGoalMgr->LockGoal( this );

	AINodeExitLevelByRezOut* pNode = (AINodeExitLevelByRezOut*)g_pLTServer->HandleToObject( m_hGuardNode );
	const char* szCmd = pNode ? pNode->GetRezOutCommand() : LTNULL;
	EnumAnimProp eAction = szCmd ? GetCommandAction( szCmd ) : kAP_None;

	CAnimationProps animProps;
	animProps.Set( kAPG_Posture, kAP_Stand );
	animProps.Set( kAPG_Action, eAction );
	if( eAction == kAP_None || !m_pAI->GetAnimationContext()->AnimationExists( animProps ) )
	{
		g_pLTServer->CPrint( "AI %s: no rez-out animation for the command \"%s\". The AI is removed at once.",
			m_pAI->GetName(), szCmd ? szCmd : "" );
		RemoveAI();
		return;
	}

	m_pAI->SetState( kState_HumanAnimate );
	CAIHumanStateAnimate* pStateAnimate = (CAIHumanStateAnimate*)m_pAI->GetState();
	pStateAnimate->SetAnimation( animProps, LTFALSE );
}

void CAIGoalExitLevelByRezOut::RemoveAI()
{
	m_pGoalMgr->UnlockGoal( this );
	m_fCurImportance = 0.f;
	SendTriggerMsgToObject( m_pAI, m_pAI->m_hObject, LTFALSE, "REMOVE" );
}
