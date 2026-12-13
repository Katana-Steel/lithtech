#include "StdAfx.h"
#include "Thorne.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "ModelButeMgr.h"
#include "AttachButeMgr.h"
#include "WeaponMgr.h"
#include "Weapon.h"
#include "WeaponFireInfo.h"
#include "ServerUtilities.h"
#include "ServerSoundMgr.h"
#include "MsgIDs.h"
#include "Attachments.h"
#include "CharacterHitBox.h"
#include "VersionMgr.h"
#include "AIUtils.h"

LINKFROM_MODULE( Thorne );

// Port choice: retail uses 0.01 (0x100583d0, 0x10058af3). Above 100 Hz, Thorne then updates on every second frame,
// but the progressive damage of m_damage counts one frame per update. As c_fUpdateDelta of the AIs.
static const LTFLOAT c_fThorneUpdateDelta = UPDATE_NEXT_FRAME;

BEGIN_CLASS(ThorneBall)
END_CLASS_DEFAULT_FLAGS(ThorneBall, ShellArmor, NULL, NULL, CF_HIDDEN)

BEGIN_CLASS(CThorne)
	ADD_STRINGPROP_FLAG(ModelTemplate, "Default", 0)
	ADD_STRINGPROP_FLAG(SummonCmd, "", 0)
	ADD_STRINGPROP_FLAG(TargetObject, "", PF_OBJECTLINK)
	ADD_STRINGPROP_FLAG(Ammo, "", 0)
	ADD_STRINGPROP_FLAG(Weapon, "", 0)
END_CLASS_DEFAULT(CThorne, GameBase, NULL, NULL)

CMDMGR_BEGIN_REGISTER_CLASS( CThorne )
	CMDMGR_ADD_MSG( ALLOWSUMMON, 1, NULL, "ALLOWSUMMON" )
CMDMGR_END_REGISTER_CLASS( CThorne, GameBase )

uint32 ThorneBall::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	// As retail: the ball updates itself. The Prop update would stop the updates.
	if( messageID == MID_UPDATE )
	{
		UpdateBall();
		return GameBase::EngineMessageFn( messageID, pData, fData );
	}

	return ShellArmor::EngineMessageFn( messageID, pData, fData );
}

// As retail, the hit box of the ball surrounds Thorne: Thorne position, Thorne dims plus 16.
// The hit test then uses the node of the ball at the Thorne socket.
void ThorneBall::UpdateBall()
{
	SetNextUpdate( 0.001f );

	HOBJECT hHitBox = GetHitBoxObject();
	HOBJECT hParent = GetParentObject();
	if( !hHitBox || !hParent )
	{
		return;
	}

	LTVector vPos;
	g_pLTServer->GetObjectPos( hParent, &vPos );
	g_pLTServer->SetObjectPos( m_hObject, &vPos );

	LTVector vDims;
	g_pPhysicsLT->GetObjectDims( hParent, &vDims );
	vDims += LTVector( 16.0f, 16.0f, 16.0f );
	g_pPhysicsLT->SetObjectDims( m_hObject, &vDims, 0 );
	g_pPhysicsLT->SetObjectDims( hHitBox, &vDims, 0 );

	CCharacterHitBox* pHitBox = dynamic_cast<CCharacterHitBox*>( g_pLTServer->HandleToObject( hHitBox ) );
	if( pHitBox )
	{
		pHitBox->Update();
	}
}

void ThorneBall::GetOccluders( std::vector<IHitBoxUser*>& aOccluders )
{
	HOBJECT hParent = GetParentObject();
	IHitBoxUser* pParent = hParent ? dynamic_cast<IHitBoxUser*>( g_pLTServer->HandleToObject( hParent ) ) : LTNULL;
	if( pParent )
	{
		aOccluders.push_back( pParent );
	}
}

void ThorneBall::Show( bool bShow )
{
	g_pCommonLT->SetObjectFlags( m_hObject, OFT_Flags, bShow ? FLAG_VISIBLE : 0, FLAG_VISIBLE );
	SetState( bShow ? eShieldAttack : eShieldNormal );
}

void ThorneBall::ResetHealth( float fMaxHitPoints )
{
	m_damage.SetMaxHitPoints( fMaxHitPoints );
	m_damage.Reset( m_damage.GetMaxHitPoints(), m_damage.GetMaxArmorPoints(), m_damage.GetMaxEnergy() );
	m_damage.SetCanDamage( LTTRUE );
}

