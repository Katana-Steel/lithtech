// ----------------------------------------------------------------------- //
//
// MODULE  : HUDAnnouncementMsgQueue.h
//
// PURPOSE : HUD queue for the level announcements (ANNOUNCEMENT and
//           ANNOUNCEMENTFINALVERSIONNUMBER player messages)
//
// ----------------------------------------------------------------------- //

#ifndef __HUD_ANNOUNCEMENT_MSG_QUEUE_H
#define __HUD_ANNOUNCEMENT_MSG_QUEUE_H

#include "HUDMessageQueue.h"

// Retail CSHELL.DLL vtable 101e4ef8. The layout is [AnnouncementMessageQueue].
class CHUDAnnouncementMsgQueue : public CHUDChatMsgQueue
{
public:

	virtual void		UpdateLayout();

	using CHUDChatMsgQueue::AddMessage;
	virtual	void		AddMessage(const char *pszString, eChatMsgType type = kMsgDefault);
};

extern CHUDAnnouncementMsgQueue* g_pAnnouncementMsgs;

#endif
