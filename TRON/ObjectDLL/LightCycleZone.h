#ifndef __LIGHT_CYCLE_ZONE_H__
#define __LIGHT_CYCLE_ZONE_H__

#include "VolumeBrush.h"
#include "LightCycleShared.h"

// The client tests the zones of the player cycle by their container code. Retail replaces the physics of the volume
// brush: a zone has no viscosity or current, and marks the AI cycles in it (0x1002c430, 0x1002c490).
class LightCycleSpeedZone : public VolumeBrush
{
	public :
		LightCycleSpeedZone() : VolumeBrush() { m_eContainerCode = CC_LIGHTCYCLE_SPEEDZONE; }
		virtual void UpdatePhysics(ContainerPhysics* pCPStruct);
};

class LightCycleSlowZone : public VolumeBrush
{
	public :
		LightCycleSlowZone() : VolumeBrush() { m_eContainerCode = CC_LIGHTCYCLE_SLOWZONE; }
		virtual void UpdatePhysics(ContainerPhysics* pCPStruct);
};

#endif // __LIGHT_CYCLE_ZONE_H__
