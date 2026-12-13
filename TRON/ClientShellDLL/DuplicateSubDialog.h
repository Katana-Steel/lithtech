// CDuplicateSubDialog: the retail "DUPLICATE CODE DETECTED!" dialog (retail 0x1001cd60 to 0x1001ea80).
// It shows the owned copy and the new copy of a subroutine. The player keeps one of them.

#ifndef __DUPLICATESUBDIALOG_H__
#define __DUPLICATESUBDIALOG_H__

#include "ltbasetypes.h"
#include "ClientUtilities.h"
#include "SubroutineMgr.h"
#include <string>

class CUIPolyString;

class CDuplicateSubDialog
{
public:
	enum Choice { kNoChoice, kKeepOwned, kKeepNew };

	CDuplicateSubDialog();
	~CDuplicateSubDialog();

	void	Open(const PlayerSubroutine* pOwned, SubVersion eNewVersion, bool bNewInfected);
	void	Close();
	bool	IsOpen() const { return m_bOpen; }

	void	OnMouseMove(int x, int y);
	// Retail 0x1001ea80: a click outside the two KEEP buttons does nothing.
	Choice	OnClick(int x, int y);
	void	Render();

	// The test bot reads the dialog and clicks its buttons.
	bool	GetKeepCenter(Choice eChoice, int &x, int &y) const;
	std::string	Describe() const;
	SubVersion	GetVersion(Choice eChoice) const { return eChoice == kKeepNew ? m_New.eVersion : m_Owned.eVersion; }
	bool		IsCorrupt(Choice eChoice) const { return eChoice == kKeepNew ? m_New.bCorrupt : m_Owned.bCorrupt; }

private:
	struct Side
	{
		SubVersion		eVersion;
		bool			bCorrupt;
		HTEXTURE		hRing;
		CUIPolyString*	pBuild;
		CUIPolyString*	pCondition;
		CUIPolyString*	pKeep;
		TextColorRuns	BuildRuns;
		LTRect			KeepRect;
		bool			bHot;
	};

	void	Init();
	void	Term();
	void	SetSide(Side &side, float fCenterX, SubVersion eVersion, bool bCorrupt);
	void	RenderSide(const Side &side);
	float	X(float x) const;
	float	Y(float y) const;

	bool			m_bInit;
	bool			m_bOpen;
	std::string		m_sName;
	HTEXTURE		m_hSprite;
	CUIPolyString*	m_pHeader;
	CUIPolyString*	m_pName;
	Side			m_Owned;
	Side			m_New;
};

#endif // __DUPLICATESUBDIALOG_H__
