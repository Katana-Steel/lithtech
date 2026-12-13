// Finder: the Tron IC Finder sentry. A level KeyFramer moves it. It turns to the player it sees,
// locks on, fires its weapon, then sweeps, closes and resumes its path.

#ifndef __FINDER_H__
#define __FINDER_H__

#include "Scanner.h"
#include "Weapons.h"
#include <string>
#include <vector>

LINKTO_MODULE( Finder );

class Finder : public CScanner
{
	public :

		Finder();
		virtual ~Finder();

		// The destroys of this Finder: with FakeDeath, it comes back and its health shows no death.
		uint32	GetDeaths() const { return m_nDeaths; }

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual uint32	ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		virtual DetectState	UpdateDetect();
		virtual LTFLOAT	GetFocusTime() { return m_fSecondsToLock; }
		virtual void	HandleDestroy(HOBJECT hDamager);
		virtual bool	Setup();

	private :

		enum State
		{
			kState_None,
			kState_Close,
			kState_Scan,
			kState_Focus,
			kState_Detected,
			kState_Linger,
			kState_TurnTo,
		};

		struct KnownTarget
		{
			LTObjRef	hTarget;
			LTFLOAT		fExpireTime;
		};

		void	ReadFinderProps(ObjectCreateStruct *pStruct);
		void	InitialUpdate();
		void	AllObjectsCreated();
		void	Update();
		void	SetState(State eState);
		void	UpdateState();
		void	UpdateAnimation();
		void	PlayAnimation(const char* pszAnim, bool bLoop);
		const char*	GetStateAnimation() const;
		LTFLOAT	TurnTo(const LTVector &vDir);
		LTVector	GetForward() const;
		void	Fire();
		void	SendToKeyframer(const char* pszMsg);
		void	RunCommand(const std::string &sCmd);
		bool	IsKnownTarget(HOBJECT hTarget) const;
		void	RememberTarget(HOBJECT hTarget);
		void	ExpireKnownTargets();
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		State		m_eState;
		LTFLOAT		m_fTurnRate;
		LTFLOAT		m_fSecondsToLock;
		LTFLOAT		m_fSecondsToLinger;
		LTFLOAT		m_fLingerMaxAngle;
		bool		m_bFakeDeath;
		std::string	m_sPropType;
		std::string	m_sKeyframerName;
		std::string	m_sClearAlarmCommand;
		std::string	m_sDeathCommand;
		std::string	m_sDeathFX;
		std::string	m_sWeaponName;

		CWeapons	m_Weapons;
		bool		m_bHasWeapon;
		LTObjRef	m_hKeyframer;

		LTRotation	m_rHome;
		LTFLOAT		m_fLastUpdateTime;
		LTFLOAT		m_fLastFireTime;
		uint32		m_nDeaths;
		bool		m_bLastTurnNegative;
		LTFLOAT		m_fLingerEndTime;
		LTVector	m_vLingerForward;
		uint8		m_nLingerPhase;
		LTVector	m_vEnemyPos;
		LTVector	m_vTurnToDir;
		bool		m_bScanInfinite;
		LTVector	m_vScanInfiniteDir;
		EnumAIStimulusID	m_eAlarmStimulus;
		std::vector<KnownTarget>	m_aKnownTargets;
};

#endif // __FINDER_H__
