// HUDArchiveBin: the retail Tron archive bin window.
// One row for each of the six bin slots, stacked up from the bottom left of the screen.
// The client times each download and tells the server when a slot is done.

#ifndef __HUDARCHIVEBIN_H__
#define __HUDARCHIVEBIN_H__

#include "ltbasetypes.h"
#include "ClientUtilities.h"

class CUIPolyString;
class ILTMessage_Read;

#define ARCHIVEBIN_SLOTS 6

// A 9-slice frame of a retail [TexturedFrameN] record of LAYOUT.TXT.
class CTexturedFrame
{
public:
	CTexturedFrame();
	bool	Load(const char* pszName);
	// Inscribe 1 draws the frame inside the rectangle. Inscribe 0 draws it around, at the margins.
	void	Draw(float l, float t, float r, float b);

private:
	enum { kTopLeft, kTop, kTopRight, kLeft, kCenter, kRight, kBottomLeft, kBottom, kBottomRight, kPieces };
	HTEXTURE	m_hTex;
	float		m_fTexW, m_fTexH;
	LTRect		m_UV[kPieces];
	LTRect		m_Margins;
	bool		m_bHollow;
	bool		m_bInscribe;
	bool		m_bLoaded;
};

class CHUDArchiveBin
{
public:
	CHUDArchiveBin();
	~CHUDArchiveBin();

	// Reads the slots, the bin and the radius of a MID_DECISION show message.
	void	Read(ILTMessage_Read *pMsg);
	void	Render();
	// Advances the downloads. Returns false when the window must close because each download is done.
	bool	Tick();
	// The player pressed the key of a slot (0 to 5).
	void	Choose(uint8 nSlot);
	// The window closes. Aborts the running downloads.
	void	OnClose(uint8 nCode);
	// The bin object is gone (for example after a load): stops the sounds and sends nothing.
	void	Reset();

	HOBJECT	GetObject() const { return m_hObject; }
	// The test bot reads the slots. False for an empty slot.
	bool	GetSlot(int nSlot, const char*& pszItem, bool& bDownloading, bool& bDone, bool& bHave) const;
	float	GetRadius() const { return m_fRadius; }
	// The test bot reads what the virus scan shows: the corruption line and the marked rows.
	bool	ShowsCorruption() const { return m_bCorruption; }
	// The test bot reads the permission set (1 to 8) of a slot, or 0 for another item.
	int		GetSlotPSet(int nSlot) const { return nSlot >= 0 && nSlot < ARCHIVEBIN_SLOTS && m_Rows[nSlot].bValid ? m_Rows[nSlot].nPSet : 0; }
	float	GetSlotCost(int nSlot) const { return nSlot >= 0 && nSlot < ARCHIVEBIN_SLOTS && m_Rows[nSlot].bValid ? m_Rows[nSlot].fCost : 0.0f; }
	bool	IsSlotWarned(int nSlot) const { return nSlot >= 0 && nSlot < ARCHIVEBIN_SLOTS && m_Rows[nSlot].bValid && m_Rows[nSlot].bWarn; }

private:
	struct Row
	{
		bool			bValid;
		bool			bDownloading;
		bool			bDone;
		bool			bHave;
		bool			bWarn;		// infected, and a Beta or Gold virus scan sees it
		float			fTime;
		float			fElapsed;
		float			fPulse;
		float			fCost;
		HTEXTURE		hIcon;
		CUIPolyString*	pNumber;
		CUIPolyString*	pName;
		CUIPolyString*	pType;
		CUIPolyString*	pCost;
		CUIPolyString*	pHave;
		TextColorRuns	TypeRuns;
		TextColorRuns	HaveRuns;
		float			fY;
		float			fHeight;
		char			szItem[64];
		int				nPSet;
	};

	void	Init();
	void	ClearRow(Row &row);
	void	SetRow(int nSlot, const char* pszType, const char* pszName, uint8 nBuild, uint8 nCondition, uint8 nPSet, float fCost);
	void	Layout();
	void	SendCode(uint8 nCode);
	void	UpdateLoopSound();
	float	TransferTime(const char* pszType, uint8 nBuild);
	uint32	PlayerEnergy();
	void	DrawQuad(HTEXTURE hTex, float x, float y, float w, float h, uint32 argb);

	bool			m_bInit;
	HOBJECT			m_hObject;
	float			m_fRadius;
	Row				m_Rows[ARCHIVEBIN_SLOTS];
	float			m_fTop;
	bool			m_bWasDownloading;
	HLTSOUND		m_hLoopSound;
	CUIPolyString*	m_pHeader;
	CTexturedFrame	m_OuterFrame;
	CTexturedFrame	m_RowFrame;
	CTexturedFrame	m_RowWarnFrame;
	CTexturedFrame	m_WarnFrame;
	CUIPolyString*	m_pWarn;
	// The build of the installed virus scan, or -1. With a scan, an infected subroutine shows the banner.
	int				m_nScanBuild;
	bool			m_bCorruption;
	HTEXTURE		m_hBadgeTex;
	HTEXTURE		m_hProgressTex;
};

#endif // __HUDARCHIVEBIN_H__
