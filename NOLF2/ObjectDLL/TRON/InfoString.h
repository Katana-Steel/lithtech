// The retail InfoString: an invisible box that only the target ray hits.
// When the crosshair is on it, the client shows its string in place of the target prompt.

#ifndef __INFOSTRING_H__
#define __INFOSTRING_H__

#include "GameBase.h"

class InfoString : public GameBase
{
	public:

		InfoString();

	protected:

		virtual uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData);
		virtual uint32	ObjectMessageFn(HOBJECT hSender, ILTMessage_Read *pMsg);
		virtual bool	OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

	private:

		void	ReadProp(ObjectCreateStruct *pStruct);
		void	UpdateFlags();

		uint32		m_nStringID;
		LTVector	m_vDims;
};

#endif
