// BuildNote: a Tron build note in the world. The player activates it to get the
// note of Attributes\Inventory.txt and its build points. A looping ClientFX shows it.

#ifndef __BUILDNOTE_H__
#define __BUILDNOTE_H__

#include "GameBase.h"
#include <string>

class BuildNote : public GameBase
{
	public :

		BuildNote();
		~BuildNote();

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData) override;
		bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg) override;

	private :

		void	ReadProp(ObjectCreateStruct *pData);
		void	MoveToFloor();
		void	SetHidden(bool bHidden);
		void	HandleActivate(HOBJECT hSender);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sNoteName;
		bool		m_bHidden;
		LTObjRef	m_hBaseFX;
};

#endif // __BUILDNOTE_H__
