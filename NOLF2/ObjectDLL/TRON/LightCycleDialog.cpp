#include "StdAfx.h"
#include "LightCycleDialog.h"
#include "LightCycleShared.h"
#include "MsgIDs.h"
#include "ServerUtilities.h"
#include <stdlib.h>

namespace
{
	// Retail interval when no player rides (0x10050748).
	const float kNoPlayerInterval = 300.0f;

	struct ObjName
	{
		explicit ObjName(HOBJECT hObj) { szName[0] = '\0'; if (hObj) g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)); }
		char szName[64];
	};
}

CLightCycleDialog::CLightCycleDialog()
{
	m_bDebug = getenv("LT_DEBUG_LIGHTCYCLE") != nullptr;
	Reset();
}

void CLightCycleDialog::Reset()
{
	m_Requests.clear();
	m_fLastTime = 0.0f;
	m_fInterval = 0.0f;
}

bool CLightCycleDialog::IntervalDone() const
{
	return g_pLTServer->GetTime() - m_fLastTime >= m_fInterval;
}

void CLightCycleDialog::StartInterval(bool bHasPlayer)
{
	const LIGHTCYCLE_DIALOG_PARAMS& params = CLightCycleButeMgr::Instance()->GetDialogParams();
	m_fInterval = bHasPlayer ? GetRandom(params.fMinInterval, params.fMaxInterval) : kNoPlayerInterval;
	m_fLastTime = g_pLTServer->GetTime();
}

void CLightCycleDialog::PlayNext()
{
	m_Requests.clear();
	m_fInterval = 0.0f;
}

void CLightCycleDialog::Request(HOBJECT hSpeaker, uint8 nColorId, int nKind, const LTVector& vSpeakerPos, const LTVector* pvPlayerPos)
{
	if (nKind < 0 || nKind >= kLCDialog_Count || !IntervalDone()) return;

	CLightCycleButeMgr* pButes = CLightCycleButeMgr::Instance();
	const LIGHTCYCLE_COLOR* pColor = pButes->GetColor(nColorId);
	const LIGHTCYCLE_DIALOG* pDialog = pColor ? pButes->GetDialog(pColor->nCycleDialog) : NULL;
	if (!pDialog)
	{
		if (m_bDebug) g_pLTServer->CPrint("LTCYCLE dialog: color %d has no CycleDialog set", (int)nColorId);
		return;
	}

	const LIGHTCYCLE_DIALOG_PARAMS& params = pButes->GetDialogParams();
	float fPriority = pDialog->kinds[nKind].fPriority;
	if (params.bPriorityWithDist)
	{
		float fDist = pvPlayerPos ? vSpeakerPos.Dist(*pvPlayerPos) : 0.0f;
		if (fDist >= params.fMaxDist) return;
		fPriority *= params.fMaxDist - fDist;
	}

	LineRequest request;
	request.hSpeaker = hSpeaker;
	request.nDialog = pColor->nCycleDialog;
	request.nKind = nKind;
	request.fPriority = fPriority;
	request.vPos = vSpeakerPos;
	m_Requests.push_back(request);
}

void CLightCycleDialog::Play(const LineRequest& request)
{
	const LIGHTCYCLE_DIALOG* pDialog = CLightCycleButeMgr::Instance()->GetDialog(request.nDialog);
	const std::vector<uint32>& sounds = pDialog->kinds[request.nKind].sounds;
	if (sounds.empty())
	{
		// Retail too: a kind without lines wins with its priority and plays nothing.
		if (m_bDebug) g_pLTServer->CPrint("LTCYCLE dialog: kind %d has no line in CycleDialog%d", request.nKind, request.nDialog);
		return;
	}

	uint32 nSound = sounds[GetRandom(0, (int)sounds.size() - 1)];
	const LIGHTCYCLE_DIALOG_PARAMS& params = CLightCycleButeMgr::Instance()->GetDialogParams();
	if (m_bDebug)
	{
		g_pLTServer->CPrint("LTCYCLE dialog: %s says kind %d, sound %u", ObjName(request.hSpeaker).szName, request.nKind, nSound);
	}

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_LIGHT_CYCLE_INFO);
	cMsg.Writeuint8(LCI_CYCLE_DIALOG);
	cMsg.Writeuint32(nSound);
	cMsg.Writebool(params.bLocalToPlayer);
	cMsg.WriteLTVector(request.vPos);
	cMsg.Writefloat(params.fSoundRadius);
	g_pLTServer->SendToClient(cMsg.Read(), LTNULL, MESSAGE_GUARANTEED);
}
