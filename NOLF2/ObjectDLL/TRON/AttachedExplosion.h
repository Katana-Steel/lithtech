// ----------------------------------------------------------------------- //
//
// MODULE  : AttachedExplosion.h
//
// PURPOSE : A Tron explosion that a character carries as an attachment.
//           It does the progressive damage of its ammo around its socket,
//           for example the damage aura of the Seeker boss.
//
// ----------------------------------------------------------------------- //

#ifndef __ATTACHED_EXPLOSION_H__
#define __ATTACHED_EXPLOSION_H__

#include "Explosion.h"

class AttachedExplosion : public Explosion
{
	typedef Explosion super;

	public :

		AttachedExplosion();

	protected :

		uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		void ReadAttachedProps();
		void SetupFromAmmo();
		void Attach(HOBJECT hParent);
		void StartDamage();
		void UpdateDamage();
		bool UpdatePosition();

		LTObjRef	m_hParent;
		uint8		m_nAmmoId;
		bool		m_bStartOn;
		bool		m_bDamageForever;
		bool		m_bDamageOn;
};

#endif
