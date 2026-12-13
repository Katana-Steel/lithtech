// ----------------------------------------------------------------------- //
//
// MODULE  : TronScreenMgr.h
//
// PURPOSE : Interface screen manager
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //


#if !defined(_TRON_SCREEN_MGR_H_)
#define _TRON_SCREEN_MGR_H_

#include "ScreenMgr.h"

class CTronScreenMgr : public CScreenMgr
{
public:
	CTronScreenMgr();
	virtual ~CTronScreenMgr();
    virtual LTBOOL			Init();
	virtual const char *	GetScreenName(eScreenID id);
	virtual uint16		GetScreenIDFromName(char * pName);
	


protected:

	void			AddScreen(eScreenID screenID);
	virtual void	SwitchToScreen(CBaseScreen *pNewScreen);
};

#endif // _TRON_SCREEN_MGR_H_