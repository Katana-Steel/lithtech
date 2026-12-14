#ifndef __LIGHT_CYCLE_POWERUP_H__
#define __LIGHT_CYCLE_POWERUP_H__

#include "GameBase.h"

class LightCyclePowerup : public GameBase
{
	public :

		LightCyclePowerup();
		virtual ~LightCyclePowerup();

		// The grab powerup: gives the nearest shown powerup of the grid to hRider. Returns false if there is none.
		static bool	GiveNearest(HOBJECT hRider);

		// The shown powerup nearest to vPoint (retail OBJECT.LTO 0x100520e0), or NULL.
		static LightCyclePowerup*	FindNearestShown(const LTVector& vPoint);

		// An AI rider that rides to the powerup claims it (retail +0x5c). Other AI riders leave it.
		HOBJECT	GetClaimer() const { return m_hClaimer; }
		void	SetClaimer(HOBJECT hRider) { m_hClaimer = hRider; }

	protected :

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private :

		void	ReadProp();
		// Retail INITIALUPDATE: the touch box, on the floor under the object.
		void	PlaceOnFloor();
		void	Update();
		void	SetShown(bool bShown);
		void	SendObjectToClients();
		bool	IsAllowed() const;
		void	SendShown(HCLIENT hClient);
		HOBJECT	FindRider() const;
		void	Give(HOBJECT hRider);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		uint8		m_nType;
		float		m_fRespawnTime;		// Negative: no respawn
		LTVector	m_vDims;
		bool		m_bPlaceOnFloor;
		bool		m_bOn;
		// Custom play shows the powerup only if this is true. Only custom play reads it, and it has no saves.
		// The world prop cannot make it false (retail 0x1002b2a2).
		bool		m_bAllowInCustom;
		bool		m_bTaken;
		bool		m_bShown;
		bool		m_bSent;
		float		m_fSendTime;
		float		m_fRespawnAt;
		LTObjRef	m_hClaimer;
};

#endif // __LIGHT_CYCLE_POWERUP_H__
