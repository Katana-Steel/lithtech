// Pixel test of the Direct3D 9 subset: draws known textures through the device and reads the back buffer.
// Usage: d3dgl_pixel_test. Exit code 0 if all checks pass. It opens a hidden window.
#include <d3d9.h>
#include <GLES3/gl3.h>
#include <SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT);
extern "C" void d3dgl_ConfigureSDL();

namespace
{
const int kSize = 64;
int g_nFailed = 0;
IDirect3D9 *g_pD3D = nullptr;

void Check(bool bOk, const char *pName, const char *pDetail)
{
    printf("%s %s: %s\n", bOk ? "PASS" : "FAIL", pName, pDetail);
    if (!bOk)
        ++g_nFailed;
}

struct RGB { int r, g, b; };

DWORD F2DW(float f)
{
    DWORD d;
    memcpy(&d, &f, sizeof(d));
    return d;
}

IDirect3DDevice9 *CreateDevice(IDirect3D9 *pD3D, SDL_Window *pWindow, D3DMULTISAMPLE_TYPE ms)
{
    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = kSize;
    pp.BackBufferHeight = kSize;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.MultiSampleType = ms;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = (HWND)pWindow;
    pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9 *pDevice = nullptr;
    if (FAILED(pD3D->CreateDevice(0, D3DDEVTYPE_HAL, (HWND)pWindow, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &pDevice)))
        return nullptr;
    pDevice->SetRenderState(D3DRS_LIGHTING, FALSE);
    pDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
    pDevice->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    return pDevice;
}

std::vector<RGB> ReadBack(IDirect3DDevice9 *pDevice)
{
    std::vector<RGB> px(kSize * kSize);
    IDirect3DSurface9 *pBack = nullptr;
    pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBack);
    D3DLOCKED_RECT lr;
    if (pBack && SUCCEEDED(pBack->LockRect(&lr, nullptr, D3DLOCK_READONLY)))
    {
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
            {
                const uint8_t *p = (const uint8_t *)lr.pBits + y * lr.Pitch + x * 4;
                px[y * kSize + x] = {p[2], p[1], p[0]};
            }
        pBack->UnlockRect();
    }
    if (pBack)
        pBack->Release();
    return px;
}

IDirect3DTexture9 *MakeTexture(IDirect3DDevice9 *pDevice, int w, int h, D3DFORMAT fmt, int levels, void (*fill)(int level, int x, int y, uint8_t *p))
{
    IDirect3DTexture9 *pTex = nullptr;
    if (FAILED(pDevice->CreateTexture(w, h, levels, 0, fmt, D3DPOOL_MANAGED, &pTex, nullptr)))
        return nullptr;
    const int bpp = fmt == D3DFMT_V8U8 ? 2 : 4;
    for (int level = 0; level < levels; ++level)
    {
        D3DLOCKED_RECT lr;
        pTex->LockRect(level, &lr, nullptr, 0);
        const int lw = std::max(w >> level, 1), lh = std::max(h >> level, 1);
        for (int y = 0; y < lh; ++y)
            for (int x = 0; x < lw; ++x)
                fill(level, x, y, (uint8_t *)lr.pBits + y * lr.Pitch + x * bpp);
        pTex->UnlockRect(level);
    }
    return pTex;
}

struct VertexTex2 { float x, y, z, rhw, u0, v0, u1, v1; };
const DWORD kFVFTex2 = D3DFVF_XYZRHW | D3DFVF_TEX2;

void DrawQuad(IDirect3DDevice9 *pDevice, float u0, float u1)
{
    const float s = (float)kSize;
    VertexTex2 v[4] = {{0, 0, 0.5f, 1, 0, 0, u0, 0}, {s, 0, 0.5f, 1, 1, 0, u1, 0},
                       {0, s, 0.5f, 1, 0, 1, u0, 1}, {s, s, 0.5f, 1, 1, 1, u1, 1}};
    pDevice->SetFVF(kFVFTex2);
    pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(VertexTex2));
}

