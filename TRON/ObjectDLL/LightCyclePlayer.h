#ifndef __LIGHT_CYCLE_PLAYER_H__
#define __LIGHT_CYCLE_PLAYER_H__

#include "LightCycleMgr.h"
#include "ParsedMsg.h"
#include <string>

class CTronPlayerObj;

class CLightCyclePlayer : public ILightCycleRider
{
	public :

		CLightCyclePlayer();
		~CLightCyclePlayer();

		void	Init(CTronPlayerObj* pPlayer) { m_pPlayer = pPlayer; }

		// Returns true if the message is a light cycle command. As retail, the start and the end wait for Update.
		bool	OnTrigger(const CParsedMsg& cMsg);

		// Does the pending end, then the pending start.
		void	Update();

		bool	IsRiding() const { return m_bRiding; }

		void	Save(ILTMessage_Write* pMsg);
		void	Load(ILTMessage_Read* pMsg, uint32 dwLoadFlags);

		// Sends the state to the client after a load.
		void	SendToClient();

		virtual void OnLightCycleCrash(const LTVector& vPoint);
		virtual void OnLightCycleRaceReply(bool bRetry);

		virtual void	GiveLightCyclePowerup(uint8 nType);
		virtual uint8	GetHeldLightCyclePowerup() const { return m_nHeldPowerup; }
		virtual void	TakeLightCyclePowerup(uint32 nTakerNameId);
		virtual void	OnLightCycleGrab(uint8 nResult, uint32 nVictimNameId);
		virtual void	OnLightCyclePowerupUsed() { m_nHeldPowerup = 0xff; }
		virtual void	ForceLightCyclePowerupUse();
		virtual void	StartLightCycleTurboCurse(float fDuration);
		virtual void	ResetLightCycleTrail();

	private :

		// A start from a trigger plays the IntroFX of the player cycle. The start after a load does not.
		void	Start(bool bSuper, bool bRezIn);
		void	End();
		void	SendRaceSkip();
		void	SendSubMsg(uint8 nSubMsg, int nByte, float fValue);

		CTronPlayerObj*	m_pPlayer;
		bool		m_bPendingStart;
		bool		m_bPendingSuper;
		bool		m_bPendingEnd;
		bool		m_bPendingRezIn;
		bool		m_bRiding;
		bool		m_bSuper;
		std::string	m_sRaceTrigger;
		std::string	m_sRaceTriggerNo;
		// The powerup that the client holds, known on the server for grab and force use.
		uint8		m_nHeldPowerup;
};

#endif // __LIGHT_CYCLE_PLAYER_H__
