#include "StdAfx.h"
#include "SecRezzer.h"
#include "ModelButeMgr.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "CharacterMgr.h"
#include "ServerSoundMgr.h"
#include "TronPlayerObj.h"
#include "PSets.h"
#include "ObjectMsgs.h"
#include "MsgIDs.h"

BaseClass *SpawnObjectTemplate(const char *pszSpawn, const char *pName, const LTVector& vPos, const LTRotation& rRot);

BEGIN_CLASS(SecRezzer)
	ADD_STRINGPROP_FLAG(Target, "", PF_OBJECTLINK)
	ADD_STRINGPROP(SpawnSound, "")
	ADD_REALPROP_FLAG(SoundRadius, 500.0f, PF_RADIUS)
	ADD_STRINGPROP_FLAG(InitialCommand, "", PF_NOTIFYCHANGE)
	ADD_DESTRUCTIBLE_AGGREGATE(PF_GROUP(1), 0)
	ADD_PSETS_PROP(PF_GROUP(2))
	ADD_LONGINTPROP(MaxActive, 1)
	ADD_LONGINTPROP(NumberToSpawn, 1)
	ADD_STRINGPROP_FLAG(InvalidPSetCommand, "", PF_NOTIFYCHANGE)
	ADD_STRINGPROP(ModelTemplate, "SecRezzer")
END_CLASS_DEFAULT_FLAGS(SecRezzer, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( SecRezzer )
	CMDMGR_ADD_MSG( ON, -1, NULL, "ON [name]" )
	CMDMGR_ADD_MSG( OFF, 1, NULL, "OFF" )
	CMDMGR_ADD_MSG( IDLE, 1, NULL, "IDLE" )
	CMDMGR_ADD_MSG( ADDPSET, 2, NULL, "ADDPSET <digits>" )
	CMDMGR_ADD_MSG( REMOVEPSET, 2, NULL, "REMOVEPSET <digits>" )
	CMDMGR_ADD_MSG( HOOKSENDER, 1, NULL, "HOOKSENDER" )
CMDMGR_END_REGISTER_CLASS( SecRezzer, GameBase )

namespace
{
	// A rez point is busy if a character stands this close to it.
	const float kRezPointClearRadius = 36.0f;
	const float kUpdateDelta = 0.001f;
	enum { kSkinNormal = 0, kSkinOff = 1, kSkinOn = 2, kSkinSpawn = 3 };
}

SecRezzer::SecRezzer() : GameBase(OT_MODEL)
{
	m_eState = kState_Start;
	m_nMaxActive = 1;
	m_nNumberToSpawn = 1;
	m_nToSpawn = 0;
	m_byPSets = 0;
	m_nModelId = eModelIdInvalid;
	m_fSoundRadius = 500.0f;
	m_bAnimLoop = false;
	AddAggregate(&m_damage);
	m_ActivateTypeHandler.Init( this, SFX_CLIENTFXANDACTIVATETYPE_ID );
}

SecRezzer::~SecRezzer()
{
}

void SecRezzer::AddRezPoint(const LTVector& vPos, const LTRotation& rRot)
{
	RezPoint point = { vPos, rRot };
	m_aRezPoints.push_back(point);
}

uint32 SecRezzer::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
			{
				ReadProp((ObjectCreateStruct*)pData);
			}
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			SetDimsFromAnim();
			if( fData != INITIALUPDATE_SAVEGAME )
			{
				InitialUpdate();
			}
			return dwRet;
		}

		case MID_UPDATE:
		{
			Update();
			return LT_OK;
		}

		case MID_MODELSTRINGKEY:
		{
			HandleModelString((ArgList*)pData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_SAVEOBJECT:
		{
			Save((ILTMessage_Write*)pData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_LOADOBJECT:
		{
			Load((ILTMessage_Read*)pData);
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void SecRezzer::ReadProp(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	if( g_pLTServer->GetPropGeneric("Target", &genProp) == LT_OK ) m_sTarget = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("SpawnSound", &genProp) == LT_OK ) m_sSpawnSound = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("SoundRadius", &genProp) == LT_OK ) m_fSoundRadius = genProp.m_Float;
	if( g_pLTServer->GetPropGeneric("InitialCommand", &genProp) == LT_OK ) m_sInitialCommand = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("InvalidPSetCommand", &genProp) == LT_OK ) m_sInvalidPSetCommand = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("MaxActive", &genProp) == LT_OK ) m_nMaxActive = genProp.m_Long;
	if( g_pLTServer->GetPropGeneric("NumberToSpawn", &genProp) == LT_OK ) m_nNumberToSpawn = genProp.m_Long;
	HANDLE_READ_PSETS_PROPS(m_byPSets);

	const char* szModel = "SecRezzer";
	if( g_pLTServer->GetPropGeneric("ModelTemplate", &genProp) == LT_OK && genProp.m_String[0] )
	{
		szModel = genProp.m_String;
	}
	m_nModelId = g_pModelButeMgr->GetModelId(szModel);
	const char* pFilename = (m_nModelId != eModelIdInvalid) ? g_pModelButeMgr->GetModelFilename((ModelId)m_nModelId) : LTNULL;
	if( !pFilename || !pFilename[0] )
	{
		g_pLTServer->CPrint("SecRezzer: model template %s does not exist", szModel);
		return;
	}

	SAFE_STRCPY(pStruct->m_Filename, pFilename);
	g_pModelButeMgr->CopySkinFilenames((ModelId)m_nModelId, 0, pStruct->m_SkinNames[0], MAX_CS_FILENAME_LEN+1);
	g_pModelButeMgr->CopyRenderStyleFilenames((ModelId)m_nModelId, pStruct);
	pStruct->m_Flags |= FLAG_VISIBLE | FLAG_SOLID | FLAG_RAYHIT | FLAG_MODELKEYS;
}

// The engine does not save the dims.
void SecRezzer::SetDimsFromAnim()
{
	LTVector vDims;
	HMODELANIM hAnim = g_pLTServer->GetModelAnimation(m_hObject);
	if( hAnim != INVALID_ANI && g_pCommonLT->GetModelAnimUserDims(m_hObject, &vDims, hAnim) == LT_OK )
	{
		g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0);
	}
}