void SetPoint(IDirect3DDevice9 *pDevice, int stage)
{
    pDevice->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    pDevice->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    pDevice->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    pDevice->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    pDevice->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
}

void ResetStages(IDirect3DDevice9 *pDevice)
{
    for (int i = 0; i < 4; ++i)
    {
        pDevice->SetTexture(i, nullptr);
        pDevice->SetTextureStageState(i, D3DTSS_COLOROP, D3DTOP_DISABLE);
        pDevice->SetTextureStageState(i, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        pDevice->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
        pDevice->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    }
    pDevice->SetPixelShader(nullptr);
}

void FillWhite(int, int, int, uint8_t *p) { p[0] = p[1] = p[2] = p[3] = 255; }

// Columns red, green, blue, white (A8R8G8B8 bytes are B, G, R, A).
void FillColumns(int, int x, int, uint8_t *p)
{
    static const uint8_t c[4][4] = {{0, 0, 255, 255}, {0, 255, 0, 255}, {255, 0, 0, 255}, {255, 255, 255, 255}};
    memcpy(p, c[x & 3], 4);
}

void TestPixelShader(IDirect3DDevice9 *pDevice)
{
    ResetStages(pDevice);
    IDirect3DTexture9 *pWhite = MakeTexture(pDevice, 1, 1, D3DFMT_A8R8G8B8, 1, FillWhite);
    // ps.1.1; def c1, 0.25, 0.5, 1, 1; tex t0; mul r0, t0, c1; +mov r0.a, c1.b (coissued)
    const DWORD ps1[] = {0xFFFF0101, 0x00000051, 0xA00F0001, F2DW(0.25f), F2DW(0.5f), F2DW(1.0f), F2DW(1.0f),
                         0x00000042, 0xB00F0000,
                         0x00000005, 0x800F0000, 0xB0E40000, 0xA0E40001,
                         0x40000001, 0x80080000, 0xA0AA0001, 0x0000FFFF};
    IDirect3DPixelShader9 *pShader = nullptr;
    HRESULT hr = pDevice->CreatePixelShader(ps1, &pShader);
    Check(SUCCEEDED(hr) && pShader, "ps.1.1 create", "def, tex, mul, coissued mov");
    if (!pShader)
        return;
    pDevice->SetTexture(0, pWhite);
    SetPoint(pDevice, 0);
    pDevice->SetPixelShader(pShader);
    pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
    DrawQuad(pDevice, 0, 1);
    std::vector<RGB> px = ReadBack(pDevice);
    RGB c = px[32 * kSize + 32];
    char buf[128];
    snprintf(buf, sizeof(buf), "rgb %d %d %d, want 64 128 255", c.r, c.g, c.b);
    Check(std::abs(c.r - 64) <= 2 && std::abs(c.g - 128) <= 2 && c.b >= 253, "ps.1.1 def and mul", buf);

    // ps.1.1; tex t0; mul_x2 r0, t0, c0, with c0 = 0.25 from SetPixelShaderConstantF
    const DWORD ps2[] = {0xFFFF0101, 0x00000042, 0xB00F0000, 0x00000005, 0x810F0000, 0xB0E40000, 0xA0E40000, 0x0000FFFF};
    IDirect3DPixelShader9 *pShader2 = nullptr;
    pDevice->CreatePixelShader(ps2, &pShader2);
    const float c0[4] = {0.25f, 0.25f, 0.25f, 0.25f};
    pDevice->SetPixelShaderConstantF(0, c0, 1);
    pDevice->SetPixelShader(pShader2);
    DrawQuad(pDevice, 0, 1);
    px = ReadBack(pDevice);
    c = px[32 * kSize + 32];
    snprintf(buf, sizeof(buf), "rgb %d %d %d, want 128 128 128", c.r, c.g, c.b);
    Check(std::abs(c.r - 128) <= 2 && std::abs(c.b - 128) <= 2, "ps.1.1 constant and _x2", buf);

    // ps.1.4 is not translated: CreatePixelShader must fail so that the engine takes its fallback.
    const DWORD ps14[] = {0xFFFF0104, 0x0000FFFF};
    IDirect3DPixelShader9 *pShader14 = nullptr;
    Check(FAILED(pDevice->CreatePixelShader(ps14, &pShader14)), "ps.1.4 refused", "CreatePixelShader fails");

    pDevice->SetPixelShader(nullptr);
    pShader->Release();
    if (pShader2) pShader2->Release();
    pWhite->Release();
}

void TestBumpEnvMap(IDirect3DDevice9 *pDevice)
{
    ResetStages(pDevice);
    char buf[160];
    Check(SUCCEEDED(g_pD3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, D3DFMT_V8U8)),
          "V8U8 format", "CheckDeviceFormat");
    // du = 64 / 127, dv = 0 everywhere.
    IDirect3DTexture9 *pBump = MakeTexture(pDevice, 4, 4, D3DFMT_V8U8, 1, [](int, int, int, uint8_t *p) { p[0] = 64; p[1] = 0; });
    IDirect3DTexture9 *pColumns = MakeTexture(pDevice, 4, 1, D3DFMT_A8R8G8B8, 1, FillColumns);
    pDevice->SetTexture(0, pBump);
    pDevice->SetTexture(1, pColumns);
    SetPoint(pDevice, 0);
    SetPoint(pDevice, 1);
    pDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_BUMPENVMAP);
    pDevice->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    pDevice->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVMAT00, F2DW(0.5f));
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVMAT01, F2DW(0.0f));
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVMAT10, F2DW(0.0f));
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVMAT11, F2DW(0.5f));
    pDevice->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    pDevice->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    pDevice->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
    DWORD passes = 0;
    Check(SUCCEEDED(pDevice->ValidateDevice(&passes)), "BUMPENVMAP validate", "ValidateDevice");
    pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
    DrawQuad(pDevice, 0, 1);
    std::vector<RGB> px = ReadBack(pDevice);
    // x = 8 is u = 0.13 in the red column. The bump adds 0.5 * 64 / 127 = 0.25, so the sample is in the green column.
    RGB c = px[32 * kSize + 8];
    snprintf(buf, sizeof(buf), "pixel 8 rgb %d %d %d, want green", c.r, c.g, c.b);
    Check(c.g > 200 && c.r < 50 && c.b < 50, "BUMPENVMAP offset", buf);

    // The same offset from a Q8W8V8U8 bump map.
    IDirect3DTexture9 *pBumpQ = MakeTexture(pDevice, 4, 4, D3DFMT_Q8W8V8U8, 1, [](int, int, int, uint8_t *p) { p[0] = 64; p[1] = p[2] = p[3] = 0; });
    pDevice->SetTexture(0, pBumpQ);
    DrawQuad(pDevice, 0, 1);
    px = ReadBack(pDevice);
    c = px[32 * kSize + 8];
    snprintf(buf, sizeof(buf), "pixel 8 rgb %d %d %d, want green", c.r, c.g, c.b);
    Check(c.g > 200 && c.r < 50 && c.b < 50, "BUMPENVMAP offset, Q8W8V8U8", buf);
    pBumpQ->Release();

    // Luminance: du = dv = 0, L = 128, scale 1, offset 0: the next stage is multiplied by 128 / 255.
    IDirect3DTexture9 *pLum = MakeTexture(pDevice, 4, 4, D3DFMT_X8L8V8U8, 1, [](int, int, int, uint8_t *p) { p[0] = 0; p[1] = 0; p[2] = 128; p[3] = 0; });
    IDirect3DTexture9 *pWhite = MakeTexture(pDevice, 1, 1, D3DFMT_A8R8G8B8, 1, FillWhite);
    pDevice->SetTexture(0, pLum);
    pDevice->SetTexture(1, pWhite);
    pDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_BUMPENVMAPLUMINANCE);
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVLSCALE, F2DW(1.0f));
    pDevice->SetTextureStageState(0, D3DTSS_BUMPENVLOFFSET, F2DW(0.0f));
    DrawQuad(pDevice, 0, 1);
    px = ReadBack(pDevice);
    c = px[32 * kSize + 32];
    snprintf(buf, sizeof(buf), "rgb %d %d %d, want 128 128 128", c.r, c.g, c.b);
    Check(std::abs(c.r - 128) <= 2 && std::abs(c.g - 128) <= 2, "BUMPENVMAPLUMINANCE scale", buf);
    ResetStages(pDevice);
    pBump->Release();
    pColumns->Release();
    pLum->Release();
    pWhite->Release();
}

