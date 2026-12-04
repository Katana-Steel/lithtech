// Direct3D 9 subset on OpenGL ES 3.0 (WebGL 2 subset).
// The engine renderer calls these classes through CDirect3DDevice9Wrapper.
// Rules for the GL code: ES 3.0 calls only, no buffer mapping, no client arrays,
// no base-vertex draws, no BGRA upload, no texture swizzle.
#pragma once

#include <d3d9.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "d3d9_unsupported.h"

namespace d3dgl
{
bool TraceEnabled();
void Log(const char *pFormat, ...) __attribute__((format(printf, 1, 2)));
// Logs the message the first time that this key is seen.
void LogOnce(const std::string &key, const char *pFormat, ...) __attribute__((format(printf, 2, 3)));
// With LT_DEBUG_GL=1, logs each GL error with the name of the operation.
void CheckGL(const char *pWhere);

double HitchThresholdMs();
double NowMs();
// With LT_DEBUG_GL_HITCH=<ms>, Present logs each frame that takes longer, with the GL work counted below.
struct FrameStats
{
    int nPrograms = 0;
    double fProgramMs = 0;
    int nUploads = 0;
    size_t nUploadBytes = 0;
    double fUploadMs = 0;
    size_t nBufferBytes = 0;
    int nUpDraws = 0;
    int nUpIndexed = 0;
    size_t nUpBytes = 0;
    int nDraws = 0;
    double fDrawMs = 0; // includes the program builds
    double fPresentMs = 0;
};

// Adds the time of its scope to the draw time of the frame.
struct DrawTimer
{
    double fStart = HitchThresholdMs() > 0 ? NowMs() : 0;
    ~DrawTimer();
};
FrameStats &CurrentFrameStats();

struct FormatInfo
{
    bool bCompressed;
    uint32_t nBlockBytes; // bytes per pixel, or bytes per 4x4 block for DXT
    GLenum internalFormat;
    GLenum format;
    GLenum type;
};
// Returns false for formats that the shim cannot store.
bool GetFormatInfo(D3DFORMAT fmt, FormatInfo &info);
bool HasS3TC();
bool HasExtension(const char *pName);
uint32_t RowPitch(D3DFORMAT fmt, uint32_t width);
uint32_t RowCount(D3DFORMAT fmt, uint32_t height);
// Converts D3D pixel rows to the GL layout of GetFormatInfo.
void ConvertToGL(D3DFORMAT fmt, const uint8_t *pSrc, uint32_t srcPitch, uint8_t *pDst, uint32_t width, uint32_t rows);
// Converts RGBA8 rows read from GL to the D3D layout.
void ConvertFromRGBA(D3DFORMAT fmt, const uint8_t *pSrc, uint8_t *pDst, uint32_t dstPitch, uint32_t width, uint32_t rows);

class Device;
class Texture;
class CubeTexture;

// A texture object that SetTexture can bind.
class GLTextureObject
{
public:
    virtual ~GLTextureObject() = default;
    GLuint m_glTex = 0;
    GLenum m_glTarget = GL_TEXTURE_2D;
    UINT m_nLevels = 1;
};

// Storage of a surface: a CPU copy plus, if any, the GL object it uploads to.
class Surface final : public D3D9UnsupportedDirect3DSurface9
{
public:
    enum Kind { kTextureLevel, kCubeFace, kRenderTarget, kDepthStencil, kOffscreen, kBackBuffer };

