#include "d3d9_gles.h"

#include "d3d9_gles_platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace d3dgl
{
namespace
{
enum Attr { kAttrPos, kAttrWeights, kAttrNormal, kAttrDiffuse, kAttrSpecular, kAttrPSize, kAttrTex0 };

inline DWORD F2DW(float f) { DWORD d; memcpy(&d, &f, 4); return d; }
inline float DW2F(DWORD d) { float f; memcpy(&f, &d, 4); return f; }

void Identity(D3DMATRIX &m)
{
    memset(&m, 0, sizeof(m));
    m._11 = m._22 = m._33 = m._44 = 1.0f;
}

D3DMATRIX Mul(const D3DMATRIX &a, const D3DMATRIX &b)
{
    D3DMATRIX r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
    return r;
}

void ColorToVec(D3DCOLOR c, float *v)
{
    v[0] = ((c >> 16) & 0xFF) / 255.0f;
    v[1] = ((c >> 8) & 0xFF) / 255.0f;
    v[2] = (c & 0xFF) / 255.0f;
    v[3] = (c >> 24) / 255.0f;
}

GLenum CompareFunc(DWORD f)
{
    switch (f)
    {
    case D3DCMP_NEVER: return GL_NEVER;
    case D3DCMP_LESS: return GL_LESS;
    case D3DCMP_EQUAL: return GL_EQUAL;
    case D3DCMP_LESSEQUAL: return GL_LEQUAL;
    case D3DCMP_GREATER: return GL_GREATER;
    case D3DCMP_NOTEQUAL: return GL_NOTEQUAL;
    case D3DCMP_GREATEREQUAL: return GL_GEQUAL;
    default: return GL_ALWAYS;
    }
}

GLenum BlendFactor(DWORD b, bool &bSupported)
{
    switch (b)
    {
    case D3DBLEND_ZERO: return GL_ZERO;
    case D3DBLEND_ONE: return GL_ONE;
    case D3DBLEND_SRCCOLOR: return GL_SRC_COLOR;
    case D3DBLEND_INVSRCCOLOR: return GL_ONE_MINUS_SRC_COLOR;
    case D3DBLEND_SRCALPHA: return GL_SRC_ALPHA;
    case D3DBLEND_INVSRCALPHA: return GL_ONE_MINUS_SRC_ALPHA;
    case D3DBLEND_DESTALPHA: return GL_DST_ALPHA;
    case D3DBLEND_INVDESTALPHA: return GL_ONE_MINUS_DST_ALPHA;
    case D3DBLEND_DESTCOLOR: return GL_DST_COLOR;
    case D3DBLEND_INVDESTCOLOR: return GL_ONE_MINUS_DST_COLOR;
    case D3DBLEND_SRCALPHASAT: return GL_SRC_ALPHA_SATURATE;
    case D3DBLEND_BLENDFACTOR: return GL_CONSTANT_COLOR;
    case D3DBLEND_INVBLENDFACTOR: return GL_ONE_MINUS_CONSTANT_COLOR;
    default: bSupported = false; return GL_ONE;
    }
}

GLenum BlendOp(DWORD op)
{
    switch (op)
    {
    case D3DBLENDOP_SUBTRACT: return GL_FUNC_SUBTRACT;
    case D3DBLENDOP_REVSUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
    case D3DBLENDOP_MIN: return GL_MIN;
    case D3DBLENDOP_MAX: return GL_MAX;
    default: return GL_FUNC_ADD;
    }
}

GLenum StencilOp(DWORD op)
{
    switch (op)
    {
    case D3DSTENCILOP_ZERO: return GL_ZERO;
    case D3DSTENCILOP_REPLACE: return GL_REPLACE;
    case D3DSTENCILOP_INCRSAT: return GL_INCR;
    case D3DSTENCILOP_DECRSAT: return GL_DECR;
    case D3DSTENCILOP_INVERT: return GL_INVERT;
    case D3DSTENCILOP_INCR: return GL_INCR_WRAP;
    case D3DSTENCILOP_DECR: return GL_DECR_WRAP;
    default: return GL_KEEP;
    }
}

GLenum AddressMode(DWORD a)
{
    switch (a)
    {
    case D3DTADDRESS_MIRROR: return GL_MIRRORED_REPEAT;
    case D3DTADDRESS_CLAMP: return GL_CLAMP_TO_EDGE;
    case D3DTADDRESS_BORDER:
        LogOnce("addrborder", "unsupported D3DTADDRESS_BORDER: the shim clamps to the edge");
        return GL_CLAMP_TO_EDGE;
    case D3DTADDRESS_MIRRORONCE:
        LogOnce("addrmirroronce", "unsupported D3DTADDRESS_MIRRORONCE: the shim mirrors");
        return GL_MIRRORED_REPEAT;
    default: return GL_REPEAT;
    }
}

bool PrimitiveInfo(D3DPRIMITIVETYPE type, UINT count, GLenum &mode, GLsizei &vertices)
{
    switch (type)
    {
    case D3DPT_POINTLIST: mode = GL_POINTS; vertices = count; return true;
    case D3DPT_LINELIST: mode = GL_LINES; vertices = count * 2; return true;
    case D3DPT_LINESTRIP: mode = GL_LINE_STRIP; vertices = count + 1; return true;
    case D3DPT_TRIANGLELIST: mode = GL_TRIANGLES; vertices = count * 3; return true;
    case D3DPT_TRIANGLESTRIP: mode = GL_TRIANGLE_STRIP; vertices = count + 2; return true;
    case D3DPT_TRIANGLEFAN: mode = GL_TRIANGLE_FAN; vertices = count + 2; return true;
    default: return false;
    }
}

// LT_DEBUG_GL_DRAWCOST=<frames>: wait for the GPU before and after each draw, clear and Present, and log
// the GPU time per kind of draw every <frames> frames. A 1x1 glReadPixels is the wait. The time of an
// empty wait is subtracted. This makes each frame many times slower: use it to compare costs only.
struct DrawCostBucket
{
    double ms = 0;
    int n = 0;
};

struct DrawCost
{
    int nFrames = 0;
    int nDone = 0;
    double fStart = 0;
    double fOverhead = 0;
    double fOverheadSum = 0;
    std::string label;
    std::map<std::string, DrawCostBucket> buckets;
};

DrawCost &TheDrawCost()
{
    static DrawCost s_cost = [] {
        DrawCost c;
        const char *p = getenv("LT_DEBUG_GL_DRAWCOST");
        c.nFrames = p ? std::max(1, atoi(p)) : 0;
        if (c.nFrames)
            Log("LT_DEBUG_GL_DRAWCOST: the shim waits for the GPU after each draw and logs the cost every %d frames", c.nFrames);
        return c;
    }();
    return s_cost;
}

void WaitForGPU()
{
    uint8_t px[4];
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

void DrawCostBegin()
{
    DrawCost &c = TheDrawCost();
    if (!c.nFrames)
        return;
    WaitForGPU();
    const double a = NowMs();
    WaitForGPU();
    c.fStart = NowMs();
    c.fOverhead = c.fStart - a;
    c.fOverheadSum += c.fOverhead;
}

void DrawCostEnd(const std::string &label)
{
    DrawCost &c = TheDrawCost();
    if (!c.nFrames)
        return;
    WaitForGPU();
    DrawCostBucket &b = c.buckets[label];
    b.ms += std::max(0.0, NowMs() - c.fStart - c.fOverhead);
    ++b.n;
}

void DrawCostFrameDone()
{
    DrawCost &c = TheDrawCost();
    if (!c.nFrames || ++c.nDone < c.nFrames)
        return;
    std::vector<std::pair<std::string, DrawCostBucket>> v(c.buckets.begin(), c.buckets.end());
    std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.second.ms > b.second.ms; });
    double total = 0;
    for (const auto &e : v)
        total += e.second.ms;
    const double k = 1.0 / c.nDone;
    Log("draw cost over %d frames: %.2f ms per frame on the GPU, %zu kinds, wait overhead %.2f ms per frame (subtracted)", c.nDone,
        total * k, v.size(), c.fOverheadSum * k);
    for (size_t i = 0; i < v.size() && i < 20; ++i)
        Log("draw cost %6.2f ms %5.1f%% %5.1f calls: %s", v[i].second.ms * k, total > 0 ? 100.0 * v[i].second.ms / total : 0.0,
            v[i].second.n * k, v[i].first.c_str());
    c.buckets.clear();
    c.nDone = 0;
    c.fOverheadSum = 0;
}
} // namespace

Device::Device(Direct3D9 *pD3D, void *pWindow, const D3DPRESENT_PARAMETERS &pp, DWORD behavior)
    : m_pD3D(pD3D), m_pWindow(pWindow), m_pp(pp), m_behavior(behavior)
{
    m_pD3D->AddRef();
    for (int i = 0; i < 256; ++i)
        m_gammaRamp.red[i] = m_gammaRamp.green[i] = m_gammaRamp.blue[i] = (WORD)(i * 257);
}

Device::~Device()
{
    if (!m_glContext)
    {
        m_pD3D->Release();
        return;
    }
    MakeCurrent();
    for (int i = 0; i < 8; ++i)
        if (m_tex[i])
            m_tex[i]->Release();
    if (m_pStream) m_pStream->Release();
    if (m_pIndices) m_pIndices->Release();
    if (m_pPixelShader) m_pPixelShader->Release();
    if (m_pRenderTarget) m_pRenderTarget->Release();
    if (m_pDepthStencil) m_pDepthStencil->Release();
    m_pRenderTarget = m_pDepthStencil = nullptr;
    DestroyBackBuffer();
    m_ffp.Clear();
    m_curProgram = 0;
    for (auto &it : m_fbos)
        glDeleteFramebuffers(1, &it.second);
    glDeleteSamplers(8, m_samplers);
    glDeleteBuffers(1, &m_upVBO);
    glDeleteBuffers(1, &m_upIBO);
    for (UpPool &pool : m_upPools)
        if (!pool.buffers.empty())
            glDeleteBuffers((GLsizei)pool.buffers.size(), pool.buffers.data());
    glDeleteVertexArrays(1, &m_vao);
    if (m_gammaProg) glDeleteProgram(m_gammaProg);
    if (m_msCopyProg) glDeleteProgram(m_msCopyProg);
    if (m_msCopyVAO) glDeleteVertexArrays(1, &m_msCopyVAO);
#ifdef __EMSCRIPTEN__
    if (m_stretchProg) glDeleteProgram(m_stretchProg);
    if (m_stretchVAO) glDeleteVertexArrays(1, &m_stretchVAO);
#endif
    if (m_gammaVAO) glDeleteVertexArrays(1, &m_gammaVAO);
    if (m_gammaLUT) glDeleteTextures(1, &m_gammaLUT);
    if (m_scaledCopyFBO) glDeleteFramebuffers(1, &m_scaledCopyFBO);
    if (m_scaledCopyTex) glDeleteTextures(1, &m_scaledCopyTex);
    if (m_glContext)
        platform::DeleteContext(m_pWindow, m_glContext);
    m_pD3D->Release();
}

void Device::MakeCurrent()
{
    if (m_glContext)
        platform::MakeCurrent(m_pWindow, m_glContext);
}

bool Device::Init()
{
    m_glContext = platform::CreateContext(m_pWindow);
    if (!m_glContext)
    {
        Log("no GL context");
        return false;
    }
    MakeCurrent();
    Log("%s | %s", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
    ApplySwapInterval();

    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    glGenBuffers(1, &m_upVBO);
    glGenBuffers(1, &m_upIBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_upIBO);
    glGenSamplers(8, m_samplers);
    if (HasExtension("GL_EXT_texture_filter_anisotropic"))
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &m_fMaxAnisotropy);
    else
        Log("no GL_EXT_texture_filter_anisotropic: an anisotropic filter samples linear");
    // Direct3D front faces are clockwise with y up. The shim negates y, so GL sees them counter-clockwise.
    glFrontFace(GL_CCW);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    HasS3TC();

    if (!CreateBackBuffer())
        return false;
    SetDefaultStates();
    m_ffp.Warm();
    CheckGL("Device::Init");
    return true;
}

// LT_GL_SWAP_INTERVAL=0 turns vsync off, for example to measure the frame rate.
void Device::ApplySwapInterval()
{
    const char *p = getenv("LT_GL_SWAP_INTERVAL");
    int interval = p ? atoi(p) : (m_pp.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : 1);
    platform::SetSwapInterval(interval);
}

static UINT MeasureHiDPIScale(void *pWindow);

