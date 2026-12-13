#ifndef __TEST_BOT_SANDBOX_H__
#define __TEST_BOT_SANDBOX_H__

#include "ltbasetypes.h"
#include <string>

class CPlayerObj;

// Sandbox test commands of the test bot (LT_TESTBOT): spawn, give, god, health, energy, remove, push.
// They skip the rules of play. The server logs each use with the prefix "LTSANDBOX".
namespace TestBotSandbox
{
	// Returns false if the verb is not a sandbox command. Else it sets bOk, sOut and hObj (can be null).
	bool	Handle(const std::string& sVerb, const char* szArgs, CPlayerObj* pPlayer, bool& bOk, std::string& sOut, HOBJECT& hObj);
}

#endif
