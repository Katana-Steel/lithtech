// ----------------------------------------------------------------------- //
//
// MODULE  : MessageBox.cpp
//
// PURPOSE : Handle the display of a simple message box
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "MessageBox.h"
#include "ScreenCommands.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"

extern CGameClientShell* g_pGameClientShell;

// KLS - Added new control type to allow for sounds when control is selected...
class CLTGUIAutoSoundTextCtrl : public CLTGUITextCtrl
{
  protected:

	// Override virtual function that is called when the state of the control
	// is changed.
	virtual void OnSelChange()
	{
		g_pInterfaceMgr->RequestInterfaceSound(IS_CHANGE);
	}
};

namespace
{
	char szOK[8] = "";
	char szCancel[16] = "";
	char szYes[8] = "";
	char szNo[8] = "";
	const uint8 kIndent = 8;
	const uint16 kBaseWidth = 320;
	const uint16 kBaseHeight = 200;
	const uint16 kBigWidth = 480;
	const uint16 kMinWidth = 160;
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CMessageBox::CMessageBox()
{
    m_pCallback = LTNULL;
    m_bVisible  = LTFALSE;
    m_bGameWasPaused = LTFALSE;

	m_pText = LTNULL;
	m_pEdit = LTNULL;
	m_pOK = LTNULL;
	m_pCancel = LTNULL;

	m_pData = LTNULL;

}

CMessageBox::~CMessageBox()
{
	Term();
}

LTBOOL CMessageBox::Init()
{

	uint8 nFont = g_pLayoutMgr->GetDialogFontFace();
	CUIFont* pFont = g_pInterfaceResMgr->GetFont(nFont);
	uint8 nFontSize = g_pLayoutMgr->GetDialogFontSize();

	uint32 selColor = g_pLayoutMgr->GetScreenSelectedColor(SCREEN_ID_MAIN);
	uint32 nonColor = g_pLayoutMgr->GetScreenNonSelectedColor(SCREEN_ID_MAIN);
	uint32 disColor = g_pLayoutMgr->GetScreenDisabledColor(SCREEN_ID_MAIN);

	LoadString(IDS_OK,szOK,sizeof(szOK));
	LoadString(IDS_CANCEL,szCancel,sizeof(szCancel));
	LoadString(IDS_YES,szYes,sizeof(szYes));
	LoadString(IDS_NO,szNo,sizeof(szNo));

	

	m_pOK = debug_new(CLTGUIAutoSoundTextCtrl);
    if (!m_pOK->Create(szOK, CMD_OK, LTNULL, pFont, nFontSize, this))
	{
		debug_delete(m_pOK);
		m_pOK = LTNULL;
        return LTFALSE;
	}
	m_pOK->SetColors(selColor, nonColor, disColor);

	m_pCancel = debug_new(CLTGUIAutoSoundTextCtrl);
    if (!m_pCancel->Create(szNo, CMD_CANCEL, LTNULL, pFont, nFontSize, this))
	{
		debug_delete(m_pCancel);
		m_pCancel = LTNULL;
        return LTFALSE;
	}
	m_pCancel->SetColors(selColor, nonColor, disColor);

	m_pText = debug_new(CLTGUITextCtrl);
    if (!m_pText->Create("", LTNULL, LTNULL, pFont, nFontSize, this))
	{
		debug_delete(m_pText);
		m_pText = LTNULL;
        return LTFALSE;
	}
	m_pText->SetColors(nonColor, nonColor, nonColor);
	m_pText->SetFixedWidth(kBaseWidth-2*kIndent);
	m_pText->Enable(LTFALSE);

	m_pEdit = debug_new(CLTGUIEditCtrl);
    if (!m_pEdit->Create(g_pLTClient, CMD_OK, pFont, nFontSize, 60, this))
	{
		debug_delete(m_pEdit);
		m_pEdit = LTNULL;
        return LTFALSE;
	}
	m_pEdit->EnableCaret(LTTRUE);
	m_pEdit->SetFixedWidth(kBaseWidth-2*kIndent,LTTRUE);
	m_pEdit->SetColors(nonColor, nonColor, nonColor);
	


	char szBack[128] = "";
	g_pLayoutMgr->GetDialogFrame(szBack,sizeof(szBack));

	m_Dlg.Create(g_pInterfaceResMgr->GetTexture(szBack),kBaseWidth,kBaseHeight);
	LTIntPt tmp(0,0);
	m_Dlg.AddControl(m_pText, tmp);
	m_Dlg.AddControl(m_pEdit, tmp);
	m_Dlg.AddControl(m_pOK, tmp);
	m_Dlg.AddControl(m_pCancel, tmp);

    return LTTRUE;
}

void CMessageBox::Term()
{
	m_Dlg.Destroy();
}

void CMessageBox::Show(int nStringID, MBCreate* pCreate, uint8 nFontSize, LTBOOL bDefaultReturn)
{
	if (m_bVisible || !pCreate)
		return;

	Show(LoadTempString(nStringID),pCreate,nFontSize,bDefaultReturn);
}

void CMessageBox::Show(const char *pString, MBCreate* pCreate, uint8 nFontSize, LTBOOL bDefaultReturn)
{
	if (m_bVisible || !pCreate)
		return;

	m_eType = pCreate->eType;

	m_bGameWasPaused = g_pGameClientShell->IsGamePaused();
	if (!m_bGameWasPaused)
        g_pGameClientShell->PauseGame(LTTRUE,LTTRUE);

	uint8 nSize;
	if (nFontSize)
		nSize = nFontSize;
	else
		nSize = g_pLayoutMgr->GetDialogFontSize();

	//build everything at normal scale to make calculations easier
	m_Dlg.SetScale(1.0f);
	// The last showing left the buttons at the screen scale. The layout below reads their base size.
	m_pOK->ApplyPosition(1.0f, 0);
	m_pCancel->ApplyPosition(1.0f, 0);

	m_pText->SetFixedWidth(kBaseWidth-2*kIndent);
	m_pText->SetString(pString);
	m_pText->SetFont(LTNULL,nSize);

	if (m_eType == LTMB_EDIT)
	{
		m_pEdit->SetText(pCreate->pString);
		m_pEdit->SetInputMode(pCreate->eInput);
		m_pEdit->SetMaxLength(pCreate->nMaxChars);

		m_pEdit->Show(LTTRUE);
		m_pEdit->SetFont(LTNULL,nSize);
	}
	else
		m_pEdit->Show(LTFALSE);



	LTFLOAT fScale = g_pInterfaceResMgr->GetYRatio();
	int nOffset = g_pInterfaceResMgr->Get4x3Offset();
	// need to do this to get accurate sizes, since the width and height of the string 
	// do not scale precicely
	m_pText->ApplyPosition(fScale, nOffset);
	float fw,fh;
	m_pText->GetString()->GetDims(&fw,&fh);
	int nWidth = (int)(fw/fScale);
	int nHeight = (int)(fh/fScale);

	if (nHeight > kBaseWidth)
	{
		m_pText->SetFixedWidth(kBigWidth-2*kIndent);
		m_pText->GetString()->GetDims(&fw,&fh);
		nWidth = (int)(fw/fScale);
		nHeight = (int)(fh/fScale);
	}

	uint16 nDlgWidth = nWidth + 2*kIndent;
	if (nDlgWidth < kMinWidth)
		nDlgWidth = kMinWidth;
	uint16 nDlgHeight = nHeight + 3*kIndent + m_pOK->GetHeight();
	if (m_eType == LTMB_EDIT)
	{
		// need to do this to get accurate sizes, since the width and height of the string 
		// do not scale precicely
		m_pEdit->ApplyPosition(fScale, nOffset);
		nDlgHeight += (kIndent + m_pEdit->GetHeight());
		if (nDlgWidth < kBaseWidth)
			nDlgWidth = kBaseWidth;
		m_pEdit->SetFixedWidth(nDlgWidth-2*kIndent,LTTRUE);
	}


	LTIntPt offset;

	m_Dlg.SetSize(nDlgWidth,nDlgHeight);

	offset.x = (nDlgWidth - nWidth) / 2;
	offset.y = kIndent;
	m_Dlg.SetControlOffset(m_pText,offset);


	switch (m_eType)
	{
	case LTMB_YESNO:
		{
			m_pOK->SetString(szYes);
			offset.x = ((nDlgWidth / 2) - m_pOK->GetWidth()) - 2*kIndent;
			offset.y = (nDlgHeight - kIndent) - m_pOK->GetHeight();
			m_Dlg.SetControlOffset(m_pOK,offset);
			m_pOK->Show(LTTRUE);

			m_pCancel->SetString(szNo);
			offset.x = (nDlgWidth / 2) + 2*kIndent;
			offset.y = (nDlgHeight - kIndent) - m_pOK->GetHeight();
			m_Dlg.SetControlOffset(m_pCancel,offset);
			m_pCancel->Show(LTTRUE);
		}	break;
	case LTMB_OK:
		{
			m_pOK->SetString(szOK);
			offset.x = (nDlgWidth - m_pOK->GetWidth()) / 2;
			offset.y = (nDlgHeight - kIndent) - m_pOK->GetHeight();
			m_Dlg.SetControlOffset(m_pOK,offset);
			m_pOK->Show(LTTRUE);
			m_pCancel->Show(LTFALSE);
		} break;
	case LTMB_EDIT:
		{
			offset.x = kIndent;
			offset.y = 2* kIndent + m_pText->GetHeight();
			m_Dlg.SetControlOffset(m_pEdit,offset);

			m_pOK->SetString(szOK);
			offset.x = ((nDlgWidth / 2) - m_pOK->GetWidth()) - 2*kIndent;
			offset.y = (nDlgHeight - kIndent) - m_pOK->GetHeight();
			m_Dlg.SetControlOffset(m_pOK,offset);
			m_pOK->Show(LTTRUE);

			m_pCancel->SetString(szCancel);
			offset.x = (nDlgWidth / 2) + 2*kIndent;
			offset.y = (nDlgHeight - kIndent) - m_pOK->GetHeight();
			m_Dlg.SetControlOffset(m_pCancel,offset);
			m_pCancel->Show(LTTRUE);
		} break;
	default: break;
	};


	m_pCallback = pCreate->pFn;
	m_pData = pCreate->pData;

	if (bDefaultReturn)
	{
		m_Dlg.SetSelection(m_Dlg.GetIndex(m_pOK));
	}
	else
	{
		m_Dlg.SetSelection(m_Dlg.GetIndex(m_pCancel));
	}

	// Reference: 640 / 2 = 320
	offset.x = (640 - nDlgWidth) / 2;
	offset.y = (480 - nDlgHeight) / 2;
	m_Dlg.SetBasePos(offset);
	m_Dlg.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), nOffset);

	m_Dlg.Show(LTTRUE);
    m_bVisible = LTTRUE;

    // Set the cursor to the appropriate state
	g_pInterfaceMgr->UpdateCursorState();
}