bool Device::CreateBackBuffer()
{
    if (!m_pp.BackBufferWidth || !m_pp.BackBufferHeight)
    {
        int w, h;
        platform::GetWindowSize(m_pWindow, w, h);
        m_pp.BackBufferWidth = w;
        m_pp.BackBufferHeight = h;
    }
    if (m_pp.BackBufferFormat == D3DFMT_UNKNOWN)
        m_pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    if (!m_nHiDPIScale)
        m_nHiDPIScale = MeasureHiDPIScale(m_pWindow);
    Log("back buffer %ux%u, %u pixels per point", m_pp.BackBufferWidth, m_pp.BackBufferHeight, m_nHiDPIScale);
    m_pBackBuffer = new Surface(this, Surface::kBackBuffer, m_pp.BackBufferWidth, m_pp.BackBufferHeight,
                                m_pp.BackBufferFormat, D3DPOOL_DEFAULT, D3DUSAGE_RENDERTARGET, m_nHiDPIScale);
    glGenTextures(1, &m_pBackBuffer->m_glRenderTex);
    glBindTexture(GL_TEXTURE_2D, m_pBackBuffer->m_glRenderTex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, m_pBackBuffer->PixelWidth(), m_pBackBuffer->PixelHeight());
    m_pBackBuffer->m_glTexTarget = GL_TEXTURE_2D;
    m_pBackBuffer->m_bOwnTex = true;
    if (m_pp.EnableAutoDepthStencil)
        m_pAutoDepth = new Surface(this, Surface::kDepthStencil, m_pp.BackBufferWidth, m_pp.BackBufferHeight,
                                   m_pp.AutoDepthStencilFormat, D3DPOOL_DEFAULT, D3DUSAGE_DEPTHSTENCIL, m_nHiDPIScale);
    if (m_pp.MultiSampleType >= D3DMULTISAMPLE_2_SAMPLES && !CreateMultisampleBuffers())
        Log("multisampling with %d samples failed: the back buffer has one sample", (int)m_pp.MultiSampleType);
    m_pRenderTarget = m_pBackBuffer;
    m_pRenderTarget->AddRef();
    m_pDepthStencil = m_pAutoDepth;
    if (m_pDepthStencil)
        m_pDepthStencil->AddRef();
    ApplyRenderTarget();
    CheckGL("CreateBackBuffer");
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void Device::DestroyBackBuffer()
{
    if (m_pRenderTarget == m_pBackBuffer && m_pRenderTarget)
    {
        m_pRenderTarget->Release();
        m_pRenderTarget = nullptr;
    }
    if (m_pDepthStencil && m_pDepthStencil == m_pAutoDepth)
    {
        m_pDepthStencil->Release();
        m_pDepthStencil = nullptr;
    }
    DestroyMultisampleBuffers();
    Surface *pBack = m_pBackBuffer, *pDepth = m_pAutoDepth;
    m_pBackBuffer = m_pAutoDepth = nullptr;
    if (pBack) pBack->Release();
    if (pDepth) pDepth->Release();
}

void Device::SetDefaultStates()
{
    memset(m_rs, 0, sizeof(m_rs));
    m_rs[D3DRS_ZENABLE] = m_pp.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
    m_rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    m_rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    m_rs[D3DRS_ZWRITEENABLE] = TRUE;
    m_rs[D3DRS_LASTPIXEL] = TRUE;
    m_rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    m_rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    m_rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    m_rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    m_rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    m_rs[D3DRS_FOGEND] = F2DW(1.0f);
    m_rs[D3DRS_FOGDENSITY] = F2DW(1.0f);
    m_rs[D3DRS_STENCILFAIL] = m_rs[D3DRS_STENCILZFAIL] = m_rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    m_rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    m_rs[D3DRS_STENCILMASK] = m_rs[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFF;
    m_rs[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFF;
    m_rs[D3DRS_CLIPPING] = TRUE;
    m_rs[D3DRS_LIGHTING] = TRUE;
    m_rs[D3DRS_COLORVERTEX] = TRUE;
    m_rs[D3DRS_LOCALVIEWER] = TRUE;
    m_rs[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    m_rs[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    m_rs[D3DRS_POINTSIZE] = F2DW(1.0f);
    m_rs[D3DRS_POINTSIZE_MIN] = F2DW(1.0f);
    m_rs[D3DRS_POINTSCALE_A] = F2DW(1.0f);
    m_rs[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
    m_rs[D3DRS_MULTISAMPLEMASK] = 0xFFFFFFFF;
    m_rs[D3DRS_POINTSIZE_MAX] = F2DW(64.0f);
    m_rs[D3DRS_COLORWRITEENABLE] = 0xF;
    m_rs[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
    m_rs[D3DRS_POSITIONDEGREE] = D3DDEGREE_CUBIC;
    m_rs[D3DRS_NORMALDEGREE] = D3DDEGREE_LINEAR;
    m_rs[D3DRS_MINTESSELLATIONLEVEL] = m_rs[D3DRS_MAXTESSELLATIONLEVEL] = F2DW(1.0f);
    m_rs[D3DRS_ADAPTIVETESS_W] = F2DW(1.0f);
    m_rs[D3DRS_CCW_STENCILFAIL] = m_rs[D3DRS_CCW_STENCILZFAIL] = m_rs[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP;
    m_rs[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
    m_rs[D3DRS_COLORWRITEENABLE1] = m_rs[D3DRS_COLORWRITEENABLE2] = m_rs[D3DRS_COLORWRITEENABLE3] = 0xF;
    m_rs[D3DRS_BLENDFACTOR] = 0xFFFFFFFF;
    m_rs[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
    m_rs[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    m_rs[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;

    memset(m_tss, 0, sizeof(m_tss));
    for (int i = 0; i < 8; ++i)
    {
        m_tss[i][D3DTSS_COLOROP] = i == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
        m_tss[i][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        m_tss[i][D3DTSS_COLORARG2] = D3DTA_CURRENT;
        m_tss[i][D3DTSS_ALPHAOP] = i == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
        m_tss[i][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        m_tss[i][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        m_tss[i][D3DTSS_TEXCOORDINDEX] = i;
        m_tss[i][D3DTSS_COLORARG0] = m_tss[i][D3DTSS_ALPHAARG0] = m_tss[i][D3DTSS_RESULTARG] = D3DTA_CURRENT;
    }
    memset(m_samp, 0, sizeof(m_samp));
    for (int i = 0; i < 16; ++i)
    {
        m_samp[i][D3DSAMP_ADDRESSU] = m_samp[i][D3DSAMP_ADDRESSV] = m_samp[i][D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        m_samp[i][D3DSAMP_MAGFILTER] = m_samp[i][D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        m_samp[i][D3DSAMP_MIPFILTER] = D3DTEXF_NONE;
        m_samp[i][D3DSAMP_MAXANISOTROPY] = 1;
    }
    for (auto &m : m_world) Identity(m);
    Identity(m_view);
    Identity(m_proj);
    for (auto &m : m_texMat) Identity(m);
    memset(&m_material, 0, sizeof(m_material));
    m_viewport = {0, 0, m_pp.BackBufferWidth, m_pp.BackBufferHeight, 0.0f, 1.0f};
    m_scissor = {0, 0, (LONG)m_pp.BackBufferWidth, (LONG)m_pp.BackBufferHeight};
    SetViewport(&m_viewport);
    m_bFixedStateDirty = true;
}

GLuint Device::FramebufferFor(Surface *pColor, Surface *pDepth)
{
    if (pColor && pColor == m_pBackBuffer)
        ResolveMultisample();
    return FramebufferForPair(pColor, pDepth);
}

GLuint Device::FramebufferForPair(Surface *pColor, Surface *pDepth)
{
    std::pair<Surface *, Surface *> key(pColor, pDepth);
    auto it = m_fbos.find(key);
    if (it != m_fbos.end())
        return it->second;
    // The caller can bind the result to one target only, so keep its other binding. Without this, Present
    // drew the back buffer into itself on the first frame (GL_INVALID_OPERATION in WebGL).
    GLint prevDraw = 0, prevRead = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    if (pColor)
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, pColor->m_glTexTarget, pColor->m_glRenderTex, pColor->m_nLevel);
    if (pDepth && pDepth->m_glRenderbuffer)
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, pDepth->m_glRenderbuffer);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE)
        Log("framebuffer incomplete 0x%04x (color %ux%u, depth %ux%u)", status, pColor ? pColor->m_nWidth : 0,
            pColor ? pColor->m_nHeight : 0, pDepth ? pDepth->m_nWidth : 0, pDepth ? pDepth->m_nHeight : 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    m_fbos[key] = fbo;
    return fbo;
}

void Device::BindFramebufferFor(Surface *pColor)
{
    glBindFramebuffer(GL_FRAMEBUFFER, FramebufferFor(pColor, nullptr));
}

void Device::ApplyRenderTarget()
{
    m_bRenderTargetDirty = false;
    Surface *pDepth = m_pDepthStencil;
    // GL needs the depth buffer and the color buffer to have the same size.
    if (pDepth && m_pRenderTarget && (pDepth->PixelWidth() < m_pRenderTarget->PixelWidth() || pDepth->PixelHeight() < m_pRenderTarget->PixelHeight()))
    {
        LogOnce("dssize", "depth buffer smaller than the render target: the shim renders without depth");
        pDepth = nullptr;
    }
    if (m_msFBO && m_pRenderTarget == m_pBackBuffer)
    {
        if (m_bMSStale)
            CopyBackBufferToMultisample();
        if (pDepth && pDepth != m_pAutoDepth)
            LogOnce("msdepth", "the multisampled back buffer with another depth buffer: the shim uses its multisampled depth");
        glBindFramebuffer(GL_FRAMEBUFFER, pDepth ? m_msFBO : m_msFBONoDepth);
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, FramebufferFor(m_pRenderTarget, pDepth));
}

void Device::ForgetSurface(Surface *pSurface)
{
    bool bFound = false;
    for (auto it = m_fbos.begin(); it != m_fbos.end();)
    {
        if (it->first.first == pSurface || it->first.second == pSurface)
        {
            if (m_glContext)
            {
                MakeCurrent();
                glDeleteFramebuffers(1, &it->second);
            }
            it = m_fbos.erase(it);
            bFound = true;
        }
        else
            ++it;
    }
    if (bFound && m_glContext && m_pRenderTarget && m_pRenderTarget != pSurface)
        ApplyRenderTarget();
}

void Device::ForgetTexture(GLTextureObject *pTexture)
{
    for (int i = 0; i < 8; ++i)
        if (m_texObj[i] == pTexture)
            m_texObj[i] = nullptr;
}

void Device::UnbindBuffer(VertexBuffer *pVB, IndexBuffer *pIB)
{
    if (pVB && m_pStream == pVB) m_pStream = nullptr;
    if (pIB && m_pIndices == pIB) m_pIndices = nullptr;
}

HRESULT STDMETHODCALLTYPE Device::GetDirect3D(IDirect3D9 **ppD3D9)
{
    *ppD3D9 = m_pD3D;
    m_pD3D->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetDeviceCaps(D3DCAPS9 *pCaps)
{
    FillCaps(*pCaps);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetDisplayMode(UINT, D3DDISPLAYMODE *pMode)
{
    pMode->Width = m_pp.BackBufferWidth;
    pMode->Height = m_pp.BackBufferHeight;
    pMode->RefreshRate = 60;
    pMode->Format = m_pp.BackBufferFormat;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *p)
{
    p->AdapterOrdinal = 0;
    p->DeviceType = D3DDEVTYPE_HAL;
    p->hFocusWindow = (HWND)m_pWindow;
    p->BehaviorFlags = m_behavior;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::Reset(D3DPRESENT_PARAMETERS *pPP)
{
    MakeCurrent();
    if (m_pRenderTarget) m_pRenderTarget->Release();
    if (m_pDepthStencil) m_pDepthStencil->Release();
    m_pRenderTarget = m_pDepthStencil = nullptr;
    DestroyBackBuffer();
    m_pp = *pPP;
    platform::SetWindowSize(m_pWindow, m_pp.BackBufferWidth, m_pp.BackBufferHeight);
    ApplySwapInterval();
    if (!CreateBackBuffer())
        return D3DERR_INVALIDCALL;
    SetDefaultStates();
    return D3D_OK;
}

static void CheckTraceTrigger(uint64_t nextFrame);

// With LT_GL_DUMP_WINDOW=<file.ppm>, writes the presented window picture (bars included) every LT_GL_DUMP_EVERY frames.
static void DumpWindow(uint64_t frame, GLint w, GLint h)
{
    static const char *s_pPath = getenv("LT_GL_DUMP_WINDOW");
    static const int s_nEvery = getenv("LT_GL_DUMP_EVERY") ? std::max(1, atoi(getenv("LT_GL_DUMP_EVERY"))) : 60;
    if (!s_pPath || frame % s_nEvery || w <= 0 || h <= 0)
        return;
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    std::string tmp = std::string(s_pPath) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    // The window holds its rows bottom to top.
    for (GLint y = h - 1; y >= 0; --y)
        for (GLint x = 0; x < w; ++x)
            fwrite(&rgba[((size_t)y * w + x) * 4], 1, 3, f);
    fclose(f);
    rename(tmp.c_str(), s_pPath);
}

// With LT_GL_DUMP=<file.ppm>, writes the back buffer to the file every LT_GL_DUMP_EVERY frames (default 60).
static void DumpBackBuffer(uint64_t frame, GLint w, GLint h)
{
    static const char *s_pPath = getenv("LT_GL_DUMP");
    static const int s_nEvery = getenv("LT_GL_DUMP_EVERY") ? std::max(1, atoi(getenv("LT_GL_DUMP_EVERY"))) : 60;
    if (!s_pPath || frame % s_nEvery)
        return;
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    std::string tmp = std::string(s_pPath) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (size_t i = 0; i < (size_t)w * h; ++i)
        fwrite(&rgba[i * 4], 1, 3, f);
    fclose(f);
    rename(tmp.c_str(), s_pPath);
}

// The back buffer and its depth buffer get the pixel size of the window (HiDPI), so the picture is sharp.
// The engine keeps its sizes in points. LT_GL_NO_HIDPI=1 keeps the back buffer at the size in points.
static UINT MeasureHiDPIScale(void *pWindow)
{
    if (getenv("LT_GL_NO_HIDPI"))
    {
        Log("LT_GL_NO_HIDPI: the back buffer has the window size in points");
        return 1;
    }
    int ww = 0, wh = 0, dw = 0, dh = 0;
    platform::GetWindowSize(pWindow, ww, wh);
    platform::GetDrawableSize(pWindow, dw, dh);
    if (ww <= 0 || wh <= 0 || dw <= ww)
        return 1;
    UINT nScale = (UINT)((dw + ww / 2) / ww);
    if (nScale < 1 || (int)nScale * wh != dh)
    {
        Log("window %dx%d points, drawable %dx%d pixels: not an integer scale, the back buffer keeps the size in points", ww, wh, dw, dh);
        return 1;
    }
    Log("HiDPI: the back buffer is %u times the window size in points (%dx%d pixels)", nScale, dw, dh);
    return nScale;
}

void Device::ScaledCopyTarget(UINT w, UINT h)
{
    if (m_scaledCopyTex && m_scaledCopyW == w && m_scaledCopyH == h)
        return;
    if (m_scaledCopyFBO) glDeleteFramebuffers(1, &m_scaledCopyFBO);
    if (m_scaledCopyTex) glDeleteTextures(1, &m_scaledCopyTex);
    glGenTextures(1, &m_scaledCopyTex);
    glBindTexture(GL_TEXTURE_2D, m_scaledCopyTex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glGenFramebuffers(1, &m_scaledCopyFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_scaledCopyFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_scaledCopyTex, 0);
    m_scaledCopyW = w;
    m_scaledCopyH = h;
}

void Device::BindScaledCopyFor(Surface *pSurface)
{
    ScaledCopyTarget(pSurface->m_nWidth, pSurface->m_nHeight);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, FramebufferFor(pSurface, nullptr));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_scaledCopyFBO);
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, pSurface->PixelWidth(), pSurface->PixelHeight(), 0, 0, pSurface->m_nWidth, pSurface->m_nHeight,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, m_scaledCopyFBO);
    m_bFixedStateDirty = true;
    CheckGL("BindScaledCopyFor");
}

void Device::UploadScaled(Surface *pSurface, const uint8_t *pRGBA, const RECT &rect)
{
    ScaledCopyTarget(pSurface->m_nWidth, pSurface->m_nHeight);
    glBindTexture(GL_TEXTURE_2D, m_scaledCopyTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pSurface->m_nWidth, pSurface->m_nHeight, GL_RGBA, GL_UNSIGNED_BYTE, pRGBA);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_scaledCopyFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, FramebufferFor(pSurface, nullptr));
    glDisable(GL_SCISSOR_TEST);
    const GLint k = (GLint)pSurface->m_nScale;
    glBlitFramebuffer(rect.left, rect.top, rect.right, rect.bottom, rect.left * k, rect.top * k, rect.right * k, rect.bottom * k,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    BackBufferWritten(pSurface);
    RestoreRenderTarget();
    CheckGL("UploadScaled");
}

HRESULT STDMETHODCALLTYPE Device::Present(const RECT *, const RECT *pDestRect, HWND, const RGNDATA *)
{
    const double fPresentStart = NowMs();
    MakeCurrent();
    int dw = 0, dh = 0;
    platform::GetDrawableSize(m_pWindow, dw, dh);
    // The destination rect is in window points, with the origin at the top left.
    int dx0 = 0, dy0 = 0, dx1 = dw, dy1 = dh;
    if (pDestRect)
    {
        int ww = 0, wh = 0;
        platform::GetWindowSize(m_pWindow, ww, wh);
        if (ww > 0 && wh > 0)
        {
            dx0 = (int)((int64_t)pDestRect->left * dw / ww);
            dx1 = (int)((int64_t)pDestRect->right * dw / ww);
            dy0 = dh - (int)((int64_t)pDestRect->bottom * dh / wh);
            dy1 = dh - (int)((int64_t)pDestRect->top * dh / wh);
        }
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    if (dx0 > 0 || dy0 > 0 || dx1 < dw || dy1 < dh)
    {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        m_bFixedStateDirty = true;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, FramebufferFor(m_pBackBuffer, nullptr));
    GLint w = m_pBackBuffer->PixelWidth(), h = m_pBackBuffer->PixelHeight();
    DumpBackBuffer(m_nFrame, w, h);
    const int rw = dx1 - dx0, rh = dy1 - dy0;
    DrawCostBegin();
    if (!m_bGammaIdentity && CreateGammaPass())
        PresentWithGamma(dx0, dy0, rw, rh);
    else // The back buffer holds rows top to bottom. The window holds them bottom to top.
        glBlitFramebuffer(0, 0, w, h, dx0, dy1, dx1, dy0, GL_COLOR_BUFFER_BIT, (w == rw && h == rh) ? GL_NEAREST : GL_LINEAR);
    if (TheDrawCost().nFrames)
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        DrawCostEnd(m_bGammaIdentity ? "Present: blit to the window" : "Present: gamma pass to the window");
        DrawCostFrameDone();
    }
    DumpWindow(m_nFrame, dw, dh);
    CheckGL("Present");
    // Benchmark switch: the display sync caps the frame rate, so wait for the GPU and show nothing.
    static const bool s_bNoPresent = getenv("LT_GL_NO_PRESENT") != nullptr;
    if (s_bNoPresent)
    {
        LogOnce("nopresent", "LT_GL_NO_PRESENT: Present waits for the GPU with glFinish and does not swap");
        glFinish();
    }
    else
        platform::Swap(m_pWindow);
    CurrentFrameStats().fPresentMs = NowMs() - fPresentStart;
    LogHitch();
    ++m_nFrame;
    m_upPools[m_nFrame % kUpPoolFrames].next = 0;
    CheckTraceTrigger(m_nFrame);
    ApplyRenderTarget();
    m_bFixedStateDirty = true;
    return D3D_OK;
}

void Device::LogHitch()
{
    const double fThreshold = HitchThresholdMs();
    if (fThreshold <= 0)
        return;
    const double fNow = NowMs();
    FrameStats &stats = CurrentFrameStats();
    if (m_fLastPresentMs > 0 && fNow - m_fLastPresentMs >= fThreshold)
        Log("hitch frame %llu: %.1f ms, %d programs in %.1f ms, %d draws in %.1f ms, %d texture uploads (%zu KB) in %.1f ms, "
            "buffers %zu KB, %d user-pointer draws (%d indexed, %zu KB of vertices), present %.1f ms",
            (unsigned long long)m_nFrame, fNow - m_fLastPresentMs, stats.nPrograms, stats.fProgramMs, stats.nDraws, stats.fDrawMs,
            stats.nUploads, stats.nUploadBytes / 1024, stats.fUploadMs, stats.nBufferBytes / 1024, stats.nUpDraws,
            stats.nUpIndexed, stats.nUpBytes / 1024, stats.fPresentMs);
    m_fLastPresentMs = fNow;
    stats = FrameStats();
}

HRESULT STDMETHODCALLTYPE Device::GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9 **ppBackBuffer)
{
    *ppBackBuffer = m_pBackBuffer;
    m_pBackBuffer->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetRasterStatus(UINT, D3DRASTER_STATUS *pRasterStatus)
{
    pRasterStatus->InVBlank = FALSE;
    pRasterStatus->ScanLine = 0;
    return D3D_OK;
}

static GLuint CompileGammaShader(GLenum type, const char *pSrc)
{
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &pSrc, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[2048];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        Log("gamma shader compile failed: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

bool Device::CreateGammaPass()
{
    if (m_gammaProg)
        return true;
    if (m_bGammaPassFailed)
        return false;
    // A full-screen triangle from gl_VertexID, with no vertex attributes. The texture rows go top to bottom.
    static const char *kVS =
        "#version 300 es\n"
        "out highp vec2 vUV;\n"
        "void main() {\n"
        "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
        "  vUV = vec2(p.x, 1.0 - p.y);\n"
        "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
        "}\n";
    // The lookup texture has 256 texels: a value v in 0..1 maps to the centre of texel round(v * 255).
    static const char *kFS =
        "#version 300 es\n"
        "precision highp float;\n"
        "uniform sampler2D uSrc;\n"
        "uniform sampler2D uLut;\n"
        "in highp vec2 vUV;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "  vec3 c = texture(uSrc, vUV).rgb * (255.0 / 256.0) + 0.5 / 256.0;\n"
        "  fragColor = vec4(texture(uLut, vec2(c.r, 0.5)).r, texture(uLut, vec2(c.g, 0.5)).g,\n"
        "                   texture(uLut, vec2(c.b, 0.5)).b, 1.0);\n"
        "}\n";
    GLuint v = CompileGammaShader(GL_VERTEX_SHADER, kVS), f = CompileGammaShader(GL_FRAGMENT_SHADER, kFS);
    GLuint prog = (v && f) ? glCreateProgram() : 0;
    if (prog)
    {
        glAttachShader(prog, v);
        glAttachShader(prog, f);
        glLinkProgram(prog);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok)
        {
            char log[2048];
            glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
            Log("gamma program link failed: %s", log);
            glDeleteProgram(prog);
            prog = 0;
        }
    }
    if (v) glDeleteShader(v);
    if (f) glDeleteShader(f);
    if (!prog)
    {
        m_bGammaPassFailed = true;
        Log("the gamma pass is not available: Present ignores the gamma ramp");
        return false;
    }
    m_gammaProg = prog;
    glUseProgram(prog);
    m_curProgram = prog;
    glUniform1i(glGetUniformLocation(prog, "uSrc"), 0);
    glUniform1i(glGetUniformLocation(prog, "uLut"), 1);
    glGenVertexArrays(1, &m_gammaVAO);
    glGenTextures(1, &m_gammaLUT);
    glBindTexture(GL_TEXTURE_2D, m_gammaLUT);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    CheckGL("CreateGammaPass");
    SetGammaRamp(0, 0, &m_gammaRamp);
    return true;
}

// The caller binds the default framebuffer. The draws after Present set their own program, textures, samplers and VAO.
bool Device::CreateMultisampleBuffers()
{
    GLint nMax = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &nMax);
    m_nSamples = std::min((GLsizei)m_pp.MultiSampleType, (GLsizei)nMax);
    if (m_nSamples < 2)
        return false;
    const GLsizei w = m_pBackBuffer->PixelWidth(), h = m_pBackBuffer->PixelHeight();
    glGenRenderbuffers(1, &m_msColorRB);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msColorRB);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, m_nSamples, GL_RGBA8, w, h);
    glGenRenderbuffers(1, &m_msDepthRB);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msDepthRB);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, m_nSamples, GL_DEPTH24_STENCIL8, w, h);
    glGenFramebuffers(1, &m_msFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msFBO);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_msColorRB);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_msDepthRB);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glGenFramebuffers(1, &m_msFBONoDepth);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msFBONoDepth);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_msColorRB);
    CheckGL("CreateMultisampleBuffers");
    if (status != GL_FRAMEBUFFER_COMPLETE || glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        Log("multisampled framebuffer incomplete 0x%04x", status);
        DestroyMultisampleBuffers();
        return false;
    }
    Log("multisampling: %d samples on a %dx%d back buffer", (int)m_nSamples, (int)w, (int)h);
    m_bMSDirty = m_bMSStale = false;
    return true;
}

void Device::DestroyMultisampleBuffers()
{
    if (m_msFBO) glDeleteFramebuffers(1, &m_msFBO);
    if (m_msFBONoDepth) glDeleteFramebuffers(1, &m_msFBONoDepth);
    if (m_msColorRB) glDeleteRenderbuffers(1, &m_msColorRB);
    if (m_msDepthRB) glDeleteRenderbuffers(1, &m_msDepthRB);
    m_msFBO = m_msFBONoDepth = m_msColorRB = m_msDepthRB = 0;
    m_nSamples = 0;
    m_bMSDirty = m_bMSStale = false;
}

// GL ES 3.0 resolves only between rects of the same size, so the back buffer texture has the size of the render buffers.
void Device::ResolveMultisample()
{
    if (!m_msFBO || !m_bMSDirty)
        return;
    // The callers bind the other framebuffer target before they call FramebufferFor, so keep both bindings.
    GLint prevDraw = 0, prevRead = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    const GLuint texFBO = FramebufferForPair(m_pBackBuffer, nullptr);
    const GLsizei w = m_pBackBuffer->PixelWidth(), h = m_pBackBuffer->PixelHeight();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msFBONoDepth);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, texFBO);
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    m_bMSDirty = false;
    m_bFixedStateDirty = true;
    CheckGL("ResolveMultisample");
}

// GL ES 3.0 cannot blit into a multisampled buffer, so a full-screen triangle copies the texture.
void Device::CopyBackBufferToMultisample()
{
    if (!m_msCopyProg)
    {
        static const char *kVS =
            "#version 300 es\n"
            "out highp vec2 vUV;\n"
            "void main() {\n"
            "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
            "  vUV = p;\n"
            "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
            "}\n";
        static const char *kFS =
            "#version 300 es\n"
            "precision highp float;\n"
            "uniform sampler2D uSrc;\n"
            "in highp vec2 vUV;\n"
            "out vec4 fragColor;\n"
            "void main() { fragColor = texture(uSrc, vUV); }\n";
        GLuint v = CompileGammaShader(GL_VERTEX_SHADER, kVS), f = CompileGammaShader(GL_FRAGMENT_SHADER, kFS);
        GLuint prog = (v && f) ? glCreateProgram() : 0;
        if (prog)
        {
            glAttachShader(prog, v);
            glAttachShader(prog, f);
            glLinkProgram(prog);
            GLint ok = 0;
            glGetProgramiv(prog, GL_LINK_STATUS, &ok);
            if (!ok)
            {
                glDeleteProgram(prog);
                prog = 0;
            }
        }
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!prog)
        {
            Log("the multisample copy program failed: a write to the back buffer outside a draw is lost");
            m_bMSStale = false;
            return;
        }
        m_msCopyProg = prog;
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "uSrc"), 0);
        glGenVertexArrays(1, &m_msCopyVAO);
    }
    const GLsizei w = m_pBackBuffer->PixelWidth(), h = m_pBackBuffer->PixelHeight();
    glBindFramebuffer(GL_FRAMEBUFFER, m_msFBONoDepth);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_msCopyProg);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_pBackBuffer->m_glRenderTex);
    glBindSampler(0, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindVertexArray(m_msCopyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(m_vao);
    glViewport(ToPixels(m_viewport.X), ToPixels(m_viewport.Y), ToPixels(m_viewport.Width), ToPixels(m_viewport.Height));
    m_curProgram = m_msCopyProg;
    m_boundSampler[0] = 0;
    m_bMSStale = false;
    m_bMSDirty = false;
    m_bFixedStateDirty = true;
    CheckGL("CopyBackBufferToMultisample");
}

void Device::PresentWithGamma(int x, int y, int dw, int dh)
{
    LogOnce("gammapass", "the gamma ramp is not the identity: Present draws through the gamma lookup texture");
    glViewport(x, y, dw, dh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_gammaProg);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_gammaLUT);
    glBindSampler(1, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_pBackBuffer->m_glRenderTex);
    glBindSampler(0, 0);
    bool bScaled = dw != m_pBackBuffer->PixelWidth() || dh != m_pBackBuffer->PixelHeight();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, bScaled ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, bScaled ? GL_LINEAR : GL_NEAREST);
    glBindVertexArray(m_gammaVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(m_vao);
    glViewport(ToPixels(m_viewport.X), ToPixels(m_viewport.Y), ToPixels(m_viewport.Width), ToPixels(m_viewport.Height));
    m_curProgram = m_gammaProg;
    m_boundSampler[0] = m_boundSampler[1] = 0;
    CheckGL("PresentWithGamma");
    // LT_DEBUG_GAMMA: compare the centre pixel before and after the gamma pass, once after 300 frames.
    static const bool s_bDebugGamma = getenv("LT_DEBUG_GAMMA") != nullptr;
    if (s_bDebugGamma && m_nFrame == 300)
    {
        uint8_t src[4] = {}, dst[4] = {};
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadPixels(dw / 2, dh / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, FramebufferFor(m_pBackBuffer, nullptr));
        glReadPixels(m_pBackBuffer->m_nWidth / 2, m_pBackBuffer->m_nHeight / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, src);
        Log("gamma pass: centre pixel %d %d %d in the back buffer, %d %d %d on the window", src[0], src[1], src[2], dst[0], dst[1], dst[2]);
    }
}

void STDMETHODCALLTYPE Device::SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP *pRamp)
{
    if (pRamp != &m_gammaRamp)
        m_gammaRamp = *pRamp;
    const bool bWasIdentity = m_bGammaIdentity;
    m_bGammaIdentity = true;
    uint8_t lut[256 * 4];
    for (int i = 0; i < 256; ++i)
    {
        const WORD rgb[3] = {m_gammaRamp.red[i], m_gammaRamp.green[i], m_gammaRamp.blue[i]};
        for (int c = 0; c < 3; ++c)
        {
            // Rounded: the engine truncates 65535 * i / 255, so a shift would give i - 1 for the identity.
            lut[i * 4 + c] = (uint8_t)(((uint32_t)rgb[c] * 255 + 32767) / 65535);
            if (lut[i * 4 + c] != i)
                m_bGammaIdentity = false;
        }
        lut[i * 4 + 3] = 255;
    }
    if (bWasIdentity != m_bGammaIdentity)
        Log("gamma ramp: %s (entry 128 maps to %d %d %d)", m_bGammaIdentity ? "identity, Present skips the gamma pass" : "not the identity",
            lut[128 * 4], lut[128 * 4 + 1], lut[128 * 4 + 2]);
    if (!m_gammaLUT)
        return;
    MakeCurrent();
    glBindTexture(GL_TEXTURE_2D, m_gammaLUT);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, lut);
    CheckGL("SetGammaRamp");
}

