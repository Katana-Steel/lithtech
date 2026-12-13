#include "StdAfx.h"
#include "LightCycleZone.h"
#include "AILightCycle.h"
#include "ServerUtilities.h"

BEGIN_CLASS(LightCycleSpeedZone)
END_CLASS_DEFAULT_FLAGS(LightCycleSpeedZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL)

CMDMGR_BEGIN_REGISTER_CLASS( LightCycleSpeedZone )
CMDMGR_END_REGISTER_CLASS( LightCycleSpeedZone, VolumeBrush )

BEGIN_CLASS(LightCycleSlowZone)
END_CLASS_DEFAULT_FLAGS(LightCycleSlowZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL)

CMDMGR_BEGIN_REGISTER_CLASS( LightCycleSlowZone )
CMDMGR_END_REGISTER_CLASS( LightCycleSlowZone, VolumeBrush )

namespace
{
	void MarkAICycle(bool bHidden, const ContainerPhysics* pCPStruct, AILightCycle::ZoneMark eMark)
	{
		if (bHidden || !pCPStruct || !pCPStruct->m_hObject || !IsKindOf(pCPStruct->m_hObject, "AILightCycle")) return;
		AILightCycle* pCycle = (AILightCycle*)g_pLTServer->HandleToObject(pCPStruct->m_hObject);
		if (pCycle) pCycle->MarkLightCycleZone(eMark);
	}
}

void LightCycleSpeedZone::UpdatePhysics(ContainerPhysics* pCPStruct)
{
	MarkAICycle(GetHidden(), pCPStruct, AILightCycle::kZoneMark_Speed);
}

void LightCycleSlowZone::UpdatePhysics(ContainerPhysics* pCPStruct)
{
	MarkAICycle(GetHidden(), pCPStruct, AILightCycle::kZoneMark_Slow);
}
