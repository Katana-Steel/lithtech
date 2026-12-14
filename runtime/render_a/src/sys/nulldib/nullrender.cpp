// Null renderer: it fills the RenderStruct with functions that draw nothing.
// Surfaces live in system memory as 32-bit A8R8G8B8, so the engine and the game can lock them.
// Each entry point that drops a request writes one line to the console the first time.

#include "bdefs.h"
#include "renderstruct.h"
#include "pixelformat.h"
#include "renderinfostruct.h"
#include "model.h"

#include <cstdio>
#include <cstring>

IDirect3DDevice9 *NullRender_GetDevice();

namespace
{

struct NullSurface
{
	uint32 m_Width;
	uint32 m_Height;
	uint32 m_Data[1];
};

RenderStruct *g_pNullStruct = NULL;
uint32 *g_pScreen = NULL;
uint32 g_ScreenWidth = 0;
uint32 g_ScreenHeight = 0;
bool g_bIn3D = false;
bool g_bInOptimized2D = false;
LTSurfaceBlend g_Optimized2DBlend = LTSURFACEBLEND_ALPHA;
HLTCOLOR g_Optimized2DColor = 0xFFFFFFFF;

void LogIgnoredOnce(bool &bLogged, const char *pName)
{
	if (bLogged)
		return;
	bLogged = true;
	fprintf(stderr, "nullrender: %s does nothing in the null renderer\n", pName);
}

#define NULL_RENDER_IGNORED() do { static bool s_bLogged = false; LogIgnoredOnce(s_bLogged, __func__); } while (0)

void FreeScreen()
{
	delete[] g_pScreen;
	g_pScreen = NULL;
	g_ScreenWidth = g_ScreenHeight = 0;
}

int nr_Init(RenderStructInit *pInit)
{
	pInit->m_RendererVersion = LTRENDER_VERSION;
	FreeScreen();
	g_ScreenWidth = pInit->m_Mode.m_Width;
	g_ScreenHeight = pInit->m_Mode.m_Height;
	g_pScreen = new uint32[g_ScreenWidth * g_ScreenHeight]();
	fprintf(stderr, "nullrender: init %ux%u\n", (unsigned)g_ScreenWidth, (unsigned)g_ScreenHeight);
	return RENDER_OK;
}

void nr_Term(bool)
{
	FreeScreen();
}

IDirect3DDevice9 *nr_GetD3DDevice()
{
	return NullRender_GetDevice();
}

void nr_BindTexture(SharedTexture *, bool) {}
void nr_UnbindTexture(SharedTexture *) {}

D3DFORMAT nr_GetTextureDDFormat1(BPPIdent, uint32)
{
	return D3DFMT_A8R8G8B8;
}

bool nr_QueryDDSupport(PFormat *)
{
	return true;
}

bool nr_GetTextureDDFormat2(BPPIdent BPP, uint32, PFormat *pFormat)
{
	if (BPP == BPP_32)
	{
		pFormat->Init(BPP_32, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
		return true;
	}
	pFormat->Init(BPP, 0, 0, 0, 0);
	return true;
}

bool nr_ConvertTexDataToDD(uint8 *, PFormat *, uint32, uint32, uint8 *, PFormat *, BPPIdent, uint32, uint32, uint32)
{
	NULL_RENDER_IGNORED();
	return true;
}

void nr_DrawPrimSetTexture(SharedTexture *) {}
void nr_DrawPrimDisableTextures() {}

HRENDERCONTEXT nr_CreateContext()
{
	HRENDERCONTEXT p;
	LT_MEM_TRACK_ALLOC(p = (HRENDERCONTEXT)LTMemAlloc(1), LT_MEM_TYPE_RENDERER);
	return p;
}

void nr_DeleteContext(HRENDERCONTEXT hContext)
{
	if (hContext)
		LTMemFree(hContext);
}

void nr_Clear(LTRect *, uint32, LTRGBColor &)
{
	if (g_pScreen)
		memset(g_pScreen, 0, g_ScreenWidth * g_ScreenHeight * sizeof(uint32));
}

bool nr_Start3D()
{
	g_bIn3D = true;
	return true;
}

bool nr_End3D()
{
	g_bIn3D = false;
	return true;
}

bool nr_IsIn3D()
{
	return g_bIn3D;
}

bool nr_StartOptimized2D()
{
	g_bInOptimized2D = true;
	return true;
}

void nr_EndOptimized2D()
{
	g_bInOptimized2D = false;
}

bool nr_IsInOptimized2D()
{
	return g_bInOptimized2D;
}

bool nr_SetOptimized2DBlend(LTSurfaceBlend blend)
{
	g_Optimized2DBlend = blend;
	return true;
}

bool nr_GetOptimized2DBlend(LTSurfaceBlend &blend)
{
	blend = g_Optimized2DBlend;
	return true;
}

bool nr_SetOptimized2DColor(HLTCOLOR color)
{
	g_Optimized2DColor = color;
	return true;
}

bool nr_GetOptimized2DColor(HLTCOLOR &color)
{
	color = g_Optimized2DColor;
	return true;
}

int nr_RenderScene(SceneDesc *)
{
	NULL_RENDER_IGNORED();
	return RENDER_OK;
}

void nr_RenderCommand(int, const char **)
{
	NULL_RENDER_IGNORED();
}

void nr_SwapBuffers(uint)
{
}

bool nr_GetScreenFormat(PFormat *pFormat)
{
	pFormat->Init(BPP_32, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
	return true;
}

HLTBUFFER nr_CreateSurface(int width, int height)
{
	if (width <= 0 || height <= 0)
		return NULL;
	NullSurface *pSurface;
	size_t nPixels = (size_t)width * (size_t)height;
	LT_MEM_TRACK_ALLOC(pSurface = (NullSurface *)LTMemAlloc(sizeof(NullSurface) + (nPixels - 1) * sizeof(uint32)), LT_MEM_TYPE_RENDERER);
	if (!pSurface)
		return NULL;
	pSurface->m_Width = (uint32)width;
	pSurface->m_Height = (uint32)height;
	memset(pSurface->m_Data, 0, nPixels * sizeof(uint32));
	return (HLTBUFFER)pSurface;
}

void nr_DeleteSurface(HLTBUFFER hSurf)
{
	if (hSurf)
		LTMemFree(hSurf);
}

void nr_GetSurfaceInfo(HLTBUFFER hSurf, uint32 *pWidth, uint32 *pHeight)
{
	NullSurface *pSurface = (NullSurface *)hSurf;
	if (pWidth)
		*pWidth = pSurface ? pSurface->m_Width : 0;
	if (pHeight)
		*pHeight = pSurface ? pSurface->m_Height : 0;
}

void *nr_LockSurface(HLTBUFFER hSurf, uint32 &Pitch)
{
	NullSurface *pSurface = (NullSurface *)hSurf;
	if (!pSurface)
		return NULL;
	Pitch = pSurface->m_Width * sizeof(uint32);
	return pSurface->m_Data;
}

void nr_UnlockSurface(HLTBUFFER) {}

bool nr_OptimizeSurface(HLTBUFFER, uint32)
{
	return false;
}

void nr_UnoptimizeSurface(HLTBUFFER) {}

bool nr_LockScreen(int left, int top, int, int, void **pData, long *pPitch)
{
	if (!g_pScreen)
		return false;
	*pData = g_pScreen + (size_t)top * g_ScreenWidth + (size_t)left;
	*pPitch = (long)(g_ScreenWidth * sizeof(uint32));
	return true;
}

void nr_UnlockScreen() {}

void nr_BlitToScreen(BlitRequest *)
{
	NULL_RENDER_IGNORED();
}

bool nr_WarpToScreen(BlitRequest *)
{
	NULL_RENDER_IGNORED();
	return true;
}

void nr_BlitFromScreen(BlitRequest *)
{
	NULL_RENDER_IGNORED();
}

void nr_MakeScreenShot(const char *)
{
	NULL_RENDER_IGNORED();
}

void nr_MakeCubicEnvMap(const char *, uint32, const SceneDesc &)
{
	NULL_RENDER_IGNORED();
}

void nr_ReadConsoleVariables() {}

void nr_GetRenderInfo(RenderInfoStruct *pInfo)
{
	if (pInfo)
		memset(pInfo, 0, sizeof(*pInfo));
}

CRenderObject *nr_CreateRenderObject(CRenderObject::RENDER_OBJECT_TYPES ObjectType)
{
	switch (ObjectType)
	{
	case CRenderObject::eRigidMesh:
	case CRenderObject::eSkelMesh:
	case CRenderObject::eVAMesh:
	case CRenderObject::eNullMesh:
	{
		// The base drawable skips the mesh data when the model loads.
		CRenderObject *pObject;
		LT_MEM_TRACK_ALLOC(pObject = new CDIModelDrawable, LT_MEM_TYPE_RENDERER);
		return pObject;
	}
	default:
		NULL_RENDER_IGNORED();
		return NULL;
	}
}

bool nr_DestroyRenderObject(CRenderObject *pObject)
{
	delete pObject;
	return true;
}

bool nr_LoadWorldData(ILTStream *)
{
	NULL_RENDER_IGNORED();
	return true;
}

bool nr_SetLightGroupColor(uint32, const LTVector &)
{
	return true;
}

LTRESULT nr_SetOccluderEnabled(uint32, bool)
{
	return LT_OK;
}

LTRESULT nr_GetOccluderEnabled(uint32, bool *pEnabled)
{
	if (pEnabled)
		*pEnabled = false;
	return LT_OK;
}

uint32 nr_GetTextureEffectVarID(const char *, uint32)
{
	return 0;
}

bool nr_SetTextureEffectVar(uint32, uint32, float)
{
	return true;
}

bool g_ObjectGroupEnabled[32];

bool nr_IsObjectGroupEnabled(uint32 nGroup)
{
	return nGroup < 32 ? g_ObjectGroupEnabled[nGroup] : true;
}

void nr_SetObjectGroupEnabled(uint32 nGroup, bool bEnable)
{
	if (nGroup < 32)
		g_ObjectGroupEnabled[nGroup] = bEnable;
}

void nr_SetAllObjectGroupEnabled()
{
	for (bool &bEnabled : g_ObjectGroupEnabled)
		bEnabled = true;
}

bool nr_AddGlowRenderStyleMapping(const char *, const char *)
{
	return true;
}

bool nr_SetGlowDefaultRenderStyle(const char *)
{
	return true;
}

bool nr_SetNoGlowRenderStyle(const char *)
{
	return true;
}

} // namespace

void rdll_RenderDLLSetup(RenderStruct *pStruct)
{
	g_pNullStruct = pStruct;

	pStruct->Init = nr_Init;
	pStruct->Term = nr_Term;
	pStruct->GetD3DDevice = nr_GetD3DDevice;
	pStruct->BindTexture = nr_BindTexture;
	pStruct->UnbindTexture = nr_UnbindTexture;
	pStruct->QueryDDSupport = nr_QueryDDSupport;
	pStruct->GetTextureDDFormat1 = nr_GetTextureDDFormat1;
	pStruct->GetTextureDDFormat2 = nr_GetTextureDDFormat2;
	pStruct->ConvertTexDataToDD = nr_ConvertTexDataToDD;
	pStruct->DrawPrimSetTexture = nr_DrawPrimSetTexture;
	pStruct->DrawPrimDisableTextures = nr_DrawPrimDisableTextures;
	pStruct->CreateContext = nr_CreateContext;
	pStruct->DeleteContext = nr_DeleteContext;
	pStruct->Clear = nr_Clear;
	pStruct->Start3D = nr_Start3D;
	pStruct->End3D = nr_End3D;
	pStruct->IsIn3D = nr_IsIn3D;
	pStruct->StartOptimized2D = nr_StartOptimized2D;
	pStruct->EndOptimized2D = nr_EndOptimized2D;
	pStruct->SetOptimized2DBlend = nr_SetOptimized2DBlend;
	pStruct->GetOptimized2DBlend = nr_GetOptimized2DBlend;
	pStruct->SetOptimized2DColor = nr_SetOptimized2DColor;
	pStruct->GetOptimized2DColor = nr_GetOptimized2DColor;
	pStruct->IsInOptimized2D = nr_IsInOptimized2D;
	pStruct->OptimizeSurface = nr_OptimizeSurface;
	pStruct->UnoptimizeSurface = nr_UnoptimizeSurface;
	pStruct->RenderScene = nr_RenderScene;
	pStruct->RenderCommand = nr_RenderCommand;
	pStruct->SwapBuffers = nr_SwapBuffers;
	pStruct->GetScreenFormat = nr_GetScreenFormat;
	pStruct->CreateSurface = nr_CreateSurface;
	pStruct->DeleteSurface = nr_DeleteSurface;
	pStruct->GetSurfaceInfo = nr_GetSurfaceInfo;
	pStruct->LockSurface = nr_LockSurface;
	pStruct->UnlockSurface = nr_UnlockSurface;
	pStruct->LockScreen = nr_LockScreen;
	pStruct->UnlockScreen = nr_UnlockScreen;
	pStruct->MakeScreenShot = nr_MakeScreenShot;
	pStruct->MakeCubicEnvMap = nr_MakeCubicEnvMap;
	pStruct->ReadConsoleVariables = nr_ReadConsoleVariables;
	pStruct->GetRenderInfo = nr_GetRenderInfo;
	pStruct->CreateRenderObject = nr_CreateRenderObject;
	pStruct->DestroyRenderObject = nr_DestroyRenderObject;
	pStruct->BlitToScreen = nr_BlitToScreen;
	pStruct->BlitFromScreen = nr_BlitFromScreen;
	pStruct->WarpToScreen = nr_WarpToScreen;
	pStruct->LoadWorldData = nr_LoadWorldData;
	pStruct->SetLightGroupColor = nr_SetLightGroupColor;
	pStruct->SetOccluderEnabled = nr_SetOccluderEnabled;
	pStruct->GetOccluderEnabled = nr_GetOccluderEnabled;
	pStruct->GetTextureEffectVarID = nr_GetTextureEffectVarID;
	pStruct->SetTextureEffectVar = nr_SetTextureEffectVar;
	pStruct->IsObjectGroupEnabled = nr_IsObjectGroupEnabled;
	pStruct->SetObjectGroupEnabled = nr_SetObjectGroupEnabled;
	pStruct->SetAllObjectGroupEnabled = nr_SetAllObjectGroupEnabled;
	pStruct->AddGlowRenderStyleMapping = nr_AddGlowRenderStyleMapping;
	pStruct->SetGlowDefaultRenderStyle = nr_SetGlowDefaultRenderStyle;
	pStruct->SetNoGlowRenderStyle = nr_SetNoGlowRenderStyle;

	nr_SetAllObjectGroupEnabled();
}

RMode *rdll_GetSupportedModes()
{
	static const uint32 kModes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 960}, {1600, 1200}, {1920, 1080}};
	RMode *pHead = NULL;
	for (int i = (int)(sizeof(kModes) / sizeof(kModes[0])) - 1; i >= 0; --i)
	{
		RMode *pMode;
		LT_MEM_TRACK_ALLOC(pMode = new RMode, LT_MEM_TYPE_RENDERER);
		memset(pMode, 0, sizeof(*pMode));
		LTStrCpy(pMode->m_Description, "NullRender", sizeof(pMode->m_Description));
		LTStrCpy(pMode->m_InternalName, "NullRender", sizeof(pMode->m_InternalName));
		pMode->m_Width = kModes[i][0];
		pMode->m_Height = kModes[i][1];
		pMode->m_BitDepth = 32;
		pMode->m_bHWTnL = true;
		pMode->m_pNext = pHead;
		pHead = pMode;
	}
	return pHead;
}

void rdll_FreeModeList(RMode *pModes)
{
	while (pModes)
	{
		RMode *pNext = pModes->m_pNext;
		delete pModes;
		pModes = pNext;
	}
}
