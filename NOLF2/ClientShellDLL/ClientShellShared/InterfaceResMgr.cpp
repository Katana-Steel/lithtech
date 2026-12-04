// ----------------------------------------------------------------------- //
//
// MODULE  : InterfaceResMgr.cpp
//
// PURPOSE : Manager for resources associated with the interface
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "StdAfx.h"
#include "GameClientShell.h"
#include "InterfaceResMgr.h"
#include "ClientButeMgr.h"


CInterfaceResMgr*   g_pInterfaceResMgr = LTNULL;

namespace
{
	const uint8 kIndent = 8;
	const uint16 kBaseWidth = 320;
	const uint16 kBaseHeight = 200;
	const uint16 kBigWidth = 480;
	const uint16 kMinWidth = 160;
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CInterfaceResMgr::CInterfaceResMgr()
{
	g_pInterfaceResMgr = this;

	m_hSurfCursor = NULL;

	m_dwScreenWidth = 0;
	m_dwScreenHeight = 0;

	m_fXRatio = 1.0f;
	m_fYRatio = 1.0f;

	m_pMsgText = LTNULL;

}

CInterfaceResMgr::~CInterfaceResMgr()
{
    g_pInterfaceResMgr = LTNULL;
}

//////////////////////////////////////////////////////////////////////
// Function name	: CInterfaceResMgr::Init
// Description	    :
// Return type      : LTBOOL
//////////////////////////////////////////////////////////////////////
LTBOOL CInterfaceResMgr::Init()
{


	// Set the English flag
    if (stricmp((const char*)"english", LoadTempString(IDS_GAME_LANGUAGE)) != 0)
    {
        m_bEnglish=LTFALSE;
	}
	else
    {
        m_bEnglish=LTTRUE;
	}

	// Load the virtual key codes for yes responses
	char szTmp[64] = "";
    LoadString(IDS_MENU_VKEY_YES,szTmp,sizeof(szTmp));
	if (strlen(szTmp))
	{
        m_nYesVKeyCode=atoi(szTmp);
	}

	// Load the virtual key codes for no responses
    LoadString(IDS_MENU_VKEY_NO,szTmp,sizeof(szTmp));
	if (strlen(szTmp))
	{
        m_nNoVKeyCode=atoi(szTmp);
	}

	// Init the InterfaceSurfMgr class
    m_InterfaceSurfMgr.Init(g_pLTClient);

	// Initialize the fonts
    if (!InitFonts())
	{
        return LTFALSE;
	}

	// set resolution dependant variables
	ScreenDimsChanged();


	uint8 nFont = g_pLayoutMgr->GetDialogFontFace();
	CUIFont* pFont = GetFont(nFont);
	uint8 nFontSize = g_pLayoutMgr->GetDialogFontSize();

	m_pMsgText = debug_new(CLTGUITextCtrl);
    if (!m_pMsgText->Create("", LTNULL, LTNULL, pFont, nFontSize, LTNULL))
	{
		debug_delete(m_pMsgText);
		m_pMsgText = LTNULL;
        return LTFALSE;
	}
	m_pMsgText->SetColors(argbBlack, argbBlack, argbBlack);
	m_pMsgText->SetFixedWidth(kBaseWidth-2*kIndent);
	m_pMsgText->Enable(LTFALSE);

		char szBack[128] = "";
	g_pLayoutMgr->GetDialogFrame(szBack,sizeof(szBack));

	m_MsgDlg.Create(GetTexture(szBack),kBaseWidth,kBaseHeight);
	LTIntPt tmp(0,0);
	m_MsgDlg.AddControl(m_pMsgText, tmp);

    return LTTRUE;
}

//////////////////////////////////////////////////////////////////////
// Function name	: CInterfaceResMgr::Term
// Description	    :
// Return type		: void
//////////////////////////////////////////////////////////////////////

void CInterfaceResMgr::Term()
{
	Clean();

	m_MsgDlg.Destroy();

	// Terminate the InterfaceSurfMgr class
	m_InterfaceSurfMgr.Term();

	// Destroy CUI fonts through the font manager
	if (g_pFontManager)
	{
		FontArray::iterator iter = m_FontArray.begin();
		while (iter != m_FontArray.end())
		{
			g_pFontManager->DestroyFont(*iter);
			iter++;
		}
		m_FontArray.clear();
	}
#ifdef _TRONBUILD
	m_TronFontTables.clear();
	m_TronFontMaps.clear();
#endif

	// Release any textures that the InterfaceResMgr has.
	for (TextureSet::iterator iter = m_TextureSet.begin(); iter != m_TextureSet.end(); iter++)
	{
		g_pTexInterface->ReleaseTextureHandle(*iter);
	}
	m_TextureSet.clear();

	if (m_hSurfCursor)
	{
        g_pLTClient->DeleteSurface(m_hSurfCursor);
		m_hSurfCursor = NULL;
	}

}

//////////////////////////////////////////////////////////////////////
// Function name	: CInterfaceResMgr::Setup
// Description	    :
// Return type      : LTBOOL
//////////////////////////////////////////////////////////////////////

LTBOOL CInterfaceResMgr::Setup()
{
	//preload common surfaces

    return LTTRUE;
}

//////////////////////////////////////////////////////////////////////
// Function name	: CInterfaceResMgr::Clean
// Description	    :
// Return type		: void
//////////////////////////////////////////////////////////////////////

void CInterfaceResMgr::Clean()
{
    if (g_pLTClient)
	{

		// free shared surfaces
		m_InterfaceSurfMgr.FreeAllSurfaces();


	}
}

//////////////////////////////////////////////////////////////////////
// Function name	: CInterfaceResMgr::DrawScreen
// Description	    :
// Return type		: void
//////////////////////////////////////////////////////////////////////
void CInterfaceResMgr::DrawScreen()
{
    _ASSERT(g_pLTClient);
    if (!g_pLTClient) return;

	if (m_dwScreenWidth == 0)
		ScreenDimsChanged();

	// The screen surface
    HSURFACE hScreen = g_pLTClient->GetScreenSurface();

	// Render the current screen
	g_pInterfaceMgr->GetScreenMgr()->Render(hScreen);

	return;
}



void CInterfaceResMgr::DrawMessage(int nMessageId, uint8 nFontSize)
{
	DrawMessage(LoadTempString(nMessageId),nFontSize);
}

void CInterfaceResMgr::DrawMessage(const char *pString, uint8 nFontSize)
{
    _ASSERT(g_pLTClient);
    if (!g_pLTClient || !pString) return;


	uint8 nSize;
	if (nFontSize)
		nSize = nFontSize;
	else
		nSize = g_pLayoutMgr->GetDialogFontSize();

	m_MsgDlg.SetScale(1.0f);

	m_pMsgText->SetFixedWidth(kBaseWidth-2*kIndent);
	m_pMsgText->SetString(pString);
	m_pMsgText->SetFont(LTNULL,nSize);


	float fw,fh;
	m_pMsgText->GetString()->GetDims(&fw,&fh);
	int nWidth = (int)fw;
	int nHeight = (int)fh;

	if (nHeight > kBaseWidth)
	{
		m_pMsgText->SetFixedWidth(kBigWidth-2*kIndent);
		m_pMsgText->GetString()->GetDims(&fw,&fh);
		nWidth = (int)fw;
		nHeight = (int)fh;
	}

	uint16 nDlgWidth = nWidth + 2*kIndent;
	if (nDlgWidth < kMinWidth)
		nDlgWidth = kMinWidth;
	uint16 nDlgHeight = nHeight + 2*kIndent;

	LTIntPt offset;

	m_MsgDlg.SetSize(nDlgWidth,nDlgHeight);

	offset.x = (nDlgWidth - nWidth) / 2;
	offset.y = kIndent;
	m_MsgDlg.SetControlOffset(m_pMsgText,offset);



	offset.x =  (640 - nDlgWidth) / 2;
	offset.y = (480 - nDlgHeight) / 2;
	m_MsgDlg.SetBasePos(offset);
	m_MsgDlg.ApplyPosition(GetYRatio(), Get4x3Offset());

	m_MsgDlg.Show(LTTRUE);

	g_pLTClient->Start3D();
	g_pLTClient->StartOptimized2D();

	m_MsgDlg.Render();

	g_pLTClient->EndOptimized2D();
	g_pLTClient->End3D(END3D_CANDRAWCONSOLE);
	g_pLTClient->FlipScreen(0);

	m_MsgDlg.Show(LTFALSE);

}

LTBOOL CInterfaceResMgr::InitFonts()
{

	if (!g_pFontManager || !g_pTexInterface)
		return (LTFALSE);

	int nNumFonts = g_pLayoutMgr->GetNumFonts();
	char szFontName[_MAX_PATH];
	char szFontFace[_MAX_PATH];
	for (int i = 0; i < nNumFonts; i++)
	{
		g_pLayoutMgr->GetFontName( i, szFontName, sizeof( szFontName ), szFontFace, sizeof( szFontFace ));
		uint8 nPtSize = g_pLayoutMgr->GetFontSize(i);
		if (!nPtSize)
			nPtSize = 24;
		CUIFont *pFont = LTNULL;
#ifdef _TRONBUILD
		char szTronFont[_MAX_PATH];
		g_pLayoutMgr->GetTronFontFile( i, szTronFont, sizeof( szTronFont ));
		size_t nLen = strlen(szTronFont);
		if (nLen > 4 && stricmp(szTronFont + nLen - 4, ".ffb") == 0)
		{
			pFont = CreateTronBitmapFont( szTronFont );
			if (!pFont)
				g_pLTClient->CPrint("ERROR: cannot read the bitmap font %s, using %s", szTronFont, szFontName);
		}
		if (!pFont)
#endif
		pFont = CreateFont( szFontName, szFontFace, nPtSize );
		if (pFont)
			m_FontArray.push_back(pFont);
		else
		{
			g_pLTClient->CPrint("Failed to create font <%s> at size %d.",szFontName,nPtSize);
		}
	}

	if ((int)m_FontArray.size() != nNumFonts)
	{
		return LTFALSE;
	}

    return LTTRUE;

}

#define USABLE_HEIGHT_I 480
#define USABLE_HEIGHT_F 480.0f

void CInterfaceResMgr::ScreenDimsChanged()
{
    if (!g_pLTClient) return;

	RMode currentMode;
    g_pLTClient->GetRenderMode(&currentMode);

	m_fXRatio = (LTFLOAT)currentMode.m_Width / 640.0f;
	m_fYRatio = (LTFLOAT)currentMode.m_Height / USABLE_HEIGHT_F;

	m_dwScreenWidth = currentMode.m_Width;
	m_dwScreenHeight = currentMode.m_Height;

	// Additive (> 1.0)
	m_fAspectRatio = (LTFLOAT)currentMode.m_Width / (LTFLOAT)currentMode.m_Height;

	// Subtractive (< 1.0)
	m_fInvAspectRatio = (LTFLOAT)currentMode.m_Height / (LTFLOAT)currentMode.m_Width;
}


HSURFACE CInterfaceResMgr::GetSurfaceCursor()
{
	if (!m_hSurfCursor)
        m_hSurfCursor = g_pLTClient->CreateSurfaceFromBitmap("interface\\cursor0.pcx");
	_ASSERT(m_hSurfCursor);
	return m_hSurfCursor;
};


const char *CInterfaceResMgr::GetSoundSelect()
{
	if (!strlen(m_szSoundSelect))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("SelectSound",m_szSoundSelect,sizeof(m_szSoundSelect));
	}
	_ASSERT(strlen(m_szSoundSelect));
	return m_szSoundSelect;
};

