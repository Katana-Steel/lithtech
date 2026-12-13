// ----------------------------------------------------------------------- //
//
// MODULE  : TronPlayerMgr.h
//
// PURPOSE : Definition of class to handle managment of player and camera.
//			 Derived from CPlayerMgr
//
// (c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#ifndef __TRON_PLAYER_MGR_H__
#define __TRON_PLAYER_MGR_H__

#include "PlayerMgr.h"
#include "TronTargetMgr.h"
#include "ConsoleVarRampMgr.h"

class CTronPlayerMgr;
extern CTronPlayerMgr* g_pTronPlayerMgr;


class CTronPlayerMgr : public CPlayerMgr
{
public:
	CTronPlayerMgr();
	virtual ~CTronPlayerMgr();

	LTBOOL Init();
	void Term();

	virtual float GetJumpVelocity(float fJumpVel, float fSuperJumpVel);

    LTBOOL	OnMessage(uint8 messageID, ILTMessage_Read *pMsg);

	LTBOOL	OnCommandOn(int command);
	LTBOOL	OnCommandOff(int command);

	void	Pause(LTBOOL bPause);
	void	Update();
	virtual void	OnEnterWorld();
	virtual void	OnExitWorld();
	virtual void	Save(ILTMessage_Write *pMsg, SaveDataState eSaveDataState);
	virtual void	Load(ILTMessage_Read *pMsg, SaveDataState eLoadDataState);

	bool	IsCamFXOn() const { return m_bCamFX; }

	// Retail Triangulate (0x100a3d30, 0x100a4a4f): zoom levels by version and the sway scales.
	bool	HandleTriangulateZoom(int command);
	void	OnTriangulateStateChange(bool bInstalled, bool bCorrupt);
	virtual void	GetCameraSwayScales(float &fAmount, float &fSpeed);

	virtual void DoActivate();

	void	HandleMsgStartEnergyTransfer(ILTMessage_Read * pMsg);

	CTronTargetMgr * GetTronTargetMgr() {return (CTronTargetMgr*)m_pTargetMgr;}
	virtual void InitTargetMgr();
	
	int		GetEnergyRequired() {return (int)m_fEnergyRequired;}
	float	GetPercentEnergyTransferred();

	bool	IsTransferringEnergy() {return m_bTransferringEnergy;}

	// The first field of MID_START_ENERGY_TRANSFER.
	enum { kEnergyTransfer_BinaryBit = 0 };

private:
	void	StopEnergyTransfer();
	void	SendEnergyTransferResult(HOBJECT hReplyTo, uint32 nResult);

	HOBJECT		m_hTransferReplyTo;
	HLTSOUND	m_hTransferSound;

	bool	m_bTransferringEnergy;
	float	m_fEnergyTransferred;
	float	m_fEnergyRequired;

	LTBOOL				m_bPause;
	float				m_fLastUpdateTime;

	CConsoleVarRampMgr	m_ConsoleVarRamps;
	bool				m_bCamFX;
};

#endif