    // nScale > 1 makes the GL storage nScale times larger than the size that the engine sees (HiDPI back buffer).
    Surface(Device *pDevice, Kind kind, UINT w, UINT h, D3DFORMAT fmt, D3DPOOL pool, DWORD usage, UINT nScale = 1);
    ~Surface() override;

    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_SURFACE; }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC *pDesc) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags) override;
    HRESULT STDMETHODCALLTYPE UnlockRect() override;
    HRESULT STDMETHODCALLTYPE GetContainer(REFIID riid, void **ppContainer) override;
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { return p; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}

    // On a scaled surface, pRect limits the area that the upload changes.
    void Upload(const RECT *pRect = nullptr);
    // Reads the GL pixels of a render target or the back buffer into the CPU copy.
    void ReadBack();
    bool IsRenderable() const { return m_kind == kRenderTarget || m_kind == kBackBuffer || m_bRenderTarget; }

    Device *m_pDevice;
    Kind m_kind;
    UINT m_nWidth, m_nHeight;
    UINT m_nScale = 1;
    GLsizei PixelWidth() const { return (GLsizei)(m_nWidth * m_nScale); }
    GLsizei PixelHeight() const { return (GLsizei)(m_nHeight * m_nScale); }
    D3DFORMAT m_format;
    D3DPOOL m_pool;
    DWORD m_usage;
    std::vector<uint8_t> m_data;
    uint32_t m_nPitch;
    bool m_bLocked = false;
    bool m_bLockReadOnly = false;
    RECT m_lockRect = {};

    // The GL texture and level that this surface uploads to, or a render buffer.
    IUnknown *m_pContainer = nullptr;
    GLuint m_glRenderTex = 0;
    GLenum m_glTexTarget = 0; // GL_TEXTURE_2D or a cube face
    GLint m_nLevel = 0;
    GLuint m_glRenderbuffer = 0;
    bool m_bRenderTarget = false; // a level of a render target texture
    bool m_bOwnTex = false;
    bool m_bHoldsDevice = false;  // a surface that the engine created holds a device reference
};

class Texture final : public D3D9UnsupportedDirect3DTexture9, public GLTextureObject
{
public:
    Texture(Device *pDevice, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool);
    ~Texture() override;
    bool Create();

    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_TEXTURE; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return m_nLevels; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD) override { return 0; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return 0; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { return p; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) override;
    HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT Level, IDirect3DSurface9 **ppSurfaceLevel) override;
    HRESULT STDMETHODCALLTYPE LockRect(UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags) override;
    HRESULT STDMETHODCALLTYPE UnlockRect(UINT Level) override;
    HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *) override { return D3D_OK; }

    Device *m_pDevice;
    UINT m_nWidth, m_nHeight;
    DWORD m_usage;
    D3DFORMAT m_format;
    D3DPOOL m_pool;
    std::vector<Surface *> m_levels;
};

class CubeTexture final : public D3D9UnsupportedDirect3DCubeTexture9, public GLTextureObject
{
public:
    CubeTexture(Device *pDevice, UINT size, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool);
    ~CubeTexture() override;
    bool Create();

    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_CUBETEXTURE; }
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return m_nLevels; }
    DWORD STDMETHODCALLTYPE SetLOD(DWORD) override { return 0; }
    DWORD STDMETHODCALLTYPE GetLOD() override { return 0; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { return p; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) override;
    HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES Face, UINT Level, IDirect3DSurface9 **ppCubeMapSurface) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES Face, UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags) override;
    HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES Face, UINT Level) override;
    HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, const RECT *) override { return D3D_OK; }

    Device *m_pDevice;
    UINT m_nSize;
    DWORD m_usage;
    D3DFORMAT m_format;
    D3DPOOL m_pool;
    std::vector<Surface *> m_faces; // index = level * 6 + face
};

class VertexBuffer final : public D3D9UnsupportedDirect3DVertexBuffer9
{
public:
    VertexBuffer(Device *pDevice, UINT length, DWORD usage, DWORD fvf, D3DPOOL pool);
    ~VertexBuffer() override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VERTEXBUFFER; }
    HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, void **ppbData, DWORD Flags) override;
    HRESULT STDMETHODCALLTYPE Unlock() override;
    HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC *pDesc) override;
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { return p; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}

    Device *m_pDevice;
    DWORD m_usage, m_fvf;
    D3DPOOL m_pool;
    std::vector<uint8_t> m_data;
    GLuint m_glBuffer = 0;
    UINT m_dirtyBegin, m_dirtyEnd;
};

