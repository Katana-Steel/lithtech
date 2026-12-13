#include "Stdafx.h"
#include "HUDArchiveBin.h"
#include "ArchiveBinItemText.h"
#include "GameButeMgr.h"
#include "HUDMessageQueue.h"
#include "InterfaceMgr.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "MsgIDs.h"
#include "PlayerMgr.h"
#include "PlayerStats.h"
#include "SubroutineMgr.h"
#include "RatingMgr.h"
#include "ClientSoundMgr.h"
#include "GameClientShell.h"
#include "TronInterfaceMgr.h"
#include <ctype.h>
#include <string>

// Retail CRES strings.
#define IDS_BIN_FOREIGN_NAME		3417
#define IDS_BIN_ENERGY				3248
#define IDS_BIN_DIRECTORY			3269
#define IDS_BIN_TRANSFERRING		3270
#define IDS_BIN_OUT_OF_RANGE		3300
#define IDS_BIN_ALPHA				3412
#define IDS_BIN_SUBROUTINE			3423
#define IDS_BIN_PROCEDURAL			3424
#define IDS_BIN_PRIMITIVE			3425
#define IDS_BIN_PERMISSION			3426
#define IDS_BIN_EMAIL				3427
#define IDS_BIN_CUSTOM				3428
#define IDS_BIN_HELPFILE			3434
#define IDS_BIN_PERMISSION_N		3953
#define IDS_BIN_CANNOT_AFFORD		3823
#define IDS_BIN_YOU_HAVE			3952
#define IDS_BIN_CORRUPTION			3237

namespace
{
	// Retail window geometry, in screen pixels.
	const float kRowX = 12.0f;
	const float kRowWidth = 200.0f;
	const float kRowGap = 4.0f;
	const float kIconSize = 32.0f;
	const uint8 kNameHeight = 20;
	const uint8 kInfoHeight = 16;

	// Reads [Ratings] of Attributes\Ratings.txt and the item icons of Attributes\Subroutines.txt.
	class CArchiveBinButes : public CGameButeMgr
	{
	public:
		LTBOOL Init(const char* szAttributeFile) { return Parse(szAttributeFile); }
		CButeMgr& Mgr() { return m_buteMgr; }
	};

	CArchiveBinButes& Ratings()
	{
		static CArchiveBinButes s_Ratings;
		static bool s_bTried = false;
		if (!s_bTried)
		{
			s_bTried = true;
			if (!s_Ratings.Init("Attributes\\Ratings.txt"))
				g_pLTClient->CPrint("ERROR CHUDArchiveBin: cannot read Attributes\\Ratings.txt. Each download takes 8 seconds.");
		}
		return s_Ratings;
	}

	CArchiveBinButes& Subroutines()
	{
		static CArchiveBinButes s_Subroutines;
		static bool s_bTried = false;
		if (!s_bTried)
		{
			s_bTried = true;
			if (!s_Subroutines.Init("Attributes\\Subroutines.txt"))
				g_pLTClient->CPrint("ERROR CHUDArchiveBin: cannot read Attributes\\Subroutines.txt. Procedurals and primitives show no icon.");
		}
		return s_Subroutines;
	}

	// Returns the icon attribute of the record "<pszTagBase>N" whose Name is pszName.
	std::string FindIcon(const char* pszTagBase, const char* pszName, const char* pszAttribute)
	{
		CButeMgr &mgr = Subroutines().Mgr();
		char szTag[64], szBuf[128];
		for (int i = 0; ; ++i)
		{
			sprintf(szTag, "%s%d", pszTagBase, i);
			if (!mgr.Exist(szTag))
				break;
			mgr.GetString(szTag, "Name", "", szBuf, sizeof(szBuf));
			if (stricmp(szBuf, pszName) == 0)
			{
				mgr.GetString(szTag, pszAttribute, "", szBuf, sizeof(szBuf));
				return szBuf;
			}
		}
		return "";
	}

	// Retail hides the window while the objectives show. The download timers stop then.
	bool IsHiddenByObjectives()
	{
		return static_cast<CTronInterfaceMgr*>(g_pInterfaceMgr)->IsDisplayingProgress();
	}

