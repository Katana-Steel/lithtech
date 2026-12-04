#include "StdAfx.h"
#include "Optimizer.h"
#include "ModelButeMgr.h"
#include "ParsedMsg.h"
#include "CommandMgr.h"
#include "ServerSoundMgr.h"
#include "TronPlayerObj.h"
#include "PSets.h"
#include "ObjectMsgs.h"
#include "MsgIDs.h"

BEGIN_CLASS(Optimizer)
	ADD_STRINGPROP_FLAG(KeyFramer, "", PF_OBJECTLINK)
	ADD_STRINGPROP(OnActivate, "")
	ADD_STRINGPROP(OnOptimize, "")
	ADD_STRINGPROP(InvalidPSetCommand, "")
	ADD_PSETS_PROP(PF_GROUP(1))
END_CLASS_DEFAULT_FLAGS(Optimizer, GameBase, NULL, NULL, 0)

CMDMGR_BEGIN_REGISTER_CLASS( Optimizer )
CMDMGR_END_REGISTER_CLASS( Optimizer, GameBase )

namespace
{
	const char* const kModelTemplate = "Optimizer";
	const char* const kActivateType = "Use Optimizer";
	const float kUpdateDelta = 0.01f;

	// ModelButes "Optimizer": skins 0..2 are the live look, 3..5 the dead look.
	// As retail, the third skin of each look goes to slot 3; slot 2 stays empty.
	enum { kNumSkins = 6, kDeadSkinsFirst = 3 };

	uint8 ParsePSetDigits(const char* szDigits)
	{
		uint8 byPSets = 0;
		for( int i = 0; szDigits[i] && i < 8; ++i )
		{
			if( szDigits[i] >= '1' && szDigits[i] <= '8' )
				byPSets |= (uint8)(1 << (szDigits[i] - '1'));
		}
		return byPSets;
	}

	void WriteCommand(ILTMessage_Write *pMsg, const std::string& s) { pMsg->WriteString(s.c_str()); }
	std::string ReadCommand(ILTMessage_Read *pMsg)
	{
		char szBuf[1024];
		pMsg->ReadString(szBuf, sizeof(szBuf));
		return szBuf;
	}

	// As retail, the third skin of a look goes to slot 3.
	void CopySkins(ModelId nModelId, int nFirst, ObjectCreateStruct* pStruct)
	{
		char szSkins[MAX_MODEL_TEXTURES][MAX_CS_FILENAME_LEN+1];
		g_pModelButeMgr->CopySkinFilenames(nModelId, 0, szSkins[0], MAX_CS_FILENAME_LEN+1);
		for( int i = 0; i < 3; ++i )
			SAFE_STRCPY(pStruct->m_SkinNames[i == 2 ? 3 : i], szSkins[nFirst + i]);
	}

	void ProcessCommand(const std::string& sCmd, HOBJECT hSender, HOBJECT hTarget)
	{
		if( !sCmd.empty() )
			g_pCmdMgr->Process(sCmd.c_str(), hSender, hTarget);
	}
}

Optimizer::Optimizer() : GameBase(OT_MODEL)
{
	m_eState = kState_StartIdle;
	m_byPSets = 0;
	m_bOptimizeDone = false;
	m_bResumeKeyFramer = false;
	m_nModelId = (uint8)eModelIdInvalid;
	m_hLoopSound = LTNULL;
	m_ActivateTypeHandler.Init( this, SFX_CLIENTFXANDACTIVATETYPE_ID );
}

Optimizer::~Optimizer()
{
	KillLoopingSound();
}

uint32 Optimizer::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
				ReadProp((ObjectCreateStruct*)pData);
			break;
		}

		case MID_INITIALUPDATE:
		{
			uint32 dwRet = GameBase::EngineMessageFn(messageID, pData, fData);
			// The engine does not save the dims.
			SetDimsFromAnim();
			if( fData != INITIALUPDATE_SAVEGAME )
				InitialUpdate();
			return dwRet;
		}

		case MID_ALLOBJECTSCREATED:
		{
			if( !m_sKeyFramer.empty() )
			{
				ObjArray<HOBJECT, 1> objArray;
				g_pLTServer->FindNamedObjects(const_cast<char*>(m_sKeyFramer.c_str()), objArray);
				if( objArray.NumObjects() )
					m_hKeyFramer = objArray.GetObject(0);
				else
					g_pLTServer->CPrint("Optimizer %s: no KeyFramer %s", GetObjectName(m_hObject), m_sKeyFramer.c_str());
			}
			break;
		}

		case MID_UPDATE:
		{
			Update();
			break;
		}

		case MID_MODELSTRINGKEY:
		{
			HandleModelString((ArgList*)pData);
			break;
		}

		case MID_SAVEOBJECT:
		{
			Save((ILTMessage_Write*)pData);
			break;
		}

		case MID_LOADOBJECT:
		{
			Load((ILTMessage_Read*)pData);
			break;
		}

		default: break;
	}

	return GameBase::EngineMessageFn(messageID, pData, fData);
}