struct VertexNormal { float x, y, z, nx, ny, nz; };

void TestSphereMap(IDirect3DDevice9 *pDevice)
{
    ResetStages(pDevice);
    // Quadrants: u < 0.5 and v < 0.5 red, u >= 0.5 green, v >= 0.5 blue, both white.
    IDirect3DTexture9 *pQuad = MakeTexture(pDevice, 2, 2, D3DFMT_A8R8G8B8, 1, [](int, int x, int y, uint8_t *p) { FillColumns(0, x + 2 * y, 0, p); });
    pDevice->SetTexture(0, pQuad);
    SetPoint(pDevice, 0);
    pDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    pDevice->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_SPHEREMAP);
    D3DMATRIX id = {};
    id._11 = id._22 = id._33 = id._44 = 1.0f;
    pDevice->SetTransform(D3DTS_WORLD, &id);
    pDevice->SetTransform(D3DTS_VIEW, &id);
    pDevice->SetTransform(D3DTS_PROJECTION, &id);
    const float nx = -0.48f, ny = 0.6f, nz = -0.64f;
    VertexNormal v[4] = {{-1, 1, 0.5f, nx, ny, nz}, {1, 1, 0.5f, nx, ny, nz}, {-1, -1, 0.5f, nx, ny, nz}, {1, -1, 0.5f, nx, ny, nz}};
    pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
    pDevice->SetFVF(D3DFVF_XYZ | D3DFVF_NORMAL);
    pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(VertexNormal));
    std::vector<RGB> px = ReadBack(pDevice);
    // At the centre P = (0, 0, 0.5): r = reflect(normalize(P), N), m = 2 |r + (0, 0, 1)|, uv = r.xy / m + 0.5 (DXVK).
    const float rx = -2 * nz * nx, ry = -2 * nz * ny, rz = 1 - 2 * nz * nz;
    const float m = 2 * std::sqrt(rx * rx + ry * ry + (rz + 1) * (rz + 1));
    const float u = rx / m + 0.5f, vv = ry / m + 0.5f;
    const int quadrant = (u >= 0.5f ? 1 : 0) + (vv >= 0.5f ? 2 : 0);
    static const RGB kWant[4] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
    RGB c = px[32 * kSize + 32];
    char buf[160];
    snprintf(buf, sizeof(buf), "uv %.2f %.2f, rgb %d %d %d, want %d %d %d", u, vv, c.r, c.g, c.b, kWant[quadrant].r, kWant[quadrant].g, kWant[quadrant].b);
    Check(std::abs(c.r - kWant[quadrant].r) < 8 && std::abs(c.g - kWant[quadrant].g) < 8 && std::abs(c.b - kWant[quadrant].b) < 8, "SPHEREMAP texgen", buf);
    ResetStages(pDevice);
    pQuad->Release();
}

