// The Tron boss Thorne of m06-02, as retail. Thorne is a model,
// not an AI, and nothing can damage it. It forms a ball at its
// fire socket, charges it and fires a projectile at its target.
// If the player destroys the ball before the throw, Thorne is
// disrupted, then summons help (after ALLOWSUMMON) or is angry.

#ifndef __THORNE_H__
#define __THORNE_H__

#include "GameBase.h"
#include "PowerArmor.h"
#include "Weapons.h"
#include "BossButes.h"


// The ball that Thorne forms. Only Thorne creates it, as an attachment.
class ThorneBall : public ShellArmor
{
	public:

		void Show( bool bShow );
		void ResetHealth( float fMaxHitPoints );
		bool IsDead() const { return !!m_damage.IsDead(); }

		// As retail: a shot at the ball that crosses a Thorne node first goes to Thorne.
		virtual void GetOccluders( std::vector<IHitBoxUser*>& aOccluders );

	protected:

		virtual uint32 EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData );

	private:

		void UpdateBall();
};

// Thorne cannot take damage. Its hit box stops the shots at its body,
// and passes the shots that cross the ball to the ball.
class CThorne : public GameBase, public IHitBoxUser
{
	typedef GameBase super;

	public:

		CThorne();
		virtual ~CThorne();

		virtual CAttachments* GetAttachments() { return LTNULL; }
		virtual ModelSkeleton GetModelSkeleton() const { return m_eModelSkeleton; }
		virtual void SetModelNodeLastHit( ModelNode ) {}
		virtual LTBOOL UsingHitDetection() const { return LTTRUE; }
		virtual HATTACHMENT GetAttachment() const { return LTNULL; }
		virtual LTFLOAT ComputeDamageModifier( ModelNode ) { return 1.0f; }
		virtual float GetNodeRadius( ModelSkeleton eModelSkeleton, ModelNode eModelNode );
		virtual void UpdateClientHitBox() {}
		virtual void GetOccluders( std::vector<IHitBoxUser*>& aOccluders );
		virtual HOBJECT GetHitBoxObject() const { return m_hHitBox; }

	protected:

		virtual uint32 EngineMessageFn( uint32 messageID, void *pData, LTFLOAT fData );
		virtual bool OnTrigger( HOBJECT hSender, const CParsedMsg &cMsg );

	private:

		void ReadThorneProps( ObjectCreateStruct *pStruct );
		void InitialUpdate();
		void Update();
		void UpdateState();
		void SetState( EnumThorneState eState );
		void PlayStateAnimation();
		void HandleModelString( ArgList *pArgList );
		void Fire();
		void CreateHitBox();
		void CreateBall();
		ThorneBall* GetBall();
		bool GetFireSocketPos( LTVector &vPos );
		void SendAttachFX( const char *pszCommand );
		void Save( ILTMessage_Write *pMsg );
		void Load( ILTMessage_Read *pMsg );

		EnumThorneState	m_eState;
		LTFLOAT			m_fChargeEndTime;
		bool			m_bAnimDone;
		bool			m_bAllowSummon;
		std::string		m_strSummonCmd;
		std::string		m_strTargetObject;
		LTObjRef		m_hTarget;
		LTObjRef		m_hBall;
		LTObjRef		m_hHitBox;
		ModelSkeleton	m_eModelSkeleton;
		ModelId			m_eModelId;
		CWeapons		m_Weapons;
		uint8			m_nWeaponId;
		uint8			m_nAmmoId;
};

#endif // __THORNE_H__
