// ----------------------------------------------------------------------- //
//
// MODULE  : TronTargetMgr.h
//
// PURPOSE : Definition of class to handle tracking what the player is aimed at.
//           Derived from CTargetMgr
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_TARGET_MGR_H__
#define __TRON_TARGET_MGR_H__

#include "TargetMgr.h"

class CTronTargetMgr : public CTargetMgr
{
public:
	CTronTargetMgr();
	virtual ~CTronTargetMgr();

	void Update();
	void HandleTargetPropertiesMessage(ILTMessage_Read *pMsg);

	bool IsEnergyRequired() {return m_bEnergyRequired;}
	int		GetEnergyRequired() {return m_nEnergyRequired;}
	HOBJECT	GetDownloadTarget() {return m_hDownloadTarget;}

	// True if the reticle shows the permission ring of the target. GetTargetPSets gives the
	// permission sets that the target needs, one bit for each set.
	bool	IsShowingPSets() const {return m_bShowPSets;}
	uint8	GetTargetPSets() const {return m_nTargetPSets;}

	// True if the player carries a weapon that looks dangerous and aims at a character in
	// target range that is not an enemy. The reticle then warns the player.
	bool	IsInnocentTarget() const {return m_bInnocentTarget;}
private:
	bool		SetActivateTypeTarget();
	bool		SetDownloadTarget();
	bool		SetInfoStringTarget();
	void		SetTalkIconTarget();
	HOBJECT		m_hTalkQueried;
	HOBJECT		m_hTalkTarget;
	float		m_fTalkQueryTime;
	uint8		m_nTalkIcon;
	uint32		m_nTalkStringID;
	HOBJECT		m_hInfoQueried;
	HOBJECT		m_hInfoTarget;
	uint32		m_nInfoStringID;
	HOBJECT		m_hQueriedTarget;
	HOBJECT		m_hDownloadTarget;
	uint8		m_nDownloadProp;

	bool		m_bEnergyRequired;
	int			m_nEnergyRequired;

	bool		m_bShowPSets;
	uint8		m_nTargetPSets;

	bool		m_bInnocentTarget;
};

#endif