class IndexBuffer final : public D3D9UnsupportedDirect3DIndexBuffer9
{
public:
    IndexBuffer(Device *pDevice, UINT length, DWORD usage, D3DFORMAT fmt, D3DPOOL pool);
    ~IndexBuffer() override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_INDEXBUFFER; }
    HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, void **ppbData, DWORD Flags) override;
    HRESULT STDMETHODCALLTYPE Unlock() override;
    HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC *pDesc) override;
    DWORD STDMETHODCALLTYPE SetPriority(DWORD p) override { return p; }
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}

    Device *m_pDevice;
    DWORD m_usage;
    D3DFORMAT m_format;
    D3DPOOL m_pool;
    std::vector<uint8_t> m_data;
    GLuint m_glBuffer = 0;
    UINT m_dirtyBegin, m_dirtyEnd;
};

class Query final : public D3D9UnsupportedDirect3DQuery9
{
public:
    Query(Device *pDevice, D3DQUERYTYPE type);
    ~Query() override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    D3DQUERYTYPE STDMETHODCALLTYPE GetType() override { return m_type; }
    DWORD STDMETHODCALLTYPE GetDataSize() override { return sizeof(BOOL); }
    HRESULT STDMETHODCALLTYPE Issue(DWORD) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetData(void *pData, DWORD dwSize, DWORD) override;

    Device *m_pDevice;
    D3DQUERYTYPE m_type;
};

// Vertex layout read from an FVF code.
struct VertexLayout
{
    DWORD fvf = 0;
    UINT stride = 0;
    int posComponents = 3; // 3 for XYZ, 4 for XYZRHW and XYZW
    bool bRHW = false;
    int numWeights = 0;    // blend weights after the position
    bool bLastBetaUByte4 = false;
    int offWeights = -1, offNormal = -1, offDiffuse = -1, offSpecular = -1, offPSize = -1;
    int numTex = 0;
    int texSize[8] = {};
    int offTex[8] = {};
};
bool ParseFVF(DWORD fvf, VertexLayout &layout);

// A pixel shader 1.x translated to GLSL. The body uses r0, r1, t0 to t3, c0 to c7, vDiffuse and vSpecular,
// and calls PsSample<n>() and PsCoord<n>(), which the program generator defines.
struct PSTranslation
{
    bool bOk = false;
    std::string error;
    std::string body;
    DWORD version = 0;
    size_t tokens = 0;
    uint32_t hash = 0;
    uint32_t samplerMask = 0, coordMask = 0, constMask = 0, defMask = 0;
};
bool TranslatePixelShader(const DWORD *pCode, PSTranslation &out);
// Returns the translation of a shader that TranslatePixelShader accepted, or null.
const PSTranslation *FindPixelShader(uint32_t hash);

// The fixed-function state that selects one generated GL program.
struct FFPKey
{
    uint32_t psHash;      // pixel shader, 0 = fixed-function texture stages
    // Vertex part
    uint8_t bRHW, numWeights, bNormal, bDiffuse, bSpecular, numTex;
    uint8_t texSize[8];
    uint8_t bLighting, bLocalViewer, bNormalize, bColorVertex, bSpecularEnable;
    uint8_t diffuseSrc, ambientSrc, specularSrc, emissiveSrc;
    uint8_t lightType[8]; // 0 = off
    uint8_t vertexBlend;  // number of matrices for D3DRS_VERTEXBLEND, 0 = off
    uint8_t fogMode;      // 0 = off, 1..3 = D3DFOG_EXP, EXP2, LINEAR
    uint8_t bFogTable;    // fog on depth in the fragment shader
    uint8_t bFogRange;
    uint8_t texCoordIndex[8];
    uint8_t texGen[8];    // D3DTSS_TCI_* >> 16
    uint8_t texTransform[8]; // D3DTSS_TEXTURETRANSFORMFLAGS
    // Fragment part
    uint8_t numStages;
    uint8_t colorOp[8], colorArg0[8], colorArg1[8], colorArg2[8];
    uint8_t alphaOp[8], alphaArg0[8], alphaArg1[8], alphaArg2[8];
    uint8_t resultArg[8];
    uint8_t texType[8];   // 0 = none, 1 = 2D, 2 = cube
    uint8_t alphaFunc;    // D3DCMP_*, 0 = test off
    uint8_t shadeFlat;

    bool operator==(const FFPKey &o) const;
};
struct FFPKeyHash { size_t operator()(const FFPKey &k) const; };

