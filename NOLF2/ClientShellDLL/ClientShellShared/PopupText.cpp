// PopupText.cpp: implementation of the CPopupText class.
//
//////////////////////////////////////////////////////////////////////

#include "StdAfx.h"
#include "PopupText.h"
#include "InterfaceMgr.h"
#include "GameClientShell.h"
#include "ClientWeaponMgr.h"
#include "PopupMgr.h"
#include "ClientSoundMgr.h"


namespace
{
}


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CPopupText::CPopupText()
{
	m_bVisible			= LTFALSE;
	m_bUsePopupState	= true;
	m_bWeaponsEnabled	= true;
#ifdef _TRONBUILD
	m_bShowImage		= false;
#endif
}



CPopupText::~CPopupText()
{
	Term();
}


void CPopupText::Init(bool bUsePopupState/*=true*/)
{
	m_bVisible		= LTFALSE;
	m_bUsePopupState = bUsePopupState;

	m_Text.Create(" ",0,0,g_pInterfaceResMgr->GetFont(0),8,LTNULL);
	m_Frame.Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame.dtx"),200,320,LTTRUE);
#ifdef _TRONBUILD
	// Retail 1014dc6b creates the image as the frame. A NULL texture makes Create fail, and the
	// image then draws as a 9-part frame with corners that do not scale.
	if (!m_Image.Create(g_pInterfaceResMgr->GetTexture("interface\\menu\\sprtex\\frame.dtx"),200,320,LTTRUE))
		g_pLTClient->CPrint("CPopupText: cannot create the image control. The note images draw as 9-part frames.");
	m_bShowImage = false;
#endif

}

void CPopupText::Term()
{
	if (m_bVisible)
	{
		Close();
	}

}


void CPopupText::Close()
{
#ifdef _TRONBUILD
	if (m_bVisible)
		g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\hidepopup.wav");
#endif

	m_bVisible = LTFALSE;


	//if we had our weapons out before, show them again now
	if (g_pInterfaceMgr && g_pPlayerMgr && m_bWeaponsEnabled)
	{
		g_pPlayerMgr->GetClientWeaponMgr()->EnableWeapons();
		g_pInterfaceMgr->EnableCrosshair(LTTRUE);
	}
}

void CPopupText::Draw()
{
	if (!m_bVisible) return;

	m_Frame.Render();
#ifdef _TRONBUILD
	if (m_bShowImage)
		m_Image.Render();
	if (!m_ColorRuns.empty() && m_Text.GetString())
		ApplyTextColorRuns(m_Text.GetString(), m_ColorRuns);
#endif
	m_Text.Render();

}


#ifdef _TRONBUILD
void CPopupText::Show(uint32 nTextId, uint8 nPopupId, const char* pszImage)
{
	DisplayPopup(nPopupId, LTNULL, nTextId);

	POPUP* pPopup = g_pPopupMgr->GetPopup(nPopupId);
	if (!pPopup || !pszImage || !pszImage[0])
		return;

	HTEXTURE hImage = g_pInterfaceResMgr->GetTexture(pszImage);
	if (!hImage)
	{
		g_pLTClient->CPrint("CPopupText: cannot load the image %s.", pszImage);
		return;
	}

	LTIntPt pos((640 - pPopup->sSize.x) / 2 + pPopup->sImageOffset.x, (480 - pPopup->sSize.y) / 2 + pPopup->sImageOffset.y);
	m_Image.SetFrame(hImage);
	// Retail 1014df9b: without ImageSize, the image has the size of its texture.
	uint32 nWidth = (uint32)pPopup->sImageSize.x;
	uint32 nHeight = (uint32)pPopup->sImageSize.y;
	if (pPopup->sImageSize.x <= 0 || pPopup->sImageSize.y <= 0)
		g_pTexInterface->GetTextureDims(hImage, nWidth, nHeight);
	m_Image.SetSize((uint16)nWidth, (uint16)nHeight);
	m_Image.SetBasePos(pos);
	m_Image.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());
	m_bShowImage = true;
}
#endif

void CPopupText::DisplayPopup(uint8 nPopupId, char *pText, uint32 nTextId)
{
	POPUP* pPopup = g_pPopupMgr->GetPopup(nPopupId);
	if (!pPopup)
	{
#ifdef _TRONBUILD
		g_pLTClient->CPrint("CPopupText: no PopupItem%d.", (int)nPopupId);
#endif
		return;
	}
#ifdef _TRONBUILD
	m_bShowImage = false;
	m_ColorRuns.clear();
#endif

	CUIFont *pFont = g_pInterfaceResMgr->GetFont(pPopup->nFont);
	LTIntPt pos;

	int width = pPopup->sSize.x;
	int height = pPopup->sSize.y;

	// We need to expand the width of our 640x480 to whatever aspect ratio we're using.
	int offset = g_pInterfaceResMgr->Get640x480Offset();

	pos.x = (640 - width) / 2;
	pos.y = (480 - height) / 2;

	m_Frame.SetFrame(g_pInterfaceResMgr->GetTexture(pPopup->szFrame));
	m_Frame.SetSize(width, height);
	m_Frame.SetBasePos(pos);
	m_Frame.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());


	pos.x += pPopup->sTextOffset.x;
	pos.y += pPopup->sTextOffset.y;

	m_Text.SetScale(1.0f);

	// If we were given a string use it, otherwise get the string from the ID...

	if( pText )
	{
		m_Text.SetString( pText );
	}
	else
	{
		char szString[1024] = "";
		LoadString(nTextId,szString,sizeof(szString));

		char *pBody = strchr(szString,'@');
		if (pBody)
		{
			++pBody;
		}
		else
		{
			pBody = szString;
		}
#ifdef _TRONBUILD
		// The Tron notes colour their text with <color r g b> tags.
		m_Text.SetString(StripTextColorTags(pBody, m_ColorRuns).c_str());
#else
		m_Text.SetString(pBody);
#endif
	}

	m_Text.SetFont(pFont,pPopup->nFontSize);
	m_Text.SetColors(pPopup->argbTextColor,pPopup->argbTextColor,pPopup->argbTextColor);
	m_Text.SetFixedWidth(pPopup->nTextWidth);
	m_Text.SetBasePos(pos);
	m_Text.ApplyPosition(g_pInterfaceResMgr->GetYRatio(), g_pInterfaceResMgr->Get4x3Offset());

	m_bVisible = LTTRUE;

	//remember whether our weapons were out
	m_bWeaponsEnabled = g_pPlayerMgr->GetClientWeaponMgr()->WeaponsEnabled();

	if (m_bUsePopupState)
	{
		g_pInterfaceMgr->ChangeState(GS_POPUP);
	}
#ifdef _TRONBUILD
	g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\showpopup.wav");
#endif
}


void CPopupText::Update()
{
}

LTBOOL CPopupText::OnKeyDown(int key, int rep)
{
	// They pressed escape - close the popup
	if (key == SDLK_ESCAPE)
	{
		Close();
        return LTTRUE;
	}
	return LTFALSE;
}