	CUIPolyString* MakeString(uint8 nFont, uint8 nHeight)
	{
		CUIPolyString* pStr = g_pFontManager->CreatePolyString(g_pInterfaceResMgr->GetFont(nFont), " ", 0.0f, 0.0f);
		if (pStr)
		{
			pStr->SetCharScreenHeight(nHeight);
			pStr->SetColor(argbWhite);
		}
		return pStr;
	}

	void FreeString(CUIPolyString* &pStr)
	{
		if (pStr)
			g_pFontManager->DestroyPolyString(pStr);
		pStr = LTNULL;
	}

	void SetLTPolyXYWH(LT_POLYFT4 &poly, float x, float y, float w, float h)
	{
		g_pDrawPrim->SetXYWH(&poly, x, y, w, h);
	}
}

// ----------------------------------------------------------------------- //

CTexturedFrame::CTexturedFrame() : m_hTex(LTNULL), m_fTexW(1.0f), m_fTexH(1.0f), m_bHollow(false), m_bInscribe(true), m_bLoaded(false)
{
	m_Margins = LTRect(0, 0, 0, 0);
}

bool CTexturedFrame::Load(const char* pszName)
{
	static const char* const kUVNames[kPieces] = {"UVTopLeft", "UVTop", "UVTopRight", "UVLeft", "UVCenter", "UVRight",
		"UVBottomLeft", "UVBottom", "UVBottomRight"};
	char szTag[64], szBuf[128];
	for (int i = 0; ; ++i)
	{
		sprintf(szTag, "TexturedFrame%d", i);
		if (!g_pLayoutMgr->Exist(szTag))
			break;
		g_pLayoutMgr->GetString(szTag, "Name", szBuf, sizeof(szBuf));
		if (stricmp(szBuf, pszName) != 0)
			continue;

		g_pLayoutMgr->GetString(szTag, "Texture", szBuf, sizeof(szBuf));
		m_hTex = g_pInterfaceResMgr->GetTexture(szBuf);
		uint32 w = 0, h = 0;
		if (!m_hTex || g_pTexInterface->GetTextureDims(m_hTex, w, h) != LT_OK || !w || !h)
		{
			g_pLTClient->CPrint("ERROR CTexturedFrame %s: cannot load %s. The frame is not drawn.", pszName, szBuf);
			return false;
		}
		m_fTexW = (float)w;
		m_fTexH = (float)h;
		m_bHollow = g_pLayoutMgr->GetBool(szTag, "Hollow");
		m_bInscribe = g_pLayoutMgr->GetBool(szTag, "Inscribe");
		for (int p = 0; p < kPieces; ++p)
			m_UV[p] = g_pLayoutMgr->GetRect(szTag, kUVNames[p]);
		m_Margins = g_pLayoutMgr->GetRect(szTag, "Margins");
		m_bLoaded = true;
		return true;
	}
	g_pLTClient->CPrint("ERROR CTexturedFrame: the layout has no [TexturedFrameN] named %s. The frame is not drawn.", pszName);
	return false;
}

void CTexturedFrame::Draw(float l, float t, float r, float b)
{
	if (!m_bLoaded)
		return;
	if (!m_bInscribe)
	{
		l -= (float)m_Margins.left;
		t -= (float)m_Margins.top;
		r += (float)m_Margins.right;
		b += (float)m_Margins.bottom;
	}

	auto pieceW = [&](int p) { return (float)(m_UV[p].right - m_UV[p].left); };
	auto pieceH = [&](int p) { return (float)(m_UV[p].bottom - m_UV[p].top); };
	float wl = pieceW(kTopLeft), wr = pieceW(kTopRight), ht = pieceH(kTopLeft), hb = pieceH(kBottomLeft);
	const float xs[4] = {l, l + wl, r - wr, r};
	const float ys[4] = {t, t + ht, b - hb, b};

	for (int p = 0; p < kPieces; ++p)
	{
		if (p == kCenter && m_bHollow)
			continue;
		const LTRect &uv = m_UV[p];
		if (uv.right <= uv.left || uv.bottom <= uv.top)
			continue;
		int col = p % 3, row = p / 3;
		LT_POLYFT4 poly;
		g_pDrawPrim->SetRGBA(&poly, argbWhite);
		SetLTPolyXYWH(poly, xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]);
		g_pDrawPrim->SetUVWH(&poly, uv.left / m_fTexW, uv.top / m_fTexH, (uv.right - uv.left) / m_fTexW, (uv.bottom - uv.top) / m_fTexH);
		// Outside a BeginDrawPrim block, each DrawPrim clears the texture.
		g_pDrawPrim->SetTexture(m_hTex);
		g_pDrawPrim->DrawPrim(&poly);
	}
}

