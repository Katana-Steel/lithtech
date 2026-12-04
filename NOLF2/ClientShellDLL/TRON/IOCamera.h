// ----------------------------------------------------------------------- //
//
// MODULE  : IOCamera.h
//
// PURPOSE : The I/O node camera: a second view, drawn in a rect of the screen,
//           that shows the program who talks to the player at an I/O node.
//
// ----------------------------------------------------------------------- //

#ifndef __IOCAMERA_H__
#define __IOCAMERA_H__

#include "ltbasedefs.h"

class ILTMessage_Read;

class CIOCamera
{
public:
	CIOCamera();

	void	Init();
	void	Term();

	// MID_IOCAM from the server.
	void	HandleMessage(ILTMessage_Read *pMsg);
	void	OnExitWorld();

	// Draws the view after the main camera, before the interface.
	void	Render(float fFrameTime);

	// The HUD draws its frame while the camera is on.
	bool	IsOn() const { return m_bOn; }

private:
	void	UpdateRect();

	HOBJECT	m_hCamera;
	HOBJECT	m_hTarget;
	bool	m_bOn;
	LTRect	m_rcScreen;
	uint32	m_nScreenWidth;
	uint32	m_nScreenHeight;
};

#endif // __IOCAMERA_H__
