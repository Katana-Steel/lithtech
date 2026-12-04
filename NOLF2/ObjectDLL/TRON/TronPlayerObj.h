/****************************************************************************
;
;	MODULE:			TronPlayerObj.h
;
;	PURPOSE:		Tron-specific player object
;
;	HISTORY:		1/28/2002 [kml] This file was created
;
;	COMMENT:		Copyright (c) 2002, Monolith Productions, Inc.
;
****************************************************************************/


#ifndef _TRONPLAYEROBJ_H_
#define _TRONPLAYEROBJ_H_

#include "PlayerObj.h"
#include "Ratings.h"
#include "CharacterMgr.h"
#include "LightCyclePlayer.h"
#include "UtilitySubroutineState.h"

class CWeapon;
class CWeapons;

class CTronPlayerObj : public CPlayerObj
{
	public :

		// Constructor/destructor
        CTronPlayerObj();
		virtual ~CTronPlayerObj();

		// Performance Ratings
		int		GetPerformanceRating(PerformanceRating p) const { ASSERT((p >= 0) && (p < NUM_RATINGS)); return m_iPerformanceRatings[p]; }
		void	SetPerformanceRating(PerformanceRating p, int i) { ASSERT((p >= 0) && (p < NUM_RATINGS)); m_iPerformanceRatings[p] = i; }
		int		GetPerformanceRatingMax(PerformanceRating p) const { ASSERT((p >= 0) && (p < NUM_RATINGS)); return m_iPerformanceRatingMax[p]; }
		LTBOOL	IsSurgePerformanceRating(PerformanceRating p) const { ASSERT((p >= 0) && (p < NUM_RATINGS)); return (m_iPerformanceRatings[p] >= m_iPerformanceRatingMax[p]); }

		// MSVC6 does NOT support templated member functions.  This function
		// belongs here but cannot due to this limitation.  This comment is
		// here to remind anyone looking for performance ratings that this
		// function exitst and is ready to go.  See the bottom of this file
		// for the implementation.
		//
		// template <typename T>
		// T InterpolatePerformanceRating( PerformanceRating ePerformanceRating,
		//                                 T tMinValue, 
		//                                 T tMaxValue,
		//                                 T tSurgeValue )

		// Permission sets
		// As retail, the permission sets live in CCharacter::m_iPermissionSet, so that
		// CPlayerObj::Respawn clears them at the start of each new level.
		uint8	GetPSets() { return m_iPermissionSet; }
		void	SetPSets(uint8 byPSets) { m_iPermissionSet = byPSets; }
		void	AddPSets(uint8 byPSets) { m_iPermissionSet |= byPSets; }
		void	RemovePSets(uint8 byPSets) { m_iPermissionSet &= ~byPSets; }

		// Armor
		void	SetArmorPercentage(int nArmor) { m_nArmorPercentage = nArmor; }

		// Specific messages from the client
		void HandleCompile(ILTMessage_Read *pMsg);
		void ApplyRatingMaxima();
		void HandleSwatMeleeAttack(ILTMessage_Read *pMsg);

		// A weapon of the client uses energy (retail message 162).
		void UseEnergy(float fAmount);

	protected:
		bool HandleEnergyAndWeaponCommand(const CParsedMsg &cMsg);
		bool HandleAnnouncementCommand(const CParsedMsg &cMsg);

	public:

		// Defense
		virtual bool	IsDefending() const;
		virtual float	GetDefensePercentage( LTVector const *pDamageDir = 0 ) const;

		// Retail Shield_prism: values of the deadly block for the current hold block,
		// and the view direction of the player. It returns false if the subroutine is not active.
		bool	GetShieldPrism( float &fDamage, float &fVelocity, LTVector &vDir ) const;
		// Retail 0x10039d71: the deadly deflected disc starts at the camera of the player.
		LTVector	GetShieldPrismStartPos() const;

		// damage filtering
		virtual bool	FilterDamage( DamageStruct *pDamageStruct );

		// tell the client that the hold block stopped a part of a hit

		// damage handling (after damage has been dealt)
		virtual void	HandleDamage(const DamageStruct& damage);

		virtual float	GetFootstepStimulusScale() const;
		const CUtilitySubroutineState&	GetUtilitySubroutines() const { return m_UtilitySubroutines; }

	protected:

		// engine hook for object to object messages
        virtual uint32 ObjectMessageFn(HOBJECT, ILTMessage_Read *);

		void HandleContinuousFireRelease( DamageType eDamageType );
		void RollInfectedAmmoCorruption( DamageType eDamageType );
		void SendHitByCorruption();
		// Retail 0x10085b00: the discs of this player in flight go away.
		void DestroyProjectiles();
		bool HandleMessageProjectile( HOBJECT hSender,
		                              ILTMessage_Read *pMsg );

		// Load/Save
		virtual void Save(ILTMessage_Write *pMsg, uint32 dwSaveFlags);
		virtual void Load(ILTMessage_Read *pMsg, uint32 dwLoadFlags);