// ----------------------------------------------------------------------- //

CHUDArchiveBin::CHUDArchiveBin() : m_bInit(false), m_hObject(LTNULL), m_fRadius(0.0f), m_fTop(0.0f), m_bWasDownloading(false),
	m_hLoopSound(LTNULL), m_pHeader(LTNULL), m_pWarn(LTNULL), m_nScanBuild(-1), m_bCorruption(false),
	m_hBadgeTex(LTNULL), m_hProgressTex(LTNULL)
{
	for (Row &row : m_Rows)
	{
		row.pNumber = row.pName = row.pType = row.pCost = row.pHave = LTNULL;
		ClearRow(row);
	}
}

CHUDArchiveBin::~CHUDArchiveBin()
{
	for (Row &row : m_Rows)
	{
		FreeString(row.pNumber);
		FreeString(row.pName);
		FreeString(row.pType);
		FreeString(row.pCost);
		FreeString(row.pHave);
	}
	FreeString(m_pHeader);
	FreeString(m_pWarn);
}

void CHUDArchiveBin::Init()
{
	if (m_bInit)
		return;
	m_bInit = true;
	m_OuterFrame.Load("chooserframe");
	m_RowFrame.Load("chooserbox");
	m_RowWarnFrame.Load("chooserboxwarn");
	m_WarnFrame.Load("chooserwarn");
	m_hBadgeTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\chooser_insert_number_on.dtx");
	m_hProgressTex = g_pInterfaceResMgr->GetTexture("interface\\hud\\progressbar_alpha.dtx");
	m_pHeader = MakeString(0, kNameHeight);
	m_pWarn = MakeString(0, kNameHeight);
	m_pWarn->SetText(LoadTempString(IDS_BIN_CORRUPTION));
	for (Row &row : m_Rows)
	{
		row.pNumber = MakeString(1, kNameHeight);
		row.pName = MakeString(1, kNameHeight);
		row.pType = MakeString(1, kInfoHeight);
		row.pCost = MakeString(1, kInfoHeight);
		row.pHave = MakeString(1, kInfoHeight);
	}
}

void CHUDArchiveBin::ClearRow(Row &row)
{
	row.bValid = row.bDownloading = row.bDone = false;
	row.fTime = row.fElapsed = 0.0f;
	row.fPulse = 1.0f;
	row.fCost = 0.0f;
	row.hIcon = LTNULL;
	row.TypeRuns.clear();
	row.HaveRuns.clear();
	row.bHave = false;
	row.bWarn = false;
	row.fY = row.fHeight = 0.0f;
	row.szItem[0] = 0;
	row.nPSet = 0;
}

void CHUDArchiveBin::Read(ILTMessage_Read *pMsg)
{
	Init();
	const PlayerSubroutine* pScan = g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine("virus_scan") : LTNULL;
	m_nScanBuild = pScan ? (int)pScan->eVersion : -1;
	m_bCorruption = false;
	for (int i = 0; i < ARCHIVEBIN_SLOTS; ++i)
	{
		ClearRow(m_Rows[i]);
		if (!pMsg->Readuint8())
			continue;
		char szType[64], szName[128];
		pMsg->ReadString(szType, sizeof(szType));
		pMsg->ReadString(szName, sizeof(szName));
		uint8 nBuild = pMsg->Readuint8();
		uint8 nCondition = pMsg->Readuint8();
		uint8 nPSet = pMsg->Readuint8();
		float fCost = pMsg->Readfloat();
		SetRow(i, szType, szName, nBuild, nCondition, nPSet, fCost);
	}
	m_hObject = pMsg->ReadObject();
	m_fRadius = pMsg->Readfloat();
	m_bWasDownloading = false;
	Layout();
}

