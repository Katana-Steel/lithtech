// The Tron AI goal of the FCon final boss. The level destroys
// the arms of the boss with name/value pairs. The goal hides the
// arm pieces of the model, shows the stumps and turns off the
// weapon of the arm. A hit on the boss plays a pain sound.

#ifndef __AIGOAL_FCON_MONSTER_H__
#define __AIGOAL_FCON_MONSTER_H__

#include "AIGoalAbstract.h"

class CAIGoalFConMonster : public CAIGoalAbstract
{
	typedef CAIGoalAbstract super;

	public:

		enum EnumArm { kArm_Left, kArm_Right, kArm_Count };

		DECLARE_AI_FACTORY_CLASS_SPECIFIC(Goal, CAIGoalFConMonster, kGoal_FConMonster);

		CAIGoalFConMonster( );

		virtual void Save(ILTMessage_Write *pMsg);
		virtual void Load(ILTMessage_Read *pMsg);

		virtual LTBOOL HandleNameValuePair(const char *szName, const char *szValue);
		virtual LTBOOL HandleDamage(const DamageStruct& damage);

		// True if the weapon at this attachment position belongs to a destroyed arm.
		bool IsWeaponPositionDisabled(const char* szPosition) const;
		bool IsLeftArmDestroyed() const { return m_abArmDestroyed[kArm_Left]; }
		bool IsRightArmDestroyed() const { return m_abArmDestroyed[kArm_Right]; }

	private:

		void DestroyArm( EnumArm eArm );
		void ShowArmPieces( EnumArm eArm );

		LTFLOAT		m_afArmHitPoints[kArm_Count];
		std::string	m_astrCommandObject[kArm_Count];
		bool		m_abArmDestroyed[kArm_Count];
		bool		m_abArmCannotHurt[kArm_Count];
};

#endif
