// ----------------------------------------------------------------------- //
//
// MODULE  : AttachedExplosion.cpp
//
// PURPOSE : A Tron explosion that a character carries as an attachment.
//           It does the progressive damage of its ammo around its socket,
//           for example the damage aura of the Seeker boss.
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "AttachedExplosion.h"
#include "Attachments.h"
#include "ParsedMsg.h"
#include "WeaponMgr.h"

LINKFROM_MODULE( AttachedExplosion );

BEGIN_CLASS(AttachedExplosion)
	ADD_STRINGPROP_FLAG(Ammo, "", 0)
	ADD_BOOLPROP_FLAG(StartOn, LTFALSE, 0)
	ADD_BOOLPROP_FLAG(DamageForever, LTFALSE, 0)
END_CLASS_DEFAULT_FLAGS(AttachedExplosion, Explosion, NULL, NULL, CF_HIDDEN)

CMDMGR_BEGIN_REGISTER_CLASS( AttachedExplosion )
	CMDMGR_ADD_MSG( ATTACH, 1, NULL, "ATTACH" )
CMDMGR_END_REGISTER_CLASS( AttachedExplosion, Explosion )

AttachedExplosion::AttachedExplosion() : Explosion()
{
	m_hParent			= LTNULL;
	m_nAmmoId			= WMGR_INVALID_ID;
	m_bStartOn			= false;
	m_bDamageForever	= false;
	m_bDamageOn			= false;
}

uint32 AttachedExplosion::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch(messageID)
	{
		case MID_PRECREATE:
		{
			uint32 dwRet = super::EngineMessageFn(messageID, pData, fData);
			if( fData == PRECREATE_WORLDFILE || fData == PRECREATE_STRINGPROP )
			{
				ReadAttachedProps();
			}
			return dwRet;
		}

		case MID_UPDATE:
		{
			UpdateDamage();
			return GameBase::EngineMessageFn(messageID, pData, fData);
		}

		case MID_SAVEOBJECT:
		{
			uint32 dwRet = super::EngineMessageFn(messageID, pData, fData);
			ILTMessage_Write* pMsg = (ILTMessage_Write*)pData;
			SAVE_HOBJECT(m_hParent);
			SAVE_BYTE(m_nAmmoId);
			SAVE_bool(m_bDamageForever);
			SAVE_bool(m_bDamageOn);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = super::EngineMessageFn(messageID, pData, fData);
			ILTMessage_Read* pMsg = (ILTMessage_Read*)pData;
			LOAD_HOBJECT(m_hParent);
			LOAD_BYTE(m_nAmmoId);
			LOAD_bool(m_bDamageForever);
			LOAD_bool(m_bDamageOn);

			// The Explosion save does not hold the owner flag of the ammo.
			AMMO const* pAmmo = g_pWeaponMgr->GetAmmo(m_nAmmoId);
			m_bIgnoreOwner = pAmmo && pAmmo->bAreaDamageIgnoreOwner;
			return dwRet;
		}

		default : break;
	}

	return super::EngineMessageFn(messageID, pData, fData);
}

bool AttachedExplosion::OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg)
{
	static CParsedMsg::CToken s_cTok_Attach(KEY_ATTACH);

	if( cMsg.GetArg(0) == s_cTok_Attach )
	{
		Attach(hSender);
		return true;
	}

	return super::OnTrigger(hSender, cMsg);
}

void AttachedExplosion::ReadAttachedProps()
{
	GenericProp genProp;

	if( g_pLTServer->GetPropGeneric("StartOn", &genProp) == LT_OK )
	{
		m_bStartOn = !!genProp.m_Bool;
	}

	if( g_pLTServer->GetPropGeneric("DamageForever", &genProp) == LT_OK )
	{
		m_bDamageForever = !!genProp.m_Bool;
	}

	if( g_pLTServer->GetPropGeneric("Ammo", &genProp) == LT_OK && genProp.m_String[0] )
	{
		AMMO const* pAmmo = g_pWeaponMgr->GetAmmo(genProp.m_String);
		if( !pAmmo )
		{
			g_pLTServer->CPrint( "AttachedExplosion: no ammo %s. The explosion does no damage.", genProp.m_String );
			return;
		}

		m_nAmmoId = (uint8)pAmmo->nId;
		SetupFromAmmo();
	}
}

void AttachedExplosion::SetupFromAmmo()
{
	AMMO const* pAmmo = g_pWeaponMgr->GetAmmo(m_nAmmoId);
	if( !pAmmo ) return;

	m_fDamageRadius			= (LTFLOAT)pAmmo->nAreaDamageRadius;
	m_fMaxDamage			= (LTFLOAT)pAmmo->nAreaDamage;
	m_eDamageType			= pAmmo->eAreaDamageType;
	m_fProgDamageRadius		= pAmmo->fProgDamageRadius;
	m_fProgDamageLifetime	= pAmmo->fProgDamageLifetime;
	m_fProgDamage			= pAmmo->fProgDamage;
	m_fProgDamageDuration	= pAmmo->fProgDamageDuration;
	m_eProgDamageType		= pAmmo->eProgDamageType;
	m_bIgnoreOwner			= pAmmo->bAreaDamageIgnoreOwner;
}

// The parent sends ATTACH after it attaches this object. The parent is
// then the owner of the damage.
void AttachedExplosion::Attach(HOBJECT hParent)
{
	HATTACHMENT hAttachment;
	if( !hParent || g_pLTServer->FindAttachment(hParent, m_hObject, &hAttachment) != LT_OK )
	{
		g_pLTServer->CPrint( "AttachedExplosion %s: ATTACH from an object that does not carry it. The message is ignored.",
			GetObjectName(m_hObject) );
		return;
	}

	m_hParent = hParent;
	m_hFiredFrom = hParent;

	if( m_bStartOn )
	{
		StartDamage();
	}
}

void AttachedExplosion::StartDamage()
{
	if( m_fProgDamageRadius <= 0.0f ) return;

	m_bDamageOn = true;
	m_ProgDamageTimer.Start(m_fProgDamageLifetime);
	SetNextUpdate(UPDATE_NEXT_FRAME);
}

void AttachedExplosion::UpdateDamage()
{
	if( !m_bDamageOn ) return;

	// The parent removes its attachments at its death or at a REMOVE command.
	if( !UpdatePosition() )
	{
		m_bDamageOn = false;
		g_pLTServer->RemoveObject(m_hObject);
		return;
	}

	ProgDamageObjectsInSphere();

	if( !m_bDamageForever && m_ProgDamageTimer.Stopped() )
	{
		m_bDamageOn = false;
		return;
	}

	SetNextUpdate(UPDATE_NEXT_FRAME);
}

bool AttachedExplosion::UpdatePosition()
{
	HATTACHMENT hAttachment;
	LTransform tf;
	if( !m_hParent
		|| g_pLTServer->FindAttachment(m_hParent, m_hObject, &hAttachment) != LT_OK
		|| g_pCommonLT->GetAttachmentTransform(hAttachment, tf, true) != LT_OK )
	{
		return false;
	}

	m_vPos = tf.m_Pos;
	return true;
}