void Optimizer::ReadProp(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	if( g_pLTServer->GetPropGeneric("KeyFramer", &genProp) == LT_OK ) m_sKeyFramer = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("OnActivate", &genProp) == LT_OK ) m_sOnActivate = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("OnOptimize", &genProp) == LT_OK ) m_sOnOptimize = genProp.m_String;
	if( g_pLTServer->GetPropGeneric("InvalidPSetCommand", &genProp) == LT_OK ) m_sInvalidPSetCommand = genProp.m_String;
	HANDLE_READ_PSETS_PROPS(m_byPSets);

	std::string* apCmds[] = { &m_sOnActivate, &m_sOnOptimize, &m_sInvalidPSetCommand };
	for( int i = 0; i < 3; ++i )
	{
		if( !apCmds[i]->empty() && !g_pCmdMgr->IsValidCmd(apCmds[i]->c_str()) )
		{
			g_pLTServer->CPrint("Optimizer: invalid command '%s', ignored", apCmds[i]->c_str());
			apCmds[i]->clear();
		}
	}

	ModelId nModelId = g_pModelButeMgr->GetModelId(kModelTemplate);
	const char* pFilename = (nModelId != eModelIdInvalid) ? g_pModelButeMgr->GetModelFilename(nModelId) : LTNULL;
	if( !pFilename || !pFilename[0] )
	{
		g_pLTServer->CPrint("Optimizer: model template %s does not exist", kModelTemplate);
		return;
	}
	m_nModelId = (uint8)nModelId;

	SAFE_STRCPY(pStruct->m_Filename, pFilename);
	if( g_pModelButeMgr->GetNumSkins(nModelId) == kNumSkins )
	{
		CopySkins(nModelId, 0, pStruct);
	}
	else
	{
		g_pLTServer->CPrint("Optimizer: model template %s has %d skins, not %d", kModelTemplate,
			g_pModelButeMgr->GetNumSkins(nModelId), (int)kNumSkins);
	}
	g_pModelButeMgr->CopyRenderStyleFilenames(nModelId, pStruct);
	pStruct->m_Flags |= FLAG_VISIBLE | FLAG_RAYHIT | FLAG_SOLID | FLAG_MODELKEYS;

	m_ActivateTypeHandler.SetActivateType(kActivateType);
}

void Optimizer::SetDimsFromAnim()
{
	LTVector vDims;
	HMODELANIM hAnim = g_pLTServer->GetModelAnimation(m_hObject);
	if( hAnim != INVALID_ANI && g_pCommonLT->GetModelAnimUserDims(m_hObject, &vDims, hAnim) == LT_OK )
		g_pPhysicsLT->SetObjectDims(m_hObject, &vDims, 0);
}

void Optimizer::InitialUpdate()
{
	// Retail OBJECT.LTO 0x10030b20 sets 0x200010 and 0x2: the use key reaches it at the long range.
	const uint32 dwActivateFlags = USRFLG_CAN_ACTIVATE | USRFLG_LONG_ACTIVATION | USRFLG_PSET_RING;
	g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, dwActivateFlags, dwActivateFlags);
	SET_OBJECT_PSETS_USER_FLAGS(m_hObject, m_byPSets);
	CreateSFXMsg();
	SetNextUpdate(kUpdateDelta);
}

// As retail: one special FX message for the ClientFX of the model and the activate type.
void Optimizer::CreateSFXMsg()
{
	CAutoMessage cMsg;
	cMsg.Writeuint8( SFX_CLIENTFXANDACTIVATETYPE_ID );
	cMsg.Writeuint8( m_nModelId );
	m_ActivateTypeHandler.WriteActivateTypeMsg( cMsg );
	g_pLTServer->SetObjectSFXMessage( m_hObject, cMsg.Read() );
}

void Optimizer::PlayAnim(const char* szAnim, bool bLoop)
{
	HMODELANIM hAnim = g_pLTServer->GetAnimIndex(m_hObject, const_cast<char*>(szAnim));
	if( hAnim == INVALID_ANI )
	{
		g_pLTServer->CPrint("Optimizer missing animation %s", szAnim);
		return;
	}
	g_pModelLT->SetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
	g_pModelLT->SetLooping(m_hObject, MAIN_TRACKER, bLoop);
	g_pModelLT->ResetAnim(m_hObject, MAIN_TRACKER);
}

