// HUD item that shows the pings (retail CHUDPings, CSHELL.DLL vtable 101e3018).

#ifndef __HUD_PINGS_H
#define __HUD_PINGS_H

#include "HUDItem.h"
#include <string>
#include <vector>

// A ping is a portrait at the left of the screen. It blinks when it arrives.
// Attributes\pings.txt defines the pings and their characters.
class CHUDPings : public CHUDItem
{
public:
	CHUDPings();

	LTBOOL		Init();
	void		Term();

	void		Render();
	void		Update();

	void		UpdateLayout();

	// Returns false if pings.txt has no such ping or character.
	bool		AddPing(const char* szName);
	void		RemovePing(const char* szName);
	void		Clear();

private:
	struct Character
	{
		std::string	sName;
		std::string	sPortrait;
		float		fStayTime;	// 0: the ping stays until a command removes it
	};

	struct PingDef
	{
		std::string	sName;
		std::string	sCharacter;
		std::string	sCancel;
	};

	struct Ping
	{
		std::string	sName;
		HTEXTURE	hTex;
		LT_POLYFT4	poly;
		int			nBlinks;
		float		fBlinkTime;
		bool		bStays;
		float		fStayTime;
	};

	void		LoadPings();
	void		PlacePings();
	const PingDef*		FindPingDef(const char* szName) const;
	const Character*	FindCharacter(const char* szName) const;

	std::vector<Character>	m_Characters;
	std::vector<PingDef>	m_PingDefs;
	std::vector<Ping>		m_Pings;

	LTIntPt		m_IconSize;
	LTIntPt		m_StartPoint;
	int			m_nSpacing;
	int			m_nBlinkCount;
	float		m_fBlinkTime;
	float		m_fScale;
};

#endif
