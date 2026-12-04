// EnergyZone: a Tron volume that changes the energy of the characters inside it.
// A negative EnergyDrain gives energy.

#ifndef __ENERGY_ZONE_H__
#define __ENERGY_ZONE_H__

#include "VolumeBrush.h"

LINKTO_MODULE( EnergyZone );

class EnergyZone : public VolumeBrush
{
	public :

		EnergyZone();

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual void	ReadProp(ObjectCreateStruct *pStruct);
		virtual void	UpdatePhysics(ContainerPhysics* pCPStruct);

	private :

		LTFLOAT	m_fEnergyDrain;
};

#endif // __ENERGY_ZONE_H__
