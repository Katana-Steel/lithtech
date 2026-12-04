#include "StdAfx.h"
#include "EnergyZone.h"
#include "Character.h"

LINKFROM_MODULE( EnergyZone );

BEGIN_CLASS(EnergyZone)
	ADD_REALPROP(EnergyDrain, 0.0f)
END_CLASS_DEFAULT_FLAGS(EnergyZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL)

CMDMGR_BEGIN_REGISTER_CLASS(EnergyZone)
CMDMGR_END_REGISTER_CLASS(EnergyZone, VolumeBrush)

EnergyZone::EnergyZone() : VolumeBrush()
{
	m_fEnergyDrain = 0.0f;
}

uint32 EnergyZone::EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData)
{
	switch (messageID)
	{
		case MID_SAVEOBJECT:
		{
			uint32 dwRet = VolumeBrush::EngineMessageFn(messageID, pData, fData);
			((ILTMessage_Write*)pData)->Writefloat(m_fEnergyDrain);
			return dwRet;
		}

		case MID_LOADOBJECT:
		{
			uint32 dwRet = VolumeBrush::EngineMessageFn(messageID, pData, fData);
			m_fEnergyDrain = ((ILTMessage_Read*)pData)->Readfloat();
			return dwRet;
		}

		default: break;
	}

	return VolumeBrush::EngineMessageFn(messageID, pData, fData);
}

void EnergyZone::ReadProp(ObjectCreateStruct *pStruct)
{
	GenericProp genProp;
	if (g_pLTServer->GetPropGeneric("EnergyDrain", &genProp) == LT_OK)
		m_fEnergyDrain = genProp.m_Float;

	VolumeBrush::ReadProp(pStruct);
}

void EnergyZone::UpdatePhysics(ContainerPhysics* pCPStruct)
{
	// As retail: the energy of a character inside moves by EnergyDrain per second, between 0 and its maximum.
	if (!GetHidden() && pCPStruct && pCPStruct->m_hObject && IsCharacter(pCPStruct->m_hObject) &&
		fabsf(m_fEnergyDrain) > FLT_EPSILON)
	{
		CCharacter* pCharacter = (CCharacter*)g_pLTServer->HandleToObject(pCPStruct->m_hObject);
		const LTFLOAT fDrain = g_pLTServer->GetFrameTime() * m_fEnergyDrain;
		if (pCharacter && fDrain != 0.0f)
		{
			CDestructible* pDestructible = pCharacter->GetDestructible();
			const LTFLOAT fEnergy = LTCLAMP(pDestructible->GetEnergy() - fDrain, 0.0f, pDestructible->GetMaxEnergy());
			pDestructible->SetEnergy(fEnergy);
		}
	}

	VolumeBrush::UpdatePhysics(pCPStruct);
}
