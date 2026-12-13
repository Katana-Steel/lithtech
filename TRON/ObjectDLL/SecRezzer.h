#ifndef __SECREZZER_H__
#define __SECREZZER_H__

#include "GameBase.h"
#include "Destructible.h"
#include "ActivateTypeMgr.h"
#include <string>
#include <vector>

class SecRezzer : public GameBase
{
	public :

		SecRezzer();
		~SecRezzer();

		void AddRezPoint(const LTVector& vPos, const LTRotation& rRot);

		bool IsDisabled() const { return m_eState >= kState_Disable; }
		bool IsIdle() const { return m_eState == kState_Start || m_eState == kState_Ready; }
		bool IsSpawning() const { return !IsDisabled() && !IsIdle(); }
		uint8 GetPSets() const { return m_byPSets; }

	protected :

		virtual uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual uint32 ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		virtual bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		enum State
		{
			kState_Start,
			kState_Ready,
			kState_Select,
			kState_WaitSelect,
			kState_Run,
			kState_WaitRun,
			kState_Open,
			kState_Deselect,
			kState_WaitDeselect,
			kState_Disable,
			kState_WaitDisable,
			kState_Disabled,
		};

		struct RezPoint
		{
			LTVector	vPos;
			LTRotation	rRot;
		};

		void ReadProp(ObjectCreateStruct *pStruct);
		void InitialUpdate();
		void SetDimsFromAnim();
		void CreateSFXMsg();
		void Update();
		void HandleModelString(ArgList* pArgList);
		void HandleActivate(HOBJECT hSender);
		void Spawn();
		int  CountActive();
		void PlayAnim(const char* szAnim, bool bLoop);
		bool IsAnimDone();
		void SetSkin(int nSkin);

		void Save(ILTMessage_Write *pMsg);
		void Load(ILTMessage_Read *pMsg);

		CDestructible		m_damage;
		CActivateTypeHandler m_ActivateTypeHandler;

		State				m_eState;
		int					m_nMaxActive;
		int					m_nNumberToSpawn;
		int					m_nToSpawn;
		uint8				m_byPSets;
		int					m_nModelId;
		float				m_fSoundRadius;
		bool				m_bAnimLoop;
		std::string			m_sTarget;
		std::string			m_sSpawnSound;
		std::string			m_sInitialCommand;
		std::string			m_sInvalidPSetCommand;
		std::string			m_sSpawnName;
		std::vector<LTObjRef> m_aSpawned;
		std::vector<RezPoint> m_aRezPoints;
};

class SecRezzerPoint : public BaseClass
{
	public :

		SecRezzerPoint();

	protected :

		virtual uint32 EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);

	private :

		char m_szSecRezzer[128];
};

#endif // __SECREZZER_H__
