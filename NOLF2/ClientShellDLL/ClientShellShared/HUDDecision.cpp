// ----------------------------------------------------------------------- //
//
// MODULE  : HUDDecision.cpp
//
// PURPOSE : Implementation of CHUDDecision to display messages
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //
#include "StdAfx.h"
#include "HUDMgr.h"
#include "HUDDecision.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "PlayerMgr.h"
#include "MsgIDs.h"
#include "ClientUtilities.h"
#include "CMoveMgr.h"
#ifdef _TRONBUILD
#endif


static const char* szOpenSound = "interface\\snd\\dialogueopen.wav";
static const char* szCloseSound = "interface\\snd\\dialogueClose.wav";

CHUDDecision::CHUDDecision()
{
	m_UpdateFlags = kHUDFrame;
	m_bVisible = LTFALSE;
	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		m_pText[i] = LTNULL;
	}
	m_hObject = LTNULL;
	m_fRadius = 0.0f;
#ifdef _TRONBUILD
	m_bArchiveBin = false;
	m_bEscapable = true;
	memset(m_bHasChoice, 0, sizeof(m_bHasChoice));
	memset(m_nChoiceID, 0, sizeof(m_nChoiceID));
#endif
}
	

LTBOOL CHUDDecision::Init()
{
	UpdateLayout();

	return LTTRUE;

}
void CHUDDecision::Term()
{
	m_Dlg.Destroy();
}

void CHUDDecision::Render()
{
	if (!m_bVisible) return;
#ifdef _TRONBUILD
	if (m_bArchiveBin)
	{
		SetRenderState();
		g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
		m_ArchiveBin.Render();
		return;
	}
#endif
	m_Dlg.Render();
}

void CHUDDecision::Update()
{
	// Sanity checks...
	if (!IsVisible()) return;

	if (m_fScale != g_pInterfaceResMgr->GetYRatio())
		ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());

	LTVector vPos;
	g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vPos);
	float fDist = vPos.Dist(m_vObjPos);
#ifdef _TRONBUILD
	// Without the object, the window position is not known. The range check would close the window by mistake.
	if (m_hObject && m_fRadius > 0.0f && fDist > m_fRadius)
#else
	if (m_fRadius > 0.0f && fDist > m_fRadius)
#endif
	{
#ifdef _TRONBUILD
		g_pLTClient->CPrint("CHUDDecision: out of range (%.0f > %.0f). The window closes.", fDist, m_fRadius);
#endif
		Hide();
		return;
	}
#ifdef _TRONBUILD
	if (m_bArchiveBin && !m_ArchiveBin.Tick())
	{
		m_hObject = LTNULL;
		m_bVisible = LTFALSE;
	}
#endif


}

void CHUDDecision::Hide()
{
#ifdef _TRONBUILD
	if (m_bArchiveBin)
	{
		m_ArchiveBin.OnClose(kArchiveBinCloseOutOfRange);
		m_hObject = LTNULL;
		m_bVisible = LTFALSE;
		return;
	}
#endif
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(-1);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	m_hObject = LTNULL;

	if (m_bVisible)
		g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
	m_bVisible = LTFALSE;
	


}