void Optimizer::Update()
{
	switch( m_eState )
	{
		case kState_StartIdle:
			if( m_bResumeKeyFramer )
			{
				SendKeyFramer("RESUME");
				m_bResumeKeyFramer = false;
			}
			PlayAnim("liveloop", true);
			m_eState = kState_Idle;
			break;

		case kState_StartOptimize:
			PlayAnim("optimize", true);
			m_eState = kState_WaitForClient;
			break;

		case kState_StartDeath:
		{
			g_pCommonLT->SetObjectFlags(m_hObject, OFT_User, 0, USRFLG_CAN_ACTIVATE);
			// Retail sends the state after eOff: no prompt.
			m_ActivateTypeHandler.SetState(ACTIVATETYPE::eMaxStates);
			PlayAnim("startdeath", false);
			m_eState = kState_Dead;
			break;
		}

		case kState_Dead:
		{
			HMODELANIM hCur = INVALID_ANI;
			g_pModelLT->GetCurAnim(m_hObject, MAIN_TRACKER, hCur);
			uint32 dwFlags = 0;
			g_pModelLT->GetPlaybackState(m_hObject, MAIN_TRACKER, dwFlags);
			if( hCur == g_pLTServer->GetAnimIndex(m_hObject, const_cast<char*>("startdeath")) && (dwFlags & MS_PLAYDONE) )
			{
				PlayAnim("deathloop", true);
				SetDeadSkins();
			}
			break;
		}

		default:
			break;
	}

	SetNextUpdate(kUpdateDelta);
}

void Optimizer::SetDeadSkins()
{
	ModelId nModelId = (ModelId)m_nModelId;
	if( nModelId == eModelIdInvalid || g_pModelButeMgr->GetNumSkins(nModelId) != kNumSkins )
		return;

	ObjectCreateStruct ocs;
	INIT_OBJECTCREATESTRUCT(ocs);
	SAFE_STRCPY(ocs.m_Filename, g_pModelButeMgr->GetModelFilename(nModelId));
	CopySkins(nModelId, kDeadSkinsFirst, &ocs);
	g_pModelButeMgr->CopyRenderStyleFilenames(nModelId, &ocs);

	// A file change resets the animation: keep the current one.
	HMODELANIM hAnim = INVALID_ANI;
	g_pModelLT->GetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
	g_pCommonLT->SetObjectFilenames(m_hObject, &ocs);
	if( hAnim != INVALID_ANI )
	{
		g_pModelLT->SetCurAnim(m_hObject, MAIN_TRACKER, hAnim);
		g_pModelLT->SetLooping(m_hObject, MAIN_TRACKER, true);
	}
}

bool Optimizer::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Activate("ACTIVATE");
	static CParsedMsg::CToken s_cTok_AddPSet("ADDPSET");
	static CParsedMsg::CToken s_cTok_RemovePSet("REMOVEPSET");
	static CParsedMsg::CToken s_cTok_Hidden("HIDDEN");

	if( cMsg.GetArg(0) == s_cTok_Activate )
	{
		HandleActivate(hSender);
		return true;
	}
	if( cMsg.GetArg(0) == s_cTok_AddPSet && cMsg.GetArgCount() > 1 )
	{
		m_byPSets |= ParsePSetDigits(cMsg.GetArg(1).c_str());
		return true;
	}
	if( cMsg.GetArg(0) == s_cTok_RemovePSet && cMsg.GetArgCount() > 1 )
	{
		m_byPSets &= ~ParsePSetDigits(cMsg.GetArg(1).c_str());
		return true;
	}
	if( cMsg.GetArg(0) == s_cTok_Hidden && cMsg.GetArgCount() > 1 )
	{
		if( cMsg.GetArg(1) == "1" || stricmp(cMsg.GetArg(1).c_str(), "TRUE") == 0 )
			KillLoopingSound();
		else
			StartLoopingSound();
	}

	return GameBase::OnTrigger(hSender, cMsg);
}

void Optimizer::HandleActivate(HOBJECT hSender)
{
	uint32 dwUserFlags = 0;
	g_pCommonLT->GetObjectFlags(m_hObject, OFT_User, dwUserFlags);
	if( !(dwUserFlags & USRFLG_CAN_ACTIVATE) )
		return;

	CTronPlayerObj* pPlayer = dynamic_cast<CTronPlayerObj*>(g_pLTServer->HandleToObject(hSender));
	if( !pPlayer )
		return;

	if( (pPlayer->GetPSets() & m_byPSets) != m_byPSets )
	{
		g_pLTServer->CPrint("Optimizer %s: the player has permission sets 0x%02x, the optimizer needs 0x%02x. Use is refused.",
			GetObjectName(m_hObject), pPlayer->GetPSets(), m_byPSets);
		ProcessCommand(m_sInvalidPSetCommand, m_hObject, hSender);
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, "OptimzerInvalidPSet");
		return;
	}

	HCLIENT hClient = pPlayer->GetClient();
	if( !hClient )
		return;

	ProcessCommand(m_sOnActivate, m_hObject, hSender);
	m_eState = kState_StartOptimize;
	SendKeyFramer("PAUSE");

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_OPTIMIZER);
	cMsg.WriteObject(m_hObject);
	g_pLTServer->SendToClient(cMsg.Read(), hClient, MESSAGE_GUARANTEED);
}

