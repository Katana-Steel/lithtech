// ----------------------------------------------------------------------- //
//
// MODULE  : Screen4x3.h
//
// PURPOSE : Put 640x480 layout values in the centred 4:3 area of the screen
//
// ----------------------------------------------------------------------- //

#ifndef __SCREEN_4X3_H__
#define __SCREEN_4X3_H__

#include "InterfaceResMgr.h"

// Retail scales layout X values by the width ratio. Retail ran only on 4:3 screens.
// The port keeps the vertical field of view and centres the 4:3 area on a wider screen.
// The 3D pieces of the interface go there, so their hit areas must also go there.
// On a 4:3 screen these functions give the retail values.
inline float Get4x3Scale()
{
	return g_pInterfaceResMgr->GetYRatio();
}

inline float To4x3ScreenX(float x)
{
	return (float)g_pInterfaceResMgr->Get4x3Offset() + x * Get4x3Scale();
}

inline float To4x3ScreenY(float y)
{
	return y * Get4x3Scale();
}

#endif