void CHUDArchiveBin::SetRow(int nSlot, const char* pszType, const char* pszName, uint8 nBuild, uint8 nCondition, uint8 nPSet, float fCost)
{
	Row &row = m_Rows[nSlot];
	row.bValid = true;
	LTStrCpy(row.szItem, pszName, sizeof(row.szItem));
	row.fCost = fCost;
	row.fTime = TransferTime(pszType, nBuild);

	char szNumber[12];
	snprintf(szNumber, sizeof(szNumber), "%d", nSlot + 1);
	row.pNumber->SetText(szNumber);
	row.pNumber->SetColor(argbWhite);

	char szName[256] = "", szType[256] = "", szIcon[128] = "";
	const bool bForeign = (nCondition == 2);
	if (stricmp(pszType, "Subroutine") == 0 && nCondition == 1 && m_nScanBuild >= 0)
	{
		m_bCorruption = true;
		row.bWarn = (m_nScanBuild == VERSION_BETA || m_nScanBuild == VERSION_GOLD);
	}
	if (stricmp(pszType, "Subroutine") == 0)
	{
		char szBuild[64];
		LoadString(IDS_BIN_ALPHA + (nBuild < 3 ? nBuild : 0), szBuild, sizeof(szBuild));
		snprintf(szType, sizeof(szType), "%s <color 255 255 255>%s", szBuild, LoadTempString(IDS_BIN_SUBROUTINE));
		if (bForeign)
		{
			LoadString(IDS_BIN_FOREIGN_NAME, szName, sizeof(szName));
			SAFE_STRCPY(szIcon, "Interface\\Subroutines\\Sprtex\\foreign_0.dtx");
		}
		else
		{
			FormatArchiveBinItemName(pszType, pszName, szName, sizeof(szName));
			TronSubroutine* pSub = g_pSubroutineMgr ? g_pSubroutineMgr->GetSubroutine(pszName) : LTNULL;
			if (pSub)
				SAFE_STRCPY(szIcon, pSub->szSprite);
			const PlayerSubroutine* pOwned = g_pSubroutineMgr ? g_pSubroutineMgr->FindOwnedSubroutine(pszName) : LTNULL;
			if (pOwned)
			{
				char szOwnedBuild[64], szHave[128];
				LoadString(IDS_BIN_ALPHA + (pOwned->eVersion < LAST_VERSION ? pOwned->eVersion : 0), szOwnedBuild, sizeof(szOwnedBuild));
				FormatString(IDS_BIN_YOU_HAVE, szHave, sizeof(szHave), szOwnedBuild);
				row.pHave->SetText(StripTextColorTags(szHave, row.HaveRuns).c_str());
				row.bHave = true;
			}
		}
	}
	else if (stricmp(pszType, "Procedural") == 0)
	{
		FormatArchiveBinItemName(pszType, pszName, szName, sizeof(szName));
		LoadString(IDS_BIN_PROCEDURAL, szType, sizeof(szType));
		SAFE_STRCPY(szIcon, FindIcon("Procedural", pszName, "DecisionIcon").c_str());
	}
	else if (stricmp(pszType, "Primitive") == 0)
	{
		FormatArchiveBinItemName(pszType, pszName, szName, sizeof(szName));
		LoadString(IDS_BIN_PRIMITIVE, szType, sizeof(szType));
		SAFE_STRCPY(szIcon, FindIcon("Primitive", pszName, "Sprite").c_str());
	}
	else if (stricmp(pszType, "Permission Set") == 0)
	{
		row.nPSet = nPSet;
		FormatString(IDS_BIN_PERMISSION_N, szName, sizeof(szName), nPSet);
		LoadString(IDS_BIN_PERMISSION, szType, sizeof(szType));
		snprintf(szIcon, sizeof(szIcon), "interface\\hud\\pset_icon_%d.dtx", nPSet);
	}
	else if (stricmp(pszType, "Email") == 0)
	{
		LoadString(IDS_BIN_EMAIL, szName, sizeof(szName));
		LoadString(IDS_BIN_EMAIL, szType, sizeof(szType));
		SAFE_STRCPY(szIcon, "interface\\hud\\email_icon.dtx");
	}
	else if (stricmp(pszType, "HelpFile") == 0)
	{
		LoadString(IDS_BIN_HELPFILE, szName, sizeof(szName));
		LoadString(IDS_BIN_HELPFILE, szType, sizeof(szType));
		SAFE_STRCPY(szIcon, "interface\\hud\\helpfile_icon.dtx");
	}
	else
	{
		if (isdigit((unsigned char)pszName[0]))
			LoadString(atoi(pszName), szName, sizeof(szName));
		if (!szName[0])
			FormatArchiveBinItemName(pszType, pszName, szName, sizeof(szName));
		LoadString(IDS_BIN_CUSTOM, szType, sizeof(szType));
		SAFE_STRCPY(szIcon, "interface\\hud\\videoarchive_icon.dtx");
	}

	row.pName->SetText(szName);
	row.pName->SetColor(argbWhite);
	row.pType->SetText(StripTextColorTags(szType, row.TypeRuns).c_str());
	if (fCost != 0.0f)
	{
		char szCost[64];
		FormatString(IDS_BIN_ENERGY, szCost, sizeof(szCost), (int)fCost);
		row.pCost->SetText(szCost);
	}
	else
	{
		row.pCost->SetText(" ");
	}
	row.hIcon = szIcon[0] ? g_pInterfaceResMgr->GetTexture(szIcon) : LTNULL;
	if (!row.hIcon)
		g_pLTClient->CPrint("CHUDArchiveBin: no icon for %s %s (%s). The row shows no icon.", pszType, pszName, szIcon);
}