// The client answers when the player closes the subroutines screen.
uint32 Optimizer::ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg)
{
	pMsg->SeekTo(0);
	uint32 messageID = pMsg->Readuint32();
	if( messageID == MID_OPTIMIZE )
	{
		if( pMsg->ReadBits(1) )
		{
			m_eState = kState_StartDeath;
			if( !m_bOptimizeDone )
			{
				ProcessCommand(m_sOnOptimize, m_hObject, LTNULL);
				m_bOptimizeDone = true;
			}
		}
		else
		{
			SendKeyFramer("RESUME");
			m_eState = kState_StartIdle;
		}
		return LT_OK;
	}

	return GameBase::ObjectMessageFn(hSender, pMsg);
}

void Optimizer::SendKeyFramer(const char* szMsg)
{
	if( m_hKeyFramer )
		SendTriggerMsgToObject(this, m_hKeyFramer, LTTRUE, szMsg);
}

bool Optimizer::IsVisible()
{
	uint32 dwFlags = 0;
	g_pCommonLT->GetObjectFlags(m_hObject, OFT_Flags, dwFlags);
	return (dwFlags & FLAG_VISIBLE) != 0;
}

void Optimizer::StartLoopingSound()
{
	KillLoopingSound();
	if( m_sLoopSound.empty() )
		return;
	m_hLoopSound = g_pServerSoundMgr->PlaySoundFromObject(m_hObject, m_sLoopSound.c_str(), -1.0f,
		SOUNDPRIORITY_MISC_MEDIUM, PLAYSOUND_LOOP | PLAYSOUND_GETHANDLE);
}

void Optimizer::KillLoopingSound()
{
	if( m_hLoopSound )
		g_pLTServer->SoundMgr()->KillSound(m_hLoopSound);
	m_hLoopSound = LTNULL;
}

void Optimizer::HandleModelString(ArgList* pArgList)
{
	if( !pArgList || pArgList->argc < 1 || !pArgList->argv[0] || !IsVisible() )
		return;

	const char* pKey = pArgList->argv[0];
	const char* pArg = pArgList->argc > 1 ? pArgList->argv[1] : LTNULL;
	if( stricmp(pKey, "BUTE_SOUND_KEY") == 0 && pArg )
	{
		g_pServerSoundMgr->PlaySoundFromObject(m_hObject, pArg);
	}
	else if( stricmp(pKey, "BUTE_SOUND_KEY_LOOPING") == 0 && pArg )
	{
		m_sLoopSound = pArg;
		StartLoopingSound();
	}
	else if( stricmp(pKey, "KILL_LOOPING_SOUND") == 0 )
	{
		KillLoopingSound();
		m_sLoopSound.clear();
	}
}

void Optimizer::Save(ILTMessage_Write *pMsg)
{
	pMsg->Writeuint8((uint8)m_eState);
	WriteCommand(pMsg, m_sKeyFramer);
	pMsg->WriteObject(m_hKeyFramer);
	pMsg->Writeuint8(m_byPSets);
	WriteCommand(pMsg, m_sOnActivate);
	WriteCommand(pMsg, m_sOnOptimize);
	pMsg->Writebool(m_bOptimizeDone);
	WriteCommand(pMsg, m_sInvalidPSetCommand);
	pMsg->Writeuint8(m_nModelId);
	m_ActivateTypeHandler.Save(pMsg);
	WriteCommand(pMsg, m_sLoopSound);
}

void Optimizer::Load(ILTMessage_Read *pMsg)
{
	m_eState = (State)pMsg->Readuint8();
	m_sKeyFramer = ReadCommand(pMsg);
	m_hKeyFramer = pMsg->ReadObject();
	m_byPSets = pMsg->Readuint8();
	m_sOnActivate = ReadCommand(pMsg);
	m_sOnOptimize = ReadCommand(pMsg);
	m_bOptimizeDone = pMsg->Readbool();
	m_sInvalidPSetCommand = ReadCommand(pMsg);
	m_nModelId = pMsg->Readuint8();
	m_ActivateTypeHandler.Load(pMsg);
	m_sLoopSound = ReadCommand(pMsg);

	// A save made while the screen was open has no client answer to wait for: the optimizer goes back to idle.
	if( m_eState == kState_StartOptimize || m_eState == kState_WaitForClient )
	{
		m_bResumeKeyFramer = true;
		m_eState = kState_StartIdle;
	}

	CreateSFXMsg();
	m_hLoopSound = LTNULL;
	StartLoopingSound();
	SetNextUpdate(kUpdateDelta);
}
