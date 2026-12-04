#include "d3d9_gles.h"
#include "d3d9_gles_platform.h"

#ifndef __EMSCRIPTEN__
#include <SDL.h>
#endif
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <set>
#include <string>

void d3dgl_Unsupported(const char *pName)
{
    d3dgl::LogOnce(pName, "unsupported method %s", pName);
}

namespace d3dgl
{
bool TraceEnabled()
{
    static const bool s_bTrace = [] {
        const char *p = getenv("LT_DEBUG_GL");
        return p && *p && strcmp(p, "0") != 0;
    }();
    return s_bTrace;
}

double HitchThresholdMs()
{
    static const double s_fMs = [] {
        const char *p = getenv("LT_DEBUG_GL_HITCH");
        return p ? atof(p) : 0.0;
    }();
    return s_fMs;
}

double NowMs()
{
    return platform::NowMs();
}

FrameStats &CurrentFrameStats()
{
    static FrameStats s_stats;
    return s_stats;
}

DrawTimer::~DrawTimer()
{
    if (fStart <= 0)
        return;
    FrameStats &stats = CurrentFrameStats();
    ++stats.nDraws;
    stats.fDrawMs += NowMs() - fStart;
}

void Log(const char *pFormat, ...)
{
    va_list args;
    va_start(args, pFormat);
    fputs("d3dgl: ", stderr);
    vfprintf(stderr, pFormat, args);
    fputc('\n', stderr);
    va_end(args);
}

void LogOnce(const std::string &key, const char *pFormat, ...)
{
    static std::mutex s_mutex;
    static std::set<std::string> s_seen;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_seen.insert(key).second)
            return;
    }
    va_list args;
    va_start(args, pFormat);
    fputs("d3dgl: ", stderr);
    vfprintf(stderr, pFormat, args);
    fputc('\n', stderr);
    va_end(args);
}

void CheckGL(const char *pWhere)
{
    if (!TraceEnabled())
        return;
    for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError())
        Log("GL error 0x%04x in %s", err, pWhere);
}

bool HasExtension(const char *pName)
{
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; ++i)
        if (!strcmp((const char *)glGetStringi(GL_EXTENSIONS, i), pName))
            return true;
    return false;
}

bool HasS3TC()
{
    static int s_nHas = -1;
    if (s_nHas < 0)
    {
        bool dxt1 = false, dxt3 = false, dxt5 = false;
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; ++i)
        {
            const char *e = (const char *)glGetStringi(GL_EXTENSIONS, i);
            // WebGL names the extension WEBGL_compressed_texture_s3tc; Emscripten adds "GL_".
            if (!strcmp(e, "GL_EXT_texture_compression_s3tc") || !strcmp(e, "GL_WEBGL_compressed_texture_s3tc"))
                dxt1 = dxt3 = dxt5 = true;
            if (!strcmp(e, "GL_EXT_texture_compression_dxt1"))
                dxt1 = true;
            if (!strcmp(e, "GL_ANGLE_texture_compression_dxt3"))
                dxt3 = true;
            if (!strcmp(e, "GL_ANGLE_texture_compression_dxt5"))
                dxt5 = true;
        }
        s_nHas = dxt1 && dxt3 && dxt5;
        if (!s_nHas)
            Log("no S3TC extension: the engine decodes DXT textures on the CPU");
    }
    return s_nHas != 0;
}