// The standard deviation of the luminance in the far rows of a slanted checker plane.
double SlantedPlaneDetail(IDirect3DDevice9 *pDevice, IDirect3DTexture9 *pChecker, bool bAniso)
{
    ResetStages(pDevice);
    pDevice->SetTexture(0, pChecker);
    pDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    pDevice->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    pDevice->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, bAniso ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR);
    pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    pDevice->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    pDevice->SetSamplerState(0, D3DSAMP_MAXANISOTROPY, 16);
    // A floor that goes away from the viewer: the top edge has w = 50, the bottom edge w = 1.
    const float s = (float)kSize, far = 0.02f;
    VertexTex2 v[4] = {{0, 0, 0.5f, far, 0, 40, 0, 0}, {s, 0, 0.5f, far, 4, 40, 0, 0},
                       {0, s, 0.5f, 1, 0, 0, 0, 0}, {s, s, 0.5f, 1, 4, 0, 0, 0}};
    pDevice->SetFVF(kFVFTex2);
    pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
    pDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(VertexTex2));
    std::vector<RGB> px = ReadBack(pDevice);
    double sum = 0, sum2 = 0;
    int n = 0;
    for (int y = 2; y < 14; ++y)
        for (int x = 0; x < kSize; ++x)
        {
            const double l = px[y * kSize + x].g;
            sum += l;
            sum2 += l * l;
            ++n;
        }
    const double mean = sum / n;
    return std::sqrt(std::max(sum2 / n - mean * mean, 0.0));
}

