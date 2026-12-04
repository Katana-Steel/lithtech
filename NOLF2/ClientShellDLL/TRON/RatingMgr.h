//
//
// RatingMgr.h
//
//
//
#ifndef __RATINGMGR_H
#define __RATINGMGR_H

#include "Ratings.h"
#include "ScreenSpriteMgr.h"

#define RATINGS_DEFAULT_FILE	"Attributes\\Ratings.txt"
#define ADDITIVE_MAX_NAME		32
#define ADDITIVE_MAX_FILE_PATH	64

struct ADDITIVE
{
	ADDITIVE();
	char				szName[ADDITIVE_MAX_NAME];		// internal string name
	uint16				nNameId;
	uint16				nDescriptionId;					// ID for description filler
	char				szSprite[ADDITIVE_MAX_FILE_PATH];
	CScreenSprite *		pSprite;
	int8				nTempSlot;
	int8				nSlot;							// -1 = nowhere, 0-2 = slot
	int8				Adjust[NUM_RATINGS];			// how much to change each rating
};

class CRatingMgr;
extern CRatingMgr* g_pRatingMgr;

// The performance ratings of the player (retail CSHELL.DLL 100513c0, data in
// Attributes\Ratings.txt). Each rating goes from its minimum to its maximum (0 to 20).
// A rating at its maximum "surges". Each new major Jet version gives PointsPerLevel points,
// and the player spends them on the subroutines screen.
class CRatingMgr : public CGameButeMgr
{
public:
	CRatingMgr();
	~CRatingMgr();

	LTBOOL		Init(const char* szAttributeFile=RATINGS_DEFAULT_FILE);
	void		Term();

	// Retail 10051710: the initial values of a new game.
	void		Reset();

	void		SetPerformanceRating(PerformanceRating p, int iVal);
	uint8		GetRating(PerformanceRating p);
	uint8		GetMinRating(PerformanceRating p) const { return m_nMin[p]; }
	uint8		GetMaxRating(PerformanceRating p) const { return m_nMax[p]; }
	LTBOOL		IsSurgeRating(PerformanceRating p) const { return m_nCurrent[p] >= m_nMax[p]; }

	// The points that the player can spend on the ratings.
	int			GetPoints() const { return m_nPoints; }
	void		SetPoints(int nPoints) { m_nPoints = nPoints; }
	int			GetPointsPerLevel() const { return m_nPointsPerLevel; }
	void		AddLevels(int nLevels) { m_nPoints += nLevels * m_nPointsPerLevel; }

	// Retail 100519a0 and 10051a00.
	void		Save(ILTMessage_Write *pMsg);
	void		Load(ILTMessage_Read *pMsg);

	// The retail game has no additives. The port keeps the 2002 calls and logs them.
	void		GivePlayerAdditive(char * pszName);
	ADDITIVE*	GetAdditive(const char *pszName) { return LTNULL; }
	bool		PlayerHasAdditive(ADDITIVE * pAdditive) { return false; }

private:
	int		m_nInitialValue;
	int		m_nMinValue;
	int		m_nMaxValue;
	int		m_nInitialPoints;
	int		m_nPointsPerLevel;

	int		m_nPoints;
	uint8	m_nCurrent[NUM_RATINGS];
	uint8	m_nMin[NUM_RATINGS];
	uint8	m_nMax[NUM_RATINGS];
};

// Retail 100517e0, 10098430 and 100928a0: at a surge the surge value, else
// tMinValue + (tMaxValue - tMinValue) * rating / maximum.
template <typename T>
T InterpolateRating( PerformanceRating ePerformanceRating,
                     T tMinValue,
                     T tMaxValue,
                     T tSurgeValue )
{
	if ( g_pRatingMgr->IsSurgeRating( ePerformanceRating ) )
		return tSurgeValue;

	const float fMax = (float)g_pRatingMgr->GetMaxRating( ePerformanceRating );
	if ( fMax <= 0.0f )
		return tMinValue;
	const float fRating = (float)g_pRatingMgr->GetRating( ePerformanceRating );
	return (T)( tMinValue + ( tMaxValue - tMinValue ) * ( fRating / fMax ) );
}



#endif // __RATINGMGR_H