struct FFPProgram
{
    GLuint program = 0;
    bool bReady = false; // false while the link can still run on an ANGLE worker
    GLint uWorldView[4], uProj, uViewport, uHalfPixel, uTexMatrix[8], uSampler[8];
    GLint uTFactor, uAlphaRef, uFogColor, uFogParams, uTexStageConst[8];
    GLint uGlobalAmbient, uMatDiffuse, uMatAmbient, uMatSpecular, uMatEmissive, uMatPower;
    GLint uLightDiffuse[8], uLightSpecular[8], uLightAmbient[8], uLightPos[8], uLightDir[8], uLightAtt[8], uLightSpot[8];
    GLint uBumpMat[8], uBumpLum[8];
    GLint uLodBias[8];
    GLint uPSConst[8];
    GLint uInvViewport;

    // The last value of each uniform location, so a draw sends only the uniforms that change.
    std::vector<float> cache;
    std::vector<uint8_t> cacheCount;
    bool Unchanged(GLint loc, const float *v, int n);
};

// Generates and caches GL programs for FFP keys.
// The cache writes each new key to a list file. At the next start, Warm starts the build of the
// programs in the list, so the first draw that needs one does not wait for the shader compiler.
class FFPCache
{
public:
    ~FFPCache();
    FFPProgram *Get(const FFPKey &key);
    void Clear();
    void Warm();
private:
    FFPProgram *Start(const FFPKey &key);
    bool Finish(FFPProgram *p, const FFPKey &key);
    void OpenKeyList(std::vector<FFPKey> &keys);
    void Remember(const FFPKey &key);
    std::unordered_map<FFPKey, FFPProgram *, FFPKeyHash> m_programs;
    FILE *m_pKeyList = nullptr;
};

class PixelShader final : public D3D9UnsupportedDirect3DPixelShader9
{
public:
    PixelShader(Device *pDevice, const PSTranslation &t, const DWORD *pCode);
    ~PixelShader() override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override;
    HRESULT STDMETHODCALLTYPE GetFunction(void *pData, UINT *pSizeOfData) override;

    Device *m_pDevice;
    PSTranslation m_translation;
    std::vector<DWORD> m_code;
};

class Direct3D9 final : public D3D9UnsupportedDirect3D9
{
public:
    UINT STDMETHODCALLTYPE GetAdapterCount() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT Adapter, DWORD Flags, D3DADAPTER_IDENTIFIER9 *pIdentifier) override;
    UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT Adapter, D3DFORMAT Format) override;
    HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT Adapter, D3DFORMAT Format, UINT Mode, D3DDISPLAYMODE *pMode) override;
    HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT Adapter, D3DDISPLAYMODE *pMode) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT AdapterFormat, D3DFORMAT BackBufferFormat, BOOL bWindowed) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT AdapterFormat, DWORD Usage, D3DRESOURCETYPE RType, D3DFORMAT CheckFormat) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT SurfaceFormat, BOOL Windowed, D3DMULTISAMPLE_TYPE MultiSampleType, DWORD *pQualityLevels) override;
    HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT Adapter, D3DDEVTYPE DeviceType, D3DFORMAT AdapterFormat, D3DFORMAT RenderTargetFormat, D3DFORMAT DepthStencilFormat) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT Adapter, D3DDEVTYPE DeviceType, D3DCAPS9 *pCaps) override;
    HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT) override { return nullptr; }
    HRESULT STDMETHODCALLTYPE CreateDevice(UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, IDirect3DDevice9 **ppReturnedDeviceInterface) override;
};

void FillCaps(D3DCAPS9 &caps);

} // namespace d3dgl

namespace d3dgl
{
class Device final : public D3D9UnsupportedDirect3DDevice9
{
public:
    Device(Direct3D9 *pD3D, void *pWindow, const D3DPRESENT_PARAMETERS &pp, DWORD behavior);
    ~Device() override;
    bool Init();