void CMessageBox::Close(LTBOOL bReturn)
{
	if (!m_bVisible)
		return;
    m_bVisible = LTFALSE;
	m_Dlg.Show(LTFALSE);

	if (m_eType == LTMB_EDIT)
		m_pData = (void*)m_pEdit->GetText();


	if (!m_bGameWasPaused)
        g_pGameClientShell->PauseGame(LTFALSE);

	if (m_pCallback)
	{
		m_pCallback(bReturn, m_pData);
	}

	// Play sound...
	g_pInterfaceMgr->RequestInterfaceSound(IS_SELECT);

	// Set the cursor to the appropriate state
	g_pInterfaceMgr->UpdateCursorState();
}

void CMessageBox::Draw()
{
	if (m_bVisible)
	{
		m_Dlg.Render();
	}
}

LTBOOL CMessageBox::HandleChar(unsigned char c)
{
	if (!m_bVisible) return LTFALSE;
	if (m_eType == LTMB_EDIT)
		return m_pEdit->HandleChar(c);

	return LTFALSE;
}

LTBOOL CMessageBox::HandleKeyDown(int key, int rep)
{
	if (!m_bVisible) return LTFALSE;
	if (m_eType == LTMB_EDIT)
	{
		//special handling for right and left arrows so that they may cycle through controls
		// when the edit box is not selected
		if (m_Dlg.GetSelectedControl() != m_pEdit)
		{
			if (key == SDLK_LEFT)
				return m_Dlg.OnUp();
			if (key == SDLK_RIGHT)
				return m_Dlg.OnDown();
		}

		if (m_pEdit->HandleKeyDown(key,rep))
			return LTTRUE;
	}

    LTBOOL handled = LTFALSE;
	switch (key)
	{
	case SDLK_LEFT:
	case SDLK_UP:
		{
			handled = m_Dlg.OnUp();
			break;
		}
	case SDLK_RIGHT:
	case SDLK_DOWN:
		{
			handled = m_Dlg.OnDown();
			break;
		}
	case SDLK_RETURN:
		{
			handled = m_Dlg.OnEnter();
			break;
		}
	case SDLK_ESCAPE:
		{
			Close(LTFALSE);
			handled = LTTRUE;
			break;
		}
	default:
		{
			CLTGUICtrl* pCtrl = m_Dlg.GetSelectedControl();
			if (pCtrl)
				handled = pCtrl->HandleKeyDown(key,rep);
			else
				handled = LTFALSE;
			break;
		}
	}

	// Handled the key
	return handled;
}

