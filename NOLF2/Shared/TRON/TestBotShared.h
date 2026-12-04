#ifndef __TEST_BOT_SHARED_H__
#define __TEST_BOT_SHARED_H__

// Sub ids of MID_TESTBOT. The test bot is on only with LT_TESTBOT.
enum TestBotMsg
{
	// Client to server: uint32 request id, string request.
	kTestBotMsg_Request = 0,
	// Server to client: uint32 request id, uint8 ok, HOBJECT object (can be null), string text.
	kTestBotMsg_Reply = 1,
	// Server to client: a level message. string sender name, string owner name (the default target, for
	// example the trigger that sends it), string targets, string message, uint8 flags.
	kTestBotMsg_LevelMsg = 2,
};

// Flags of kTestBotMsg_LevelMsg.
enum TestBotLevelMsgFlags
{
	// The message unlocks a trigger that the player can walk into.
	kTestBotLevelMsg_WalkIn = 1,
};

// The longest text of a request or a reply.
const int kTestBotMaxText = 32768;

#endif