void SecRezzer::InitialUpdate()
{
	m_damage.SetCanDamage(LTFALSE);

	SET_OBJECT_PSETS_USER_FLAGS(m_hObject, m_byPSets);
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_IGNORE_PROJECTILES, USRFLG_IGNORE_PROJECTILES);

	m_ActivateTypeHandler.SetActivateType( "Disable Secrezzer" );
	m_ActivateTypeHandler.SetState( ACTIVATETYPE::eOn, false );
	CreateSFXMsg();

	SetNextUpdate(kUpdateDelta);
}

// As retail: one special FX message for the ClientFX of the model (the console screens) and the activate type.
void SecRezzer::CreateSFXMsg()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8( SFX_CLIENTFXANDACTIVATETYPE_ID );
	cMsg.Writeuint8( (uint8)m_nModelId );
	m_ActivateTypeHandler.WriteActivateTypeMsg( cMsg );
	g_pLTServer->SetObjectSFXMessage( m_hObject, cMsg.Read() );
}

void SecRezzer::PlayAnim(const char* szAnim, bool bLoop)
{
	HMODELANIM hAnim = g_pLTServer->GetAnimIndex(m_hObject, const_cast<char*>(szAnim));
	if( hAnim == INVALID_ANI )
	{
		g_pLTServer->CPrint("SecRezzer %s: the model has no animation %s", GetObjectName(m_hObject), szAnim);
		return;
	}
	g_pModelLT->SetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
	g_pModelLT->SetLooping(m_hObject, MAIN_TRACKER, bLoop);
	m_bAnimLoop = bLoop;
	g_pModelLT->ResetAnim(m_hObject, MAIN_TRACKER);
}