void TestAnisotropic(IDirect3DDevice9 *pDevice)
{
    D3DCAPS9 caps;
    pDevice->GetDeviceCaps(&caps);
    Check((caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) && caps.MaxAnisotropy == 16 &&
              !(caps.VertexTextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC),
          "anisotropic caps", "as DXVK: texture filter yes, vertex texture filter no, 16 samples");
    // A 64x64 checker of 4x4 squares with its mip chain: the small levels are grey.
    IDirect3DTexture9 *pChecker = MakeTexture(pDevice, 64, 64, D3DFMT_A8R8G8B8, 7, [](int level, int x, int y, uint8_t *p) {
        const int sq = 4 >> level;
        const uint8_t v = sq >= 1 ? ((((x / sq) + (y / sq)) & 1) ? 255 : 0) : 128;
        p[0] = p[1] = p[2] = v;
        p[3] = 255;
    });
    const double fLinear = SlantedPlaneDetail(pDevice, pChecker, false);
    const double fAniso = SlantedPlaneDetail(pDevice, pChecker, true);
    char buf[128];
    snprintf(buf, sizeof(buf), "detail of the far rows: linear %.1f, anisotropic %.1f", fLinear, fAniso);
    Check(fAniso > fLinear * 1.3, "anisotropic filter", buf);
    pChecker->Release();
}

// The number of pixels along a diagonal edge that are neither black nor white.
int EdgeMixedPixels(IDirect3DDevice9 *pDevice)
{
    ResetStages(pDevice);
    pDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    pDevice->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    struct V { float x, y, z, rhw; DWORD c; } v[3] = {{0, 0, 0.5f, 1, 0xFFFFFFFF}, {64, 0, 0.5f, 1, 0xFFFFFFFF}, {0, 50, 0.5f, 1, 0xFFFFFFFF}};
    pDevice->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
    pDevice->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    pDevice->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(V));
    std::vector<RGB> px = ReadBack(pDevice);
    int n = 0;
    for (const RGB &c : px)
        if (c.g > 16 && c.g < 240)
            ++n;
    return n;
}
const char *const kWindowDump = "/tmp/d3dgl_pixel_test_window.ppm";

