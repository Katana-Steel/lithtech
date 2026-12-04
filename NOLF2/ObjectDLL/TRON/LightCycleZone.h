#ifndef __LIGHT_CYCLE_ZONE_H__
#define __LIGHT_CYCLE_ZONE_H__

#include "VolumeBrush.h"
#include "LightCycleShared.h"

class LightCycleSpeedZone : public VolumeBrush
{
	public :
		LightCycleSpeedZone() : VolumeBrush() { m_eContainerCode = CC_LIGHTCYCLE_SPEEDZONE; }
};

class LightCycleSlowZone : public VolumeBrush
{
	public :
		LightCycleSlowZone() : VolumeBrush() { m_eContainerCode = CC_LIGHTCYCLE_SLOWZONE; }
};

#endif // __LIGHT_CYCLE_ZONE_H__
