#ifndef __HUD_LIGHT_CYCLE_H__
#define __HUD_LIGHT_CYCLE_H__

#include "HUDItem.h"
#include "HUDArchiveBin.h"
#include "LightCycleShared.h"
#include <vector>

class CHUDLightCycle : public CHUDItem
{
	public :

		CHUDLightCycle();

		LTBOOL	Init();
		void	Term();
		void	Render();
		void	Update();
		void	UpdateLayout();

	private :

		void	RenderRoster(float fX, float fY);
		void	ClearRoster();
		// The light cycle game: the lives of the player, and the circuit intro at the start of a wave.
		void	RenderLives(float fX, float fY);
		void	RenderIntro(float fX, float fY);
		void	RenderCountdown(float fX, float fY);
		void	ClearIntro();
		CUIPolyString*	CreateText(const char* szText, int nHeight, float fY);

		CTexturedFrame	m_Frame;
		CUIPolyString*	m_pSpeedStr;
		int				m_nShownSpeed;
		LTIntPt			m_SpeedPos;
		int				m_nTextHeight;
		int				m_nVBorder;
		int				m_nHBorder;
		int				m_nFrameWidth;
		int				m_nFrameHeight;
		LTIntPt			m_IconPos;
		HTEXTURE		m_ahIcons[kLCPowerup_Count];

		// Roster: one line per rider, the icon of its color and its name.
		struct RosterLine
		{
			uint32			nNameId;
			CUIPolyString*	pText;
		};
		std::vector<RosterLine>	m_Roster;
		uint8			m_nRosterFont;
		LTIntPt			m_RosterPos;
		int				m_nRosterTextHeight;
		int				m_nRosterTextOffset;
		int				m_nRosterLineOffset;
		bool			m_bRosterIconScaling;
		LTIntPt			m_RosterIconSize;

		LTIntPt			m_LivesIconPos;
		int				m_nLivesTextOffset;
		int				m_nLivesTextHeight;
		CUIPolyString*	m_pLivesStr;
		int				m_nShownLives;

		CTexturedFrame	m_IntroFrame;
		LTIntPt			m_IntroPos;
		int				m_nIntroVBorder;
		int				m_nIntroHBorder;
		int				m_nIntroTitleHeight;
		int				m_nIntroEntryHeight;
		int				m_nIntroTitleSpace;
		int				m_nIntroEntrySpace;
		int				m_nIntroHeaderOffset;
		int				m_nIntroValueOffset;
		float			m_fIntroTime;
		float			m_fIntroShownFor;
		CUIPolyString*	m_pIntroTitle;
		std::vector<CUIPolyString*>	m_IntroHeaders;
		std::vector<CUIPolyString*>	m_IntroValues;
};

#endif // __HUD_LIGHT_CYCLE_H__