const char *CInterfaceResMgr::GetSoundUnselectable()
{
	if (!strlen(m_szSoundUnselectable))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("UnselectableSound",m_szSoundUnselectable,sizeof(m_szSoundUnselectable));
	}
	_ASSERT(strlen(m_szSoundUnselectable));
	return m_szSoundUnselectable;
};

const char *CInterfaceResMgr::GetSoundChange()
{
	if (!strlen(m_szSoundChange))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("SelectChangeSound",m_szSoundChange,sizeof(m_szSoundChange));
	}
	_ASSERT(strlen(m_szSoundChange));
	return m_szSoundChange;
};

const char *CInterfaceResMgr::GetSoundPageChange()
{
	if (!strlen(m_szSoundPageChange))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("PageChangeSound",m_szSoundPageChange,sizeof(m_szSoundPageChange));
	}
	_ASSERT(strlen(m_szSoundPageChange));
	return m_szSoundPageChange;
};

const char *CInterfaceResMgr::GetSoundArrowUp()
{
	if (!strlen(m_szSoundArrowUp))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ArrowUpSound",m_szSoundArrowUp,sizeof(m_szSoundArrowUp));
	}
	_ASSERT(strlen(m_szSoundArrowUp));
	return m_szSoundArrowUp;
};

const char *CInterfaceResMgr::GetSoundArrowDown()
{
	if (!strlen(m_szSoundArrowDown))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ArrowDownSound",m_szSoundArrowDown,sizeof(m_szSoundArrowDown));
	}
	_ASSERT(strlen(m_szSoundArrowDown));
	return m_szSoundArrowDown;
};