// LT_DEBUG_GUI logs each click on a message box: the point, the control under it and the result.
static void TraceClick(const char *pWhat, CLTGUIWindow &dlg, int x, int y, LTBOOL bResult)
{
	static const bool s_bDebug = getenv("LT_DEBUG_GUI") != nullptr;
	if (!s_bDebug)
		return;
	uint16 nIndex = 0xFFFF;
	CLTGUICtrl *pCtrl = dlg.GetControlUnderPoint(x, y, &nIndex);
	printf("gui: message box %s at %d,%d: control %d%s, selected %d, result %d\n", pWhat, x, y,
		pCtrl ? (int)nIndex : -1, pCtrl && !pCtrl->IsEnabled() ? " (disabled)" : "", (int)dlg.GetSelectedIndex(), (int)bResult);
	for (uint16 i = 0; i < dlg.GetNumControls(); ++i)
	{
		CLTGUICtrl *pC = dlg.GetControl(i);
		LTIntPt pos = pC->GetPos(), base = pC->GetBasePos();
		printf("gui:   control %d at %d,%d size %dx%d base %d,%d scale %.3f visible %d\n", (int)i, pos.x, pos.y,
			(int)pC->GetWidth(), (int)pC->GetHeight(), base.x, base.y, pC->GetScale(), (int)pC->IsVisible());
	}
}

LTBOOL CMessageBox::OnLButtonDown(int x, int y)
{
	if (m_bVisible)
	{
		LTBOOL bResult = m_Dlg.OnLButtonDown( x, y);
		TraceClick("down", m_Dlg, x, y, bResult);
		return bResult;
	}
    return LTFALSE;
}

LTBOOL CMessageBox::OnLButtonUp(int x, int y)
{
	if (m_bVisible)
	{
		LTBOOL bResult = m_Dlg.OnLButtonUp( x, y);
		TraceClick("up", m_Dlg, x, y, bResult);
		return bResult;
	}
    return LTFALSE;
}


LTBOOL CMessageBox::OnMouseMove(int x, int y)
{
	if (m_bVisible)
	{
		return m_Dlg.OnMouseMove(x,y);
	}
    return LTFALSE;
}

uint32 CMessageBox::OnCommand(uint32 dwCommand, uintptr_t dwParam1, uint32 dwParam2)
{
	switch(dwCommand)
	{
	case CMD_OK:
        Close(LTTRUE);
        return LTTRUE;
		break;
	case CMD_CANCEL:
        Close(LTFALSE);
        return LTTRUE;
		break;
	default:
        return LTFALSE;
		break;
	}
}
