// ----------------------------------------------------------------------- //
//
// MODULE  : IOCamera.cpp
//
// PURPOSE : The I/O node camera (retail CSHELL.DLL behaviour)
//
// ----------------------------------------------------------------------- //

#include "Stdafx.h"
#include "IOCamera.h"
#include "Screen4x3.h"
#include "InterfaceMgr.h"
#include "InterfaceResMgr.h"
#include "LayoutMgr.h"
#include "ClientUtilities.h"

namespace
{
	const char* const kLayoutTag = "Miscellaneous";
	const char* const kRectAttribute = "IOCameraRect";
	const char* const kFovXAttribute = "IOCameraFOVX";
	const char* const kFovYAttribute = "IOCameraFOVY";
	const float kDefaultFovX = 90.0f;
	const float kDefaultFovY = 78.0f;
}

CIOCamera::CIOCamera()
{
	m_hCamera = LTNULL;
	m_hTarget = LTNULL;
	m_bOn = false;
	m_nScreenWidth = 0;
	m_nScreenHeight = 0;
}

void CIOCamera::Init()
{
	ObjectCreateStruct theStruct;
	INIT_OBJECTCREATESTRUCT(theStruct);
	theStruct.m_ObjectType = OT_CAMERA;
	m_hCamera = g_pLTClient->CreateObject(&theStruct);
	if (!m_hCamera)
		g_pLTClient->CPrint("CIOCamera: cannot create the camera object. The I/O node view does not show.");
}

void CIOCamera::Term()
{
	if (m_hCamera)
	{
		g_pLTClient->RemoveObject(m_hCamera);
		m_hCamera = LTNULL;
	}
	m_hTarget = LTNULL;
	m_bOn = false;
}

void CIOCamera::OnExitWorld()
{
	m_hTarget = LTNULL;
	m_bOn = false;
}

void CIOCamera::HandleMessage(ILTMessage_Read *pMsg)
{
	m_bOn = (pMsg->Readuint8() != 0);
	if (!m_bOn)
	{
		m_hTarget = LTNULL;
		return;
	}

	LTVector vPos = pMsg->ReadLTVector();
	LTRotation rRot = pMsg->ReadLTRotation();
	m_hTarget = pMsg->ReadObject();
	if (m_hCamera)
	{
		g_pLTClient->SetObjectPos(m_hCamera, &vPos);
		g_pLTClient->SetObjectRotation(m_hCamera, &rRot);
	}
	if (!m_hTarget)
		g_pLTClient->CPrint("CIOCamera: the target is not on the client. Only the frame of the I/O node view shows.");
}

void CIOCamera::UpdateRect()
{
	m_nScreenWidth = g_pInterfaceResMgr->GetScreenWidth();
	m_nScreenHeight = g_pInterfaceResMgr->GetScreenHeight();

	LTRect rcLayout = g_pLayoutMgr->GetRect(kLayoutTag, kRectAttribute);
	if (rcLayout.right <= rcLayout.left || rcLayout.bottom <= rcLayout.top)
		g_pLTClient->CPrint("CIOCamera: no %s in the layout. The I/O node view does not show.", kRectAttribute);

	// The ring of CHUDIONodeCam goes around this rect. Both use the 4:3 area.
	m_rcScreen.left = (int)To4x3ScreenX((float)rcLayout.left);
	m_rcScreen.right = (int)To4x3ScreenX((float)rcLayout.right);
	m_rcScreen.top = (int)To4x3ScreenY((float)rcLayout.top);
	m_rcScreen.bottom = (int)To4x3ScreenY((float)rcLayout.bottom);
	if (!m_hCamera)
		return;

	g_pLTClient->SetCameraRect(m_hCamera, false, m_rcScreen.left, m_rcScreen.top, m_rcScreen.right, m_rcScreen.bottom);

	// Retail scales the X angle by the rect aspect over the 4:3 screen aspect.
	float fWidth = (float)(m_rcScreen.right - m_rcScreen.left);
	float fHeight = (float)(m_rcScreen.bottom - m_rcScreen.top);
	float fFovX = g_pLayoutMgr->HasValue(kLayoutTag, kFovXAttribute) ? g_pLayoutMgr->GetFloat(kLayoutTag, kFovXAttribute) : kDefaultFovX;
	float fFovY = g_pLayoutMgr->HasValue(kLayoutTag, kFovYAttribute) ? g_pLayoutMgr->GetFloat(kLayoutTag, kFovYAttribute) : kDefaultFovY;
	if (fHeight > 0.0f)
		fFovX *= fWidth / fHeight * 0.75f;
	g_pLTClient->SetCameraFOV(m_hCamera, MATH_DEGREES_TO_RADIANS(fFovX), MATH_DEGREES_TO_RADIANS(fFovY));
}

void CIOCamera::Render(float fFrameTime)
{
	if (!m_bOn || !m_hTarget || !m_hCamera || g_pInterfaceMgr->GetGameState() != GS_PLAYING)
		return;

	if (g_pInterfaceResMgr->GetScreenWidth() != m_nScreenWidth || g_pInterfaceResMgr->GetScreenHeight() != m_nScreenHeight)
		UpdateRect();
	if (m_rcScreen.right <= m_rcScreen.left || m_rcScreen.bottom <= m_rcScreen.top)
		return;

	// The player weapon is near the main camera. Hide it in this view.
	int nDrawGuns = GetConsoleInt("DrawGuns", 1);
	WriteConsoleInt("DrawGuns", 0);
	g_pLTClient->ClearScreen(&m_rcScreen, CLEARSCREEN_SCREEN | CLEARSCREEN_RENDER, LTNULL);
	g_pLTClient->RenderCamera(m_hCamera, fFrameTime);
	WriteConsoleInt("DrawGuns", nDrawGuns);
}
