// ----------------------------------------------------------------------- //
//
// MODULE  : Explosion.h
//
// PURPOSE : Explosion - Definition
//
// CREATED : 11/25/97
//
// (c) 1997-2000 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __EXPLOSION_H__
#define __EXPLOSION_H__

#include "GameBase.h"
#include "DamageTypes.h"
#include "FXButeMgr.h"
#include "Timer.h"

LINKTO_MODULE( Explosion );

class Explosion : public GameBase
{
	public :

 		Explosion();
        void Setup(HOBJECT hFiredFrom, uint8 nAmmoType);
#ifdef _TRONBUILD
		// Call it before Setup. Retail 0x100ef400 multiplies the area and progressive damage, not the radius.
		void SetDamageMultiplier( LTFLOAT fMultiplier ) { m_fDamageMultiplier = fMultiplier; }
		// Retail Setup (0x100ee700) also takes the ImpactFX of the ammo. In the port, CProjectile::AddImpact
		// sends that ImpactFX before it calls Setup, so Setup does not take it. The Finder uses this call.
		void SetupWithImpactFX(HOBJECT hFiredFrom, uint8 nAmmoType);
#endif

		HOBJECT GetFiredFrom() const { return m_hFiredFrom; }

	protected :

        uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT lData);
		bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

        virtual LTVector GetBoundingBoxColor();

        virtual void Start(HOBJECT hFiredFrom=LTNULL);

        LTFLOAT			m_fDamageRadius;
        LTFLOAT         m_fMaxDamage;
		DamageType		m_eDamageType;
		LTObjRef		m_hFiredFrom;
        LTVector        m_vPos;
        LTBOOL          m_bRemoveWhenDone;
        uint8           m_nImpactFXId;

        LTFLOAT         m_fProgDamage;
        LTFLOAT         m_fProgDamageLifetime;
        LTFLOAT         m_fProgDamageDuration;
        LTFLOAT         m_fProgDamageRadius;
		DamageType		m_eProgDamageType;

		CTimer			m_ProgDamageTimer;

#ifdef _TRONBUILD
		// The save does not hold this flag: after a load, the progressive damage can hit the owner.
		bool			m_bIgnoreOwner;
		// Not saved: Setup applies it to the saved damage values.
		LTFLOAT			m_fDamageMultiplier;
		bool			IsOwnerOrOwnerHitBox( HOBJECT hObj ) const;
		friend class AttachedExplosion;
#endif

	private :

		void Update();
		void ReadProp();
		void AreaDamageObjectsInSphere();
		void AreaDamageObject(HOBJECT hObj);
		void ProgDamageObjectsInSphere();
		void ProgDamageObject(HOBJECT hObj);

        void Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags);
        void Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags);
};

#ifndef __PSX2
class CExplosionPlugin : public IObjectPlugin
{
	public:

        virtual LTRESULT PreHook_EditStringList(
			const char* szRezPath,
			const char* szPropName,
			char** aszStrings,
            uint32* pcStrings,
            const uint32 cMaxStrings,
            const uint32 cMaxStringLength);

	private:

		CFXButeMgrPlugin	m_FXButeMgrPlugin;
};
#endif

#endif // __EXPLOSION_H__