bool SecRezzer::IsAnimDone()
{
	uint32 dwFlags = 0;
	g_pModelLT->GetPlaybackState(m_hObject, MAIN_TRACKER, dwFlags);
	return ( dwFlags & MS_PLAYDONE ) != 0;
}

void SecRezzer::SetSkin(int nSkin)
{
	if( m_nModelId == eModelIdInvalid )
		return;

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	SAFE_STRCPY(ocs.m_Filename, g_pModelButeMgr->GetModelFilename((ModelId)m_nModelId));
	char szSkins[MAX_MODEL_TEXTURES][MAX_CS_FILENAME_LEN+1];
	g_pModelButeMgr->CopySkinFilenames((ModelId)m_nModelId, 0, szSkins[0], MAX_CS_FILENAME_LEN+1);
	if( !szSkins[nSkin][0] )
	{
		g_pLTServer->CPrint("SecRezzer %s: the model has no skin %d", GetObjectName(m_hObject), nSkin);
		return;
	}
	SAFE_STRCPY(ocs.m_SkinNames[0], szSkins[nSkin]);
	g_pModelButeMgr->CopyRenderStyleFilenames((ModelId)m_nModelId, &ocs);

	// A file change resets the animation: keep the current one.
	HMODELANIM hAnim = INVALID_ANI;
	uint32 nTime = 0;
	g_pModelLT->GetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
	g_pModelLT->GetCurAnimTime(m_hObject, MAIN_TRACKER, nTime);

	g_pCommonLT->SetObjectFilenames(m_hObject, &ocs);

	if( hAnim != INVALID_ANI )
	{
		g_pModelLT->SetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
		g_pModelLT->SetLooping(m_hObject, MAIN_TRACKER, m_bAnimLoop);
		g_pModelLT->SetCurAnimTime(m_hObject, MAIN_TRACKER, nTime);
	}
}

int SecRezzer::CountActive()
{
	std::vector<LTObjRef>::iterator it = m_aSpawned.begin();
	while( it != m_aSpawned.end() )
	{
		if( !*it )
			it = m_aSpawned.erase(it);
		else
			++it;
	}
	return (int)m_aSpawned.size();
}

void SecRezzer::Update()
{
	switch( m_eState )
	{
		case kState_Start:
			PlayAnim("Idle", true);
			SetSkin(kSkinNormal);
			m_eState = kState_Ready;
			break;

		case kState_Ready:
			if( CountActive() <= m_nMaxActive - m_nNumberToSpawn )
			{
				g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_CAN_ACTIVATE, USRFLG_CAN_ACTIVATE);
			}
			break;

		case kState_Select:
			g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, 0, USRFLG_CAN_ACTIVATE);
			SetSkin(kSkinOn);
			PlayAnim("Select", false);
			m_eState = kState_WaitSelect;
			break;

		case kState_WaitSelect:
			if( IsAnimDone() ) m_eState = kState_Run;
			break;

		case kState_Run:
			PlayAnim("Run", false);
			SetSkin(kSkinOn);
			m_damage.SetCanDamage(LTTRUE);
			m_eState = kState_WaitRun;
			break;

		case kState_WaitRun:
			if( IsAnimDone() )
			{
				PlayAnim("Open", false);
				m_eState = kState_Open;
			}
			break;

		case kState_Open:
			if( m_nToSpawn > 0 )
			{
				m_eState = kState_Run;
			}
			else
			{
				m_damage.SetCanDamage(LTFALSE);
				m_eState = kState_Deselect;
			}
			break;

		case kState_Deselect:
			PlayAnim("Deselect", false);
			m_nToSpawn = 0;
			SetSkin(kSkinNormal);
			m_eState = kState_WaitDeselect;
			break;

		case kState_WaitDeselect:
			if( IsAnimDone() )
			{
				PlayAnim("Idle", true);
				m_eState = kState_Ready;
				g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, USRFLG_CAN_ACTIVATE, USRFLG_CAN_ACTIVATE);
			}
			break;

		case kState_Disable:
			g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, 0, USRFLG_CAN_ACTIVATE);
			m_damage.SetCanDamage(LTFALSE);
			SetSkin(kSkinOff);
			PlayAnim("Disable", false);
			m_ActivateTypeHandler.SetDisabled(true);
			CreateSFXMsg();
			m_eState = kState_WaitDisable;
			break;

		case kState_WaitDisable:
			if( IsAnimDone() )
			{
				PlayAnim("Disabled", true);
				m_eState = kState_Disabled;
			}
			break;

		case kState_Disabled:
			break;
	}

	SetNextUpdate(kUpdateDelta);
}

