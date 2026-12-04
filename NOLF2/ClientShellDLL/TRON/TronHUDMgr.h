// ----------------------------------------------------------------------- //
//
// MODULE  : TronHUDMgr.h
//
// PURPOSE : Definition of derived CHUDMgr class
//
// CREATED : 11/5/01
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __TRONHUDMGR_H
#define __TRONHUDMGR_H

#include "HUDMgr.h"		// base class

#include "TRONPlayerStats.h"

// TO2 dependencies
#include "HUDCrosshair.h"
#include "HUDDamage.h"
#include "HUDDamageDir.h"
#include "HUDWeapons.h"

// Tron dependencies
#include "HUDPermissions.h"
#include "HUDVersion.h"
#include "HUDBuildNoteCount.h"
#include "HUDHealthEnergy.h"
#include "HUDArmor.h"
#include "HUDEnergyTransfer.h"
#include "HUDProgress.h"
#include "HUDChooser.h"
#include "HUDWeapon.h"
#include "HUDIONodeCam.h"
#include "HUDLightCycle.h"
#include "HUDPings.h"
#include "HUDProcedurals.h"
#include "HUDSubChooser.h"
#include "HUDCamFX.h"
#include "HUDProfiler.h"
#include "HUDAnnouncementMsgQueue.h"
#include "InterfaceResMgr.h"

// Scale for HUD sizes (font heights, icon sizes, gaps). Retail scales them by the width ratio.
// On 4:3 and 5:4 screens this is the same value. On a wider screen the width ratio makes
// the HUD texts too large for the vertical layout, so the port takes the smaller ratio.
inline float GetHUDSizeScale()
{
	float fX = g_pInterfaceResMgr->GetXRatio();
	float fY = g_pInterfaceResMgr->GetYRatio();
	static float s_fLoggedX = 0.0f;
	if (fX > fY && fX != s_fLoggedX)
	{
		s_fLoggedX = fX;
		g_pLTClient->CPrint("HUD: the screen is wider than 4:3. HUD sizes use the height ratio %.2f, not the width ratio %.2f.", fY, fX);
	}
	return fX < fY ? fX : fY;
}

//******************************************************************************************
//** Tron HUD Manager
//******************************************************************************************
class CTronHUDMgr: public CHUDMgr
{
public:

	CTronHUDMgr();
	~CTronHUDMgr();

	LTBOOL		Init();
	void		Render();
	CHUDPings*	GetPings() { return &m_Pings; }
	const CHUDBuildNoteCount*	GetBuildNoteCount() const { return &m_BuildNoteCount; }
	CHUDProcedurals*	GetProcedurals() { return &m_Procedurals; }
	CHUDArmor*	GetArmor() { return &m_Armor; }

protected:

	void		UpdateLightCycleMode();
	void		SetLightCycleMode(bool bOn);

	bool				m_bLightCycleMode;

	CHUDCrosshair		m_Crosshair;
	CHUDWeapons			m_Weapons;

	// New Tron items
	CHUDPermissions		m_Permissions;
	CHUDVersion			m_Version;
	CHUDBuildNoteCount	m_BuildNoteCount;
	CHUDDamageDir		m_DamageDir;
	CHUDHealthEnergy	m_HealthEnergy;
	CHUDArmor			m_Armor;
	CHUDEnergyTransfer	m_EnergyTrans;
	CHUDProgress		m_Progress;
	CHUDWpnChooser		m_WpnChooser;
	CHUDAmmoChooser		m_AmmoChooser;
	CHUDLightCycle		m_LightCycle;
	CHUDWeapon			m_Weapon;
	CHUDIONodeCam		m_IONodeCam;
	CHUDPings			m_Pings;
	CHUDProcedurals		m_Procedurals;
	CHUDSubChooser		m_SubChooser;
	CHUDCamFX			m_CamFX;
	CHUDProfiler		m_Profiler;
	CHUDAnnouncementMsgQueue	m_AnnouncementMsgs;
};
extern CHUDCrosshair*		g_pCrosshair;

#endif // __TRONHUDMGR_H
