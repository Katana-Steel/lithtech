#include "Stdafx.h"
#include "TestBot.h"

// A light cycle level can be one long ride (m05-03: three arenas and the corridors between them, on one cycle).
// The ride never ends there, so "ride ... until <text>" ends the command at a level message with the text, and the
// next ride command goes on with the same cycle.

// True after a level message with the "until" text of the ride (cmd.sClass) that came during the command.
// cmd.nTries is 1 + the count of all level messages that the command has seen.
bool CTestBot::RideUntilSeen(Command& cmd)
{
	if (cmd.sClass.empty()) return false;
	if (cmd.nTries == 0) cmd.nTries = (int)m_nMsgTotal + 1;
	const size_t nFirst = m_nMsgTotal - m_LevelMsgs.size();
	for (; (size_t)(cmd.nTries - 1) < m_nMsgTotal; ++cmd.nTries)
	{
		const size_t nTotal = (size_t)(cmd.nTries - 1);
		if (nTotal < nFirst) continue;
		const LevelMsg& msg = m_LevelMsgs[nTotal - nFirst];
		std::string sLine = msg.sSender + (msg.sOwner.empty() ? "" : "/" + msg.sOwner) + " > " + msg.sTargets + " " + msg.sMsg;
		if (sLine.find(cmd.sClass) == std::string::npos) continue;
		Log(cmd.sId, "info", "until: " + sLine);
		++cmd.nTries;
		return true;
	}
	return false;
}
