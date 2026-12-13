// ----------------------------------------------------------------------- //
//
// MODULE  : TriangulateZoom.cpp
//
// PURPOSE : Zoom of the retail Triangulate subroutine (CTronPlayerMgr)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "TronPlayerMgr.h"
#include "SubroutineMgr.h"
#include "ClientSoundMgr.h"
#include "CommandIDs.h"
#include "InterfaceMgr.h"
#include "ClientWeaponMgr.h"
#include "LightCycleClientMgr.h"

namespace
{
	bool DebugLog()
	{
		static const bool s_bLog = getenv( "LT_DEBUG_UTILITY" ) != LTNULL;
		return s_bLog;
	}
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::HandleTriangulateZoom()
//
//	PURPOSE:	Retail 0x100a3d30: the zoom of the LOL and of the
//				Triangulate subroutine. With Triangulate installed, zoom in
//				steps through version + 1 levels and then back to 0, else the
//				LOL has 1 level. Zoom out goes one level back. Each step
//				starts the zoom overlays of [Overlay] 6..14 in LAYOUT.TXT.
//
// ----------------------------------------------------------------------- //

bool CTronPlayerMgr::HandleTriangulateZoom(int command)
{
	if ( CLightCycleClientMgr::Instance().IsLocalRiding() )
	{
		return true;
	}

	const PlayerSubroutine *pSub = g_pSubroutineMgr ? g_pSubroutineMgr->FindInstalledSubroutine( "Triangulate" ) : LTNULL;
	IClientWeaponBase *pWeapon = m_pClientWeaponMgr ? m_pClientWeaponMgr->GetCurrentClientWeapon() : LTNULL;
	WEAPON const *pWeaponData = pWeapon ? pWeapon->GetWeapon() : LTNULL;
	m_bZoomTriangulate = pSub != LTNULL;
	m_bZoomTriangulateCorrupt = pSub && pSub->eState == SUBSTATE_CORRUPT;
	m_bZoomLOL = pWeaponData && !stricmp( pWeaponData->szName, "LOL" );
	if ( ( !m_bZoomTriangulate && !m_bZoomLOL ) || m_bZooming )
	{
		return true;
	}

	const int nLevels = pSub ? (int)pSub->eVersion + 1 : 1;
	const int nOld = m_nZoomView;
	if ( command == COMMAND_ID_ZOOM_IN )
	{
		m_nZoomView = ( nOld + 1 ) % ( nLevels + 1 );
	}
	else if ( nOld > 0 )
	{
		m_nZoomView = nOld - 1;
	}

	if ( m_nZoomView > nOld )
	{
		m_bZooming = LTTRUE;
		m_bZoomingIn = LTTRUE;
		if ( nOld == 0 )
		{
			BeginZoom();
		}
		g_pInterfaceMgr->RemoveOverlay( OVM_TRIANGULATE_CORRUPT_LOOP );
		g_pInterfaceMgr->RemoveOverlay( OVM_TRIANGULATE_LOOP );
		g_pInterfaceMgr->RemoveOverlay( OVM_LOL_LOOP );
		if ( m_bZoomTriangulate )
		{
			g_pInterfaceMgr->CreateOverlay( m_bZoomTriangulateCorrupt ? OVM_TRIANGULATE_CORRUPT_IN : OVM_TRIANGULATE_IN );
		}
		if ( m_bZoomLOL )
		{
			g_pInterfaceMgr->CreateOverlay( OVM_ZOOM_IN );
		}
		g_pClientSoundMgr->PlaySoundLocal( "lolzoomin", SOUNDPRIORITY_MISC_MEDIUM );
	}
	else if ( m_nZoomView < nOld )
	{
		m_bZooming = LTTRUE;
		m_bZoomingIn = LTFALSE;
		if ( m_bZoomTriangulate )
		{
			if ( m_bZoomTriangulateCorrupt )
			{
				g_pInterfaceMgr->RemoveOverlay( OVM_TRIANGULATE_CORRUPT_LOOP );
				g_pInterfaceMgr->CreateOverlay( OVM_TRIANGULATE_CORRUPT_OUT );
			}
			else
			{
				g_pInterfaceMgr->RemoveOverlay( OVM_TRIANGULATE_LOOP );
				g_pInterfaceMgr->CreateOverlay( OVM_TRIANGULATE_OUT );
			}
		}
		if ( m_bZoomLOL )
		{
			g_pInterfaceMgr->RemoveOverlay( OVM_LOL_LOOP );
			g_pInterfaceMgr->CreateOverlay( OVM_ZOOM_OUT );
		}
		g_pClientSoundMgr->PlaySoundLocal( "lolzoomout", SOUNDPRIORITY_MISC_MEDIUM );
	}
	if ( DebugLog() )
	{
		g_pLTClient->CPrint( "LTUTIL zoom %d -> %d (levels %d, triangulate %d, corrupt %d, LOL %d)", nOld, m_nZoomView, nLevels,
			(int)m_bZoomTriangulate, (int)m_bZoomTriangulateCorrupt, (int)m_bZoomLOL );
	}
	return true;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::OnTriangulateStateChange()
//
//	PURPOSE:	Retail 0x100a6f7f: the Triangulate state changes during a
//				Triangulate zoom. If Triangulate is not installed now, the
//				zoom ends. If the zoom started corrupt, the loop overlay
//				follows the new state. A zoom that started clean keeps its
//				overlays.
//
// ----------------------------------------------------------------------- //

void CTronPlayerMgr::OnTriangulateStateChange( bool bInstalled, bool bCorrupt )
{
	if ( !m_bZoomTriangulate )
	{
		return;
	}
	if ( DebugLog() )
	{
		g_pLTClient->CPrint( "LTUTIL triangulate state installed=%d corrupt=%d during zoom %d (corrupt zoom %d)", (int)bInstalled, (int)bCorrupt,
			m_nZoomView, (int)m_bZoomTriangulateCorrupt );
	}
	if ( !bInstalled )
	{
		HandleZoomChange( LTTRUE );
		return;
	}
	if ( !m_bZoomTriangulateCorrupt )
	{
		return;
	}
	g_pInterfaceMgr->RemoveOverlay( bCorrupt ? OVM_TRIANGULATE_LOOP : OVM_TRIANGULATE_CORRUPT_LOOP );
	g_pInterfaceMgr->CreateOverlay( bCorrupt ? OVM_TRIANGULATE_CORRUPT_LOOP : OVM_TRIANGULATE_LOOP );
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CTronPlayerMgr::GetCameraSwayScales()
//
//	PURPOSE:	Retail 0x100a4a4f: Triangulate scales the zoom sway by
//				SwayAmountMultiplier and its speed by SwaySpeedMultiplier.
//
// ----------------------------------------------------------------------- //

void CTronPlayerMgr::GetCameraSwayScales(float &fAmount, float &fSpeed)
{
	fAmount = 1.0f;
	fSpeed = 1.0f;
	if ( !g_pSubroutineMgr || !g_pSubroutineMgr->FindInstalledSubroutine( "Triangulate" ) )
	{
		return;
	}
	fAmount = g_pSubroutineMgr->GetInstalledSubroutineValue( "Triangulate", "SwayAmountMultiplier", 1.0f );
	fSpeed = g_pSubroutineMgr->GetInstalledSubroutineValue( "Triangulate", "SwaySpeedMultiplier", 1.0f );
}
