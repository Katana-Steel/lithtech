// ----------------------------------------------------------------------- //
//
// MODULE  : ProjectilePrankster.h
//
// PURPOSE : The projectile of the Prankster Bit (retail CProjectilePrankster)
//
// ----------------------------------------------------------------------- //

#ifndef __PROJECTILE_PRANKSTER_H__
#define __PROJECTILE_PRANKSTER_H__

#include "Projectile.h"
#include <vector>

struct PRANKSTERCLASSDATA;

// Retail OBJECT.LTO vtable 0x10294984. The view of the owner steers the bit.
// At its impact, the bit hides and catches the characters that it sees
// for TimeToAcquireTargets. Each victim stays in stasis, then implodes.
class CProjectilePrankster : public CProjectile
{
	public :

		CProjectilePrankster();

		virtual LTBOOL	Setup( CWeapon const* pWeapon, WeaponFireInfo const& info );
		virtual void	RemoveObject();

		virtual void	Save( ILTMessage_Write *pMsg, uint32 dwSaveFlags );
		virtual void	Load( ILTMessage_Read *pMsg, uint32 dwLoadFlags );

	protected :

		uint32 EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData );
		uint32 ObjectMessageFn( HOBJECT hSender, ILTMessage_Read *pMsg );
		virtual void AddSpecialFX();
		virtual void AddCollision( HOBJECT hObj );

	private :

		enum EState
		{
			kState_Flying,
			kState_Eliminating,
			kState_Done,
		};

		struct Victim
		{
			LTObjRef	hObject;
			LTFLOAT		fStartTime;
			LTFLOAT		fStasisTime;
		};

		void	SendOwnerMessages( uint8 nSubType ) const;
		void	RemoveFromWorld();
		void	UpdateFlight();
		void	StartElimination();
		void	UpdateElimination();
		void	FindVictims();
		void	UpdateVictims();
		bool	HasVictim( HOBJECT hObject ) const;
		bool	CanSee( HOBJECT hObject, LTVector const& vBitPos ) const;
		bool	IsAnyVictimSpecialDamaged() const;

		EState		m_eState;
		LTFLOAT		m_fAcquireStartTime;
		LTFLOAT		m_fVictimSpeed;
		LTFLOAT		m_fDeathRadius;
		LTFLOAT		m_fMaxDistance;
		LTFLOAT		m_fStasisTime;
		LTFLOAT		m_fStasisTimeRange;
		LTFLOAT		m_fTimeToAcquire;
		std::string	m_strEliminateFX;
		std::vector<Victim>	m_aVictims;
};

#endif // __PROJECTILE_PRANKSTER_H__
