// ----------------------------------------------------------------------- //
//
// MODULE  : UtilitySubroutineState.h
//
// PURPOSE : Server state of the utility subroutines of a player
//
// ----------------------------------------------------------------------- //

#ifndef __UTILITY_SUBROUTINE_STATE_H__
#define __UTILITY_SUBROUTINE_STATE_H__

#include <string>
#include <vector>

// The client sends the state of each utility subroutine (retail object
// message 137, CTronPlayerObj 0x10062570). A utility subroutine is active
// while it is installed.
class CUtilitySubroutineState
{
public:
	void	Read( ILTMessage_Read *pMsg );

	bool	IsActive( const char *pszName ) const;
	bool	IsCorrupt( const char *pszName ) const;

	// The value <Key>[Corrupt]<Difficulty> of SUBROUTINES.TXT for the version
	// of an active subroutine. Returns false if the subroutine is not active.
	bool	GetValue( const char *pszName, const char *pszKey, float &fValue ) const;

private:
	struct Entry
	{
		std::string	strName;
		bool		bCorrupt;
		uint8		nVersion;
	};

	const Entry*	Find( const char *pszName ) const;

	std::vector<Entry>	m_Active;
};

// The NameId of a subroutine record of SUBROUTINES.TXT, or 0.
uint16 GetSubroutineNameId( const char *pszName );

#endif // __UTILITY_SUBROUTINE_STATE_H__