CThorne::CThorne() : GameBase( OT_MODEL )
{
	m_eState			= kThorne_CreateBall;
	m_fChargeEndTime	= 0.0f;
	m_bAnimDone			= false;
	m_bAllowSummon		= false;
	m_nWeaponId			= WMGR_INVALID_ID;
	m_nAmmoId			= WMGR_INVALID_ID;
	m_eModelSkeleton	= eModelSkeletonInvalid;
	m_eModelId			= eModelIdInvalid;
}

CThorne::~CThorne()
{
	if( m_hBall )
	{
		g_pLTServer->RemoveObject( m_hBall );
	}
	if( m_hHitBox )
	{
		g_pLTServer->RemoveObject( m_hHitBox );
	}
}

float CThorne::GetNodeRadius( ModelSkeleton eModelSkeleton, ModelNode eModelNode )
{
	return g_pModelButeMgr->GetSkeletonNodeHitRadius( eModelSkeleton, eModelNode );
}

void CThorne::GetOccluders( std::vector<IHitBoxUser*>& aOccluders )
{
	ThorneBall* pBall = GetBall();
	if( pBall )
	{
		aOccluders.push_back( pBall );
	}
}

uint32 CThorne::EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData )
{
	switch( messageID )
	{
		case MID_PRECREATE:
		{
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
			{
				ReadThorneProps( (ObjectCreateStruct*)pData );
			}
		}
		break;

		case MID_INITIALUPDATE:
		{
			if( fData != INITIALUPDATE_SAVEGAME )
			{
				InitialUpdate();
			}
		}
		break;

		case MID_UPDATE:
		{
			Update();
		}
		break;

		// As retail: after a saved game load, this starts the updates again.
		case MID_ALLOBJECTSCREATED:
		{
			SetNextUpdate( c_fThorneUpdateDelta );
		}
		break;

		case MID_MODELSTRINGKEY:
		{
			// The keys are Thorne actions, not commands for the command manager.
			HandleModelString( (ArgList*)pData );
			return 0;
		}

		case MID_SAVEOBJECT:
		{
			Save( (ILTMessage_Write*)pData );
		}
		break;

		case MID_LOADOBJECT:
		{
			Load( (ILTMessage_Read*)pData );
		}
		break;

		default : break;
	}

	return super::EngineMessageFn( messageID, pData, fData );
}

bool CThorne::OnTrigger( HOBJECT hSender, const CParsedMsg &cMsg )
{
	static CParsedMsg::CToken s_cTok_AllowSummon( "ALLOWSUMMON" );

	if( cMsg.GetArg(0) == s_cTok_AllowSummon )
	{
		m_bAllowSummon = true;
		return true;
	}

	return super::OnTrigger( hSender, cMsg );
}

void CThorne::ReadThorneProps( ObjectCreateStruct *pStruct )
{
	GenericProp genProp;

	if( g_pLTServer->GetPropGeneric( "ModelTemplate", &genProp ) == LT_OK )
	{
		ModelId eModelId = g_pModelButeMgr->GetModelId( genProp.m_String );
		if( eModelId == eModelIdInvalid )
		{
			g_pLTServer->CPrint( "CThorne %s: unknown ModelTemplate %s", pStruct->m_Name, genProp.m_String );
		}
		else
		{
			m_eModelId = eModelId;
			m_eModelSkeleton = g_pModelButeMgr->GetModelSkeleton( eModelId );
			const char* pszModel = g_pModelButeMgr->GetModelFilename( eModelId );
			if( pszModel && pszModel[0] )
			{
				LTStrCpy( pStruct->m_Filename, pszModel, sizeof(pStruct->m_Filename) );
			}
			g_pModelButeMgr->CopySkinFilenames( eModelId, 0, pStruct->m_SkinNames[0], MAX_CS_FILENAME_LEN+1 );
			g_pModelButeMgr->CopyRenderStyleFilenames( eModelId, pStruct );
		}
	}

	if( g_pLTServer->GetPropGeneric( "SummonCmd", &genProp ) == LT_OK )
	{
		m_strSummonCmd = genProp.m_String;
		if( !m_strSummonCmd.empty() && !g_pCmdMgr->IsValidCmd( m_strSummonCmd.c_str() ) )
		{
			g_pLTServer->CPrint( "CThorne %s: invalid summon command %s", pStruct->m_Name, m_strSummonCmd.c_str() );
		}
	}

	if( g_pLTServer->GetPropGeneric( "TargetObject", &genProp ) == LT_OK )
	{
		m_strTargetObject = genProp.m_String;
	}

	if( g_pLTServer->GetPropGeneric( "Ammo", &genProp ) == LT_OK && genProp.m_String[0] )
	{
		AMMO const* pAmmo = g_pWeaponMgr->GetAmmo( genProp.m_String );
		m_nAmmoId = pAmmo ? pAmmo->nId : WMGR_INVALID_ID;
		if( !pAmmo )
		{
			g_pLTServer->CPrint( "CThorne %s: unknown Ammo %s", pStruct->m_Name, genProp.m_String );
		}
	}

	if( g_pLTServer->GetPropGeneric( "Weapon", &genProp ) == LT_OK && genProp.m_String[0] )
	{
		WEAPON const* pWeapon = g_pWeaponMgr->GetWeapon( genProp.m_String );
		m_nWeaponId = pWeapon ? pWeapon->nId : WMGR_INVALID_ID;
		if( !pWeapon )
		{
			g_pLTServer->CPrint( "CThorne %s: unknown Weapon %s", pStruct->m_Name, genProp.m_String );
		}
	}

	// As retail: the model is not solid and does not take ray hits.
	pStruct->m_ObjectType = OT_MODEL;
	pStruct->m_Flags = ( pStruct->m_Flags & ~( FLAG_RAYHIT | FLAG_SOLID | FLAG_TOUCH_NOTIFY | FLAG_GRAVITY ) ) | FLAG_VISIBLE | FLAG_MODELKEYS;
}