void CHUDDecision::Show(ILTMessage_Read *pMsg)
{
	HOBJECT hObj = LTNULL;
	float	fRad = 0.0f;
	uint32  nID[MAX_DECISION_CHOICES];
	memset(nID,0,sizeof(nID));

	LTBOOL bShow = (LTBOOL)pMsg->Readuint8();
	if (bShow)
	{
		LTBOOL bForce = (LTBOOL)pMsg->Readuint8();
		g_pLTClient->CPrint("CHUDDecision::Show() : show");

#ifdef _TRONBUILD
		uint8 nWindow = pMsg->Readuint8();
		// Retail shows the core dump items in the archive bin window, with no cost.
		bool bArchiveBin = (nWindow == kDecisionWindow_ArchiveBin || nWindow == kDecisionWindow_CoreDump);
		// Retail closes an open bin window first, also for the same bin.
		if (m_bVisible && m_hObject && m_bArchiveBin)
		{
			m_ArchiveBin.OnClose(kArchiveBinClose);
			m_hObject = LTNULL;
			m_bVisible = LTFALSE;
		}
		if (bArchiveBin)
		{
			m_ArchiveBin.Read(pMsg);
			hObj = m_ArchiveBin.GetObject();
			fRad = m_ArchiveBin.GetRadius();
		}
		else
#endif
		{
			for (int i=0; i < MAX_DECISION_CHOICES; i++)
			{
				nID[i] = pMsg->Readuint32();
			}

			hObj = pMsg->ReadObject();
			fRad = pMsg->Readfloat();
#ifdef _TRONBUILD
			m_bEscapable = (pMsg->Readuint8() != 0);
			for (int i = 0; i < MAX_DECISION_CHOICES; i++)
			{
				m_bHasChoice[i] = (nID[i] != 0);
				m_nChoiceID[i] = nID[i];
			}
			if (nWindow != kDecisionWindow_Dialogue)
			{
				g_pLTClient->CPrint("CHUDDecision: window style %d has no layout in the port. The window uses style 0.", nWindow);
			}
#endif
		}

		//if a decision window is open and we get a new one, hide (and abort) the old one.
		//An object that sends its window again only replaces it.
		if (m_bVisible && m_hObject && m_hObject != hObj)
		{
			m_bVisible = LTFALSE; //set here so close soun doesn't play
			Hide();
		}

		g_pLTClient->GetObjectPos(hObj, &m_vObjPos);
#ifdef _TRONBUILD
		if (!hObj)
		{
			g_pLTClient->CPrint("CHUDDecision::Show() : the client does not have the object of the window. The range check is off.");
		}
#endif

		LTVector vPos;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vPos);
		float fDist = vPos.Dist(m_vObjPos);

		m_hObject = hObj;
		m_fRadius = fRad;

#ifdef _TRONBUILD
		// Set before the range check, so Hide closes the right window type.
		m_bArchiveBin = bArchiveBin;
#endif
		//if we're out of range, bail right away
		if (!bForce && fRad > 0.0f && fDist > fRad)
		{
			g_pLTClient->CPrint("CHUDDecision::Show() : out of range");
			Hide();
			return;
		}

#ifdef _TRONBUILD
		if (bArchiveBin)
		{
			// The server plays the retail bin sound.
			m_bVisible = LTTRUE;
			return;
		}
#endif

		//fill the new window
		m_Dlg.SetScale(1.0f);
		LTIntPt offset = m_Offset;
		for (int i=0; i < MAX_DECISION_CHOICES; i++)
		{
			char szStr[256] = "";
			if (nID[i])
			{
				LoadString(nID[i],szStr,sizeof(szStr));
			}
			if (strlen(szStr))
			{
				if (m_pText[i])
				{
					m_pText[i]->Show(LTTRUE);
					m_pText[i]->GetColumn(1)->SetString(szStr);
					m_Dlg.SetControlOffset(m_pText[i],offset);
					offset.y += m_pText[i]->GetHeight() + 4;
				}
			}
			else if (m_pText[i])
			{
				m_pText[i]->Show(LTFALSE);
			}
		}

		m_Dlg.SetSize(m_nWidth,(offset.y+m_Offset.y));
		m_Dlg.ApplyPosition(m_fScale, g_pInterfaceResMgr->Get4x3Offset());

		if (!m_bVisible)
			g_pClientSoundMgr->PlayInterfaceSound(szOpenSound);

		m_bVisible = LTTRUE;
	}
	else
	{
		HOBJECT hObject = pMsg->ReadObject();
		if (m_hObject == hObject)
		{
			g_pLTClient->CPrint("CHUDDecision::Show() : hide");
			m_hObject = LTNULL;
			if (m_bVisible)
				g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
			m_bVisible = LTFALSE;
		}

	}





}

