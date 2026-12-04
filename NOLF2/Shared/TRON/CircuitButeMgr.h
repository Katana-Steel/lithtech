#ifndef __CIRCUIT_BUTE_MGR_H__
#define __CIRCUIT_BUTE_MGR_H__

#include "GameButeMgr.h"
#include <string>
#include <vector>

#define CIRCUIT_BUTES_FILE	"Attributes\\Circuits.txt"

struct CIRCUIT_WAVE
{
	uint8	nSpeedScalarId;	// [GameSpeedScalars] of LightCycles.txt
	uint8	nTrailLengthId;	// [TrailLengthValues] of LightCycles.txt
};

// One [CircuitN] of Attributes\Circuits.txt: a light cycle circuit of the single player game.
struct CIRCUIT
{
	int							nIndex;
	std::string					sNameKey;
	std::string					sImage;
	int							nCircuitNameId;
	int							nBriefingId;
	int							nStandardCycleRestrictionId;
	int							nSuperCycleRestrictionId;
	int							nCircuitCompleteId;
	std::string					sCircuitCompleteSound;
	std::string					sMapName;
	bool						bInitiallyLocked;
	int							nInitialLives;
	std::vector<std::string>	Unlocks;
	std::vector<CIRCUIT_WAVE>	Waves;
	std::vector<std::string>	CyclesAllowed;

	bool	IsCycleAllowed(const char* szCycle) const;
};

class CCircuitButeMgr : public CGameButeMgr
{
	public :

		CCircuitButeMgr();
		~CCircuitButeMgr();

		// Returns the manager. The first call reads the file.
		static CCircuitButeMgr* Instance();

		LTBOOL	Init(const char* szAttributeFile = CIRCUIT_BUTES_FILE);
		void	Term();

		int				GetNumCircuits() const { return (int)m_Circuits.size(); }
		const CIRCUIT*	GetCircuit(int nIndex) const;

	private :

		int		ReadInt(const char* szTag, const char* szKey, int nDefault);
		void	ReadString(const char* szTag, const char* szKey, std::string& sOut);

		std::vector<CIRCUIT*>	m_Circuits;
};

#endif // __CIRCUIT_BUTE_MGR_H__