void CThorne::InitialUpdate()
{
	CreateHitBox();
	CreateBall();

	m_Weapons.Init( m_hObject );
	if( m_nWeaponId != WMGR_INVALID_ID )
	{
		m_Weapons.ObtainWeapon( m_nWeaponId );
	}

	SetState( kThorne_CreateBall );
	SetNextUpdate( c_fThorneUpdateDelta );

	CAutoMessage cMsg;
	cMsg.Writeuint8( SFX_CLIENTFXUSER_ID );
	cMsg.Writeuint8( (uint8)m_eModelId );
	g_pLTServer->SetObjectSFXMessage( m_hObject, cMsg.Read() );
}

void CThorne::CreateHitBox()
{
	HCLASS hClass = g_pLTServer->GetClass( "CCharacterHitBox" );
	if( !hClass )
	{
		g_pLTServer->CPrint( "CThorne: no class CCharacterHitBox. Thorne has no hit box." );
		return;
	}

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT( ocs );
	g_pLTServer->GetObjectPos( m_hObject, &ocs.m_Pos );
	g_pLTServer->GetObjectRotation( m_hObject, &ocs.m_Rotation );

	CCharacterHitBox* pHitBox = dynamic_cast<CCharacterHitBox*>( (LPBASECLASS)g_pLTServer->CreateObject( hClass, &ocs ) );
	if( !pHitBox )
	{
		g_pLTServer->CPrint( "CThorne: the hit box is not created." );
		return;
	}

	m_hHitBox = pHitBox->m_hObject;
	pHitBox->Init( m_hObject, this );
	pHitBox->SetDimsToModel();
}