// The highest slot sits at the bottom. The rows stack up from the bottom left of the screen.
void CHUDArchiveBin::Layout()
{
	int nHUDOffset = g_pLayoutMgr->GetInt("ProgressBox", "HUDOffset", 64);
	float y = (float)g_pInterfaceResMgr->GetScreenHeight() - (float)nHUDOffset;
	for (int i = ARCHIVEBIN_SLOTS - 1; i >= 0; --i)
	{
		Row &row = m_Rows[i];
		if (!row.bValid)
			continue;
		float w = 0.0f, h = 0.0f;
		row.pName->GetDims(&w, &h);
		row.fHeight = 3.0f * (h > 0.0f ? h : (float)kNameHeight);
		y -= row.fHeight;
		row.fY = y;
		y -= kRowGap;
	}
	m_fTop = y;
}

uint32 CHUDArchiveBin::PlayerEnergy()
{
	return g_pPlayerStats ? g_pPlayerStats->GetEnergy() : 0;
}

// Retail: the time goes from v0 at rating 0 to v1 at the maximum rating, and is v2 at the maximum (surge).
float CHUDArchiveBin::TransferTime(const char* pszType, uint8 nBuild)
{
	const char* pszKey = "CustomTransfer";
	if (stricmp(pszType, "Subroutine") == 0)
		pszKey = nBuild == 1 ? "BetaSubTransfer" : (nBuild == 2 ? "GoldSubTransfer" : "AlphaSubTransfer");
	else if (stricmp(pszType, "Procedural") == 0)
		pszKey = "ProceduralTransfer";
	else if (stricmp(pszType, "Primitive") == 0)
		pszKey = "PrimitiveTransfer";
	else if (stricmp(pszType, "Permission Set") == 0)
		pszKey = "PsetTransfer";
	else if (stricmp(pszType, "Email") == 0)
		pszKey = "EmailTransfer";
	else if (stricmp(pszType, "HelpFile") == 0)
		pszKey = "HelpFileTransfer";

	CAVector v(8.0, 8.0, 8.0);
	if (Ratings().Mgr().Exist("Ratings", pszKey))
		v = Ratings().Mgr().GetVector("Ratings", pszKey);
	else
		g_pLTClient->CPrint("ERROR CHUDArchiveBin: Attributes\\Ratings.txt has no [Ratings] %s. The download takes 8 seconds.", pszKey);

	// Retail 100517e0: the time by the transfer rating.
	if (!g_pRatingMgr)
	{
		g_pLTClient->CPrint("ERROR CHUDArchiveBin: no rating manager. The download takes the time of the lowest rating.");
		return (float)v.Geti();
	}
	return InterpolateRating<float>(Rating_TransferRate, (float)v.Geti(), (float)v.Getj(), (float)v.Getk());
}

void CHUDArchiveBin::Choose(uint8 nSlot)
{
	if (!m_hObject || nSlot >= ARCHIVEBIN_SLOTS)
		return;
	Row &row = m_Rows[nSlot];
	if (!row.bValid || row.bDownloading || row.bDone)
		return;
	if ((float)PlayerEnergy() < row.fCost)
	{
		g_pPickupMsgs->AddMessage(LoadTempString(IDS_BIN_CANNOT_AFFORD), "");
		g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\cantafford.wav");
		return;
	}
	row.bDownloading = true;
	row.fElapsed = 0.0f;
}

