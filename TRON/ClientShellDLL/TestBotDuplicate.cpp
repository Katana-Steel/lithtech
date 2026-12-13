#include "Stdafx.h"
#include "TestBot.h"
#include "InterfaceMgr.h"
#include "TronInterfaceMgr.h"
#include "DuplicateSubDialog.h"

// A download or a pickup of a subroutine that the player owns opens the duplicate dialog in the game. The open
// dialog stops the movement. m01-02 c5: after "download P4 Primitive_charge" the goto made no progress for 150 s.
// The rule keeps the better copy, as "subs auto" does: a clean copy first, then the higher build.
namespace
{
	const float kDuplicateDelay = 1.0f;
}

void CTestBot::UpdateDuplicateDialog()
{
	const std::string& v = m_Current.sVerb;
	const bool bOwnRule = v == "subs" || v == "keep" || v == "dialog" || v == "subscreen" || v == "hookproc";
	const bool bGame = g_pInterfaceMgr->GetGameState() != GS_SCREEN;
	const CDuplicateSubDialog& dlg = static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr)->GetDuplicateDialog();
	if (!m_bCurrent || bOwnRule || !bGame || !dlg.IsOpen())
	{
		m_fDuplicateSince = -1.0f;
		return;
	}
	if (m_fDuplicateSince < 0.0f) m_fDuplicateSince = Now();
	if (Now() - m_fDuplicateSince < kDuplicateDelay) return;
	typedef CDuplicateSubDialog D;
	const bool bNewClean = !dlg.IsCorrupt(D::kKeepNew), bOwnedClean = !dlg.IsCorrupt(D::kKeepOwned);
	const bool bNew = bNewClean != bOwnedClean ? bNewClean : dlg.GetVersion(D::kKeepNew) > dlg.GetVersion(D::kKeepOwned);
	int x = 0, y = 0;
	if (!dlg.GetKeepCenter(bNew ? D::kKeepNew : D::kKeepOwned, x, y)) return;
	Log(m_Current.sId, "info", std::string("a duplicate dialog stops the command: ") + dlg.Describe() + ": keep the " + (bNew ? "new" : "owned") + " copy");
	g_pInterfaceMgr->OnMouseMove(x, y);
	g_pInterfaceMgr->OnLButtonDown(x, y);
	g_pInterfaceMgr->OnLButtonUp(x, y);
	m_fDuplicateSince = Now();
}