const char *CInterfaceResMgr::GetSoundArrowLeft()
{
	if (!strlen(m_szSoundArrowLeft))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ArrowLeftSound",m_szSoundArrowLeft,sizeof(m_szSoundArrowLeft));
	}
	_ASSERT(strlen(m_szSoundArrowLeft));
	return m_szSoundArrowLeft;
};

const char *CInterfaceResMgr::GetSoundArrowRight()
{
	if (!strlen(m_szSoundArrowLeft))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ArrowRightSound",m_szSoundArrowLeft,sizeof(m_szSoundArrowLeft));
	}
	_ASSERT(strlen(m_szSoundArrowLeft));
	return m_szSoundArrowLeft;
};



const char *CInterfaceResMgr::GetObjectiveAddedSound()
{
	if (!strlen(m_szSoundObjAdd))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ObjAddSound",m_szSoundObjAdd,sizeof(m_szSoundObjAdd));
	}
	_ASSERT(strlen(m_szSoundObjAdd));
	return m_szSoundObjAdd;
};

const char *CInterfaceResMgr::GetObjectiveRemovedSound()
{
	if (!strlen(m_szSoundObjRemove))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ObjRemoveSound",m_szSoundObjRemove,sizeof(m_szSoundObjRemove));
	}
	_ASSERT(strlen(m_szSoundObjRemove));
	return m_szSoundObjRemove;
};

