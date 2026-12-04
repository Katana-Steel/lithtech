// ratings.h
// definitions useful to other programs for ratings.

#ifndef __RATINGS_H
#define __RATINGS_H

typedef enum 
{
	Rating_Health = 0,
	Rating_Energy,
	Rating_Accuracy,
	Rating_Stealth,
	Rating_Efficiency,
	NUM_RATINGS,

	// The retail names (CRES strings 3850 to 3854) of the three last ratings.
	Rating_WeaponEfficiency = Rating_Accuracy,
	Rating_TransferRate = Rating_Stealth,
	Rating_Processor = Rating_Efficiency,
} PerformanceRating;

#endif // __RATINGS_H