void CThorne::CreateBall()
{
	int nAttachmentId = g_pAttachButeMgr->GetAttachmentIDByName( "ThorneBall" );
	if( nAttachmentId < 0 )
	{
		g_pLTServer->CPrint( "CThorne: no attachment ThorneBall. Thorne has no ball." );
		return;
	}

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT( ocs );
	ocs.m_Flags = FLAG_VISIBLE | FLAG_GOTHRUWORLD;
	ocs.m_Flags2 |= FLAG2_DYNAMICDIRLIGHT;
	ocs.m_NextUpdate = 1.0f;

	char szClass[128] = "";
	g_pAttachButeMgr->GetAttachmentClass( nAttachmentId, szClass, sizeof(szClass) );
	g_pAttachButeMgr->GetAttachmentModel( nAttachmentId, ocs.m_Filename, sizeof(ocs.m_Filename) );
	g_pAttachButeMgr->CopyAttachmentSkins( nAttachmentId, ocs.m_SkinNames[0], MAX_CS_FILENAME_LEN+1 );
	g_pAttachButeMgr->CopyAttachmentRenderStyles( nAttachmentId, ocs.m_RenderStyleNames[0], MAX_CS_FILENAME_LEN+1 );
	if( g_pAttachButeMgr->GetAttachmentTranslcuent( nAttachmentId ) )
	{
		ocs.m_Flags2 |= FLAG2_FORCETRANSLUCENT;
	}

	HCLASS hClass = g_pLTServer->GetClass( szClass );
	if( !hClass )
	{
		g_pLTServer->CPrint( "CThorne: no class %s for the ball. Thorne has no ball.", szClass );
		return;
	}

	char szProperties[256] = "";
	g_pAttachButeMgr->GetAttachmentProperties( nAttachmentId, szProperties, sizeof(szProperties) );
	ThorneBall* pBall = dynamic_cast<ThorneBall*>( (LPBASECLASS)g_pLTServer->CreateObjectProps( hClass, &ocs, szProperties ) );
	if( !pBall )
	{
		g_pLTServer->CPrint( "CThorne: the ball of class %s is not created.", szClass );
		return;
	}

	const ThorneButes& butes = GetThorneButes();
	LTVector vOffset( 0.0f, 0.0f, 0.0f );
	LTRotation rOffset;
	HATTACHMENT hAttachment;
	if( g_pLTServer->CreateAttachment( m_hObject, pBall->m_hObject, const_cast<char*>( butes.strFireSocket.c_str() ), &vOffset, &rOffset, &hAttachment ) != LT_OK )
	{
		g_pLTServer->CPrint( "CThorne: cannot attach the ball to the socket %s.", butes.strFireSocket.c_str() );
	}
	SendTriggerMsgToObject( this, pBall->m_hObject, LTFALSE, KEY_ATTACH );

	pBall->ResetHealth( butes.fBaseBallHealth );
	pBall->Show( false );
	m_hBall = pBall->m_hObject;
}

ThorneBall* CThorne::GetBall()
{
	return m_hBall ? dynamic_cast<ThorneBall*>( g_pLTServer->HandleToObject( m_hBall ) ) : LTNULL;
}

bool CThorne::GetFireSocketPos( LTVector &vPos )
{
	HMODELSOCKET hSocket;
	LTransform transform;
	if( g_pModelLT->GetSocket( m_hObject, const_cast<char*>( GetThorneButes().strFireSocket.c_str() ), hSocket ) != LT_OK ||
		g_pModelLT->GetSocketTransform( m_hObject, hSocket, transform, LTTRUE ) != LT_OK )
	{
		g_pLTServer->GetObjectPos( m_hObject, &vPos );
		return false;
	}

	vPos = transform.m_Pos;
	return true;
}

void CThorne::Update()
{
	// As retail: without its ball, Thorne stops.
	if( !GetBall() )
	{
		return;
	}

	if( !m_hTarget && !m_strTargetObject.empty() )
	{
		HOBJECT hTarget;
		if( FindNamedObject( m_strTargetObject.c_str(), hTarget ) == LT_OK )
		{
			m_hTarget = hTarget;
		}
	}

	SetNextUpdate( c_fThorneUpdateDelta );

	CCharacterHitBox* pHitBox = m_hHitBox ? dynamic_cast<CCharacterHitBox*>( g_pLTServer->HandleToObject( m_hHitBox ) ) : LTNULL;
	if( pHitBox )
	{
		pHitBox->Update();
	}

	if( !m_bAnimDone )
	{
		uint32 dwState = 0;
		g_pModelLT->GetPlaybackState( m_hObject, MAIN_TRACKER, dwState );
		m_bAnimDone = ( dwState & MS_PLAYDONE ) != 0;
	}

	UpdateState();
}

void CThorne::UpdateState()
{
	ThorneBall* pBall = GetBall();

	switch( m_eState )
	{
		case kThorne_Disrupt:
			if( m_bAnimDone )
			{
				if( m_bAllowSummon )
				{
					m_bAllowSummon = false;
					SetState( kThorne_Summon );
				}
				else
				{
					SetState( kThorne_Angry );
				}
			}
			break;

		case kThorne_Summon:
		case kThorne_Angry:
		case kThorne_ThrowBall:
			if( m_bAnimDone )
			{
				SetState( kThorne_CreateBall );
			}
			break;

		case kThorne_CreateBall:
			if( pBall && pBall->IsDead() )
			{
				SetState( kThorne_Disrupt );
			}
			else if( m_bAnimDone )
			{
				SetState( kThorne_ChargeBall );
			}
			break;

		case kThorne_ChargeBall:
			if( pBall && pBall->IsDead() )
			{
				SetState( kThorne_Disrupt );
			}
			else if( g_pLTServer->GetTime() >= m_fChargeEndTime )
			{
				SetState( kThorne_ThrowBall );
			}
			else if( m_bAnimDone )
			{
				m_bAnimDone = false;
				PlayStateAnimation();
			}
			break;

		default : break;
	}
}