const char *CInterfaceResMgr::GetObjectiveCompletedSound()
{
	if (!strlen(m_szSoundObjComplete))
	{
		g_pClientButeMgr->GetInterfaceAttributeString("ObjCompleteSound",m_szSoundObjComplete,sizeof(m_szSoundObjComplete));
	}
	_ASSERT(strlen(m_szSoundObjComplete));
	return m_szSoundObjComplete;
};



void CInterfaceResMgr::ConvertScreenPos(int &x, int &y)
{
	if (m_dwScreenWidth == 640 && m_dwScreenHeight == USABLE_HEIGHT_I)
		return;

	x = (int)( (LTFLOAT)x * m_fXRatio );
	y = (int)( (LTFLOAT)y * m_fYRatio );
};

void CInterfaceResMgr::ConvertScreenRect(LTRect &rect)
{
	if (m_dwScreenWidth == 640 && m_dwScreenHeight == USABLE_HEIGHT_I)
		return;

	rect.left = (int)( (LTFLOAT)rect.left * m_fXRatio );
	rect.right = (int)( (LTFLOAT)rect.right * m_fXRatio );
	rect.top = (int)( (LTFLOAT)rect.top * m_fYRatio );
	rect.bottom = (int)( (LTFLOAT)rect.bottom * m_fYRatio );

};

CUIFont* CInterfaceResMgr::GetFont(uint32 nIndex)
{
	if (nIndex >= m_FontArray.size())
		return LTNULL;
	return m_FontArray.at(nIndex);
}

//////////////////////////////////////////////////////////////////////
// Load font information from file and build the font
CUIFont* CInterfaceResMgr::CreateFont(char const* pszFontFile, char const* pszFontFace, uint8 ptSize)
{
	// Must specify a font face.
	if ( !pszFontFace ) 
		return LTNULL;

	CUIFont * pFont = g_pFontManager->CreateFont( pszFontFile, pszFontFace, ptSize, 33, 255);
	
	//this will set the width of the space character for proportional fonts
	if (pFont)
	{
		//[dlj] This is now handled programmatically in cuiformattedpolystring_impl		pFont->SetDefCharWidth((ptSize/4));
		pFont->SetDefColor(argbBlack);
	}

	if (pFont)
	{
		uint32 w,h;
		g_pTexInterface->GetTextureDims(pFont->GetTexture(),w,h);
		g_pLTClient->CPrint("Created font <%s> using a %dX%d texture.",pszFontFace,w,h);

	}

	
	return (pFont);

/*
//create a font from a texture

	HTEXTURE hTex = LTNULL;
	LTIntPt ptSize(23,23);

	char szFontName[128] = "Interface/Fonts/font_large.dtx";
	char szFontTable[128] = "Interface/Fonts/font_large.ftb";

	g_pTexInterface->CreateTextureFromName(hTex, szFontName);

	// Note valid textures which we will need to release during termination
	if (hTex)
		m_TextureSet.Add(hTex);

	// Got a table name, use it.
	uint8 *pBuf = LTNULL;
	ILTStream *pStream;
	int32 iSize;

	// Slurp the font table into memory
	if(g_pLTClient->OpenFile(szFontTable, &pStream) == LT_OK)
	{
		iSize = pStream->GetLen();
		pBuf = debug_newa(uint8, iSize);

		if (!pBuf)
		{
			g_pLTClient->CPrint("Couldn't alloc for font table");
			pStream->Release();
			return LTNULL;
		}

		// Slurp the whole file into memory.
		pStream->Read(pBuf, iSize);
		pStream->Release();
	}
	pFont = g_pFontManager->CreateFont(hTex, pBuf, ptSize.y);

	if (!pFont)
		return (pDefault);

	// Perform any necessary rescaling
	if (ht != 0) pFont->SetDefCharHeight(ht);

	pFont->SetDefColor(0xFF000000);
	return (pFont);

*/			

}


