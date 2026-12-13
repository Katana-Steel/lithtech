// TronTurret: the Tron tank turret. It sits on a socket of its parent model, turns about the vertical axis
// to its target (a named object or the player it sees) and fires its weapon at a fixed rate.

#ifndef __TRON_TURRET_H__
#define __TRON_TURRET_H__

#include "Scanner.h"
#include "Weapons.h"
#include <string>

LINKTO_MODULE( TronTurret );

class TronTurret : public CScanner
{
	public :

		TronTurret();
		virtual ~TronTurret();

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		virtual LTBOOL	HandleSenseRecord(CAIStimulusRecord* pStimulusRecord, uint32 nCycle);
		virtual LTVector	GetScanPosition() { return m_vEyePos; }
		virtual bool	Setup();

	private :

		enum State
		{
			kState_Idle,
			kState_Turning,
			kState_Aligned,
			kState_Returning,
		};

		void	ReadTurretProps(ObjectCreateStruct *pStruct);
		void	AllObjectsCreated();
		void	Update();
		void	UpdateTarget();
		void	UpdateSounds(const LTVector &vBasePos);
		void	GetBasePose(LTVector &vPos, LTRotation &rRot) const;
		LTFLOAT	TurnStep(const LTRotation &rRot, const LTVector &vDir) const;
		bool	Fire();
		void	SetSensing(bool bOn);
		void	KillSound(HLTSOUND &hSound);
		bool	IsSoundDone(HLTSOUND hSound) const;
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sParent;
		std::string	m_sParentSocket;
		std::string	m_sSensingSocket;
		std::string	m_sFireSocket;
		std::string	m_sTarget;
		std::string	m_sWeapon;

		State		m_eState;
		State		m_eLastState;
		LTFLOAT		m_fLastUpdateTime;
		LTFLOAT		m_fNextShotTime;
		LTObjRef	m_hParent;
		HMODELSOCKET	m_hParentSocket;
		bool		m_bParentSocket;
		LTVector	m_vHomePos;
		LTRotation	m_rHome;
		LTFLOAT		m_fYaw;
		LTFLOAT		m_fTurnRate;
		uint8		m_nRateOfFire;
		bool		m_bOn;
		LTFLOAT		m_fFireFOV;
		HMODELSOCKET	m_hSensingSocket;
		bool		m_bSensingSocket;
		HMODELSOCKET	m_hFireSocket;
		bool		m_bFireSocket;
		LTVector	m_vEyePos;
		LTransform	m_tFire;
		bool		m_bNamedTarget;
		LTObjRef	m_hNamedTarget;
		LTObjRef	m_hTarget;

		CWeapons	m_Weapons;

		HLTSOUND	m_hLoopSound;
		HLTSOUND	m_hStartSound;
		HLTSOUND	m_hStopSound;
};

#endif // __TRON_TURRET_H__