    // IDirect3DDevice9
    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return D3D_OK; }
    UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 1024u << 20; }
    HRESULT STDMETHODCALLTYPE EvictManagedResources() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9 **ppD3D9) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9 *pCaps) override;
    HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT iSwapChain, D3DDISPLAYMODE *pMode) override;
    HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) override;
    void STDMETHODCALLTYPE SetCursorPosition(int, int, DWORD) override {}
    BOOL STDMETHODCALLTYPE ShowCursor(BOOL) override { return FALSE; }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *pPresentationParameters) override;
    HRESULT STDMETHODCALLTYPE Present(const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion) override;
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT iSwapChain, UINT iBackBuffer, D3DBACKBUFFER_TYPE Type, IDirect3DSurface9 **ppBackBuffer) override;
    HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT, D3DRASTER_STATUS *pRasterStatus) override;
    void STDMETHODCALLTYPE SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP *) override;
    void STDMETHODCALLTYPE GetGammaRamp(UINT, D3DGAMMARAMP *pRamp) override;
    HRESULT STDMETHODCALLTYPE CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture9 **ppTexture, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DCubeTexture9 **ppCubeTexture, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer9 **ppVertexBuffer, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DIndexBuffer9 **ppIndexBuffer, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Lockable, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Discard, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9 *pSourceSurface, const RECT *pSourceRect, IDirect3DSurface9 *pDestinationSurface, const POINT *pDestPoint) override;
    HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9 *pSourceTexture, IDirect3DBaseTexture9 *pDestinationTexture) override;
    HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9 *pRenderTarget, IDirect3DSurface9 *pDestSurface) override;
    HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9 *pSourceSurface, const RECT *pSourceRect, IDirect3DSurface9 *pDestSurface, const RECT *pDestRect, D3DTEXTUREFILTERTYPE Filter) override;
    HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9 *pSurface, const RECT *pRect, D3DCOLOR color) override;
    HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DPOOL Pool, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override;
    HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD RenderTargetIndex, IDirect3DSurface9 *pRenderTarget) override;
    HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD RenderTargetIndex, IDirect3DSurface9 **ppRenderTarget) override;
    HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9 *pNewZStencil) override;
    HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9 **ppZStencilSurface) override;
    HRESULT STDMETHODCALLTYPE BeginScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE EndScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE Clear(DWORD Count, const D3DRECT *pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil) override;
    HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMatrix) override;
    HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX *pMatrix) override;
    HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMatrix) override;
    HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9 *pViewport) override;
    HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9 *pViewport) override;
    HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9 *pMaterial) override;
    HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9 *pMaterial) override;
    HRESULT STDMETHODCALLTYPE SetLight(DWORD Index, const D3DLIGHT9 *pLight) override;
    HRESULT STDMETHODCALLTYPE GetLight(DWORD Index, D3DLIGHT9 *pLight) override;
    HRESULT STDMETHODCALLTYPE LightEnable(DWORD Index, BOOL Enable) override;
    HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Index, BOOL *pEnable) override;
    HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD Index, const float *pPlane) override;
    HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Index, float *pPlane) override;
    HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE State, DWORD Value) override;
    HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE State, DWORD *pValue) override;
    HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS9 *) override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetTexture(DWORD Stage, IDirect3DBaseTexture9 **ppTexture) override;
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD Stage, IDirect3DBaseTexture9 *pTexture) override;
    HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD *pValue) override;
    HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value) override;
    HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD *pValue) override;
    HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD Value) override;
    HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *pNumPasses) override;
    HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT *pRect) override;
    HRESULT STDMETHODCALLTYPE GetScissorRect(RECT *pRect) override;
    HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL bSoftware) override { m_bSWVP = bSoftware; return D3D_OK; }
    BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { return m_bSWVP; }
    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE PrimitiveType, UINT StartVertex, UINT PrimitiveCount) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT BaseVertexIndex, UINT MinVertexIndex, UINT NumVertices, UINT startIndex, UINT primCount) override;
    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT PrimitiveCount, const void *pVertexStreamZeroData, UINT VertexStreamZeroStride) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT MinVertexIndex, UINT NumVertices, UINT PrimitiveCount, const void *pIndexData, D3DFORMAT IndexDataFormat, const void *pVertexStreamZeroData, UINT VertexStreamZeroStride) override;
    HRESULT STDMETHODCALLTYPE SetFVF(DWORD FVF) override { m_fvf = FVF; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetFVF(DWORD *pFVF) override { *pFVF = m_fvf; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9 *pShader) override;
    HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9 **ppShader) override { *ppShader = nullptr; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *pFunction, IDirect3DPixelShader9 **ppShader) override;
    HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9 *pShader) override;
    HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9 **ppShader) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT StartRegister, const float *pConstantData, UINT Vector4fCount) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT StartRegister, float *pConstantData, UINT Vector4fCount) override;
    HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9 *pDecl) override;
    HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9 **ppDecl) override { *ppDecl = nullptr; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer9 *pStreamData, UINT OffsetInBytes, UINT Stride) override;
    HRESULT STDMETHODCALLTYPE GetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer9 **ppStreamData, UINT *pOffsetInBytes, UINT *pStride) override;
    HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9 *pIndexData) override;
    HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9 **ppIndexData) override;
    HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE Type, IDirect3DQuery9 **ppQuery) override;

    // Shim internals
    void MakeCurrent();
    GLuint FramebufferFor(Surface *pColor, Surface *pDepth);
    void BindFramebufferFor(Surface *pColor);
    // Binds the current render target again after a read or a copy.
    void RestoreRenderTarget() { if (m_pRenderTarget) ApplyRenderTarget(); m_bFixedStateDirty = true; }
    // Copies a scaled surface down to its engine size and binds that copy to GL_FRAMEBUFFER.
    void BindScaledCopyFor(Surface *pSurface);
    // Uploads engine-size RGBA pixels into the rect of a scaled surface. The rest keeps its pixels.
    void UploadScaled(Surface *pSurface, const uint8_t *pRGBA, const RECT &rect);
    GLint ToPixels(LONG v) const { return (GLint)v * (GLint)(m_pRenderTarget ? m_pRenderTarget->m_nScale : 1); }
    void ForgetSurface(Surface *pSurface);
    void ForgetTexture(GLTextureObject *pTexture);
    void UnbindBuffer(VertexBuffer *pVB, IndexBuffer *pIB);
    // A write to the back buffer texture outside a draw: the next draw copies it to the multisampled buffer.
    void BackBufferWritten(Surface *pSurface) { if (m_msFBO && pSurface == m_pBackBuffer) m_bMSStale = true; }