void SecRezzer::HandleModelString(ArgList* pArgList)
{
	if( !pArgList || pArgList->argc < 1 || !pArgList->argv[0] )
		return;

	const char* szKey = pArgList->argv[0];
	if( !stricmp(szKey, "SPAWN") )
	{
		Spawn();
	}
	else if( !stricmp(szKey, "DEATHFX") && pArgList->argc > 1 )
	{
		PlayClientFX(const_cast<char*>(pArgList->argv[1]), m_hObject);
	}
	else if( !stricmp(szKey, "BUTE_SOUND_KEY") && pArgList->argc > 1 )
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, pArgList->argv[1]);
	}
}

void SecRezzer::Spawn()
{
	if( m_nToSpawn <= 0 )
		return;

	if( !m_sSpawnSound.empty() )
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_sSpawnSound.c_str(), m_fSoundRadius, SOUNDPRIORITY_MISC_MEDIUM);
	}

	std::vector<int> aFree;
	for( int i = 0; i < (int)m_aRezPoints.size(); i++ )
	{
		CTList<CCharacter*> lstChars;
		if( !g_pCharacterMgr->FindCharactersWithinRadius(&lstChars, m_aRezPoints[i].vPos, kRezPointClearRadius) )
		{
			aFree.push_back(i);
		}
	}
	if( aFree.empty() )
	{
		if( m_aRezPoints.empty() )
		{
			g_pLTServer->CPrint("SecRezzer %s: no SecRezzerPoint names this object", GetObjectName(m_hObject));
		}
		return;
	}

	const RezPoint& point = m_aRezPoints[aFree[GetRandom(0, (int)aFree.size() - 1)]];
	SetSkin(kSkinSpawn);

	BaseClass* pObj = SpawnObjectTemplate(m_sTarget.c_str(), m_sSpawnName.c_str(), point.vPos, point.rRot);
	if( !pObj )
	{
		g_pLTServer->CPrint("SecRezzer %s: cannot spawn the template %s", GetObjectName(m_hObject), m_sTarget.c_str());
		return;
	}

	m_aSpawned.push_back(LTObjRef(pObj->m_hObject));
	if( !m_sInitialCommand.empty() && g_pCmdMgr->IsValidCmd(m_sInitialCommand.c_str()) )
	{
		g_pCmdMgr->Process(m_sInitialCommand.c_str(), this, pObj);
	}
	--m_nToSpawn;
}

uint32 SecRezzer::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	uint32 messageID = pMsg->Readuint32();
	pMsg->SeekTo(0);

	uint32 dwRet = GameBase::ObjectMessageFn(hSender, pMsg);

	if( messageID == MID_DAMAGE && m_damage.IsDead() &&
		m_eState != kState_Disable && m_eState != kState_WaitDisable && m_eState != kState_Disabled )
	{
		m_eState = kState_Disable;
	}
	return dwRet;
}

void SecRezzer::HandleActivate(HOBJECT hSender)
{
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags(m_hObject, OFT_User, dwFlags);
	if( !(dwFlags & USRFLG_CAN_ACTIVATE) || !IsPlayer(hSender) )
		return;

	CTronPlayerObj* pPlayer = dynamic_cast<CTronPlayerObj*>(g_pLTServer->HandleToObject(hSender));
	if( !pPlayer )
		return;

	if( (pPlayer->GetPSets() & m_byPSets) == m_byPSets )
	{
		if( m_eState == kState_Start || m_eState == kState_Ready )
		{
			m_eState = kState_Disable;
			m_damage.HandleDestruction(hSender);
		}
		return;
	}

	if( !m_sInvalidPSetCommand.empty() && g_pCmdMgr->IsValidCmd(m_sInvalidPSetCommand.c_str()) )
	{
		g_pCmdMgr->Process(m_sInvalidPSetCommand.c_str(), this, this);
	}
	g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "SecrezzerInvalidPSet");
}