void CThorne::SetState( EnumThorneState eState )
{
	AITRACE( AIShowStates, ( m_hObject, "CThorne: state %d", (int)eState ) );

	m_eState = eState;
	m_bAnimDone = false;

	SendAttachFX( "RESET_ATTACHFX" );
	ThorneBall* pBall = GetBall();
	if( pBall )
	{
		pBall->Show( false );
	}

	PlayStateAnimation();

	LTVector vSocketPos;
	switch( m_eState )
	{
		case kThorne_Disrupt:
			GetFireSocketPos( vSocketPos );
			// Retail 0x10059313 also gives no rotation: PlayClientFX logs an error and the effect never plays.
			PlayClientFX( "DEATHFX_thornboss_dissipate", LTNULL, &vSocketPos );
			break;

		case kThorne_CreateBall:
			if( pBall )
			{
				pBall->ResetHealth( GetThorneButes().fBaseBallHealth );
				pBall->Show( true );
			}
			break;

		case kThorne_ChargeBall:
		{
			const ThorneButes& butes = GetThorneButes();
			m_fChargeEndTime = g_pLTServer->GetTime() + GetRandom( butes.fChargeTimeMin, butes.fChargeTimeMax );
			if( pBall )
			{
				pBall->Show( true );
			}
			SendAttachFX( "SHOW_ATTACHFX 2" );
		}
		break;

		case kThorne_ThrowBall:
		{
			GetFireSocketPos( vSocketPos );
			LTRotation rRot;
			PlayClientFX( "DEATHFX_thornboss_fire", LTNULL, &vSocketPos, &rRot );
		}
		break;

		default : break;
	}
}

void CThorne::PlayStateAnimation()
{
	const std::vector<std::string>& astrAnims = GetThorneButes().astrAnimations[m_eState];
	if( astrAnims.empty() )
	{
		return;
	}

	const std::string& strAnim = astrAnims[ GetRandom( 0, (int)astrAnims.size() - 1 ) ];
	HMODELANIM hAnim;
	if( g_pModelLT->GetAnimIndex( m_hObject, const_cast<char*>( strAnim.c_str() ), hAnim ) != LT_OK || hAnim == INVALID_MODEL_ANIM )
	{
		g_pLTServer->CPrint( "CThorne: no animation %s in the model.", strAnim.c_str() );
		m_bAnimDone = true;
		return;
	}

	HMODELANIM hCurAnim = INVALID_MODEL_ANIM;
	g_pModelLT->GetCurAnim( m_hObject, MAIN_TRACKER, hCurAnim );
	if( hCurAnim == hAnim )
	{
		g_pModelLT->ResetAnim( m_hObject, MAIN_TRACKER );
	}
	else
	{
		g_pModelLT->SetCurAnim( m_hObject, MAIN_TRACKER, hAnim );
	}
	g_pModelLT->SetLooping( m_hObject, MAIN_TRACKER, false );

	LTVector vDims;
	if( g_pCommonLT->GetModelAnimUserDims( m_hObject, &vDims, hAnim ) == LT_OK )
	{
		g_pPhysicsLT->SetObjectDims( m_hObject, &vDims, 0 );
		CCharacterHitBox* pHitBox = m_hHitBox ? dynamic_cast<CCharacterHitBox*>( g_pLTServer->HandleToObject( m_hHitBox ) ) : LTNULL;
		if( pHitBox )
		{
			pHitBox->SetDimsToModel();
		}
	}
}

