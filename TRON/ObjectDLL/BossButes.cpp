#include "StdAfx.h"
#include "BossButes.h"
#include "GameButeMgr.h"

namespace
{
	const char* const s_szThorneTag = "Thorne";

	// The order is the order of EnumThorneState.
	const char* const s_aszAnimationSets[kThorne_StateCount] =
	{
		"Disrupt", "Summon", "Angry", "CreateBall", "ChargeBall", "ThrowBall"
	};

	class CBossButes : public CGameButeMgr
	{
	public:
		virtual LTBOOL Init( const char* szAttributeFile = "" )
		{
			if ( !Parse( szAttributeFile ) )
			{
				g_pLTServer->CPrint( "CBossButes: cannot read %s", szAttributeFile );
				return LTFALSE;
			}
			return LTTRUE;
		}

		float GetFloat( const char *pszKey, float fDefault )
		{
			if ( !m_buteMgr.Exist( s_szThorneTag, pszKey ) )
			{
				g_pLTServer->CPrint( "CBossButes: no [%s] %s, the value is %.1f", s_szThorneTag, pszKey, fDefault );
				return fDefault;
			}
			return (float)m_buteMgr.GetDouble( s_szThorneTag, pszKey );
		}

		void Read( ThorneButes &butes )
		{
			butes.fBaseBallHealth	= GetFloat( "BaseBallHealth", 20.0f );
			butes.vFireOffset		= LTVector( GetFloat( "XFireOffset", 0.0f ), GetFloat( "YFireOffset", 0.0f ), GetFloat( "ZFireOffset", 0.0f ) );

			CARange rDefault( 3.0, 5.0 );
			if ( !m_buteMgr.Exist( s_szThorneTag, "ChargeTimeRange" ) )
			{
				g_pLTServer->CPrint( "CBossButes: no [%s] ChargeTimeRange, the value is [3,5]", s_szThorneTag );
			}
			CARange rCharge = m_buteMgr.GetRange( s_szThorneTag, "ChargeTimeRange", rDefault );
			butes.fChargeTimeMin = (float)rCharge.GetMin();
			butes.fChargeTimeMax = (float)rCharge.GetMax();

			char szValue[128];
			m_buteMgr.GetString( s_szThorneTag, "FireSocketName", "ThornSocket", szValue, sizeof(szValue) );
			butes.strFireSocket = szValue;

			for ( int iSet = 0; iSet < kThorne_StateCount; ++iSet )
			{
				for ( int iAnim = 0; ; ++iAnim )
				{
					char szKey[32];
					LTSNPrintF( szKey, sizeof(szKey), "%s%d", s_aszAnimationSets[iSet], iAnim );
					if ( !m_buteMgr.Exist( s_szThorneTag, szKey ) )
					{
						break;
					}
					m_buteMgr.GetString( s_szThorneTag, szKey, "", szValue, sizeof(szValue) );
					butes.astrAnimations[iSet].push_back( szValue );
				}
			}
		}
	};
}

const ThorneButes& GetThorneButes()
{
	static ThorneButes s_Butes;
	static bool s_bLoaded = false;

	if ( !s_bLoaded )
	{
		s_bLoaded = true;
		CBossButes butes;
		if ( butes.Init( "Attributes\\Bosses.txt" ) )
		{
			butes.Read( s_Butes );
		}
		else
		{
			s_Butes.fBaseBallHealth	= 20.0f;
			s_Butes.fChargeTimeMin	= 3.0f;
			s_Butes.fChargeTimeMax	= 5.0f;
			s_Butes.vFireOffset		= LTVector( 0.0f, 0.0f, 0.0f );
			s_Butes.strFireSocket	= "ThornSocket";
		}
	}

	return s_Butes;
}