		// get game specific info out of the fire message
		virtual void GetExtraFireMessageInfo(
					uint8 nWeaponType,
					ILTMessage_Read *pMsg,
					WeaponFireInfo *pInfo
				);

		// Update functions
        virtual LTBOOL Update();
		virtual void UpdateInterface( bool bForceUpdate ); // Send client interface info.

		// Message functions
        virtual bool OnTrigger(HOBJECT hSender, const CParsedMsg &cMsg);

		// Verify functions
		bool CheckSubState(char const* pState);
		bool CheckSubCondition(char const* pCondition);

		// Inventory acquire functions
		bool AcquireSubroutine(char const* pName, char const* pState, char const* pCondition);
		bool AcquireAdditive(char const* pName);
		bool AcquireProcedural(char const* pName);
		bool AcquirePrimitive(char const* pName);
		void SendPrimitiveObtained(char const* pName);
		virtual void AcquireWeaponPrerequisites(char const* pWeaponName);

		// Retail 0x10084d30, 0x10084f20, 0x100850c0, 0x10085200: the Ideal* loadout of the current level.
		enum EIdealPart { kIdeal_Weapons = 1, kIdeal_Subroutines = 2, kIdeal_Procedurals = 4, kIdeal_BuildPoints = 8, kIdeal_All = 15 };
		void GiveIdealLoadout(uint32 nParts);
		void GiveIdealWeapons(std::string const& sList);
		void GiveIdealSubroutines(std::string const& sList);
		void GiveIdealProcedurals(std::string const& sList);

		// Light cycle functions
	public:
		void SetLightCyclePhysics(bool bOn) { SetPhysicsModel(bOn ? PPM_LIGHTCYCLE : PPM_NORMAL); }
	protected:
		void SetVehiclePhysicsModel(PlayerPhysicsModel eModel);
		void SetNormalPhysicsModel();

		// invalidates the vars that keep of the block
		void ResetDefend();

		CWeapon* GetSwatWeapon();

		// Member vars
		uint8	m_byOldPSets;
		uint8	m_nArmorPercentage;
		uint8	m_iPerformanceRatings[NUM_RATINGS];
		uint8	m_iPerformanceRatingMax[NUM_RATINGS];
		uint16	m_nBuildPoints;
		uint16  m_nOldBuildPoints;

		// Retail player +0x3218: the pings that are on. A load sends them to the client again.
		std::vector<std::string>	m_aPings;
		bool	m_bSendPings;
		bool	m_bSendPSets;
		void	SetPing(const char* pszName, bool bOn);
		void	SendPing(const char* pszName, bool bOn);

		// for defending
		int			m_nDefendClientTimeStarted;
		int			m_nDefendServerTimeStarted;
		int			m_nDefendDuration;
		int8		m_cDefendType;
		uint8		m_cDefendAmmoId;
		uint8		m_cDefendWeaponId;

		// Retail keeps the swat weapon in its own container, out of the player's weapons.
		// It is not saved: GetSwatWeapon() makes it again after a load.
		CWeapons*	m_pSwatWeapons;
		bool		m_bSwatWeaponMissing;

		// Shield_prism state that the client sends with the hold block. It is not saved: a block does not survive a load.
		bool		m_bShieldPrismActive;
		uint8		m_nShieldPrismVersion;
		bool		m_bShieldPrismCorrupt;
		CLightCyclePlayer	m_LightCyclePlayer;

		// The client sends it again at each new world and after a load, so it is not saved.
		CUtilitySubroutineState	m_UtilitySubroutines;
};




// ----------------------------------------------------------------------- //
//
//	ROUTINE:	InterpolatePerformanceRating()
//
//	PURPOSE:	Using the specificed rating, map the value to a given range.
//				If the rating is in Surge mode, return the surge value.
//				Otherwise, interpolate between the min and max values.
//
//				NOTE: this belongs in the CTronPlayerObj class, but MSVC6
//				doesn't support member templates so this function must be
//				placed externally.  I'll place in here to keep it close to
//				where it is supposed to go.
//
// ----------------------------------------------------------------------- //

template <typename T>
T InterpolatePerformanceRating( PerformanceRating ePerformanceRating,
                                T tMinValue, 
                                T tMaxValue,
                                T tSurgeValue )
{
	// get the player object
	CTronPlayerObj const *pPlayer =
		dynamic_cast< CTronPlayerObj* >( g_pCharacterMgr->FindPlayer() );

	if ( pPlayer->IsSurgePerformanceRating( ePerformanceRating ) )
	{
		//
		// rating is in surge mode
		//
		
		// return the surge value
		return tSurgeValue;
	}
	else
	{
		//
		// rating is NOT in surge mode
		//

		// Retail OBJECT.LTO 10068549: the rating against its maximum.
		const float fMax = (float)pPlayer->GetPerformanceRatingMax( ePerformanceRating );
		if ( fMax <= 0.0f )
			return tMinValue;
		const float fRating = (float)pPlayer->GetPerformanceRating( ePerformanceRating );
		return (T)( tMinValue + ( tMaxValue - tMinValue ) * ( fRating / fMax ) );
	}
}


#endif  // _TRONPLAYEROBJ_H_