void CThorne::HandleModelString( ArgList *pArgList )
{
	if( !pArgList || pArgList->argc < 1 || !pArgList->argv[0] )
	{
		return;
	}

	const char* pszKey = pArgList->argv[0];

	if( !stricmp( pszKey, "FIRE" ) )
	{
		Fire();
	}
	else if( !stricmp( pszKey, "SUMMON" ) )
	{
		// As retail: the key does not check m_bAllowSummon. That flag only
		// chooses the Summon state after a disruption.
		if( !m_strSummonCmd.empty() )
		{
			g_pCmdMgr->Process( m_strSummonCmd.c_str(), m_hObject, LTNULL );
		}
	}
	else if( !stricmp( pszKey, "PLAYSOUND" ) || !stricmp( pszKey, "BUTE_SOUND_KEY" ) )
	{
		if( pArgList->argc >= 2 && pArgList->argv[1] )
		{
			g_pServerSoundMgr->PlaySoundFromObject( m_hObject, pArgList->argv[1] );
		}
	}
	else if( !stricmp( pszKey, "CREATEBALL" ) )
	{
		SendAttachFX( "SHOW_ATTACHFX 1" );
	}
}

void CThorne::Fire()
{
	if( !m_hTarget )
	{
		g_pLTServer->CPrint( "CThorne: no target object %s. Thorne does not fire.", m_strTargetObject.c_str() );
		return;
	}

	m_Weapons.ChangeWeapon( m_nWeaponId );
	CWeapon* pWeapon = m_Weapons.GetCurWeapon();
	if( !pWeapon )
	{
		g_pLTServer->CPrint( "CThorne: no weapon. Thorne does not fire." );
		return;
	}

	m_Weapons.SetAmmo( m_nAmmoId );
	pWeapon->ReloadClip( LTFALSE, -1, m_nAmmoId );

	LTVector vTarget;
	g_pLTServer->GetObjectPos( m_hTarget, &vTarget );
	vTarget += GetThorneButes().vFireOffset;

	LTVector vFirePos;
	GetFireSocketPos( vFirePos );

	WeaponFireInfo info;
	info.hFiredFrom		= m_hObject;
	info.hTestObj		= m_hTarget;
	info.hObjectTarget	= m_hTarget;
	info.vPath			= vTarget - vFirePos;
	info.vFirePos		= vFirePos;
	info.vFlashPos		= vFirePos;
	info.fPerturbU		= 0.0f;
	info.fPerturbR		= 0.0f;
	info.nFireTimestamp	= (uint32)( g_pLTServer->GetTime() * 1000.0f );
	pWeapon->Fire( info );
}

void CThorne::SendAttachFX( const char* pCommand )
{
	CAutoMessage cMsg;
	cMsg.Writeuint8( MID_SFX_MESSAGE );
	cMsg.Writeuint8( SFX_CLIENTFXUSER_ID );
	cMsg.WriteObject( m_hObject );
	cMsg.Writeuint8( CLIENTFXUSER_COMMAND );
	cMsg.WriteString( pCommand );
	g_pLTServer->SendToClient( cMsg.Read(), LTNULL, MESSAGE_GUARANTEED );
}

void CThorne::Save( ILTMessage_Write *pMsg )
{
	SAVE_BYTE( m_eState );
	SAVE_TIME( m_fChargeEndTime );
	SAVE_bool( m_bAnimDone );
	SAVE_bool( m_bAllowSummon );
	SAVE_STDSTRING( m_strSummonCmd );
	SAVE_STDSTRING( m_strTargetObject );
	SAVE_HOBJECT( m_hBall );
	SAVE_BYTE( m_nWeaponId );
	SAVE_BYTE( m_nAmmoId );
	m_Weapons.Save( pMsg, 0 );
	SAVE_HOBJECT( m_hHitBox );
	SAVE_BYTE( m_eModelSkeleton );
}

void CThorne::Load( ILTMessage_Read *pMsg )
{
	LOAD_BYTE_CAST( m_eState, EnumThorneState );
	LOAD_TIME( m_fChargeEndTime );
	LOAD_bool( m_bAnimDone );
	LOAD_bool( m_bAllowSummon );
	char szString[256];
	pMsg->ReadString( szString, sizeof(szString) );
	m_strSummonCmd = szString;
	pMsg->ReadString( szString, sizeof(szString) );
	m_strTargetObject = szString;
	LOAD_HOBJECT( m_hBall );
	LOAD_BYTE( m_nWeaponId );
	LOAD_BYTE( m_nAmmoId );
	m_Weapons.Load( pMsg, 0 );
	if( g_pVersionMgr->GetCurrentSaveVersion() >= CVersionMgr::kSaveVersion__TronThorneHitBox )
	{
		LOAD_HOBJECT( m_hHitBox );
		LOAD_BYTE_CAST( m_eModelSkeleton, ModelSkeleton );
	}
}
