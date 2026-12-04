// The engine's D3D9 code path (clientde_impl, d3ddrawprim, ltrendermgr_impl, model, interface_linkage)
// links to symbols of LIB_D3DRender directly, not through RenderStruct. With the null renderer,
// this file defines them. The device is a NullD3DDevice9, so every device call fails and logs once.

// This file defines the renderer console variables. The define must come before any header
// that includes rendererconsolevars.h.
#define INSTANTIATE_RENDERER_CONSOLE_VARS
#include "bdefs.h"
#include "rendererconsolevars.h"
#include "renderstruct.h"
#include "d3d_device.h"
#include "d3d_device_wrapper.h"
#include "d3d_viewparams.h"
#include "common_draw.h"
#include "d3d_draw.h"
#include "3d_ops.h"
#include "ltvertexshadermgr.h"
#include "ltpixelshadermgr.h"
#include "d3d_renderstyleinterface.h"

#include "null_d3d9device.h"

#include <cmath>
#include <cstdio>

namespace
{

void LogIgnoredOnce(bool &bLogged, const char *pName)
{
	if (bLogged)
		return;
	bLogged = true;
	fprintf(stderr, "nullrender: %s does nothing in the null renderer\n", pName);
}

} // namespace

#define NULL_RENDER_IGNORED() do { static bool s_bLogged = false; LogIgnoredOnce(s_bLogged, __func__); } while (0)

IDirect3DDevice9 *NullRender_GetDevice()
{
	return &NullD3DDevice9::Get();
}

BaseConVar *g_pConVars = NULL;

CD3D_Device g_Device;

static CDirect3DDevice9Wrapper *NullDeviceWrapper()
{
	static CDirect3DDevice9Wrapper *s_pWrapper = nullptr;
	if (!s_pWrapper)
	{
		s_pWrapper = new CDirect3DDevice9Wrapper;
		s_pWrapper->SetDevice(&NullD3DDevice9::Get());
	}
	return s_pWrapper;
}

void CD3D_Device::Reset()
{
	m_pD3DDevice = NullDeviceWrapper();
}

void CD3D_Device::FreeAll()
{
	Reset();
}

ViewParams g_ViewParams;

bool d3d_InitFrustum(ViewParams *, float, float, float, float, float, float, float, float,
	const LTVector *, const LTRotation *, ViewParams::ERenderMode)
{
	NULL_RENDER_IGNORED();
	return false;
}

void d3d_SetD3DTransformStates(const ViewParams &)
{
	NULL_RENDER_IGNORED();
}

void D3DMatrixIdentity(D3DMATRIX *out)
{
	memset(out, 0, sizeof(*out));
	out->_11 = out->_22 = out->_33 = out->_44 = 1.0f;
}

D3DMATRIX *D3DMatrixPerspectiveFovLH(D3DMATRIX *out, float fovy, float aspect, float zn, float zf)
{
	// Same result as D3DXMatrixPerspectiveFovLH.
	float yScale = 1.0f / tanf(fovy * 0.5f);
	memset(out, 0, sizeof(*out));
	out->_11 = yScale / aspect;
	out->_22 = yScale;
	out->_33 = zf / (zf - zn);
	out->_34 = 1.0f;
	out->_43 = -zn * zf / (zf - zn);
	return out;
}

LTVertexShaderMgr::LTVertexShaderMgr() {}
LTVertexShaderMgr::~LTVertexShaderMgr() {}

LTVertexShaderMgr &LTVertexShaderMgr::GetSingleton()
{
	static LTVertexShaderMgr s_Mgr;
	return s_Mgr;
}

bool LTVertexShaderMgr::AddVertexShader(ILTStream *, const char *, int, const D3DVERTEXELEMENT9 *, uint32, bool)
{
	NULL_RENDER_IGNORED();
	return false;
}

void LTVertexShaderMgr::RemoveVertexShader(int) {}
void LTVertexShaderMgr::RemoveAllVertexShaders() {}

LTVertexShader *LTVertexShaderMgr::GetVertexShader(int)
{
	return NULL;
}

LTPixelShaderMgr::LTPixelShaderMgr() {}
LTPixelShaderMgr::~LTPixelShaderMgr() {}

LTPixelShaderMgr &LTPixelShaderMgr::GetSingleton()
{
	static LTPixelShaderMgr s_Mgr;
	return s_Mgr;
}

bool LTPixelShaderMgr::AddPixelShader(ILTStream *, const char *, int, bool)
{
	NULL_RENDER_IGNORED();
	return false;
}

void LTPixelShaderMgr::RemovePixelShader(int) {}
void LTPixelShaderMgr::RemoveAllPixelShaders() {}

LTPixelShader *LTPixelShaderMgr::GetPixelShader(int)
{
	return NULL;
}

define_interface(D3DRenderStyles, ILTRenderStyles);

CRenderStyle *D3DRenderStyles::DuplicateRenderStyle(CRenderStyle *)
{
	NULL_RENDER_IGNORED();
	return NULL;
}

CRenderStyle *D3DRenderStyles::CreateRenderStyle(bool)
{
	NULL_RENDER_IGNORED();
	return NULL;
}

CRenderStyle *D3DRenderStyles::LoadRenderStyle(const char *)
{
	NULL_RENDER_IGNORED();
	return NULL;
}

void D3DRenderStyles::FreeRenderStyle(CRenderStyle *) {}
void D3DRenderStyles::OnDelete(CD3DRenderStyle *) {}