bool GetFormatInfo(D3DFORMAT fmt, FormatInfo &info)
{
    switch (fmt)
    {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
    case D3DFMT_A8B8G8R8:
    case D3DFMT_X8B8G8R8:
    case D3DFMT_A1R5G5B5:
    case D3DFMT_X1R5G5B5:
    case D3DFMT_A4R4G4B4:
    case D3DFMT_X4R4G4B4:
    case D3DFMT_A8:
    case D3DFMT_L8:
    case D3DFMT_A8L8:
        info = {false, 4, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
        info.nBlockBytes = (fmt == D3DFMT_A8 || fmt == D3DFMT_L8) ? 1 : (fmt == D3DFMT_A8L8 || fmt == D3DFMT_A1R5G5B5 || fmt == D3DFMT_X1R5G5B5 || fmt == D3DFMT_A4R4G4B4 || fmt == D3DFMT_X4R4G4B4) ? 2 : 4;
        return true;
    case D3DFMT_R5G6B5:
        info = {false, 2, GL_RGB565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5};
        return true;
    // Bump maps: U and V are signed. The L of X8L8V8U8 is unsigned, so Surface::Upload converts it to floats, as DXVK does.
    case D3DFMT_V8U8:
        info = {false, 2, GL_RG8_SNORM, GL_RG, GL_BYTE};
        return true;
    case D3DFMT_Q8W8V8U8:
        info = {false, 4, GL_RGBA8_SNORM, GL_RGBA, GL_BYTE};
        return true;
    case D3DFMT_X8L8V8U8:
        info = {false, 4, GL_RGBA16F, GL_RGBA, GL_FLOAT};
        return true;
    case D3DFMT_DXT1:
        info = {true, 8, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0, 0};
        return HasS3TC();
    case D3DFMT_DXT2:
    case D3DFMT_DXT3:
        info = {true, 16, GL_COMPRESSED_RGBA_S3TC_DXT3_ANGLE, 0, 0};
        return HasS3TC();
    case D3DFMT_DXT4:
    case D3DFMT_DXT5:
        info = {true, 16, GL_COMPRESSED_RGBA_S3TC_DXT5_ANGLE, 0, 0};
        return HasS3TC();
    case D3DFMT_D24S8:
    case D3DFMT_D24X8:
    case D3DFMT_D16:
    case D3DFMT_D32:
    case D3DFMT_D24X4S4:
    case D3DFMT_D15S1:
        info = {false, 4, GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8};
        return true;
    default:
        return false;
    }
}

static bool IsDXT(D3DFORMAT fmt)
{
    return fmt == D3DFMT_DXT1 || fmt == D3DFMT_DXT2 || fmt == D3DFMT_DXT3 || fmt == D3DFMT_DXT4 || fmt == D3DFMT_DXT5;
}

uint32_t RowPitch(D3DFORMAT fmt, uint32_t width)
{
    FormatInfo info;
    if (!GetFormatInfo(fmt, info))
        info.nBlockBytes = 4;
    if (IsDXT(fmt))
        return ((width + 3) / 4) * (fmt == D3DFMT_DXT1 ? 8 : 16);
    return width * info.nBlockBytes;
}

uint32_t RowCount(D3DFORMAT fmt, uint32_t height)
{
    return IsDXT(fmt) ? (height + 3) / 4 : height;
}

static inline uint8_t Expand5(uint32_t v) { return (uint8_t)((v << 3) | (v >> 2)); }
static inline uint8_t Expand4(uint32_t v) { return (uint8_t)((v << 4) | v); }

void ConvertToGL(D3DFORMAT fmt, const uint8_t *pSrc, uint32_t srcPitch, uint8_t *pDst, uint32_t width, uint32_t rows)
{
    FormatInfo info;
    GetFormatInfo(fmt, info);
    if (info.bCompressed || fmt == D3DFMT_R5G6B5)
    {
        uint32_t bytes = RowPitch(fmt, width);
        for (uint32_t y = 0; y < rows; ++y)
            memcpy(pDst + y * bytes, pSrc + y * srcPitch, bytes);
        return;
    }
    for (uint32_t y = 0; y < rows; ++y)
    {
        const uint8_t *s = pSrc + y * srcPitch;
        uint8_t *d = pDst + y * width * 4;
        for (uint32_t x = 0; x < width; ++x, d += 4)
        {
            switch (fmt)
            {
            case D3DFMT_A8R8G8B8:
            case D3DFMT_X8R8G8B8:
                d[0] = s[x * 4 + 2]; d[1] = s[x * 4 + 1]; d[2] = s[x * 4 + 0];
                d[3] = fmt == D3DFMT_X8R8G8B8 ? 255 : s[x * 4 + 3];
                break;
            case D3DFMT_A8B8G8R8:
            case D3DFMT_X8B8G8R8:
                memcpy(d, s + x * 4, 4);
                if (fmt == D3DFMT_X8B8G8R8)
                    d[3] = 255;
                break;
            case D3DFMT_A1R5G5B5:
            case D3DFMT_X1R5G5B5:
            {
                uint32_t v = s[x * 2] | (s[x * 2 + 1] << 8);
                d[0] = Expand5((v >> 10) & 31); d[1] = Expand5((v >> 5) & 31); d[2] = Expand5(v & 31);
                d[3] = (fmt == D3DFMT_X1R5G5B5 || (v & 0x8000)) ? 255 : 0;
                break;
            }
            case D3DFMT_A4R4G4B4:
            case D3DFMT_X4R4G4B4:
            {
                uint32_t v = s[x * 2] | (s[x * 2 + 1] << 8);
                d[0] = Expand4((v >> 8) & 15); d[1] = Expand4((v >> 4) & 15); d[2] = Expand4(v & 15);
                d[3] = fmt == D3DFMT_X4R4G4B4 ? 255 : Expand4(v >> 12);
                break;
            }
            case D3DFMT_A8:
                d[0] = d[1] = d[2] = 0; d[3] = s[x];
                break;
            case D3DFMT_L8:
                d[0] = d[1] = d[2] = s[x]; d[3] = 255;
                break;
            case D3DFMT_A8L8:
                d[0] = d[1] = d[2] = s[x * 2]; d[3] = s[x * 2 + 1];
                break;
            default:
                d[0] = d[1] = d[2] = d[3] = 255;
                break;
            }
        }
    }
}

void ConvertFromRGBA(D3DFORMAT fmt, const uint8_t *pSrc, uint8_t *pDst, uint32_t dstPitch, uint32_t width, uint32_t rows)
{
    for (uint32_t y = 0; y < rows; ++y)
    {
        const uint8_t *s = pSrc + y * width * 4;
        uint8_t *d = pDst + y * dstPitch;
        for (uint32_t x = 0; x < width; ++x, s += 4)
        {
            switch (fmt)
            {
            case D3DFMT_A8R8G8B8:
            case D3DFMT_X8R8G8B8:
                d[x * 4 + 0] = s[2]; d[x * 4 + 1] = s[1]; d[x * 4 + 2] = s[0]; d[x * 4 + 3] = s[3];
                break;
            case D3DFMT_R5G6B5:
            {
                uint16_t v = (uint16_t)(((s[0] >> 3) << 11) | ((s[1] >> 2) << 5) | (s[2] >> 3));
                memcpy(d + x * 2, &v, 2);
                break;
            }
            case D3DFMT_A1R5G5B5:
            case D3DFMT_X1R5G5B5:
            {
                uint16_t v = (uint16_t)(((s[3] >> 7) << 15) | ((s[0] >> 3) << 10) | ((s[1] >> 3) << 5) | (s[2] >> 3));
                memcpy(d + x * 2, &v, 2);
                break;
            }
            default:
                LogOnce("readback" + std::to_string(fmt), "no read back to D3D format %d", fmt);
                return;
            }
        }
    }
}

bool ParseFVF(DWORD fvf, VertexLayout &l)
{
    l = VertexLayout();
    l.fvf = fvf;
    UINT off = 0;
    switch (fvf & D3DFVF_POSITION_MASK)
    {
    case D3DFVF_XYZ: l.posComponents = 3; break;
    case D3DFVF_XYZRHW: l.posComponents = 4; l.bRHW = true; break;
    case D3DFVF_XYZW: l.posComponents = 4; break;
    case D3DFVF_XYZB1: l.numWeights = 1; break;
    case D3DFVF_XYZB2: l.numWeights = 2; break;
    case D3DFVF_XYZB3: l.numWeights = 3; break;
    case D3DFVF_XYZB4: l.numWeights = 4; break;
    case D3DFVF_XYZB5: l.numWeights = 5; break;
    default:
        LogOnce("fvfpos" + std::to_string(fvf & D3DFVF_POSITION_MASK), "unsupported FVF position type 0x%x", (unsigned)(fvf & D3DFVF_POSITION_MASK));
        return false;
    }
    off = l.posComponents * 4;
    if (l.numWeights)
    {
        l.bLastBetaUByte4 = (fvf & D3DFVF_LASTBETA_UBYTE4) != 0;
        if (l.bLastBetaUByte4 || (fvf & D3DFVF_LASTBETA_D3DCOLOR))
            LogOnce("fvfbeta", "unsupported indexed vertex blend in FVF 0x%x: the matrix indices are ignored", (unsigned)fvf);
        l.offWeights = off;
        off += l.numWeights * 4;
    }
    if (fvf & D3DFVF_NORMAL) { l.offNormal = off; off += 12; }
    if (fvf & D3DFVF_PSIZE) { l.offPSize = off; off += 4; }
    if (fvf & D3DFVF_DIFFUSE) { l.offDiffuse = off; off += 4; }
    if (fvf & D3DFVF_SPECULAR) { l.offSpecular = off; off += 4; }
    l.numTex = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    if (l.numTex > 8)
        return false;
    for (int i = 0; i < l.numTex; ++i)
    {
        static const int s_sizes[4] = {2, 3, 4, 1};
        l.texSize[i] = s_sizes[(fvf >> (16 + i * 2)) & 3];
        l.offTex[i] = off;
        off += l.texSize[i] * 4;
    }
    l.stride = off;
    return true;
}

// The window modes that the engine can pick. The window is resizable by mode only.
static const struct { UINT w, h; } s_modes[] = {
    {640, 480}, {800, 600}, {1024, 768}, {1152, 864}, {1280, 720}, {1280, 800}, {1280, 960},
    {1280, 1024}, {1366, 768}, {1440, 900}, {1600, 900}, {1600, 1200}, {1680, 1050},
    {1920, 1080}, {1920, 1200}, {2560, 1440}, {2560, 1600},
};

HRESULT Direct3D9::GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER9 *pId)
{
    memset(pId, 0, sizeof(*pId));
    snprintf(pId->Driver, sizeof(pId->Driver), "d3d9-gles");
    snprintf(pId->Description, sizeof(pId->Description), "Direct3D 9 on OpenGL ES 3");
    snprintf(pId->DeviceName, sizeof(pId->DeviceName), "display0");
    pId->VendorId = 0x106b;
    pId->DeviceId = 0x0001;
    return D3D_OK;
}

