// HUD item that shows the pings (retail CHUDPings, CSHELL.DLL vtable 101e3018).

#include "Stdafx.h"
#include "TronHUDMgr.h"
#include "TronInterfaceMgr.h"
#include "ClientSoundMgr.h"
#include "GameButeMgr.h"

namespace
{
	const char* const kPingFile = "attributes\\pings.txt";

	class CPingButeMgr : public CGameButeMgr
	{
	public:
		LTBOOL Init(const char* szAttributeFile) { return Parse(szAttributeFile); }
		CButeMgr & Bute() { return m_buteMgr; }
	};

	const char* HUDLayoutTag(int nLayout, const char* szAttribute)
	{
		static char s_szTag[32];
		sprintf(s_szTag, "HUDLayout%d", nLayout);
		if (!g_pLayoutMgr->HasValue(s_szTag, szAttribute))
			sprintf(s_szTag, "HUDLayout0");
		return s_szTag;
	}
}

CHUDPings::CHUDPings()
{
	m_UpdateFlags = kHUDNone;
	m_IconSize = LTIntPt(104, 52);
	m_StartPoint = LTIntPt(6, 80);
	m_nSpacing = 0;
	m_nBlinkCount = 4;
	m_fBlinkTime = 0.5f;
	m_fScale = 0.0f;
}

LTBOOL CHUDPings::Init()
{
	LoadPings();
	UpdateLayout();
	return LTTRUE;
}

void CHUDPings::Term()
{
	Clear();
}

void CHUDPings::LoadPings()
{
	m_Characters.clear();
	m_PingDefs.clear();

	CPingButeMgr bute;
	if (!bute.Init(kPingFile))
	{
		g_pLTClient->CPrint("ERROR CHUDPings: cannot read %s. No ping shows.", kPingFile);
		return;
	}

	char szTag[32];
	char szValue[256];
	for (int i = 0; ; ++i)
	{
		sprintf(szTag, "Ping%d", i);
		if (!bute.Bute().Exist(szTag))
			break;
		PingDef def;
		bute.Bute().GetString(szTag, "Name", "", szValue, sizeof(szValue));
		def.sName = szValue;
		bute.Bute().GetString(szTag, "Character", "", szValue, sizeof(szValue));
		def.sCharacter = szValue;
		bute.Bute().GetString(szTag, "Cancel", "", szValue, sizeof(szValue));
		def.sCancel = szValue;
		m_PingDefs.push_back(def);
	}

	for (int i = 0; ; ++i)
	{
		sprintf(szTag, "Character%d", i);
		if (!bute.Bute().Exist(szTag))
			break;
		Character chr;
		bute.Bute().GetString(szTag, "Name", "", szValue, sizeof(szValue));
		chr.sName = szValue;
		bute.Bute().GetString(szTag, "Portrait", "", szValue, sizeof(szValue));
		chr.sPortrait = szValue;
		chr.fStayTime = (float)bute.Bute().GetDouble(szTag, "StayTime", 0.0);
		m_Characters.push_back(chr);
	}
}

const CHUDPings::PingDef* CHUDPings::FindPingDef(const char* szName) const
{
	for (const PingDef & def : m_PingDefs)
	{
		if (!stricmp(def.sName.c_str(), szName))
			return &def;
	}
	return LTNULL;
}

const CHUDPings::Character* CHUDPings::FindCharacter(const char* szName) const
{
	for (const Character & chr : m_Characters)
	{
		if (!stricmp(chr.sName.c_str(), szName))
			return &chr;
	}
	return LTNULL;
}

bool CHUDPings::AddPing(const char* szName)
{
	const PingDef* pDef = szName ? FindPingDef(szName) : LTNULL;
	if (!pDef)
	{
		g_pLTClient->CPrint("PING: no such ping '%s'", szName ? szName : "");
		return false;
	}
	const Character* pChr = FindCharacter(pDef->sCharacter.c_str());
	if (!pChr)
	{
		// Retail 1003fa90 prints this message.
		g_pLTClient->CPrint("PING: no such character '%s'", pDef->sCharacter.c_str());
		return false;
	}

	if (!pDef->sCancel.empty())
		RemovePing(pDef->sCancel.c_str());
	RemovePing(pDef->sName.c_str());

	Ping ping;
	ping.sName = pDef->sName;
	ping.hTex = g_pInterfaceResMgr->GetTexture(pChr->sPortrait.c_str());
	if (!ping.hTex)
	{
		g_pLTClient->CPrint("ERROR CHUDPings: cannot load %s", pChr->sPortrait.c_str());
		return false;
	}
	g_pDrawPrim->SetRGBA(&ping.poly, argbWhite);
	g_pDrawPrim->SetUVWH(&ping.poly, 0.0f, 0.0f, 1.0f, 1.0f);
	ping.nBlinks = m_nBlinkCount;
	ping.fBlinkTime = m_fBlinkTime;
	ping.bStays = pChr->fStayTime > 0.0f;
	ping.fStayTime = pChr->fStayTime;
	m_Pings.push_back(ping);
	PlacePings();
	return true;
}