void CHUDDecision::Choose(uint8 nChoice)
{
#ifdef _TRONBUILD
	if (m_bArchiveBin && m_bVisible)
	{
		// Keys 1 to 6 start the download of a slot. MAX_DECISION_CHOICES (Escape) closes the window.
		if (nChoice < MAX_DECISION_CHOICES)
		{
			m_ArchiveBin.Choose(nChoice);
			return;
		}
		m_ArchiveBin.OnClose(kArchiveBinClose);
		m_hObject = LTNULL;
		m_bVisible = LTFALSE;
		return;
	}
	// Retail ignores a key for an empty row. The server would abort the window on it.
	if (nChoice < MAX_DECISION_CHOICES && !m_bHasChoice[nChoice])
	{
		return;
	}
#endif
	m_bVisible = LTFALSE;
	if (!m_hObject) return;

	if (nChoice > MAX_DECISION_CHOICES)
		nChoice = MAX_DECISION_CHOICES;

	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(nChoice);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);

	g_pClientSoundMgr->PlayInterfaceSound(szCloseSound);
	m_hObject = LTNULL;
}

 void CHUDDecision::ApplyPosition(float fScale, int nOffset)
{
	m_Dlg.ApplyPosition(fScale, nOffset);
	m_fScale = fScale;
}

void CHUDDecision::UpdateLayout()
{

	const char *pTag = "DecisionWindow";
#ifdef _TRONBUILD
	// Tron levels use window style 0 for dialogue choices, laid out by [DecisionWindow0].
	if (g_pLayoutMgr->Exist("DecisionWindow0"))
		pTag = "DecisionWindow0";
	else
		g_pLTClient->CPrint("CHUDDecision: the layout has no [DecisionWindow0]. Dialogue choices use [DecisionWindow].");
#endif
	m_BasePos = g_pLayoutMgr->GetPoint(pTag,"Pos");

	uint8 nFont = (uint8)g_pLayoutMgr->GetInt(pTag,"Font");
	m_pFont = g_pInterfaceResMgr->GetFont(nFont);
	m_nFontSize = m_nBaseFontSize = (uint8)g_pLayoutMgr->GetInt(pTag,"FontSize");

	uint16 nHeaderWidth = 2 * m_nFontSize;

	m_nWidth = (uint16)g_pLayoutMgr->GetInt(pTag,"Width");

	m_Offset = g_pLayoutMgr->GetPoint(pTag,"TextOffset");
	LTIntPt offset = m_Offset;

	uint16 nTextWidth = (m_nWidth - 2 * offset.x) - nHeaderWidth;
	LTVector vCol = g_pLayoutMgr->GetVector(pTag,"TextColor");
	uint8 nR = (uint8)vCol.x;
	uint8 nG = (uint8)vCol.y;
	uint8 nB = (uint8)vCol.z;
	uint32 color = SET_ARGB(0xFF,nR,nG,nB);

	char szFrame[128] = "";
	g_pLayoutMgr->GetString(pTag,"Frame",szFrame,sizeof(szFrame));

	m_Dlg.Create(g_pInterfaceResMgr->GetTexture(szFrame),m_nWidth,m_nWidth);
	m_Dlg.Show(LTTRUE);
	m_Dlg.SetScale(1.0f);

	for (int i = 0; i < MAX_DECISION_CHOICES; i++)
	{
		if (m_pText[i])
		{
			m_Dlg.SetControlOffset(m_pText[i],offset);
			m_pText[i]->SetFont(m_pFont,m_nFontSize);
		}
		else
		{
			char szTmp[4];
			sprintf(szTmp,"%d.",i+1);
			m_pText[i] = debug_new(CLTGUIColumnCtrl);
			m_pText[i]->Create(LTNULL,LTNULL,m_pFont,m_nFontSize,LTNULL);
			m_pText[i]->AddColumn(szTmp,nHeaderWidth);
			m_pText[i]->AddColumn("X",nTextWidth);

			m_Dlg.AddControl(m_pText[i],offset);
		}

		m_pText[i]->SetColors(color,color,color);
//		m_pText[i]->SetFixedWidth(nTextWidth);

		offset.y += m_pText[i]->GetBaseHeight() + 4;

	}

	m_Dlg.SetBasePos(m_BasePos);

	m_Dlg.SetSize(m_nWidth,(offset.y+m_Offset.y));

	m_Dlg.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());

}



void CHUDDecision::OnObjectRemove(HLOCALOBJ hObj)
{
	if (!hObj || m_hObject != hObj) return;

#ifdef _TRONBUILD
	if (m_bArchiveBin)
	{
		g_pLTClient->CPrint("CHUDDecision: the archive bin of the open window is removed. The window closes.");
		m_ArchiveBin.Reset();
	}
#endif
	m_hObject = LTNULL;
	m_bVisible = LTFALSE;

}


