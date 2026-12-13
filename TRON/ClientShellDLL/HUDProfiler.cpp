// ----------------------------------------------------------------------- //
//
// MODULE  : HUDProfiler.cpp
//
// PURPOSE : HUDItem for the text of the retail Profiler subroutine
//           (CSHELL.DLL CHUDProfiler: render 0x100328e0, update 0x10032b00,
//           layout 0x10032ce0)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "HUDProfiler.h"
#include "HUDMgr.h"
#include "InterfaceMgr.h"
#include "UtilitySubroutines.h"

namespace
{
	const char* const kLayoutTag = "HUDLayout0";
	// Retail: a corrupt Profiler moves and fades its text again every 0.1 s.
	const float kFlickerPeriod = 0.1f;
	const float kJitterPerXRatio = 5.0f;
}

CHUDProfiler::CHUDProfiler()
{
	m_UpdateFlags = kHUDFrame;
	m_Pos = LTIntPt( 370, 240 );
	m_nCharHeight = 16;
	m_fJitter = 0.0f;
	m_fNextFlicker = 0.0f;
}

LTBOOL CHUDProfiler::Init()
{
	UpdateLayout();
	return LTTRUE;
}

void CHUDProfiler::Term()
{
	DestroyLines();
}

void CHUDProfiler::DestroyLines()
{
	for ( size_t i = 0; i < m_Lines.size(); ++i )
	{
		g_pFontManager->DestroyPolyString( m_Lines[i].pString );
	}
	m_Lines.clear();
}

void CHUDProfiler::PlaceLines( float fOffsetX, float fOffsetY )
{
	float x = (float)m_Pos.x * g_pInterfaceResMgr->GetXRatio() + fOffsetX;
	float y = (float)m_Pos.y * g_pInterfaceResMgr->GetYRatio() + fOffsetY;
	for ( size_t i = 0; i < m_Lines.size(); ++i )
	{
		m_Lines[i].pString->SetPosition( x, y );
		y += (float)m_nCharHeight;
	}
}

void CHUDProfiler::Render()
{
	if ( m_Lines.empty() )
	{
		return;
	}
	SetRenderState();

	if ( UtilitySubroutines::IsProfilerCorrupt() )
	{
		const float fNow = g_pLTClient->GetTime();
		if ( fNow >= m_fNextFlicker )
		{
			m_fNextFlicker = fNow + kFlickerPeriod;
			PlaceLines( GetRandom( -m_fJitter, m_fJitter ), GetRandom( -m_fJitter, m_fJitter ) );
			const uint32 nColor = SET_ARGB( GetRandom( 0x80, 0xff ), 0xff, 0xff, 0xff );
			for ( size_t i = 0; i < m_Lines.size(); ++i )
			{
				m_Lines[i].pString->SetColor( nColor );
				ApplyTextColorRuns( m_Lines[i].pString, m_Lines[i].ColorRuns );
			}
		}
	}
	for ( size_t i = 0; i < m_Lines.size(); ++i )
	{
		m_Lines[i].pString->Render();
	}
}

void CHUDProfiler::Update()
{
	const char *pszText = UtilitySubroutines::GetProfileText();
	if ( m_strText != pszText )
	{
		SetText( pszText );
	}
}

void CHUDProfiler::SetText( const char *pszText )
{
	m_strText = pszText;
	DestroyLines();

	std::string strRest = m_strText;
	while ( !strRest.empty() )
	{
		const size_t nEnd = strRest.find( '\n' );
		std::string strLine = strRest.substr( 0, nEnd );
		strRest = ( nEnd == std::string::npos ) ? std::string() : strRest.substr( nEnd + 1 );
		while ( !strLine.empty() && ( strLine.back() == ' ' || strLine.back() == '\r' ) )
		{
			strLine.erase( strLine.size() - 1 );
		}
		if ( strLine.empty() )
		{
			continue;
		}
		Line line;
		const std::string strPlain = StripTextColorTags( strLine.c_str(), line.ColorRuns );
		line.pString = g_pFontManager->CreatePolyString( g_pInterfaceResMgr->GetFont( 0 ), strPlain.c_str(), 0.0f, 0.0f );
		if ( !line.pString )
		{
			g_pLTClient->CPrint( "CHUDProfiler: cannot create a text line, the line is not shown" );
			continue;
		}
		line.pString->SetCharScreenHeight( m_nCharHeight );
		line.pString->SetColor( argbWhite );
		ApplyTextColorRuns( line.pString, line.ColorRuns );
		m_Lines.push_back( line );
	}
	PlaceLines( 0.0f, 0.0f );
}

void CHUDProfiler::UpdateLayout()
{
	if ( g_pLayoutMgr->HasValue( kLayoutTag, "ProfilerPos" ) )
	{
		m_Pos = g_pLayoutMgr->GetPoint( kLayoutTag, "ProfilerPos" );
	}
	else
	{
		g_pLTClient->CPrint( "CHUDProfiler: no ProfilerPos in [%s], the text is at (%d, %d)", kLayoutTag, m_Pos.x, m_Pos.y );
	}
	int nTextSize = 16;
	if ( g_pLayoutMgr->HasValue( kLayoutTag, "ProfilerTextSize" ) )
	{
		nTextSize = g_pLayoutMgr->GetInt( kLayoutTag, "ProfilerTextSize" );
	}
	m_nCharHeight = (uint8)( nTextSize * g_pInterfaceResMgr->GetYRatio() );
	m_fJitter = g_pInterfaceResMgr->GetXRatio() * kJitterPerXRatio;
	SetText( m_strText.c_str() );
}