void CHUDPings::RemovePing(const char* szName)
{
	for (std::vector<Ping>::iterator it = m_Pings.begin(); it != m_Pings.end(); ++it)
	{
		if (!stricmp(it->sName.c_str(), szName))
		{
			m_Pings.erase(it);
			PlacePings();
			return;
		}
	}
}

void CHUDPings::Clear()
{
	m_Pings.clear();
}

// Retail 100318b0: a column of icons from the start point, down the screen.
void CHUDPings::PlacePings()
{
	float y = (float)m_StartPoint.y;
	for (Ping & ping : m_Pings)
	{
		g_pDrawPrim->SetXYWH(&ping.poly, (float)m_StartPoint.x, y, (float)m_IconSize.x, (float)m_IconSize.y);
		y += (float)(m_IconSize.y + m_nSpacing);
	}
}

// Retail 10031300 counts the stay time and the blinks here, not in Update.
void CHUDPings::Render()
{
	if (m_Pings.empty())
		return;

	if (m_fScale != g_pInterfaceResMgr->GetXRatio())
	{
		UpdateLayout();
		m_fScale = g_pInterfaceResMgr->GetXRatio();
	}

	float fFrameTime = g_pLTClient->GetFrameTime();

	bool bRemoved = false;
	for (std::vector<Ping>::iterator it = m_Pings.begin(); it != m_Pings.end(); )
	{
		if (it->bStays)
		{
			it->fStayTime -= fFrameTime;
			if (it->fStayTime < 0.0f)
			{
				it = m_Pings.erase(it);
				bRemoved = true;
				continue;
			}
		}
		++it;
	}
	if (bRemoved)
		PlacePings();

	SetRenderState();
	g_pDrawPrim->SetAlphaBlendMode(DRAWPRIM_BLEND_MOD_SRCALPHA);

	for (Ping & ping : m_Pings)
	{
		float fAlpha = 1.0f;
		if (ping.nBlinks)
		{
			ping.fBlinkTime -= fFrameTime;
			if (ping.fBlinkTime < 0.0f && --ping.nBlinks)
			{
				ping.fBlinkTime += m_fBlinkTime;
				g_pClientSoundMgr->PlaySoundLocal("blink_obj");
			}
			fAlpha = 2.0f * ping.fBlinkTime;
		}
		uint8 nAlpha = (uint8)(LTCLAMP(fAlpha, 0.0f, 1.0f) * 255.0f);
		g_pDrawPrim->SetALPHA(&ping.poly, nAlpha);
		g_pDrawPrim->SetTexture(ping.hTex);
		g_pDrawPrim->DrawPrim(&ping.poly);
	}
}

void CHUDPings::Update()
{
}

// Retail 100319d0: the icon size is in pixels. The start point and the spacing scale with the screen.
void CHUDPings::UpdateLayout()
{
	int nLayout = GetConsoleInt("HUDLayout", 0);
	m_IconSize = g_pLayoutMgr->GetPoint(HUDLayoutTag(nLayout, "PingIconSize"), "PingIconSize");
	LTIntPt start = g_pLayoutMgr->GetPoint(HUDLayoutTag(nLayout, "PingStartPoint"), "PingStartPoint");
	m_StartPoint.x = (int)((float)start.x * g_pInterfaceResMgr->GetXRatio());
	m_StartPoint.y = (int)((float)start.y * g_pInterfaceResMgr->GetYRatio());
	int nSpacing = g_pLayoutMgr->GetInt(HUDLayoutTag(nLayout, "PingSpacing"), "PingSpacing", 0);
	m_nSpacing = (int)((float)nSpacing * g_pInterfaceResMgr->GetYRatio());
	m_nBlinkCount = g_pLayoutMgr->GetInt(HUDLayoutTag(nLayout, "PingBlinkCount"), "PingBlinkCount", 4);
	m_fBlinkTime = g_pLayoutMgr->GetFloat(HUDLayoutTag(nLayout, "PingBlinkTime"), "PingBlinkTime", 0.5f);
	PlacePings();
}