// Presents the frame, then counts the pixels of the window (LT_GL_DUMP_WINDOW) that are neither black nor
// white, and the GL errors since the last call. Returns -1 if the window has no dump.
int PresentMixedPixels(IDirect3DDevice9 *pDevice, int &nErrors)
{
    remove(kWindowDump);
    pDevice->Present(nullptr, nullptr, nullptr, nullptr);
    nErrors = 0;
    while (glGetError() != GL_NO_ERROR)
        ++nErrors;
    FILE *f = fopen(kWindowDump, "rb");
    if (!f)
        return -1;
    int w = 0, h = 0, maxv = 0;
    int n = -1;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &maxv) == 3 && fgetc(f) != EOF)
    {
        std::vector<uint8_t> rgb((size_t)w * h * 3);
        if (fread(rgb.data(), 1, rgb.size(), f) == rgb.size())
        {
            n = 0;
            for (size_t i = 1; i < rgb.size(); i += 3)
                if (rgb[i] > 16 && rgb[i] < 240)
                    ++n;
        }
    }
    fclose(f);
    return n;
}
} // namespace

int main(int, char **)
{
    setenv("LT_GL_NO_HIDPI", "1", 1);
    setenv("LT_GL_PROGRAM_LIST", "0", 1);
    setenv("LT_GL_DUMP_WINDOW", kWindowDump, 1);
    setenv("LT_GL_DUMP_EVERY", "1", 1);
    // As the engine: SDL_Init first, then the GL ES attributes.
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        printf("FAIL SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    d3dgl_ConfigureSDL();
    SDL_Window *pWindow = SDL_CreateWindow("d3dgl_pixel_test", 0, 0, kSize, kSize, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    IDirect3D9 *pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    g_pD3D = pD3D;
    IDirect3DDevice9 *pDevice = pWindow ? CreateDevice(pD3D, pWindow, D3DMULTISAMPLE_NONE) : nullptr;
    if (!pDevice)
    {
        printf("FAIL CreateDevice\n");
        return 1;
    }
    TestPixelShader(pDevice);
    TestBumpEnvMap(pDevice);
    TestSphereMap(pDevice);
    TestAnisotropic(pDevice);
    const int nSingle = EdgeMixedPixels(pDevice);
    int nErrors = 0;
    const int nSingleWindow = PresentMixedPixels(pDevice, nErrors);
    pDevice->Release();
    char buf[128];
    snprintf(buf, sizeof(buf), "%d GL errors, %d mixed edge pixels in the window", nErrors, nSingleWindow);
    Check(nErrors == 0 && nSingleWindow >= 0, "present, 1 sample", buf);

    Check(SUCCEEDED(pD3D->CheckDeviceMultiSampleType(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, TRUE, D3DMULTISAMPLE_4_SAMPLES, nullptr)) &&
              FAILED(pD3D->CheckDeviceMultiSampleType(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, TRUE, D3DMULTISAMPLE_3_SAMPLES, nullptr)),
          "multisample types", "4 yes, 3 no (power of two, as DXVK)");
    pDevice = CreateDevice(pD3D, pWindow, D3DMULTISAMPLE_4_SAMPLES);
    const int nMulti = pDevice ? EdgeMixedPixels(pDevice) : 0;
    snprintf(buf, sizeof(buf), "edge pixels between black and white: 1 sample %d, 4 samples %d", nSingle, nMulti);
    Check(nSingle == 0 && nMulti >= 32, "multisampling", buf);
    const int nMultiWindow = pDevice ? PresentMixedPixels(pDevice, nErrors) : -1;
    snprintf(buf, sizeof(buf), "%d GL errors, %d mixed edge pixels in the window", nErrors, nMultiWindow);
    // The window can be larger than the back buffer (Retina), so Present scales it and both counts include filtered pixels.
    Check(nErrors == 0 && nMultiWindow > nSingleWindow + 32, "present, 4 samples", buf);
    if (pDevice)
        pDevice->Release();
    pD3D->Release();
    SDL_DestroyWindow(pWindow);
    SDL_Quit();
    printf("%s: %d failed\n", g_nFailed ? "FAIL" : "PASS", g_nFailed);
    return g_nFailed ? 1 : 0;
}