void STDMETHODCALLTYPE Device::GetGammaRamp(UINT, D3DGAMMARAMP *pRamp)
{
    *pRamp = m_gammaRamp;
}

HRESULT STDMETHODCALLTYPE Device::CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format,
                                                D3DPOOL Pool, IDirect3DTexture9 **ppTexture, HANDLE *)
{
    MakeCurrent();
    Texture *t = new Texture(this, Width, Height, Levels, Usage, Format, Pool);
    if (!t->Create())
    {
        t->Release();
        *ppTexture = nullptr;
        return D3DERR_INVALIDCALL;
    }
    *ppTexture = t;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateCubeTexture(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format,
                                                    D3DPOOL Pool, IDirect3DCubeTexture9 **ppCubeTexture, HANDLE *)
{
    MakeCurrent();
    CubeTexture *t = new CubeTexture(this, EdgeLength, Levels, Usage, Format, Pool);
    if (!t->Create())
    {
        t->Release();
        *ppCubeTexture = nullptr;
        return D3DERR_INVALIDCALL;
    }
    *ppCubeTexture = t;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool,
                                                     IDirect3DVertexBuffer9 **ppVertexBuffer, HANDLE *)
{
    *ppVertexBuffer = new VertexBuffer(this, Length, Usage, FVF, Pool);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
                                                    IDirect3DIndexBuffer9 **ppIndexBuffer, HANDLE *)
{
    // Keep the device VAO element binding: index buffers bind it on creation.
    *ppIndexBuffer = new IndexBuffer(this, Length, Usage, Format, Pool);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateRenderTarget(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample,
                                                     DWORD, BOOL, IDirect3DSurface9 **ppSurface, HANDLE *)
{
    if (MultiSample != D3DMULTISAMPLE_NONE)
        LogOnce("rtmsaa", "unsupported multisampled render target: the shim makes a single-sample target");
    MakeCurrent();
    Surface *s = new Surface(this, Surface::kRenderTarget, Width, Height, Format, D3DPOOL_DEFAULT, D3DUSAGE_RENDERTARGET);
    s->m_bHoldsDevice = true;
    AddRef();
    *ppSurface = s;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateDepthStencilSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE,
                                                            DWORD, BOOL, IDirect3DSurface9 **ppSurface, HANDLE *)
{
    MakeCurrent();
    Surface *s = new Surface(this, Surface::kDepthStencil, Width, Height, Format, D3DPOOL_DEFAULT, D3DUSAGE_DEPTHSTENCIL);
    s->m_bHoldsDevice = true;
    AddRef();
    *ppSurface = s;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateOffscreenPlainSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DPOOL Pool,
                                                              IDirect3DSurface9 **ppSurface, HANDLE *)
{
    Surface *s = new Surface(this, Surface::kOffscreen, Width, Height, Format, Pool, 0);
    s->m_bHoldsDevice = true;
    AddRef();
    *ppSurface = s;
    return D3D_OK;
}

static void CopyRect(Surface *pSrc, const RECT &src, Surface *pDst, POINT dst)
{
    if (pSrc->m_format != pDst->m_format)
    {
        LogOnce("copyfmt", "unsupported surface copy between formats %d and %d", pSrc->m_format, pDst->m_format);
        return;
    }
    if (pDst->m_data.empty())
        pDst->m_data.resize((size_t)pDst->m_nPitch * RowCount(pDst->m_format, pDst->m_nHeight));
    if (pSrc->m_data.empty())
        pSrc->m_data.resize((size_t)pSrc->m_nPitch * RowCount(pSrc->m_format, pSrc->m_nHeight));
    bool dxt = RowCount(pSrc->m_format, 4) == 1;
    UINT bpp = dxt ? (pSrc->m_format == D3DFMT_DXT1 ? 8 : 16) : pSrc->m_nPitch / pSrc->m_nWidth;
    UINT div = dxt ? 4 : 1;
    UINT rows = (UINT)(src.bottom - src.top + div - 1) / div;
    UINT bytes = (UINT)(src.right - src.left + div - 1) / div * bpp;
    for (UINT y = 0; y < rows; ++y)
    {
        UINT sy = src.top / div + y, dy = dst.y / div + y;
        if (sy >= RowCount(pSrc->m_format, pSrc->m_nHeight) || dy >= RowCount(pDst->m_format, pDst->m_nHeight))
            break;
        memcpy(pDst->m_data.data() + (size_t)dy * pDst->m_nPitch + dst.x / div * bpp,
               pSrc->m_data.data() + (size_t)sy * pSrc->m_nPitch + src.left / div * bpp, bytes);
    }
}

HRESULT STDMETHODCALLTYPE Device::UpdateSurface(IDirect3DSurface9 *pSourceSurface, const RECT *pSourceRect,
                                                IDirect3DSurface9 *pDestinationSurface, const POINT *pDestPoint)
{
    Surface *pSrc = AsSurface(pSourceSurface), *pDst = AsSurface(pDestinationSurface);
    if (!pSrc || !pDst)
        return D3DERR_INVALIDCALL;
    if (pSrc->IsRenderable())
        pSrc->ReadBack();
    RECT src = pSourceRect ? *pSourceRect : RECT{0, 0, (LONG)pSrc->m_nWidth, (LONG)pSrc->m_nHeight};
    POINT dst = pDestPoint ? *pDestPoint : POINT{0, 0};
    CopyRect(pSrc, src, pDst, dst);
    pDst->Upload();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::UpdateTexture(IDirect3DBaseTexture9 *pSourceTexture, IDirect3DBaseTexture9 *pDestinationTexture)
{
    if (!pSourceTexture || !pDestinationTexture || pSourceTexture->GetType() != D3DRTYPE_TEXTURE ||
        pDestinationTexture->GetType() != D3DRTYPE_TEXTURE)
    {
        LogOnce("updtex", "UpdateTexture supports 2D textures only");
        return D3DERR_INVALIDCALL;
    }
    Texture *pSrc = static_cast<Texture *>(static_cast<IDirect3DTexture9 *>(pSourceTexture));
    Texture *pDst = static_cast<Texture *>(static_cast<IDirect3DTexture9 *>(pDestinationTexture));
    UINT n = std::min(pSrc->m_nLevels, pDst->m_nLevels);
    for (UINT i = 0; i < n; ++i)
    {
        Surface *s = pSrc->m_levels[i], *d = pDst->m_levels[i];
        CopyRect(s, RECT{0, 0, (LONG)s->m_nWidth, (LONG)s->m_nHeight}, d, POINT{0, 0});
        d->Upload();
    }
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetRenderTargetData(IDirect3DSurface9 *pRenderTarget, IDirect3DSurface9 *pDestSurface)
{
    Surface *pSrc = AsSurface(pRenderTarget), *pDst = AsSurface(pDestSurface);
    if (!pSrc || !pDst)
        return D3DERR_INVALIDCALL;
    pSrc->ReadBack();
    CopyRect(pSrc, RECT{0, 0, (LONG)pSrc->m_nWidth, (LONG)pSrc->m_nHeight}, pDst, POINT{0, 0});
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::StretchRect(IDirect3DSurface9 *pSourceSurface, const RECT *pSourceRect,
                                              IDirect3DSurface9 *pDestSurface, const RECT *pDestRect, D3DTEXTUREFILTERTYPE Filter)
{
    Surface *pSrc = AsSurface(pSourceSurface), *pDst = AsSurface(pDestSurface);
    if (!pSrc || !pDst || !pSrc->m_glRenderTex || !pDst->m_glRenderTex)
    {
        LogOnce("stretch", "StretchRect supports render targets and textures only");
        return D3DERR_INVALIDCALL;
    }
    MakeCurrent();
    RECT s = pSourceRect ? *pSourceRect : RECT{0, 0, (LONG)pSrc->m_nWidth, (LONG)pSrc->m_nHeight};
    RECT d = pDestRect ? *pDestRect : RECT{0, 0, (LONG)pDst->m_nWidth, (LONG)pDst->m_nHeight};
#ifdef __EMSCRIPTEN__
    // LT_GL_BLIT=1 uses glBlitFramebuffer, to test a Chrome that fixes the bug in web/ANGLE-BLIT-BUG.md.
    static const bool s_bBlit = []
    {
        const char *p = getenv("LT_GL_BLIT");
        const bool b = p && strcmp(p, "1") == 0;
        if (b)
            Log("LT_GL_BLIT=1: StretchRect uses glBlitFramebuffer (Chrome on ANGLE Metal can lose it, see web/ANGLE-BLIT-BUG.md)");
        return b;
    }();
    if (!s_bBlit && StretchByDraw(pSrc, s, pDst, d, Filter == D3DTEXF_POINT || Filter == D3DTEXF_NONE ? GL_NEAREST : GL_LINEAR))
    {
        BackBufferWritten(pDst);
        CheckGL("StretchRect");
        ApplyRenderTarget();
        return D3D_OK;
    }
#endif
    glBindFramebuffer(GL_READ_FRAMEBUFFER, FramebufferFor(pSrc, nullptr));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, FramebufferFor(pDst, nullptr));
    glDisable(GL_SCISSOR_TEST);
    const GLint ks = (GLint)pSrc->m_nScale, kd = (GLint)pDst->m_nScale;
    glBlitFramebuffer(s.left * ks, s.top * ks, s.right * ks, s.bottom * ks, d.left * kd, d.top * kd, d.right * kd, d.bottom * kd, GL_COLOR_BUFFER_BIT,
                      Filter == D3DTEXF_POINT || Filter == D3DTEXF_NONE ? GL_NEAREST : GL_LINEAR);
    BackBufferWritten(pDst);
    CheckGL("StretchRect");
    ApplyRenderTarget();
    m_bFixedStateDirty = true;
    return D3D_OK;
}

#ifdef __EMSCRIPTEN__
// Chrome on ANGLE Metal: after a glBlitFramebuffer into the back buffer, the Present blit reads the back buffer
// without that write, so the startup movies showed black. A draw into the back buffer has no such problem.
bool Device::StretchByDraw(Surface *pSrc, const RECT &s, Surface *pDst, const RECT &d, GLenum filter)
{
    if (!m_stretchProg)
    {
        static const char *kVS =
            "#version 300 es\n"
            "uniform highp vec4 uRect;\n"
            "out highp vec2 vUV;\n"
            "void main() {\n"
            "  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
            "  vUV = mix(uRect.xy, uRect.zw, p);\n"
            "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
            "}\n";
        static const char *kFS =
            "#version 300 es\n"
            "precision highp float;\n"
            "uniform sampler2D uSrc;\n"
            "in highp vec2 vUV;\n"
            "out vec4 fragColor;\n"
            "void main() { fragColor = texture(uSrc, vUV); }\n";
        GLuint v = CompileGammaShader(GL_VERTEX_SHADER, kVS), f = CompileGammaShader(GL_FRAGMENT_SHADER, kFS);
        GLuint prog = (v && f) ? glCreateProgram() : 0;
        if (prog)
        {
            glAttachShader(prog, v);
            glAttachShader(prog, f);
            glLinkProgram(prog);
            GLint ok = 0;
            glGetProgramiv(prog, GL_LINK_STATUS, &ok);
            if (!ok)
            {
                glDeleteProgram(prog);
                prog = 0;
            }
        }
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        if (!prog)
        {
            LogOnce("stretchdraw", "the StretchRect program failed: StretchRect uses glBlitFramebuffer");
            return false;
        }
        m_stretchProg = prog;
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "uSrc"), 0);
        m_stretchRectLoc = glGetUniformLocation(prog, "uRect");
        glGenVertexArrays(1, &m_stretchVAO);
    }
    // The draw samples the texture, so the multisampled draws must reach it first.
    if (pSrc == m_pBackBuffer)
        ResolveMultisample();
    const GLint kd = (GLint)pDst->m_nScale;
    glBindFramebuffer(GL_FRAMEBUFFER, FramebufferFor(pDst, nullptr));
    glViewport(d.left * kd, d.top * kd, (d.right - d.left) * kd, (d.bottom - d.top) * kd);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(m_stretchProg);
    const float w = (float)pSrc->m_nWidth, h = (float)pSrc->m_nHeight;
    glUniform4f(m_stretchRectLoc, s.left / w, s.top / h, s.right / w, s.bottom / h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, pSrc->m_glRenderTex);
    glBindSampler(0, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindVertexArray(m_stretchVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(m_vao);
    glViewport(ToPixels(m_viewport.X), ToPixels(m_viewport.Y), ToPixels(m_viewport.Width), ToPixels(m_viewport.Height));
    m_curProgram = m_stretchProg;
    m_boundSampler[0] = 0;
    m_bFixedStateDirty = true;
    return true;
}
#endif

HRESULT STDMETHODCALLTYPE Device::ColorFill(IDirect3DSurface9 *pSurface, const RECT *pRect, D3DCOLOR color)
{
    Surface *s = AsSurface(pSurface);
    if (!s || !s->IsRenderable())
    {
        LogOnce("colorfill", "ColorFill supports render targets only");
        return D3DERR_INVALIDCALL;
    }
    MakeCurrent();
    BindFramebufferFor(s);
    RECT r = pRect ? *pRect : RECT{0, 0, (LONG)s->m_nWidth, (LONG)s->m_nHeight};
    glEnable(GL_SCISSOR_TEST);
    const GLint k = (GLint)s->m_nScale;
    glScissor(r.left * k, r.top * k, (r.right - r.left) * k, (r.bottom - r.top) * k);
    float c[4];
    ColorToVec(color, c);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(c[0], c[1], c[2], c[3]);
    glClear(GL_COLOR_BUFFER_BIT);
    BackBufferWritten(s);
    ApplyRenderTarget();
    m_bFixedStateDirty = true;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetRenderTarget(DWORD RenderTargetIndex, IDirect3DSurface9 *pRenderTarget)
{
    if (RenderTargetIndex != 0)
    {
        if (pRenderTarget)
            LogOnce("mrt", "unsupported render target index %u", (unsigned)RenderTargetIndex);
        return pRenderTarget ? D3DERR_INVALIDCALL : D3D_OK;
    }
    Surface *s = AsSurface(pRenderTarget);
    if (!s || !s->m_glRenderTex)
        return D3DERR_INVALIDCALL;
    MakeCurrent();
    s->AddRef();
    if (m_pRenderTarget)
        m_pRenderTarget->Release();
    m_pRenderTarget = s;
    m_bRenderTargetDirty = true;
    D3DVIEWPORT9 vp = {0, 0, s->m_nWidth, s->m_nHeight, 0.0f, 1.0f};
    SetViewport(&vp);
    m_scissor = {0, 0, (LONG)s->m_nWidth, (LONG)s->m_nHeight};
    m_bFixedStateDirty = true;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetRenderTarget(DWORD RenderTargetIndex, IDirect3DSurface9 **ppRenderTarget)
{
    if (RenderTargetIndex != 0 || !m_pRenderTarget)
    {
        *ppRenderTarget = nullptr;
        return D3DERR_NOTFOUND;
    }
    *ppRenderTarget = m_pRenderTarget;
    m_pRenderTarget->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetDepthStencilSurface(IDirect3DSurface9 *pNewZStencil)
{
    Surface *s = AsSurface(pNewZStencil);
    MakeCurrent();
    if (s)
        s->AddRef();
    if (m_pDepthStencil)
        m_pDepthStencil->Release();
    m_pDepthStencil = s;
    m_bRenderTargetDirty = true;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetDepthStencilSurface(IDirect3DSurface9 **ppZStencilSurface)
{
    *ppZStencilSurface = m_pDepthStencil;
    if (!m_pDepthStencil)
        return D3DERR_NOTFOUND;
    m_pDepthStencil->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::Clear(DWORD Count, const D3DRECT *pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil)
{
    MakeCurrent();
    BindDirtyRenderTarget();
    MarkDraw();
    GLbitfield mask = 0;
    if (Flags & D3DCLEAR_TARGET)
    {
        float c[4];
        ColorToVec(Color, c);
        glClearColor(c[0], c[1], c[2], c[3]);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if ((Flags & D3DCLEAR_ZBUFFER) && m_pDepthStencil)
    {
        glClearDepthf(Z);
        glDepthMask(GL_TRUE);
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if ((Flags & D3DCLEAR_STENCIL) && m_pDepthStencil)
    {
        glClearStencil(Stencil);
        glStencilMask(0xFF);
        mask |= GL_STENCIL_BUFFER_BIT;
    }
    if (!mask)
        return D3D_OK;
    glEnable(GL_SCISSOR_TEST);
    // Direct3D clips the clear to the viewport.
    RECT vp = {(LONG)m_viewport.X, (LONG)m_viewport.Y, (LONG)(m_viewport.X + m_viewport.Width), (LONG)(m_viewport.Y + m_viewport.Height)};
    DrawCostBegin();
    if (!Count || !pRects)
    {
        glScissor(ToPixels(vp.left), ToPixels(vp.top), ToPixels(vp.right - vp.left), ToPixels(vp.bottom - vp.top));
        glClear(mask);
    }
    else
    {
        for (DWORD i = 0; i < Count; ++i)
        {
            LONG l = std::max(pRects[i].x1, vp.left), t = std::max(pRects[i].y1, vp.top);
            LONG r = std::min(pRects[i].x2, vp.right), b = std::min(pRects[i].y2, vp.bottom);
            if (r <= l || b <= t)
                continue;
            glScissor(ToPixels(l), ToPixels(t), ToPixels(r - l), ToPixels(b - t));
            glClear(mask);
        }
    }
    DrawCostEnd("Clear " + std::to_string(mask));
    CheckGL("Clear");
    m_bFixedStateDirty = true;
    return D3D_OK;
}

static D3DMATRIX *TransformSlot(D3DTRANSFORMSTATETYPE State, D3DMATRIX *world, D3DMATRIX &view, D3DMATRIX &proj, D3DMATRIX *tex)
{
    if (State == D3DTS_VIEW) return &view;
    if (State == D3DTS_PROJECTION) return &proj;
    if (State >= D3DTS_TEXTURE0 && State <= D3DTS_TEXTURE7) return &tex[State - D3DTS_TEXTURE0];
    if (State >= D3DTS_WORLDMATRIX(0) && State <= D3DTS_WORLDMATRIX(3)) return &world[State - D3DTS_WORLDMATRIX(0)];
    return nullptr;
}

HRESULT STDMETHODCALLTYPE Device::SetTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMatrix)
{
    D3DMATRIX *m = TransformSlot(State, m_world, m_view, m_proj, m_texMat);
    if (!m)
    {
        LogOnce("xform" + std::to_string(State), "unsupported transform %d", (int)State);
        return D3D_OK;
    }
    *m = *pMatrix;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX *pMatrix)
{
    D3DMATRIX *m = TransformSlot(State, m_world, m_view, m_proj, m_texMat);
    if (!m)
    {
        Identity(*pMatrix);
        return D3D_OK;
    }
    *pMatrix = *m;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::MultiplyTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMatrix)
{
    D3DMATRIX *m = TransformSlot(State, m_world, m_view, m_proj, m_texMat);
    if (m)
        *m = Mul(*pMatrix, *m);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetViewport(const D3DVIEWPORT9 *pViewport)
{
    m_viewport = *pViewport;
    MakeCurrent();
    glViewport(ToPixels(m_viewport.X), ToPixels(m_viewport.Y), ToPixels(m_viewport.Width), ToPixels(m_viewport.Height));
    glDepthRangef(m_viewport.MinZ, m_viewport.MaxZ);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetViewport(D3DVIEWPORT9 *pViewport)
{
    *pViewport = m_viewport;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetMaterial(const D3DMATERIAL9 *pMaterial)
{
    m_material = *pMaterial;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetMaterial(D3DMATERIAL9 *pMaterial)
{
    *pMaterial = m_material;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetLight(DWORD Index, const D3DLIGHT9 *pLight)
{
    if (Index >= m_lights.size())
    {
        m_lights.resize(Index + 1);
        m_lightOn.resize(Index + 1, false);
    }
    m_lights[Index] = *pLight;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetLight(DWORD Index, D3DLIGHT9 *pLight)
{
    if (Index >= m_lights.size())
        return D3DERR_INVALIDCALL;
    *pLight = m_lights[Index];
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::LightEnable(DWORD Index, BOOL Enable)
{
    if (Index >= m_lights.size())
    {
        D3DLIGHT9 def = {};
        def.Type = D3DLIGHT_DIRECTIONAL;
        def.Diffuse = {1.0f, 1.0f, 1.0f, 0.0f};
        def.Direction = {0.0f, 0.0f, 1.0f};
        SetLight(Index, &def);
    }
    m_lightOn[Index] = Enable != FALSE;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetLightEnable(DWORD Index, BOOL *pEnable)
{
    if (Index >= m_lights.size())
        return D3DERR_INVALIDCALL;
    *pEnable = m_lightOn[Index] ? 128 : FALSE;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetClipPlane(DWORD Index, const float *pPlane)
{
    if (Index < 6)
        memcpy(m_clipPlanes[Index], pPlane, sizeof(m_clipPlanes[Index]));
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetClipPlane(DWORD Index, float *pPlane)
{
    if (Index >= 6)
        return D3DERR_INVALIDCALL;
    memcpy(pPlane, m_clipPlanes[Index], sizeof(m_clipPlanes[Index]));
    return D3D_OK;
}

void Device::LogUnsupportedState(D3DRENDERSTATETYPE State, DWORD Value)
{
    switch (State)
    {
    case D3DRS_FILLMODE:
        if (Value != D3DFILL_SOLID)
            LogOnce("fill" + std::to_string(Value), "unsupported D3DRS_FILLMODE %u: the shim fills solid", (unsigned)Value);
        break;
    case D3DRS_CLIPPLANEENABLE:
        if (Value)
            LogOnce("clipplane", "unsupported D3DRS_CLIPPLANEENABLE: the shim ignores user clip planes");
        break;
    case D3DRS_POINTSPRITEENABLE:
    case D3DRS_POINTSCALEENABLE:
        if (Value)
            LogOnce("point" + std::to_string(State), "unsupported point sprite state %d", (int)State);
        break;
    case D3DRS_INDEXEDVERTEXBLENDENABLE:
        if (Value)
            LogOnce("ivb", "unsupported D3DRS_INDEXEDVERTEXBLENDENABLE: the shim ignores the matrix indices");
        break;
    case D3DRS_TWOSIDEDSTENCILMODE:
        if (Value)
            LogOnce("twosided", "unsupported D3DRS_TWOSIDEDSTENCILMODE: the shim uses the clockwise stencil state for both faces");
        break;
    case D3DRS_SEPARATEALPHABLENDENABLE:
        if (Value)
            LogOnce("sepalpha", "D3DRS_SEPARATEALPHABLENDENABLE: separate alpha blend is not tested");
        break;
    case D3DRS_WRAP0: case D3DRS_WRAP1: case D3DRS_WRAP2: case D3DRS_WRAP3:
    case D3DRS_WRAP4: case D3DRS_WRAP5: case D3DRS_WRAP6: case D3DRS_WRAP7:
        if (Value)
            LogOnce("wrap", "unsupported D3DRS_WRAPn: the shim ignores texture wrapping of coordinates");
        break;
    case D3DRS_PATCHEDGESTYLE:
    case D3DRS_ENABLEADAPTIVETESSELLATION:
        if (Value)
            LogOnce("patch", "unsupported patch state %d", (int)State);
        break;
    case D3DRS_SRGBWRITEENABLE:
        if (Value)
            LogOnce("srgbwrite", "unsupported D3DRS_SRGBWRITEENABLE");
        break;
    case D3DRS_SHADEMODE:
        if (Value == D3DSHADE_FLAT)
            LogOnce("flat", "D3DSHADE_FLAT: GL takes the color of the last vertex, Direct3D of the first");
        break;
    case D3DRS_VERTEXBLEND:
        if (Value == D3DVBF_TWEENING)
            LogOnce("tween", "unsupported D3DVBF_TWEENING");
        break;
    default:
        break;
    }
}

HRESULT STDMETHODCALLTYPE Device::SetRenderState(D3DRENDERSTATETYPE State, DWORD Value)
{
    if ((unsigned)State >= 256)
        return D3DERR_INVALIDCALL;
    if (m_rs[State] != Value)
    {
        LogUnsupportedState(State, Value);
        m_rs[State] = Value;
        m_bFixedStateDirty = true;
    }
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetRenderState(D3DRENDERSTATETYPE State, DWORD *pValue)
{
    if ((unsigned)State >= 256)
        return D3DERR_INVALIDCALL;
    *pValue = m_rs[State];
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetTexture(DWORD Stage, IDirect3DBaseTexture9 **ppTexture)
{
    if (Stage >= 8)
    {
        *ppTexture = nullptr;
        return D3D_OK;
    }
    *ppTexture = m_tex[Stage];
    if (m_tex[Stage])
        m_tex[Stage]->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetTexture(DWORD Stage, IDirect3DBaseTexture9 *pTexture)
{
    if (Stage >= 8)
    {
        if (pTexture)
            LogOnce("stage" + std::to_string(Stage), "unsupported texture stage %u", (unsigned)Stage);
        return D3D_OK;
    }
    if (m_tex[Stage] == pTexture)
        return D3D_OK;
    if (pTexture)
        pTexture->AddRef();
    if (m_tex[Stage])
        m_tex[Stage]->Release();
    m_tex[Stage] = pTexture;
    m_texObj[Stage] = AsGLTexture(pTexture);
    if (pTexture && (!m_texObj[Stage] || !m_texObj[Stage]->m_glTex))
        LogOnce("texnogl", "SetTexture with a texture that has no GL storage (system memory pool)");
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD *pValue)
{
    if (Stage >= 8 || (unsigned)Type >= 33)
        return D3DERR_INVALIDCALL;
    *pValue = m_tss[Stage][Type];
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value)
{
    if (Stage >= 8 || (unsigned)Type >= 33)
        return D3DERR_INVALIDCALL;
    m_tss[Stage][Type] = Value;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD *pValue)
{
    if (Sampler >= 16 || (unsigned)Type >= 14)
        return D3DERR_INVALIDCALL;
    *pValue = m_samp[Sampler][Type];
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD Value)
{
    if (Sampler >= 16 || (unsigned)Type >= 14)
        return D3DERR_INVALIDCALL;
    m_samp[Sampler][Type] = Value;
    if (Type == D3DSAMP_SRGBTEXTURE && Value)
        LogOnce("srgbtex", "unsupported D3DSAMP_SRGBTEXTURE");
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::ValidateDevice(DWORD *pNumPasses)
{
    if (pNumPasses)
        *pNumPasses = 1;
    for (int i = 0; i < 8 && m_tss[i][D3DTSS_COLOROP] != D3DTOP_DISABLE; ++i)
    {
        DWORD cop = m_tss[i][D3DTSS_COLOROP], aop = m_tss[i][D3DTSS_ALPHAOP];
        if (cop == D3DTOP_PREMODULATE)
            return D3DERR_UNSUPPORTEDCOLOROPERATION;
        if (aop == D3DTOP_BUMPENVMAP || aop == D3DTOP_BUMPENVMAPLUMINANCE || aop == D3DTOP_PREMODULATE)
            return D3DERR_UNSUPPORTEDALPHAOPERATION;
    }
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetScissorRect(const RECT *pRect)
{
    m_scissor = *pRect;
    m_bFixedStateDirty = true;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetScissorRect(RECT *pRect)
{
    *pRect = m_scissor;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetVertexShader(IDirect3DVertexShader9 *pShader)
{
    if (pShader)
        LogOnce("vs", "unsupported vertex shader: the shim draws with the fixed-function pipeline");
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreatePixelShader(const DWORD *pFunction, IDirect3DPixelShader9 **ppShader)
{
    *ppShader = nullptr;
    PSTranslation t;
    if (!pFunction || !TranslatePixelShader(pFunction, t))
    {
        Log("unsupported pixel shader (version 0x%08x): %s. CreatePixelShader fails, so the engine takes its fallback",
            pFunction ? (unsigned)pFunction[0] : 0u, t.error.c_str());
        return D3DERR_INVALIDCALL;
    }
    if (TraceEnabled())
        Log("pixel shader %08x (version 0x%08x):\n%s", t.hash, (unsigned)t.version, t.body.c_str());
    *ppShader = new PixelShader(this, t, pFunction);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetPixelShader(IDirect3DPixelShader9 *pShader)
{
    PixelShader *p = static_cast<PixelShader *>(pShader);
    if (p == m_pPixelShader)
        return D3D_OK;
    if (p)
        p->AddRef();
    if (m_pPixelShader)
        m_pPixelShader->Release();
    m_pPixelShader = p;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetPixelShader(IDirect3DPixelShader9 **ppShader)
{
    *ppShader = m_pPixelShader;
    if (m_pPixelShader)
        m_pPixelShader->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetPixelShaderConstantF(UINT StartRegister, const float *pConstantData, UINT Vector4fCount)
{
    if (StartRegister + Vector4fCount > 32)
        return D3DERR_INVALIDCALL;
    memcpy(m_psConst[StartRegister], pConstantData, Vector4fCount * 4 * sizeof(float));
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetPixelShaderConstantF(UINT StartRegister, float *pConstantData, UINT Vector4fCount)
{
    if (StartRegister + Vector4fCount > 32)
        return D3DERR_INVALIDCALL;
    memcpy(pConstantData, m_psConst[StartRegister], Vector4fCount * 4 * sizeof(float));
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetVertexDeclaration(IDirect3DVertexDeclaration9 *pDecl)
{
    if (pDecl)
        LogOnce("decl", "unsupported vertex declaration: the shim reads the FVF only");
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer9 *pStreamData, UINT OffsetInBytes, UINT Stride)
{
    if (StreamNumber != 0)
    {
        if (pStreamData)
            LogOnce("stream" + std::to_string(StreamNumber), "unsupported vertex stream %u", StreamNumber);
        return D3D_OK;
    }
    VertexBuffer *vb = static_cast<VertexBuffer *>(pStreamData);
    if (vb)
        vb->AddRef();
    if (m_pStream)
        m_pStream->Release();
    m_pStream = vb;
    m_streamOffset = OffsetInBytes;
    m_streamStride = Stride;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetStreamSource(UINT StreamNumber, IDirect3DVertexBuffer9 **ppStreamData, UINT *pOffsetInBytes, UINT *pStride)
{
    if (StreamNumber != 0)
    {
        *ppStreamData = nullptr;
        return D3D_OK;
    }
    *ppStreamData = m_pStream;
    if (m_pStream)
        m_pStream->AddRef();
    *pOffsetInBytes = m_streamOffset;
    *pStride = m_streamStride;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::SetIndices(IDirect3DIndexBuffer9 *pIndexData)
{
    IndexBuffer *ib = static_cast<IndexBuffer *>(pIndexData);
    if (ib)
        ib->AddRef();
    if (m_pIndices)
        m_pIndices->Release();
    m_pIndices = ib;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::GetIndices(IDirect3DIndexBuffer9 **ppIndexData)
{
    *ppIndexData = m_pIndices;
    if (m_pIndices)
        m_pIndices->AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::CreateQuery(D3DQUERYTYPE Type, IDirect3DQuery9 **ppQuery)
{
    if (Type != D3DQUERYTYPE_EVENT)
    {
        LogOnce("query" + std::to_string(Type), "unsupported query type %d", (int)Type);
        if (ppQuery)
            *ppQuery = nullptr;
        return D3DERR_NOTAVAILABLE;
    }
    if (ppQuery)
        *ppQuery = new Query(this, Type);
    return D3D_OK;
}

void Device::ApplyFixedState()
{
    if (!m_bFixedStateDirty)
        return;
    m_bFixedStateDirty = false;
    const DWORD *rs = m_rs;

    if (rs[D3DRS_ZENABLE] && m_pDepthStencil)
    {
        if (rs[D3DRS_ZENABLE] == D3DZB_USEW)
            LogOnce("wbuffer", "unsupported W buffer: the shim uses the Z buffer");
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(CompareFunc(rs[D3DRS_ZFUNC]));
    }
    else
        glDisable(GL_DEPTH_TEST);
    glDepthMask(rs[D3DRS_ZWRITEENABLE] && m_pDepthStencil ? GL_TRUE : GL_FALSE);

    if (rs[D3DRS_ALPHABLENDENABLE])
    {
        bool ok = true;
        glEnable(GL_BLEND);
        DWORD src = rs[D3DRS_SRCBLEND], dst = rs[D3DRS_DESTBLEND];
        GLenum s, d;
        if (src == D3DBLEND_BOTHSRCALPHA)
            s = GL_SRC_ALPHA, d = GL_ONE_MINUS_SRC_ALPHA;
        else if (src == D3DBLEND_BOTHINVSRCALPHA)
            s = GL_ONE_MINUS_SRC_ALPHA, d = GL_SRC_ALPHA;
        else
            s = BlendFactor(src, ok), d = BlendFactor(dst, ok);
        if (rs[D3DRS_SEPARATEALPHABLENDENABLE])
        {
            glBlendFuncSeparate(s, d, BlendFactor(rs[D3DRS_SRCBLENDALPHA], ok), BlendFactor(rs[D3DRS_DESTBLENDALPHA], ok));
            glBlendEquationSeparate(BlendOp(rs[D3DRS_BLENDOP]), BlendOp(rs[D3DRS_BLENDOPALPHA]));
        }
        else
        {
            glBlendFunc(s, d);
            glBlendEquation(BlendOp(rs[D3DRS_BLENDOP]));
        }
        if (!ok)
            LogOnce("blend" + std::to_string(src) + "_" + std::to_string(dst), "unsupported blend factors %u %u", (unsigned)src, (unsigned)dst);
        float bf[4];
        ColorToVec(rs[D3DRS_BLENDFACTOR], bf);
        glBlendColor(bf[0], bf[1], bf[2], bf[3]);
    }
    else
        glDisable(GL_BLEND);

    switch (rs[D3DRS_CULLMODE])
    {
    case D3DCULL_NONE: glDisable(GL_CULL_FACE); break;
    case D3DCULL_CW: glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); break;
    default: glEnable(GL_CULL_FACE); glCullFace(GL_BACK); break;
    }

    DWORD cw = rs[D3DRS_COLORWRITEENABLE];
    glColorMask((cw & 1) != 0, (cw & 2) != 0, (cw & 4) != 0, (cw & 8) != 0);

    if (rs[D3DRS_STENCILENABLE] && m_pDepthStencil)
    {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(CompareFunc(rs[D3DRS_STENCILFUNC]), rs[D3DRS_STENCILREF] & 0xFF, rs[D3DRS_STENCILMASK] & 0xFF);
        glStencilOp(StencilOp(rs[D3DRS_STENCILFAIL]), StencilOp(rs[D3DRS_STENCILZFAIL]), StencilOp(rs[D3DRS_STENCILPASS]));
        glStencilMask(rs[D3DRS_STENCILWRITEMASK] & 0xFF);
    }
    else
        glDisable(GL_STENCIL_TEST);

    if (rs[D3DRS_SCISSORTESTENABLE])
    {
        glEnable(GL_SCISSOR_TEST);
        glScissor(ToPixels(m_scissor.left), ToPixels(m_scissor.top), ToPixels(m_scissor.right - m_scissor.left), ToPixels(m_scissor.bottom - m_scissor.top));
    }
    else
        glDisable(GL_SCISSOR_TEST);

    float bias = DW2F(rs[D3DRS_DEPTHBIAS]), slope = DW2F(rs[D3DRS_SLOPESCALEDEPTHBIAS]);
    if (bias != 0.0f || slope != 0.0f)
    {
        glEnable(GL_POLYGON_OFFSET_FILL);
        // Direct3D gives the bias in depth units, GL in steps of the 24-bit depth buffer.
        glPolygonOffset(slope, bias * 16777215.0f);
    }
    else
        glDisable(GL_POLYGON_OFFSET_FILL);
}

bool Device::BuildKey(const VertexLayout &l, FFPKey &k)
{
    memset(&k, 0, sizeof(k));
    const DWORD *rs = m_rs;
    k.bRHW = l.bRHW;
    k.numWeights = l.numWeights;
    k.bNormal = l.offNormal >= 0;
    k.bDiffuse = l.offDiffuse >= 0;
    k.bSpecular = l.offSpecular >= 0;
    k.numTex = l.numTex;
    for (int i = 0; i < l.numTex; ++i)
        k.texSize[i] = l.texSize[i];
    k.bSpecularEnable = rs[D3DRS_SPECULARENABLE] != 0;
    k.shadeFlat = rs[D3DRS_SHADEMODE] == D3DSHADE_FLAT;

    if (!l.bRHW)
    {
        k.bLighting = rs[D3DRS_LIGHTING] != 0;
        if (rs[D3DRS_VERTEXBLEND] >= D3DVBF_1WEIGHTS && rs[D3DRS_VERTEXBLEND] <= D3DVBF_3WEIGHTS)
            k.vertexBlend = (uint8_t)(rs[D3DRS_VERTEXBLEND] + 1);
    }
    if (k.bLighting)
    {
        k.bLocalViewer = rs[D3DRS_LOCALVIEWER] != 0;
        k.bNormalize = rs[D3DRS_NORMALIZENORMALS] != 0;
        k.bColorVertex = rs[D3DRS_COLORVERTEX] != 0;
        k.diffuseSrc = (uint8_t)rs[D3DRS_DIFFUSEMATERIALSOURCE];
        k.ambientSrc = (uint8_t)rs[D3DRS_AMBIENTMATERIALSOURCE];
        k.specularSrc = (uint8_t)rs[D3DRS_SPECULARMATERIALSOURCE];
        k.emissiveSrc = (uint8_t)rs[D3DRS_EMISSIVEMATERIALSOURCE];
        int n = 0;
        for (size_t i = 0; i < m_lights.size() && n < 8; ++i)
            if (m_lightOn[i])
                k.lightType[n++] = (uint8_t)m_lights[i].Type;
    }
    if (rs[D3DRS_FOGENABLE])
    {
        if (rs[D3DRS_FOGTABLEMODE] != D3DFOG_NONE)
        {
            k.fogMode = (uint8_t)rs[D3DRS_FOGTABLEMODE];
            k.bFogTable = 1;
        }
        else if (rs[D3DRS_FOGVERTEXMODE] != D3DFOG_NONE && !l.bRHW)
        {
            k.fogMode = (uint8_t)rs[D3DRS_FOGVERTEXMODE];
            k.bFogRange = rs[D3DRS_RANGEFOGENABLE] != 0;
        }
        else
            k.fogMode = 4;
    }

    if (m_pPixelShader)
    {
        // A ps 1.x shader reads the texture coordinates of stage n in t<n>, after the fixed-function texture transform.
        const PSTranslation &t = m_pPixelShader->m_translation;
        k.psHash = t.hash;
        k.bSpecularEnable = 0;
        int stages = 0;
        for (int i = 0; i < 4; ++i)
        {
            if (!((t.samplerMask | t.coordMask) & (1u << i)))
                continue;
            const DWORD *ts = m_tss[i];
            GLTextureObject *tex = m_texObj[i];
            k.texType[i] = (tex && tex->m_glTex) ? (tex->m_glTarget == GL_TEXTURE_CUBE_MAP ? 2 : 1) : 0;
            if (!k.texType[i] && (t.coordMask & (1u << i)))
                LogOnce("pscoord", "unsupported texcoord or texkill in a pixel shader on a stage without a texture: the coordinates are 0");
            k.texCoordIndex[i] = (uint8_t)(ts[D3DTSS_TEXCOORDINDEX] & 0xFFFF);
            k.texGen[i] = l.bRHW ? 0 : (uint8_t)(ts[D3DTSS_TEXCOORDINDEX] >> 16);
            k.texTransform[i] = (uint8_t)(ts[D3DTSS_TEXTURETRANSFORMFLAGS] & 0xFF);
            if (ts[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED)
                k.texTransform[i] |= D3DTTFF_PROJECTED;
            stages = i + 1;
        }
        k.numStages = (uint8_t)stages;
        if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
            k.alphaFunc = (uint8_t)rs[D3DRS_ALPHAFUNC];
        return true;
    }

    int stages = 0;
    for (; stages < 8; ++stages)
    {
        const DWORD *t = m_tss[stages];
        if (t[D3DTSS_COLOROP] == D3DTOP_DISABLE)
            break;
        k.colorOp[stages] = (uint8_t)t[D3DTSS_COLOROP];
        k.colorArg0[stages] = (uint8_t)t[D3DTSS_COLORARG0];
        k.colorArg1[stages] = (uint8_t)t[D3DTSS_COLORARG1];
        k.colorArg2[stages] = (uint8_t)t[D3DTSS_COLORARG2];
        k.alphaOp[stages] = (uint8_t)t[D3DTSS_ALPHAOP];
        k.alphaArg0[stages] = (uint8_t)t[D3DTSS_ALPHAARG0];
        k.alphaArg1[stages] = (uint8_t)t[D3DTSS_ALPHAARG1];
        k.alphaArg2[stages] = (uint8_t)t[D3DTSS_ALPHAARG2];
        k.resultArg[stages] = (uint8_t)t[D3DTSS_RESULTARG];
        GLTextureObject *tex = m_texObj[stages];
        k.texType[stages] = (tex && tex->m_glTex) ? (tex->m_glTarget == GL_TEXTURE_CUBE_MAP ? 2 : 1) : 0;
        k.texCoordIndex[stages] = (uint8_t)(t[D3DTSS_TEXCOORDINDEX] & 0xFFFF);
        k.texGen[stages] = (uint8_t)(t[D3DTSS_TEXCOORDINDEX] >> 16);
        k.texTransform[stages] = (uint8_t)(t[D3DTSS_TEXTURETRANSFORMFLAGS] & 0xFF);
        if (t[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED)
            k.texTransform[stages] |= D3DTTFF_PROJECTED;
        if (l.bRHW && k.texGen[stages])
            k.texGen[stages] = 0;
    }
    k.numStages = (uint8_t)stages;
    if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
        k.alphaFunc = (uint8_t)rs[D3DRS_ALPHAFUNC];
    return true;
}

void Device::ApplySamplers(const FFPKey &k)
{
    for (int i = 0; i < k.numStages; ++i)
    {
        if (!k.texType[i])
            continue;
        GLTextureObject *tex = m_texObj[i];
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(tex->m_glTarget, tex->m_glTex);
        const DWORD *s = m_samp[i];
        GLuint smp = m_samplers[i];
        if (s[D3DSAMP_MINFILTER] > D3DTEXF_ANISOTROPIC || s[D3DSAMP_MAGFILTER] > D3DTEXF_ANISOTROPIC)
            LogOnce("filter", "unsupported pyramidal or gaussian filter: the shim filters linear");
        // As DXVK: an anisotropic min or mag filter samples linear with MAXANISOTROPY (1 to 16) samples.
        const bool bAniso = s[D3DSAMP_MINFILTER] == D3DTEXF_ANISOTROPIC || s[D3DSAMP_MAGFILTER] == D3DTEXF_ANISOTROPIC;
        float aniso = bAniso ? (float)std::min<DWORD>(std::max<DWORD>(s[D3DSAMP_MAXANISOTROPY], 1), 16) : 1.0f;
        aniso = std::min(aniso, std::max(m_fMaxAnisotropy, 1.0f));
        bool linMin = s[D3DSAMP_MINFILTER] >= D3DTEXF_LINEAR, linMag = s[D3DSAMP_MAGFILTER] >= D3DTEXF_LINEAR;
        GLenum minf;
        if (tex->m_nLevels <= 1 || s[D3DSAMP_MIPFILTER] == D3DTEXF_NONE)
            minf = linMin ? GL_LINEAR : GL_NEAREST;
        else if (s[D3DSAMP_MIPFILTER] == D3DTEXF_POINT)
            minf = linMin ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
        else
            minf = linMin ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
        SamplerState &st = m_samplerState[i];
        auto setParam = [&](GLenum &cached, GLenum pname, GLenum value) {
            if (cached != value)
            {
                glSamplerParameteri(smp, pname, value);
                cached = value;
            }
        };
        setParam(st.minf, GL_TEXTURE_MIN_FILTER, minf);
        setParam(st.magf, GL_TEXTURE_MAG_FILTER, linMag ? GL_LINEAR : GL_NEAREST);
        setParam(st.wrapS, GL_TEXTURE_WRAP_S, AddressMode(s[D3DSAMP_ADDRESSU]));
        setParam(st.wrapT, GL_TEXTURE_WRAP_T, AddressMode(s[D3DSAMP_ADDRESSV]));
        setParam(st.wrapR, GL_TEXTURE_WRAP_R, AddressMode(s[D3DSAMP_ADDRESSW]));
        if (m_fMaxAnisotropy > 0.0f && st.aniso != aniso)
        {
            glSamplerParameterf(smp, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
            st.aniso = aniso;
        }
        float minLod = s[D3DSAMP_MAXMIPLEVEL] ? (float)s[D3DSAMP_MAXMIPLEVEL] : -1000.0f;
        if (st.minLod != minLod)
        {
            glSamplerParameterf(smp, GL_TEXTURE_MIN_LOD, minLod);
            st.minLod = minLod;
        }
        if (m_boundSampler[i] != smp)
        {
            glBindSampler(i, smp);
            m_boundSampler[i] = smp;
        }
    }
    glActiveTexture(GL_TEXTURE0);
}

bool FFPProgram::Unchanged(GLint loc, const float *v, int n)
{
    size_t base = (size_t)loc * 16;
    if (cache.size() < base + 16)
    {
        cache.resize(base + 16);
        cacheCount.resize((size_t)loc + 1);
    }
    if (cacheCount[loc] == n && memcmp(&cache[base], v, n * sizeof(float)) == 0)
        return true;
    memcpy(&cache[base], v, n * sizeof(float));
    cacheCount[loc] = (uint8_t)n;
    return false;
}

static void SetVec(FFPProgram *p, GLint loc, int n, const float *v)
{
    if (loc < 0 || p->Unchanged(loc, v, n))
        return;
    switch (n)
    {
    case 1: glUniform1fv(loc, 1, v); break;
    case 2: glUniform2fv(loc, 1, v); break;
    default: glUniform4fv(loc, 1, v); break;
    }
}

static void SetVec4(FFPProgram *p, GLint loc, float x, float y, float z, float w)
{
    const float v[4] = {x, y, z, w};
    SetVec(p, loc, 4, v);
}

static void SetMat(FFPProgram *p, GLint loc, const D3DMATRIX &m)
{
    if (loc >= 0 && !p->Unchanged(loc, &m.m[0][0], 16))
        glUniformMatrix4fv(loc, 1, GL_FALSE, &m.m[0][0]);
}

void Device::SetUniforms(FFPProgram *p, const FFPKey &k)
{
    if (k.bRHW)
    {
        SetVec4(p, p->uViewport, (float)m_viewport.X, (float)m_viewport.Y, (float)m_viewport.Width, (float)m_viewport.Height);
    }
    else
    {
        int n = k.vertexBlend > 1 ? k.vertexBlend : 1;
        for (int i = 0; i < n; ++i)
        {
            D3DMATRIX wv = Mul(m_world[i], m_view);
            SetMat(p, p->uWorldView[i], wv);
        }
        SetMat(p, p->uProj, m_proj);
    }
    // Direct3D 9 puts pixel centers on integer coordinates. GL puts them at +0.5.
    const float half[2] = {1.0f / m_viewport.Width, -1.0f / m_viewport.Height};
    SetVec(p, p->uHalfPixel, 2, half);
    float v[4];
    ColorToVec(m_rs[D3DRS_TEXTUREFACTOR], v);
    SetVec(p, p->uTFactor, 4, v);
    const float alphaRef = (float)(m_rs[D3DRS_ALPHAREF] & 0xFF);
    SetVec(p, p->uAlphaRef, 1, &alphaRef);
    if (k.fogMode)
    {
        ColorToVec(m_rs[D3DRS_FOGCOLOR], v);
        SetVec(p, p->uFogColor, 4, v);
        SetVec4(p, p->uFogParams, DW2F(m_rs[D3DRS_FOGSTART]), DW2F(m_rs[D3DRS_FOGEND]), DW2F(m_rs[D3DRS_FOGDENSITY]), 0.0f);
    }
    if (k.psHash)
        for (int i = 0; i < 8; ++i)
            SetVec(p, p->uPSConst[i], 4, m_psConst[i]);
    for (int i = 0; i < k.numStages; ++i)
    {
        SetMat(p, p->uTexMatrix[i], m_texMat[i]);
        const float lodBias = DW2F(m_samp[i][D3DSAMP_MIPMAPLODBIAS]);
        SetVec(p, p->uLodBias[i], 1, &lodBias);
        if (p->uBumpMat[i] >= 0)
        {
            const DWORD *t = m_tss[i];
            SetVec4(p, p->uBumpMat[i], DW2F(t[D3DTSS_BUMPENVMAT00]), DW2F(t[D3DTSS_BUMPENVMAT10]), DW2F(t[D3DTSS_BUMPENVMAT01]),
                    DW2F(t[D3DTSS_BUMPENVMAT11]));
            const float lum[2] = {DW2F(t[D3DTSS_BUMPENVLSCALE]), DW2F(t[D3DTSS_BUMPENVLOFFSET])};
            SetVec(p, p->uBumpLum[i], 2, lum);
        }
        if (p->uTexStageConst[i] >= 0)
        {
            ColorToVec(m_tss[i][D3DTSS_CONSTANT], v);
            SetVec(p, p->uTexStageConst[i], 4, v);
        }
    }
    if (k.bLighting)
    {
        ColorToVec(m_rs[D3DRS_AMBIENT], v);
        SetVec(p, p->uGlobalAmbient, 4, v);
        SetVec(p, p->uMatDiffuse, 4, &m_material.Diffuse.r);
        SetVec(p, p->uMatAmbient, 4, &m_material.Ambient.r);
        SetVec(p, p->uMatSpecular, 4, &m_material.Specular.r);
        SetVec(p, p->uMatEmissive, 4, &m_material.Emissive.r);
        const float power = std::max(m_material.Power, 0.0001f);
        SetVec(p, p->uMatPower, 1, &power);
        int n = 0;
        const D3DMATRIX &V = m_view;
        for (size_t i = 0; i < m_lights.size() && n < 8; ++i)
        {
            if (!m_lightOn[i])
                continue;
            const D3DLIGHT9 &L = m_lights[i];
            float pos[4] = {L.Position.x * V._11 + L.Position.y * V._21 + L.Position.z * V._31 + V._41,
                            L.Position.x * V._12 + L.Position.y * V._22 + L.Position.z * V._32 + V._42,
                            L.Position.x * V._13 + L.Position.y * V._23 + L.Position.z * V._33 + V._43, 1.0f};
            float dir[4] = {L.Direction.x * V._11 + L.Direction.y * V._21 + L.Direction.z * V._31,
                            L.Direction.x * V._12 + L.Direction.y * V._22 + L.Direction.z * V._32,
                            L.Direction.x * V._13 + L.Direction.y * V._23 + L.Direction.z * V._33, 0.0f};
            float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            if (len > 0.0f)
                dir[0] /= len, dir[1] /= len, dir[2] /= len;
            SetVec(p, p->uLightDiffuse[n], 4, &L.Diffuse.r);
            SetVec(p, p->uLightSpecular[n], 4, &L.Specular.r);
            SetVec(p, p->uLightAmbient[n], 4, &L.Ambient.r);
            SetVec(p, p->uLightPos[n], 4, pos);
            SetVec(p, p->uLightDir[n], 4, dir);
            SetVec4(p, p->uLightAtt[n], L.Range > 0.0f ? L.Range : 1e30f, L.Attenuation0, L.Attenuation1, L.Attenuation2);
            SetVec4(p, p->uLightSpot[n], std::cos(L.Theta * 0.5f), std::cos(L.Phi * 0.5f), L.Falloff, 0.0f);
            ++n;
        }
    }
}

// With LT_DEBUG_GL_FRAME=<n>, logs each draw of frame n.
// With LT_DEBUG_GL_TRIGGER=<file>, logs each draw of the frame after the file appears, then deletes the file.
static long long s_nTraceFrame = -2;
static bool TraceThisFrame(uint64_t frame)
{
    if (s_nTraceFrame == -2)
        s_nTraceFrame = getenv("LT_DEBUG_GL_FRAME") ? atoll(getenv("LT_DEBUG_GL_FRAME")) : -1;
    return (long long)frame == s_nTraceFrame;
}

static void CheckTraceTrigger(uint64_t nextFrame)
{
    static const char *s_pTrigger = getenv("LT_DEBUG_GL_TRIGGER");
    if (s_pTrigger && remove(s_pTrigger) == 0)
    {
        TraceThisFrame(0);
        s_nTraceFrame = (long long)nextFrame;
        Log("trace of frame %llu", (unsigned long long)nextFrame);
    }
}

bool Device::PrepareDraw(const VertexLayout &l, GLuint vbo, size_t base)
{
    MakeCurrent();
    BindDirtyRenderTarget();
    MarkDraw();
    ApplyFixedState();
    FFPKey key;
    BuildKey(l, key);
    if (TraceThisFrame(m_nFrame))
    {
        std::string st;
        for (int i = 0; i < key.numStages; ++i)
            st += " [" + std::to_string(key.colorOp[i]) + ":" + std::to_string(key.colorArg1[i]) + "," + std::to_string(key.colorArg2[i]) +
                  " a" + std::to_string(key.alphaOp[i]) + ":" + std::to_string(key.alphaArg1[i]) + "," + std::to_string(key.alphaArg2[i]) +
                  " tex" + std::to_string(key.texType[i]) + " tci" + std::to_string(key.texGen[i]) + "/" + std::to_string(key.texCoordIndex[i]) +
                  " ttf" + std::to_string(key.texTransform[i]) + "]";
        Log("draw fvf=0x%x stride=%u rt=%ux%u vp=%u,%u,%ux%u z=%u/%u/%u blend=%u %u>%u cull=%u light=%u lights=%d fog=%u atest=%u ref=%u tf=%08x%s",
            (unsigned)l.fvf, l.stride, m_pRenderTarget->m_nWidth, m_pRenderTarget->m_nHeight, (unsigned)m_viewport.X,
            (unsigned)m_viewport.Y, (unsigned)m_viewport.Width, (unsigned)m_viewport.Height, (unsigned)m_rs[D3DRS_ZENABLE],
            (unsigned)m_rs[D3DRS_ZWRITEENABLE], (unsigned)m_rs[D3DRS_ZFUNC], (unsigned)m_rs[D3DRS_ALPHABLENDENABLE],
            (unsigned)m_rs[D3DRS_SRCBLEND], (unsigned)m_rs[D3DRS_DESTBLEND], (unsigned)m_rs[D3DRS_CULLMODE], key.bLighting,
            (int)std::count(m_lightOn.begin(), m_lightOn.end(), true), key.fogMode, key.alphaFunc, (unsigned)m_rs[D3DRS_ALPHAREF],
            (unsigned)m_rs[D3DRS_TEXTUREFACTOR], st.c_str());
    }
    if (TheDrawCost().nFrames)
    {
        std::string ops;
        for (int i = 0; i < key.numStages; ++i)
            ops += " " + std::to_string(key.colorOp[i]) + "/" + std::to_string(key.alphaOp[i]) + (key.texType[i] ? "t" : "");
        char buf[256];
        snprintf(buf, sizeof(buf), "rt %ux%u%s stages%s, blend %u %u>%u, z %u/%u, atest %u, fog %u, light %u",
                 m_pRenderTarget->m_nWidth, m_pRenderTarget->m_nHeight, l.bRHW ? " rhw" : "", ops.c_str(),
                 (unsigned)m_rs[D3DRS_ALPHABLENDENABLE], (unsigned)m_rs[D3DRS_SRCBLEND], (unsigned)m_rs[D3DRS_DESTBLEND],
                 (unsigned)m_rs[D3DRS_ZENABLE], (unsigned)m_rs[D3DRS_ZWRITEENABLE], key.alphaFunc, key.fogMode, key.bLighting);
        TheDrawCost().label = buf;
    }
    FFPProgram *p = m_ffp.Get(key);
    if (!p)
        return false;
    if (p->program != m_curProgram)
    {
        glUseProgram(p->program);
        m_curProgram = p->program;
    }
    SetUniforms(p, key);
    ApplySamplers(key);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    uint32_t mask = 0;
    auto attr = [&](int loc, int size, GLenum type, GLboolean norm, int off) {
        mask |= 1u << loc;
        glVertexAttribPointer(loc, size, type, norm, l.stride, (const void *)(base + off));
    };
    attr(kAttrPos, l.posComponents, GL_FLOAT, GL_FALSE, 0);
    if (l.numWeights)
        attr(kAttrWeights, std::min(l.numWeights - (l.bLastBetaUByte4 ? 1 : 0), 4), GL_FLOAT, GL_FALSE, l.offWeights);
    if (l.offNormal >= 0) attr(kAttrNormal, 3, GL_FLOAT, GL_FALSE, l.offNormal);
    if (l.offDiffuse >= 0) attr(kAttrDiffuse, 4, GL_UNSIGNED_BYTE, GL_TRUE, l.offDiffuse);
    if (l.offSpecular >= 0) attr(kAttrSpecular, 4, GL_UNSIGNED_BYTE, GL_TRUE, l.offSpecular);
    for (int i = 0; i < l.numTex; ++i)
        attr(kAttrTex0 + i, l.texSize[i], GL_FLOAT, GL_FALSE, l.offTex[i]);
    for (uint32_t changed = mask ^ m_attribMask; changed; changed &= changed - 1)
    {
        int loc = __builtin_ctz(changed);
        if (mask & (1u << loc))
            glEnableVertexAttribArray(loc);
        else
            glDisableVertexAttribArray(loc);
    }
    m_attribMask = mask;
    return true;
}

HRESULT STDMETHODCALLTYPE Device::DrawPrimitive(D3DPRIMITIVETYPE PrimitiveType, UINT StartVertex, UINT PrimitiveCount)
{
    DrawTimer timer;
    VertexLayout l;
    GLenum mode;
    GLsizei count;
    if (!m_pStream || !ParseFVF(m_fvf, l) || !PrimitiveInfo(PrimitiveType, PrimitiveCount, mode, count))
        return D3DERR_INVALIDCALL;
    UINT stride = m_streamStride ? m_streamStride : l.stride;
    l.stride = stride;
    if (!PrepareDraw(l, m_pStream->m_glBuffer, m_streamOffset + (size_t)StartVertex * stride))
        return D3DERR_INVALIDCALL;
    DrawCostBegin();
    glDrawArrays(mode, 0, count);
    DrawCostEnd(TheDrawCost().label);
    CheckGL("DrawPrimitive");
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE PrimitiveType, INT BaseVertexIndex, UINT, UINT,
                                                       UINT startIndex, UINT primCount)
{
    DrawTimer timer;
    VertexLayout l;
    GLenum mode;
    GLsizei count;
    if (!m_pStream || !m_pIndices || !ParseFVF(m_fvf, l) || !PrimitiveInfo(PrimitiveType, primCount, mode, count))
        return D3DERR_INVALIDCALL;
    UINT stride = m_streamStride ? m_streamStride : l.stride;
    l.stride = stride;
    // GL ES has no base vertex draw. The base vertex moves the attribute offsets.
    if (!PrepareDraw(l, m_pStream->m_glBuffer, m_streamOffset + (size_t)(ptrdiff_t)BaseVertexIndex * stride))
        return D3DERR_INVALIDCALL;
    bool b32 = m_pIndices->m_format == D3DFMT_INDEX32;
    if (TraceThisFrame(m_nFrame) && !l.bRHW)
    {
        const uint8_t *ib = m_pIndices->m_data.data();
        uint32_t idx = b32 ? ((const uint32_t *)ib)[startIndex] : ((const uint16_t *)ib)[startIndex];
        const float *v = (const float *)(m_pStream->m_data.data() + m_streamOffset + (size_t)(BaseVertexIndex + (INT)idx) * stride);
        D3DMATRIX wvp = Mul(Mul(m_world[0], m_view), m_proj);
        float c[4];
        for (int j = 0; j < 4; ++j)
            c[j] = v[0] * wvp.m[0][j] + v[1] * wvp.m[1][j] + v[2] * wvp.m[2][j] + wvp.m[3][j];
        Log("  idx=%u base=%d start=%u count=%d pos=%g,%g,%g clip=%g,%g,%g,%g vb=%zu ib=%zu", idx, BaseVertexIndex, startIndex, count,
            v[0], v[1], v[2], c[0], c[1], c[2], c[3], m_pStream->m_data.size(), m_pIndices->m_data.size());
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_pIndices->m_glBuffer);
    DrawCostBegin();
    glDrawElements(mode, count, b32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, (const void *)(size_t)(startIndex * (b32 ? 4 : 2)));
    DrawCostEnd(TheDrawCost().label);
    CheckGL("DrawIndexedPrimitive");
    return D3D_OK;
}

GLuint Device::UploadToPool(const void *pData, size_t size)
{
    UpPool &pool = m_upPools[m_nFrame % kUpPoolFrames];
    if (pool.next == pool.buffers.size())
    {
        GLuint buffer = 0;
        glGenBuffers(1, &buffer);
        pool.buffers.push_back(buffer);
        pool.capacities.push_back(0);
    }
    const GLuint buffer = pool.buffers[pool.next];
    size_t &capacity = pool.capacities[pool.next];
    ++pool.next;
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    if (size > capacity)
    {
        capacity = (size + 4095) & ~(size_t)4095;
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)capacity, nullptr, GL_STREAM_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)size, pData);
    FrameStats &stats = CurrentFrameStats();
    ++stats.nUpDraws;
    stats.nUpBytes += size;
    return buffer;
}

GLuint Device::UploadUpVertices(const void *pData, size_t size, size_t &base)
{
    base = 0;
    // Benchmark switch: the old path, one glBufferData per user-pointer draw.
    static const bool s_bNoPool = getenv("LT_GL_NO_UP_POOL") != nullptr;
    if (!s_bNoPool)
        return UploadToPool(pData, size);
    LogOnce("noUpPool", "LT_GL_NO_UP_POOL: each user-pointer draw allocates its vertex buffer with glBufferData");
    glBindBuffer(GL_ARRAY_BUFFER, m_upVBO);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, pData, GL_STREAM_DRAW);
    return m_upVBO;
}

HRESULT STDMETHODCALLTYPE Device::DrawPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT PrimitiveCount,
                                                  const void *pVertexStreamZeroData, UINT VertexStreamZeroStride)
{
    DrawTimer timer;
    VertexLayout l;
    GLenum mode;
    GLsizei count;
    if (!ParseFVF(m_fvf, l) || !PrimitiveInfo(PrimitiveType, PrimitiveCount, mode, count))
        return D3DERR_INVALIDCALL;
    l.stride = VertexStreamZeroStride;
    MakeCurrent();
    size_t base;
    GLuint vbo = UploadUpVertices(pVertexStreamZeroData, (size_t)count * VertexStreamZeroStride, base);
    if (!PrepareDraw(l, vbo, base))
        return D3DERR_INVALIDCALL;
    DrawCostBegin();
    glDrawArrays(mode, 0, count);
    DrawCostEnd(TheDrawCost().label + ", user pointer");
    CheckGL("DrawPrimitiveUP");
    // Direct3D resets the stream source after a UP draw.
    SetStreamSource(0, nullptr, 0, 0);
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType, UINT MinVertexIndex, UINT NumVertices,
                                                         UINT PrimitiveCount, const void *pIndexData, D3DFORMAT IndexDataFormat,
                                                         const void *pVertexStreamZeroData, UINT VertexStreamZeroStride)
{
    DrawTimer timer;
    VertexLayout l;
    GLenum mode;
    GLsizei count;
    if (!ParseFVF(m_fvf, l) || !PrimitiveInfo(PrimitiveType, PrimitiveCount, mode, count))
        return D3DERR_INVALIDCALL;
    l.stride = VertexStreamZeroStride;
    MakeCurrent();
    size_t base;
    GLuint vbo = UploadUpVertices(pVertexStreamZeroData, (size_t)(MinVertexIndex + NumVertices) * VertexStreamZeroStride, base);
    if (!PrepareDraw(l, vbo, base))
        return D3DERR_INVALIDCALL;
    ++CurrentFrameStats().nUpIndexed;
    // Indices stay out of a ring: in Chrome on ANGLE Metal, a sub-update of an index buffer stalled
    // the GPU process (m01-02 fell from 120 to 78 fps).
    bool b32 = IndexDataFormat == D3DFMT_INDEX32;
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_upIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)count * (b32 ? 4 : 2), pIndexData, GL_STREAM_DRAW);
    DrawCostBegin();
    glDrawElements(mode, count, b32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
    DrawCostEnd(TheDrawCost().label + ", user pointer");
    CheckGL("DrawIndexedPrimitiveUP");
    SetStreamSource(0, nullptr, 0, 0);
    SetIndices(nullptr);
    return D3D_OK;
}

} // namespace d3dgl