HTEXTURE CInterfaceResMgr::GetTexture(const char *szTexName)
{
	HTEXTURE hTex = LTNULL;

	LTRESULT res = g_pTexInterface->FindTextureFromName(hTex, szTexName);

	//if we found it, see if it's in our list
	if (res == LT_OK)
	{
		TextureSet::iterator iter = m_TextureSet.find(hTex);

		//if is not in our list, inc the ref count so no one else frees it
		if (iter == m_TextureSet.end())
		{
//			g_pLTClient->CPrint("CInterfaceResMgr::GetTexture() : increasing ref count to existing texture %s",szTexName);
			g_pTexInterface->AddRefTextureHandle(hTex);
			m_TextureSet.insert(hTex);
		}
	}
	else
	{
//		g_pLTClient->CPrint("CInterfaceResMgr::GetTexture() : creating texture %s",szTexName);
		g_pTexInterface->CreateTextureFromName(hTex, szTexName);
		// Note valid textures which we will need to release during termination
		if (hTex)
			m_TextureSet.insert(hTex);
		else if (szTexName && m_MissingTextures.insert(szTexName).second)
			g_pLTClient->CPrint("ERROR CInterfaceResMgr::GetTexture: cannot load %s", szTexName);

	}

	return hTex;
}

#ifdef _TRONBUILD
namespace
{
	// One glyph of a Triton .ffb font: its width and position in the first texture page.
	struct FFBGlyph { uint16 w, x, y; };

	// A glyph record is: uint16 page, uint8 unknown, uint16 width, uint16 x, uint16 y.
	const uint32 kFFBRecordSize = 9;

	bool ReadFFBChain(const std::vector<uint8> &data, uint32 nOffset, uint32 nCount, uint16 nTexW, uint16 nTexH,
					  const FFBGlyph* pPrev, std::vector<FFBGlyph> &glyphs)
	{
		if (nOffset + nCount * kFFBRecordSize > data.size())
			return false;
		glyphs.clear();
		for (uint32 i = 0; i < nCount; ++i)
		{
			const uint8* p = &data[nOffset + i * kFFBRecordSize];
			uint16 nPage = (uint16)(p[0] | (p[1] << 8));
			FFBGlyph g = { (uint16)(p[3] | (p[4] << 8)), (uint16)(p[5] | (p[6] << 8)), (uint16)(p[7] | (p[8] << 8)) };
			// Only the first page is supported. The glyphs fill each row from left to right.
			if (nPage != 1 || g.x + g.w > nTexW || g.y >= nTexH)
				return false;
			if (pPrev && !((g.y == pPrev->y && g.x >= pPrev->x + pPrev->w) || g.y > pPrev->y))
				return false;
			glyphs.push_back(g);
			pPrev = &glyphs.back();
		}
		return true;
	}
}