static bool IsDisplayFormat(D3DFORMAT f) { return f == D3DFMT_X8R8G8B8 || f == D3DFMT_A8R8G8B8; }

UINT Direct3D9::GetAdapterModeCount(UINT, D3DFORMAT Format)
{
    return Format == D3DFMT_X8R8G8B8 ? (UINT)(sizeof(s_modes) / sizeof(s_modes[0])) : 0;
}

HRESULT Direct3D9::EnumAdapterModes(UINT, D3DFORMAT Format, UINT Mode, D3DDISPLAYMODE *pMode)
{
    if (Format != D3DFMT_X8R8G8B8 || Mode >= sizeof(s_modes) / sizeof(s_modes[0]))
        return D3DERR_INVALIDCALL;
    pMode->Width = s_modes[Mode].w;
    pMode->Height = s_modes[Mode].h;
    pMode->RefreshRate = 60;
    pMode->Format = D3DFMT_X8R8G8B8;
    return D3D_OK;
}

HRESULT Direct3D9::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE *pMode)
{
    int w = 1920, h = 1080, hz = 60;
    if (!platform::GetDesktopMode(w, h, hz))
        LogOnce("desktopmode", "no desktop display mode, reporting %dx%d at %d Hz", w, h, hz);
    pMode->Width = w;
    pMode->Height = h;
    pMode->RefreshRate = hz;
    pMode->Format = D3DFMT_X8R8G8B8;
    return D3D_OK;
}