static uint8 ParsePSetDigits(const char* szDigits)
{
	uint8 byPSets = 0;
	for( int i = 0; szDigits && szDigits[i] && i < 8; i++ )
	{
		if( szDigits[i] >= '1' && szDigits[i] <= '8' )
			byPSets |= 1 << (szDigits[i] - '1');
	}
	return byPSets;
}

bool SecRezzer::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");
	static CParsedMsg::CToken s_cTok_On("ON");
	static CParsedMsg::CToken s_cTok_Off("OFF");
	static CParsedMsg::CToken s_cTok_Idle("IDLE");
	static CParsedMsg::CToken s_cTok_AddPSet("ADDPSET");
	static CParsedMsg::CToken s_cTok_RemovePSet("REMOVEPSET");
	static CParsedMsg::CToken s_cTok_HookSender("HOOKSENDER");

	if( cMsg.GetArg(0) == s_cTok_Activate )
	{
		HandleActivate(hSender);
	}
	else if( cMsg.GetArg(0) == s_cTok_On )
	{
		if( m_eState == kState_Start || m_eState == kState_Ready )
		{
			if( CountActive() <= m_nMaxActive - m_nNumberToSpawn )
			{
				m_nToSpawn = m_nNumberToSpawn;
				m_eState = kState_Select;
			}
		}
		else if( m_eState != kState_Deselect && m_eState != kState_WaitDeselect && m_eState < kState_Disable && cMsg.GetArgCount() > 1 )
		{
			m_sSpawnName = cMsg.GetArg(1).c_str();
		}
	}
	else if( cMsg.GetArg(0) == s_cTok_Off )
	{
		m_nToSpawn = 0;
	}
	else if( cMsg.GetArg(0) == s_cTok_Idle )
	{
		if( m_eState >= kState_Select && m_eState <= kState_Open )
			m_eState = kState_Deselect;
	}
	else if( cMsg.GetArg(0) == s_cTok_AddPSet && cMsg.GetArgCount() > 1 )
	{
		m_byPSets |= ParsePSetDigits(cMsg.GetArg(1).c_str());
	}
	else if( cMsg.GetArg(0) == s_cTok_RemovePSet && cMsg.GetArgCount() > 1 )
	{
		m_byPSets &= ~ParsePSetDigits(cMsg.GetArg(1).c_str());
	}
	else if( cMsg.GetArg(0) == s_cTok_HookSender )
	{
		// Retail sends LOCK, UNLOCK and DISABLE to the AI node that hooks it. Not done: the node stays usable.
	}
	else
	{
		return GameBase::OnTrigger(hSender, cMsg);
	}
	return true;
}

void SecRezzer::Save(ILTMessage_Write *pMsg)
{
	SAVE_DWORD((uint32)m_eState);
	SAVE_INT(m_nToSpawn);
	SAVE_INT(m_nMaxActive);
	SAVE_INT(m_nNumberToSpawn);
	SAVE_BYTE(m_byPSets);
	SAVE_INT(m_nModelId);
	SAVE_FLOAT(m_fSoundRadius);
	SAVE_CHARSTRING(m_sTarget.c_str());
	SAVE_CHARSTRING(m_sSpawnSound.c_str());
	SAVE_CHARSTRING(m_sInitialCommand.c_str());
	SAVE_CHARSTRING(m_sInvalidPSetCommand.c_str());
	SAVE_CHARSTRING(m_sSpawnName.c_str());

	SAVE_DWORD((uint32)m_aSpawned.size());
	for( size_t i = 0; i < m_aSpawned.size(); i++ )
	{
		SAVE_HOBJECT(m_aSpawned[i]);
	}
	SAVE_DWORD((uint32)m_aRezPoints.size());
	for( size_t i = 0; i < m_aRezPoints.size(); i++ )
	{
		SAVE_VECTOR(m_aRezPoints[i].vPos);
		SAVE_ROTATION(m_aRezPoints[i].rRot);
	}
	m_ActivateTypeHandler.Save(pMsg);
}

