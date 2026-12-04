#include "StdAfx.h"
#include "LightCycleZone.h"

BEGIN_CLASS(LightCycleSpeedZone)
END_CLASS_DEFAULT_FLAGS(LightCycleSpeedZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL)

CMDMGR_BEGIN_REGISTER_CLASS( LightCycleSpeedZone )
CMDMGR_END_REGISTER_CLASS( LightCycleSpeedZone, VolumeBrush )

BEGIN_CLASS(LightCycleSlowZone)
END_CLASS_DEFAULT_FLAGS(LightCycleSlowZone, VolumeBrush, NULL, NULL, CF_WORLDMODEL)

CMDMGR_BEGIN_REGISTER_CLASS( LightCycleSlowZone )
CMDMGR_END_REGISTER_CLASS( LightCycleSlowZone, VolumeBrush )