void CHUDArchiveBin::SendCode(uint8 nCode)
{
	CAutoMessage cMsg;
	cMsg.Writeuint8(MID_DECISION);
	cMsg.WriteObject(m_hObject);
	cMsg.Writeuint8(nCode);
	g_pLTClient->SendToServer(cMsg.Read(), MESSAGE_GUARANTEED);
}

void CHUDArchiveBin::UpdateLoopSound()
{
	bool bDownloading = false;
	for (const Row &row : m_Rows)
		bDownloading = bDownloading || row.bDownloading;

	if (bDownloading && !m_bWasDownloading)
	{
		m_hLoopSound = g_pClientSoundMgr->PlaySoundLocal("download", SOUNDPRIORITY_MISC_LOW, PLAYSOUND_GETHANDLE | PLAYSOUND_LOOP);
	}
	else if (!bDownloading && m_bWasDownloading)
	{
		if (m_hLoopSound)
			g_pLTClient->SoundMgr()->KillSound(m_hLoopSound);
		m_hLoopSound = LTNULL;
		g_pClientSoundMgr->PlaySoundLocal("download_done");
	}
	m_bWasDownloading = bDownloading;
	m_pHeader->SetText(LoadTempString(bDownloading ? IDS_BIN_TRANSFERRING : IDS_BIN_DIRECTORY));
}

bool CHUDArchiveBin::Tick()
{
	if (!m_hObject || IsHiddenByObjectives())
		return true;
	float fFrameTime = g_pGameClientShell->IsGamePaused() ? 0.0f : g_pGameClientShell->GetFrameTime();
	bool bAllDone = true;
	for (int i = 0; i < ARCHIVEBIN_SLOTS; ++i)
	{
		Row &row = m_Rows[i];
		if (!row.bValid)
			continue;
		// Retail stops a download without a message if the player no longer has the energy.
		if (row.bDownloading && (float)PlayerEnergy() < row.fCost)
		{
			row.bDownloading = false;
			row.fElapsed = 0.0f;
		}
		if (row.bDownloading)
		{
			row.fElapsed += fFrameTime;
			if (row.fElapsed >= row.fTime)
			{
				row.bDownloading = false;
				row.bDone = true;
				row.pName->SetColor(0xFFB0B0B0);
				SendCode((uint8)i);
				g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\actioncomplete.wav");
			}
		}
		row.fPulse -= fFrameTime;
		if (row.fPulse < 0.0f)
			row.fPulse = 1.0f;
		bAllDone = bAllDone && row.bDone;
	}
	UpdateLoopSound();
	if (bAllDone)
	{
		SendCode(kArchiveBinCloseDone);
		m_hObject = LTNULL;
		return false;
	}
	return true;
}

void CHUDArchiveBin::Reset()
{
	if (m_hLoopSound)
		g_pLTClient->SoundMgr()->KillSound(m_hLoopSound);
	m_hLoopSound = LTNULL;
	m_hObject = LTNULL;
	m_bWasDownloading = false;
	for (Row &row : m_Rows)
		row.bDownloading = false;
}

void CHUDArchiveBin::OnClose(uint8 nCode)
{
	if (m_hLoopSound)
		g_pLTClient->SoundMgr()->KillSound(m_hLoopSound);
	m_hLoopSound = LTNULL;

	bool bDownloading = false;
	for (const Row &row : m_Rows)
		bDownloading = bDownloading || row.bDownloading;
	if (bDownloading)
	{
		g_pClientSoundMgr->PlayInterfaceSound("interface\\snd\\downloadaborted.wav");
		if (nCode == kArchiveBinCloseOutOfRange)
			g_pPickupMsgs->AddMessage(LoadTempString(IDS_BIN_OUT_OF_RANGE), "");
	}
	if (m_hObject)
		SendCode(nCode);
	m_hObject = LTNULL;
	m_bWasDownloading = false;
	for (Row &row : m_Rows)
		row.bDownloading = false;
}

void CHUDArchiveBin::DrawQuad(HTEXTURE hTex, float x, float y, float w, float h, uint32 argb)
{
	LT_POLYFT4 poly;
	g_pDrawPrim->SetRGBA(&poly, argb);
	SetLTPolyXYWH(poly, x, y, w, h);
	g_pDrawPrim->SetUVWH(&poly, 0.0f, 0.0f, 1.0f, 1.0f);
	g_pDrawPrim->SetTexture(hTex);
	g_pDrawPrim->DrawPrim(&poly);
}

