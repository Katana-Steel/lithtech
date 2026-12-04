#ifndef __LIGHT_CYCLE_SPEED_H__
#define __LIGHT_CYCLE_SPEED_H__

#include "LightCycleButeMgr.h"

class ILTCSBase;

enum LightCycleZone
{
	kLightCycleZone_None = 0,
	kLightCycleZone_Speed,
	kLightCycleZone_Slow,
};

// Returns the zone volume that holds a point.
LightCycleZone GetLightCycleZone(ILTCSBase* pBase, const LTVector& vPoint);

class CLightCycleSpeed
{
	public :

		CLightCycleSpeed();

		void	Init(const LIGHTCYCLE_SPEEDS& speeds);
		const LIGHTCYCLE_SPEEDS& GetValues() const { return m_Values; }
		void	SetBaseSpeed(float fBase) { m_Values.fBaseSpeed = fBase; }

		// LightCycles.txt: a zone overrides the other speeds; manual accel, wall accel and brake add together.
		float	Update(float fFrameTime, bool bAccel, bool bBrake, bool bNearWall, LightCycleZone eZone);

		// Retail OBJECT.LTO 0x100bc987 and CSHELL 0x100ff197: a turn cuts TurnSpeedLossPercent of the speed above
		// MinSpeed. A cycle under a Turbo Curse or in a zone keeps its speed.
		void	OnTurn();

		// The turbo powerup: MaxTurboSpeed at TurboAccelRate for fDuration seconds.
		// A turbo stops a turbo curse, as retail (OBJECT.LTO 0x100bd027).
		void	StartTurbo(float fDuration) { m_fTurboLeft = fDuration; m_fCurseLeft = 0.0f; }
		void	StartTurboCurse(float fDuration) { m_fCurseLeft = fDuration; }
		bool	IsTurbo() const { return m_fTurboLeft > 0.0f; }
		bool	IsTurboCursed() const { return m_fCurseLeft > 0.0f; }

		float	GetSpeed() const { return m_fSpeed; }

	private :

		LIGHTCYCLE_SPEEDS	m_Values;
		float				m_fManualAdd;
		float				m_fWallAdd;
		float				m_fBrakeSub;
		float				m_fZoneAdd;
		float				m_fTurboAdd;
		float				m_fTurboLeft;
		float				m_fCurseLeft;
		float				m_fSpeed;
		float				m_fTurnSub;
		LightCycleZone		m_eZone;
};

#endif // __LIGHT_CYCLE_SPEED_H__