// Reads the glyph rectangles of a Triton .ffb font for the codes 0x20-0x7E and 0xA0-0xFF.
// The format is not documented. This reader finds the two record chains and checks that
// they tile the texture page, so a file with another layout gives no font.
CUIFont* CInterfaceResMgr::CreateTronBitmapFont(char const* pszFontFile)
{
	ILTStream* pStream = LTNULL;
	if (g_pLTClient->OpenFile(pszFontFile, &pStream) != LT_OK || !pStream)
		return LTNULL;
	std::vector<uint8> data(pStream->GetLen());
	LTRESULT res = data.empty() ? LT_ERROR : pStream->Read(&data[0], (uint32)data.size());
	pStream->Release();
	if (res != LT_OK || data.size() < 16)
		return LTNULL;

	uint16 nTexW = (uint16)(data[4] | (data[5] << 8));
	uint16 nTexH = (uint16)(data[6] | (data[7] << 8));
	uint16 nCharH = (uint16)(data[10] | (data[11] << 8));
	if (!nTexW || !nTexH || !nCharH || nCharH > 255)
		return LTNULL;

	const uint32 kNumAscii = 0x7F - 0x20;
	const uint32 kNumLatin = 0x100 - 0xA0;
	std::vector<FFBGlyph> ascii, latin;
	bool bFound = false;
	for (uint32 nOffset = 0; nOffset + kNumAscii * kFFBRecordSize <= data.size() && !bFound; ++nOffset)
	{
		const uint8* p = &data[nOffset];
		// The space is the first glyph of the first row: page 1, width 0, x 1.
		if (p[0] != 1 || p[1] != 0 || p[3] != 0 || p[4] != 0 || p[5] != 1 || p[6] != 0)
			continue;
		if (!ReadFFBChain(data, nOffset, kNumAscii, nTexW, nTexH, LTNULL, ascii))
			continue;
		uint32 nEnd = nOffset + kNumAscii * kFFBRecordSize;
		for (uint32 nLatin = nEnd; nLatin < nEnd + 0x200 && !bFound; ++nLatin)
			bFound = ReadFFBChain(data, nLatin, kNumLatin, nTexW, nTexH, &ascii.back(), latin);
	}
	if (!bFound)
		return LTNULL;

	std::string sTexture(pszFontFile, strlen(pszFontFile) - 4);
	sTexture += "_000.dtx";
	HTEXTURE hTex = GetTexture(sTexture.c_str());
	if (!hTex)
		return LTNULL;

	std::vector<uint16> table(256 * 3, 0);
	std::vector<uint8> map(256);
	for (uint32 c = 0; c < 256; ++c)
		map[c] = (uint8)c;
	// The page has no glyphs for 0x80-0x9F. The retail strings use code page 1252
	// punctuation there, so draw it with the nearest ASCII glyph.
	static const struct { uint8 nCode; char cGlyph; } s_aSubstitutes[] =
	{
		{ 0x85, '.' }, { 0x91, '\'' }, { 0x92, '\'' }, { 0x93, '"' }, { 0x94, '"' },
		{ 0x95, '-' }, { 0x96, '-' }, { 0x97, '-' },
	};
	for (const auto& sub : s_aSubstitutes)
		map[sub.nCode] = (uint8)sub.cGlyph;
	// A record width excludes the last column of the glyph.
	for (uint32 i = 0; i < kNumAscii; ++i)
	{
		table[(0x20 + i) * 3 + 0] = ascii[i].w ? ascii[i].w + 1 : 0;
		table[(0x20 + i) * 3 + 1] = ascii[i].x;
		table[(0x20 + i) * 3 + 2] = ascii[i].y;
	}
	for (uint32 i = 0; i < kNumLatin; ++i)
	{
		table[(0xA0 + i) * 3 + 0] = latin[i].w ? latin[i].w + 1 : 0;
		table[(0xA0 + i) * 3 + 1] = latin[i].x;
		table[(0xA0 + i) * 3 + 2] = latin[i].y;
	}
	// The engine reads the width of a space from the first entry. Use the width of 'n'.
	table[0] = table['n' * 3];

	m_TronFontTables.push_back(table);
	m_TronFontMaps.push_back(map);
	CUIFont* pFont = g_pFontManager->CreateFont(hTex, &m_TronFontTables.back()[0], (uint8)nCharH, &m_TronFontMaps.back()[0]);
	if (!pFont)
	{
		m_TronFontTables.pop_back();
		m_TronFontMaps.pop_back();
		return LTNULL;
	}
	pFont->SetDefColor(argbBlack);
	pFont->SetDefSpacingH(1);
	g_pLTClient->CPrint("Created font <%s> from the bitmap %s (%ux%u, height %u). Codes 0x20-0x7E and 0xA0-0xFF have glyphs; 0x85 and 0x91-0x97 use ASCII glyphs; other codes draw nothing.", pszFontFile, sTexture.c_str(), nTexW, nTexH, nCharH);
	return pFont;
}
#endif