void CHUDArchiveBin::Render()
{
	if (!m_hObject || IsHiddenByObjectives())
		return;

	float fContentH = 0.0f;
	for (const Row &row : m_Rows)
	{
		if (row.bValid)
			fContentH += row.fHeight + kRowGap;
	}
	float fFrameRight = kRowX + kRowWidth - 15.0f;
	m_OuterFrame.Draw(kRowX, m_fTop, fFrameRight, m_fTop + fContentH);

	m_pHeader->SetPosition(32.0f, m_fTop - 34.0f);
	m_pHeader->SetColor(argbWhite);
	m_pHeader->Render();

	if (m_bCorruption)
	{
		const float fWarnX = kRowX - 4.0f, fWarnY = m_fTop - 26.0f - 36.0f;
		m_WarnFrame.Draw(fWarnX, fWarnY, fWarnX + kRowWidth + 4.0f, fWarnY + 26.0f);
		m_pWarn->SetPosition(fWarnX + 20.0f, fWarnY + 6.0f);
		m_pWarn->SetColor(argbWhite);
		m_pWarn->Render();
	}

	for (Row &row : m_Rows)
	{
		if (!row.bValid)
			continue;
		const float x = kRowX, y = row.fY;
		uint8 nAlpha = (uint8)(255.0f * (row.fPulse > 0.5f ? row.fPulse : 1.0f - row.fPulse));
		uint32 pulse = ((uint32)nAlpha << 24) | 0xFFFFFF;

		(row.bWarn ? m_RowWarnFrame : m_RowFrame).Draw(x, y, x + kRowWidth, y + row.fHeight);
		if (row.bDownloading && row.fTime > 0.0f)
		{
			// Retail adds the bar to the row. The texture alpha is only 25 %, so a blend by alpha hides it.
			g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_ADD);
			DrawQuad(m_hProgressTex, x, y, kRowWidth * LTMIN(row.fElapsed / row.fTime, 1.0f), row.fHeight, argbWhite);
			g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);
		}
		DrawQuad(m_hBadgeTex, x, y + 2.0f, kIconSize, kIconSize, argbWhite);
		row.pNumber->SetPosition(x + 14.0f, y + 6.0f);
		row.pNumber->Render();
		if (!row.bDone && row.hIcon)
			DrawQuad(row.hIcon, x + 164.0f, y + 6.0f, kIconSize, kIconSize, argbWhite);
		float nameW = 0.0f, nameH = 0.0f;
		row.pName->GetDims(&nameW, &nameH);
		row.pName->SetPosition(x + 38.0f, y + 6.0f);
		row.pName->Render();
		if (row.bDone)
			continue;

		row.pType->SetPosition(x + 38.0f, y + 6.0f + nameH);
		row.pType->SetColor(argbWhite);
		ApplyTextColorRuns(row.pType, row.TypeRuns);
		row.pType->Render();

		if (row.bHave)
		{
			float typeW = 0.0f, typeH = 0.0f;
			row.pType->GetDims(&typeW, &typeH);
			row.pHave->SetPosition(x + 38.0f, y + 6.0f + nameH + typeH);
			row.pHave->SetColor(pulse);
			ApplyTextColorRuns(row.pHave, row.HaveRuns);
			row.pHave->Render();
		}

		float costW = 0.0f, costH = 0.0f;
		row.pCost->GetDims(&costW, &costH);
		row.pCost->SetPosition(x + kRowWidth - costW - 4.0f, y + 38.0f);
		row.pCost->SetColor(row.fCost > (float)PlayerEnergy() ? pulse : argbWhite);
		row.pCost->Render();
	}
}

bool CHUDArchiveBin::GetSlot(int nSlot, const char*& pszItem, bool& bDownloading, bool& bDone, bool& bHave) const
{
	if (nSlot < 0 || nSlot >= ARCHIVEBIN_SLOTS || !m_Rows[nSlot].bValid) return false;
	const Row &row = m_Rows[nSlot];
	pszItem = row.szItem;
	bDownloading = row.bDownloading;
	bDone = row.bDone;
	bHave = row.bHave;
	return true;
}
