#ifndef __TEST_BOT_SERVER_H__
#define __TEST_BOT_SERVER_H__

#include "ltbasetypes.h"

class ILTBaseClass;

// The server half of the test bot (LT_TESTBOT). It keeps no state: a load destroys the server objects,
// and the client keeps the command queue. It answers the requests of the client: object names, paths on
// the AI volumes, a state snapshot, level commands. It also sends each level message to the client, so a
// test can wait for a trigger or a message.
namespace TestBotServer
{
	bool	IsEnabled();
	void	OnMessage(HCLIENT hSender, ILTMessage_Read* pMsg);
	// pOwner is the default target of the command: for a Trigger, the trigger. Its sender is the object that touched it.
	void	OnLevelMsg(ILTBaseClass* pSender, ILTBaseClass* pOwner, const char* szTargets, const char* szMsg);
}

#endif