static std::string LoadString(ILTMessage_Read *pMsg)
{
	char szBuf[1024];
	LOAD_CHARSTRING(szBuf, sizeof(szBuf));
	return szBuf;
}

void SecRezzer::Load(ILTMessage_Read *pMsg)
{
	uint32 dwState;
	LOAD_DWORD(dwState);
	m_eState = (State)dwState;
	LOAD_INT(m_nToSpawn);
	LOAD_INT(m_nMaxActive);
	LOAD_INT(m_nNumberToSpawn);
	LOAD_BYTE(m_byPSets);
	LOAD_INT(m_nModelId);
	LOAD_FLOAT(m_fSoundRadius);
	m_sTarget = LoadString(pMsg);
	m_sSpawnSound = LoadString(pMsg);
	m_sInitialCommand = LoadString(pMsg);
	m_sInvalidPSetCommand = LoadString(pMsg);
	m_sSpawnName = LoadString(pMsg);

	uint32 nCount;
	LOAD_DWORD(nCount);
	m_aSpawned.clear();
	for( uint32 i = 0; i < nCount; i++ )
	{
		HOBJECT hObj;
		LOAD_HOBJECT(hObj);
		m_aSpawned.push_back(LTObjRef(hObj));
	}
	LOAD_DWORD(nCount);
	m_aRezPoints.clear();
	for( uint32 i = 0; i < nCount; i++ )
	{
		RezPoint point;
		LOAD_VECTOR(point.vPos);
		LOAD_ROTATION(point.rRot);
		m_aRezPoints.push_back(point);
	}
	m_ActivateTypeHandler.Load(pMsg);
	CreateSFXMsg();
}

BEGIN_CLASS(SecRezzerPoint)
	ADD_STRINGPROP_FLAG(SecRezzer, "", PF_OBJECTLINK)
END_CLASS_DEFAULT_FLAGS(SecRezzerPoint, BaseClass, NULL, NULL, 0)

SecRezzerPoint::SecRezzerPoint() : BaseClass(OT_NORMAL)
{
	m_szSecRezzer[0] = '\0';
}

uint32 SecRezzerPoint::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch( messageID )
	{
		case MID_PRECREATE:
		{
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
			{
				GenericProp genProp;
				if( g_pLTServer->GetPropGeneric("SecRezzer", &genProp) == LT_OK )
				{
					SAFE_STRCPY(m_szSecRezzer, genProp.m_String);
				}
			}
			break;
		}

		case MID_ALLOBJECTSCREATED:
		{
			// Give the point to its SecRezzer, which saves it, then go away.
			HOBJECT hRezzer = LTNULL;
			SecRezzer* pRezzer = LTNULL;
			if( m_szSecRezzer[0] && FindNamedObject(m_szSecRezzer, hRezzer) == LT_OK )
			{
				pRezzer = dynamic_cast<SecRezzer*>(g_pLTServer->HandleToObject(hRezzer));
			}
			if( pRezzer )
			{
				LTVector vPos;
				LTRotation rRot;
				g_pLTServer->GetObjectPos(m_hObject, &vPos);
				g_pLTServer->GetObjectRotation(m_hObject, &rRot);
				pRezzer->AddRezPoint(vPos, rRot);
			}
			else
			{
				g_pLTServer->CPrint("SecRezzerPoint %s: SecRezzer %s does not exist", GetObjectName(m_hObject), m_szSecRezzer);
			}
			g_pLTServer->RemoveObject(m_hObject);
			break;
		}

		default: break;
	}

	return BaseClass::EngineMessageFn(messageID, pData, fData);
}