private:
    void SetDefaultStates();
    bool CreateBackBuffer();
    void DestroyBackBuffer();
    void ApplyRenderTarget();
    // SetRenderTarget and SetDepthStencilSurface bind the pair at the next Clear or draw. Between the two
    // calls the pair can have two sizes, which WebGL 2 calls incomplete.
    void BindDirtyRenderTarget() { if (m_bRenderTargetDirty) ApplyRenderTarget(); }
    void ApplyFixedState();
    void ApplySwapInterval();
    bool CreateGammaPass();
    void PresentWithGamma(int x, int y, int dw, int dh);
    void ApplySamplers(const FFPKey &key);
    bool BuildKey(const VertexLayout &layout, FFPKey &key);
    void SetUniforms(FFPProgram *pProg, const FFPKey &key);
    bool PrepareDraw(const VertexLayout &layout, GLuint vbo, size_t vboOffset);
    // Each user-pointer draw gets its own buffer from the pool of its frame. A pool is used again
    // kUpPoolFrames frames later, when the GPU no longer reads it.
    static constexpr int kUpPoolFrames = 4;
    struct UpPool
    {
        std::vector<GLuint> buffers;
        std::vector<size_t> capacities;
        size_t next = 0;
    };
    GLuint UploadToPool(const void *pData, size_t size);
    // Returns the buffer that holds the vertices, and their offset in base.
    GLuint UploadUpVertices(const void *pData, size_t size, size_t &base);
    void LogUnsupportedState(D3DRENDERSTATETYPE State, DWORD Value);

    Direct3D9 *m_pD3D;
    void *m_pWindow;
    void *m_glContext = nullptr;
    D3DPRESENT_PARAMETERS m_pp;
    DWORD m_behavior;
    BOOL m_bSWVP = FALSE;

    DWORD m_rs[256];
    DWORD m_tss[8][33];
    DWORD m_samp[16][14];
    GLTextureObject *m_texObj[8] = {};
    IDirect3DBaseTexture9 *m_tex[8] = {};
    D3DMATRIX m_world[4], m_view, m_proj, m_texMat[8];
    D3DVIEWPORT9 m_viewport;
    RECT m_scissor;
    D3DMATERIAL9 m_material;
    std::vector<D3DLIGHT9> m_lights;
    std::vector<bool> m_lightOn;
    float m_clipPlanes[6][4] = {};
    DWORD m_fvf = 0;
    PixelShader *m_pPixelShader = nullptr;
    float m_psConst[32][4] = {};
    VertexBuffer *m_pStream = nullptr;
    UINT m_streamOffset = 0, m_streamStride = 0;
    IndexBuffer *m_pIndices = nullptr;

    Surface *m_pBackBuffer = nullptr;
    Surface *m_pAutoDepth = nullptr;
    Surface *m_pRenderTarget = nullptr;
    Surface *m_pDepthStencil = nullptr;
    std::map<std::pair<Surface *, Surface *>, GLuint> m_fbos;
    bool m_bFixedStateDirty = true;
    bool m_bRenderTargetDirty = false;

    GLuint m_vao = 0;
    GLuint m_upVBO = 0, m_upIBO = 0;
    UpPool m_upPools[kUpPoolFrames];
    GLuint m_samplers[8] = {};
    // State caches. Code that changes this GL state outside the draw path must reset the cache.
    GLuint m_curProgram = 0;
    uint32_t m_attribMask = 0;
    GLuint m_boundSampler[8] = {};
    struct SamplerState { GLenum minf = 0, magf = 0, wrapS = 0, wrapT = 0, wrapR = 0; float minLod = -1.0f, aniso = 0.0f; } m_samplerState[8];
    float m_fMaxAnisotropy = 0.0f; // 0 without EXT_texture_filter_anisotropic
    FFPCache m_ffp;
    uint64_t m_nFrame = 0;
    double m_fLastPresentMs = 0;
    void LogHitch();

    // Gamma ramp: Present draws the back buffer through a 256x1 lookup texture if the ramp is not the identity.
    D3DGAMMARAMP m_gammaRamp;
    bool m_bGammaIdentity = true;
    bool m_bGammaPassFailed = false;
    GLuint m_gammaProg = 0, m_gammaVAO = 0, m_gammaLUT = 0;
    UINT m_nHiDPIScale = 0;  // 0 until the first back buffer measures it
    GLuint m_scaledCopyTex = 0, m_scaledCopyFBO = 0;
    UINT m_scaledCopyW = 0, m_scaledCopyH = 0;
    void ScaledCopyTarget(UINT w, UINT h);

    // MSAA: with a MultiSampleType of 2 or more, draws to the back buffer go to multisampled render buffers.
    // A read of the back buffer texture resolves them first (FramebufferFor).
    GLsizei m_nSamples = 0;
    GLuint m_msColorRB = 0, m_msDepthRB = 0, m_msFBO = 0, m_msFBONoDepth = 0;
    bool m_bMSDirty = false; // the multisampled buffer has draws that the texture lacks
    bool m_bMSStale = false; // the texture has writes that the multisampled buffer lacks
    GLuint m_msCopyProg = 0, m_msCopyVAO = 0;
    bool CreateMultisampleBuffers();
    void DestroyMultisampleBuffers();
    void ResolveMultisample();
    void CopyBackBufferToMultisample();
#ifdef __EMSCRIPTEN__
    GLuint m_stretchProg = 0, m_stretchVAO = 0;
    GLint m_stretchRectLoc = -1;
    bool StretchByDraw(Surface *pSrc, const RECT &s, Surface *pDst, const RECT &d, GLenum filter);
#endif
    GLuint FramebufferForPair(Surface *pColor, Surface *pDepth);
    void MarkDraw() { if (m_msFBO && m_pRenderTarget == m_pBackBuffer) m_bMSDirty = true; }
};

GLTextureObject *AsGLTexture(IDirect3DBaseTexture9 *pTexture);
Surface *AsSurface(IDirect3DSurface9 *pSurface);
} // namespace d3dgl
