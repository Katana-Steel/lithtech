// IONode: a Tron I/O node. A ping makes the node usable. Use sends the node command.

#ifndef __IONODE_H__
#define __IONODE_H__

#include "PropType.h"
#include <string>

class IONode : public PropType
{
	public :

		IONode();
		virtual ~IONode();

		// Turns the ping on or off for each node that has this ping name.
		// Returns the number of nodes that have the ping name.
		static int SetPing(const char* pszPingName, bool bOn);

		// The player command "IOCAM <on/off> [Location] [Target]".
		// With a location, the client shows the view from that object in the I/O node HUD.
		static void SendIOCamera(HCLIENT hClient, const CParsedMsg &cMsg);

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		bool	Setup();

	private :

		enum State
		{
			kState_Off,
			kState_Ready,
			kState_Opening,
			kState_Open,
			kState_Closing,
		};

		void	ReadIONodeProps();
		void	SetupModel(ObjectCreateStruct *pStruct);
		void	HandleActivate(HOBJECT hSender);
		void	Engage(HOBJECT hEngager);
		void	Close();
		void	SetState(State eState);
		void	Update();
		void	UpdateCanActivate();
		void	SetSkin(bool bOn);
		void	PlayAnim(const char* pszAnim, bool bLoop);
		void	PlaySound(const char* pszSound);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sPingName;
		std::string	m_sTriggerCommand;
		uint8		m_byPSets;
		bool		m_bPinged;

		State		m_eState;
		LTObjRef	m_hEngager;
		LTVector	m_vEngagerPos;
};

#endif // __IONODE_H__
