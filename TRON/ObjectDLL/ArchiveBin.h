// ArchiveBin: a Tron archive bin. The player opens it and downloads its items for energy.

#ifndef __ARCHIVEBIN_H__
#define __ARCHIVEBIN_H__

#include "Prop.h"
#include <string>

class CTronPlayerObj;

#define ARCHIVEBIN_MAX_ITEMS 6

class ArchiveBin : public Prop
{
	public :

		ArchiveBin();
		virtual ~ArchiveBin();

		// Handles a reply of the download window (MID_DECISION): a finished slot, or a close code.
		void	HandleChoose(uint8 nCode);
		// The test bot reads the permission set (1 to 8) that a slot gives or gave, else 0.
		int		GetSlotPSet(int nSlot) const;

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		uint32	ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);
		bool	Setup();

	private :

		struct Item
		{
			std::string	sType;
			std::string	sName;
			std::string	sBuild;
			std::string	sCondition;
			std::string	sCustomCmd;
			std::string	sOnWithdraw;
			int			nPSet;
			float		fCost;
			bool		bWithdrawn;
			// The condition index that a failed virus scan can show.
			uint8		nFalseCondition;
		};

		void	ReadArchiveBinProps(ObjectCreateStruct *pStruct);
		void	RollFalseConditions();
		void	HandleActivate(HOBJECT hSender);
		void	ShowWindow(bool bShow);
		bool	IsEmpty() const;
		void	UpdateActivateFlag();
		void	SetPSetUserFlags();
		void	Withdraw(int nItem, CTronPlayerObj* pPlayer);
		bool	GiveItem(Item &item, HOBJECT hPlayer);
		void	CreateContentModels();
		HOBJECT	CreateAttachedModel(const char* pszTemplate, const char* pszSocket, const char* pszName);
		void	RemoveBerry(int nItem);
		void	GetBerryName(int nItem, char* pBuf, size_t nBufLen);
		void	Save(ILTMessage_Write *pMsg);
		void	Load(ILTMessage_Read *pMsg);

		std::string	m_sOnUseCmd;
		std::string	m_sInvalidPSetCmd;
		uint8		m_byPSets;
		float		m_fRadius;

		// Set by a load. The next update creates the content models if the save has none.
		bool		m_bCheckContentModels;
		Item		m_aItems[ARCHIVEBIN_MAX_ITEMS];
};

// A model inside an archive bin: one berry for each item, and the frame.
// The bin attaches it to a socket. The engine saves it with its attachment.
class Berry : public GameBase
{
	public :

		Berry() : GameBase(OT_MODEL) {}
};

#endif // __ARCHIVEBIN_H__