HRESULT Direct3D9::CheckDeviceType(UINT, D3DDEVTYPE DevType, D3DFORMAT AdapterFormat, D3DFORMAT BackBufferFormat, BOOL)
{
    if (DevType != D3DDEVTYPE_HAL || !IsDisplayFormat(AdapterFormat))
        return D3DERR_NOTAVAILABLE;
    return (BackBufferFormat == D3DFMT_UNKNOWN || IsDisplayFormat(BackBufferFormat)) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD Usage, D3DRESOURCETYPE RType, D3DFORMAT CheckFormat)
{
    bool bDepth = CheckFormat == D3DFMT_D24S8 || CheckFormat == D3DFMT_D24X8 || CheckFormat == D3DFMT_D16;
    if (Usage & D3DUSAGE_DEPTHSTENCIL)
        return bDepth ? D3D_OK : D3DERR_NOTAVAILABLE;
    if (bDepth)
        return D3DERR_NOTAVAILABLE;
    if (Usage & D3DUSAGE_RENDERTARGET)
        return IsDisplayFormat(CheckFormat) ? D3D_OK : D3DERR_NOTAVAILABLE;
    if (RType == D3DRTYPE_VOLUMETEXTURE)
        return D3DERR_NOTAVAILABLE;
    if (CheckFormat == D3DFMT_DXT1 || CheckFormat == D3DFMT_DXT3 || CheckFormat == D3DFMT_DXT5)
    {
        // The answer needs a GL context. Before the device exists, ANGLE has all three.
        if (!platform::HasCurrentContext())
            return D3D_OK;
        return HasS3TC() ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    FormatInfo info;
    return GetFormatInfo(CheckFormat, info) && !IsDXT(CheckFormat) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE MultiSampleType, DWORD *pQualityLevels)
{
    if (pQualityLevels)
        *pQualityLevels = 1;
    // As DXVK: a power of two up to the sample count of the GPU. Before the device exists, ANGLE on Metal has 4.
    GLint nMax = 4;
    if (platform::HasCurrentContext())
        glGetIntegerv(GL_MAX_SAMPLES, &nMax);
    const int n = (int)MultiSampleType;
    if (n >= 2 && n <= nMax && (n & (n - 1)) == 0)
        return D3D_OK;
    return MultiSampleType == D3DMULTISAMPLE_NONE ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT DepthStencilFormat)
{
    return (DepthStencilFormat == D3DFMT_D24S8 || DepthStencilFormat == D3DFMT_D24X8 || DepthStencilFormat == D3DFMT_D16) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

void FillCaps(D3DCAPS9 &c)
{
    memset(&c, 0, sizeof(c));
    c.DeviceType = D3DDEVTYPE_HAL;
    c.Caps2 = 0;
    c.Caps3 = D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD;
    c.PresentationIntervals = D3DPRESENT_INTERVAL_IMMEDIATE | D3DPRESENT_INTERVAL_ONE;
    c.DevCaps = D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_HWRASTERIZATION | D3DDEVCAPS_PUREDEVICE |
                D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_EXECUTEVIDEOMEMORY | D3DDEVCAPS_TLVERTEXVIDEOMEMORY |
                D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX |
                D3DDEVCAPS_CANRENDERAFTERFLIP;
    c.PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW |
                          D3DPMISCCAPS_COLORWRITEENABLE | D3DPMISCCAPS_BLENDOP | D3DPMISCCAPS_TSSARGTEMP;
    c.RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE |
                   D3DPRASTERCAPS_ZFOG | D3DPRASTERCAPS_WFOG | D3DPRASTERCAPS_SCISSORTEST |
                   D3DPRASTERCAPS_DEPTHBIAS | D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS | D3DPRASTERCAPS_MIPMAPLODBIAS |
                   D3DPRASTERCAPS_ANISOTROPY;
    c.ZCmpCaps = c.AlphaCmpCaps = 0xFF;
    c.SrcBlendCaps = c.DestBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR |
        D3DPBLENDCAPS_INVSRCCOLOR | D3DPBLENDCAPS_SRCALPHA | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA |
        D3DPBLENDCAPS_INVDESTALPHA | D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR | D3DPBLENDCAPS_SRCALPHASAT |
        D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA | D3DPBLENDCAPS_BLENDFACTOR;
    c.ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND |
                  D3DPSHADECAPS_FOGGOURAUD;
    c.TextureCaps = D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_MIPCUBEMAP |
                    D3DPTEXTURECAPS_PROJECTED | D3DPTEXTURECAPS_PERSPECTIVE;
    c.TextureFilterCaps = c.CubeTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR |
        D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR |
        D3DPTFILTERCAPS_MINFANISOTROPIC | D3DPTFILTERCAPS_MAGFANISOTROPIC;
    // DXVK reports no anisotropic vertex texture filter. The engine tests this field before it asks for an
    // anisotropic filter, so the Mac takes the same path as Linux.
    c.VertexTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFPOINT |
                                D3DPTFILTERCAPS_MAGFLINEAR;
    c.TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
                           D3DPTADDRESSCAPS_INDEPENDENTUV;
    c.LineCaps = D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP | D3DLINECAPS_FOG;
    c.MaxTextureWidth = c.MaxTextureHeight = 4096;
    c.MaxTextureRepeat = 8192;
    c.MaxTextureAspectRatio = 4096;
    c.MaxAnisotropy = 16;
    c.MaxVertexW = 1e10f;
    c.GuardBandLeft = c.GuardBandTop = -32768.0f;
    c.GuardBandRight = c.GuardBandBottom = 32768.0f;
    c.StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT |
                    D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    c.FVFCaps = 8 | D3DFVFCAPS_DONOTSTRIPELEMENTS;
    // PREMODULATE is not in the ubershader.
    c.TextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 | D3DTEXOPCAPS_MODULATE |
        D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED |
        D3DTEXOPCAPS_ADDSIGNED2X | D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH | D3DTEXOPCAPS_BLENDDIFFUSEALPHA |
        D3DTEXOPCAPS_BLENDTEXTUREALPHA | D3DTEXOPCAPS_BLENDFACTORALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHAPM |
        D3DTEXOPCAPS_BLENDCURRENTALPHA | D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
        D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA | D3DTEXOPCAPS_DOTPRODUCT3 |
        D3DTEXOPCAPS_MULTIPLYADD | D3DTEXOPCAPS_LERP | D3DTEXOPCAPS_BUMPENVMAP | D3DTEXOPCAPS_BUMPENVMAPLUMINANCE;
    c.MaxTextureBlendStages = 8;
    c.MaxSimultaneousTextures = 8;
    c.VertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 | D3DVTXPCAPS_DIRECTIONALLIGHTS |
                             D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_LOCALVIEWER;
    c.MaxActiveLights = 8;
    c.MaxUserClipPlanes = 0;
    c.MaxVertexBlendMatrices = 4;
    c.MaxVertexBlendMatrixIndex = 0;
    // A point size of 1 makes the engine draw sprites as quads.
    c.MaxPointSize = 1.0f;
    c.MaxPrimitiveCount = 0xFFFFFF;
    c.MaxVertexIndex = 0xFFFFFF;
    c.MaxStreams = 1;
    c.MaxStreamStride = 1024;
    c.VertexShaderVersion = 0;
    c.PixelShaderVersion = D3DPS_VERSION(1, 3);
    c.PixelShader1xMaxValue = 8.0f;
    c.DevCaps2 = D3DDEVCAPS2_STREAMOFFSET;
    c.NumberOfAdaptersInGroup = 1;
    c.NumSimultaneousRTs = 1;
    c.StretchRectFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFPOINT |
                              D3DPTFILTERCAPS_MAGFLINEAR;
}

HRESULT Direct3D9::GetDeviceCaps(UINT, D3DDEVTYPE DeviceType, D3DCAPS9 *pCaps)
{
    FillCaps(*pCaps);
    pCaps->DeviceType = DeviceType;
    return DeviceType == D3DDEVTYPE_HAL ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CreateDevice(UINT, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags,
                                D3DPRESENT_PARAMETERS *pPP, IDirect3DDevice9 **ppDevice)
{
    *ppDevice = nullptr;
    if (DeviceType != D3DDEVTYPE_HAL)
        return D3DERR_NOTAVAILABLE;
    void *pWindow = (void *)(pPP->hDeviceWindow ? pPP->hDeviceWindow : hFocusWindow);
    if (!pWindow && platform::NeedsWindow())
    {
        Log("CreateDevice: no window");
        return D3DERR_INVALIDCALL;
    }
    Device *pDevice = new Device(this, pWindow, *pPP, BehaviorFlags);
    if (!pDevice->Init())
    {
        pDevice->Release();
        return D3DERR_NOTAVAILABLE;
    }
    *ppDevice = pDevice;
    return D3D_OK;
}

} // namespace d3dgl

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT)
{
    return new d3dgl::Direct3D9();
}

#ifndef __EMSCRIPTEN__
// Call before the first window: it selects ANGLE and the GL ES 3 context in SDL.
extern "C" void d3dgl_ConfigureSDL()
{
    // ANGLE picks its OpenGL back end by default on macOS. Metal is the target.
    setenv("ANGLE_DEFAULT_PLATFORM", "metal", 0);
    // SDL loads EGL and GLES by leaf name, which dyld does not search with @rpath.
    // Give SDL the files that the executable links.
    Dl_info info;
    if (dladdr((const void *)&glGetString, &info) && info.dli_fname)
    {
        std::string gles = info.dli_fname;
        std::string dir = gles.substr(0, gles.find_last_of('/') + 1);
        setenv("SDL_VIDEO_GL_DRIVER", gles.c_str(), 0);
        setenv("SDL_VIDEO_EGL_DRIVER", (dir + "libEGL.dylib").c_str(), 0);
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
}
#endif
