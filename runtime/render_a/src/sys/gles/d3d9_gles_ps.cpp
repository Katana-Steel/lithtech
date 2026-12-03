// Translates Direct3D pixel shader 1.0 to 1.3 byte code to a GLSL ES 3.00 fragment shader body.
#include "d3d9_gles.h"

#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace d3dgl
{
namespace
{
std::string S(int i) { return std::to_string(i); }

std::string Float(float f)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%.9g", f);
    std::string s = buf;
    if (s.find_first_of(".eEn") == std::string::npos)
        s += ".0";
    return s;
}

int RegType(DWORD tok) { return (int)(((tok & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT) | ((tok & D3DSP_REGTYPE_MASK2) >> D3DSP_REGTYPE_SHIFT2)); }
int RegNum(DWORD tok) { return (int)(tok & D3DSP_REGNUM_MASK); }

class Translator
{
public:
    Translator(const DWORD *pCode, PSTranslation &out) : m_pCode(pCode), m_out(out) {}

    bool Run()
    {
        const DWORD version = m_pCode[0];
        if ((version & 0xFFFF0000) != 0xFFFF0000 || D3DSHADER_VERSION_MAJOR(version) != 1 || D3DSHADER_VERSION_MINOR(version) > 3)
            return Fail("version " + S(D3DSHADER_VERSION_MAJOR(version)) + "." + S(D3DSHADER_VERSION_MINOR(version)) + " is not 1.0 to 1.3");
        m_out.version = version;
        size_t i = 1;
        const size_t kMaxTokens = 4096;
        while (i < kMaxTokens)
        {
            const DWORD tok = m_pCode[i];
            const int op = (int)(tok & D3DSI_OPCODE_MASK);
            if (op == D3DSIO_END)
            {
                FlushWrites();
                m_out.tokens = i + 1;
                m_out.body = m_decl + m_code;
                return true;
            }
            if (op == D3DSIO_COMMENT)
            {
                i += 1 + ((tok & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT);
                continue;
            }
            const bool bCoissue = (tok & D3DSI_COISSUE) != 0;
            if (!bCoissue)
                FlushWrites();
            if (!Instruction(op, &m_pCode[i + 1], i))
                return false;
        }
        return Fail("no end token");
    }

private:
    const DWORD *m_pCode;
    PSTranslation &m_out;
    std::string m_decl, m_code, m_pending;
    int m_nTemp = 0;

    bool Fail(const std::string &why)
    {
        m_out.error = why;
        return false;
    }

    void FlushWrites()
    {
        m_code += m_pending;
        m_pending.clear();
    }

    std::string Reg(DWORD tok, bool bDest)
    {
        const int n = RegNum(tok);
        switch (RegType(tok))
        {
        case D3DSPR_TEMP: return "r" + S(n);
        case D3DSPR_INPUT: return n == 0 ? "vDiffuse" : "vSpecular";
        case D3DSPR_CONST:
            if (bDest)
                return std::string();
            m_out.constMask |= 1u << n;
            return "c" + S(n);
        case D3DSPR_TEXTURE: return "t" + S(n);
        default: return std::string();
        }
    }

    bool Source(DWORD tok, std::string &out)
    {
        std::string r = Reg(tok, false);
        if (r.empty() || RegNum(tok) > 7)
            return Fail("source register type " + S(RegType(tok)) + " number " + S(RegNum(tok)));
        const DWORD swz = (tok & D3DSP_SWIZZLE_MASK) >> D3DSP_SWIZZLE_SHIFT;
        if (swz != 0xE4)
        {
            static const char kComp[] = "xyzw";
            r += ".";
            for (int c = 0; c < 4; ++c)
                r += kComp[(swz >> (2 * c)) & 3];
        }
        switch (tok & D3DSP_SRCMOD_MASK)
        {
        case D3DSPSM_NONE: break;
        case D3DSPSM_NEG: r = "(-" + r + ")"; break;
        case D3DSPSM_BIAS: r = "(" + r + " - vec4(0.5))"; break;
        case D3DSPSM_BIASNEG: r = "(vec4(0.5) - " + r + ")"; break;
        case D3DSPSM_SIGN: r = "(2.0 * " + r + " - vec4(1.0))"; break;
        case D3DSPSM_SIGNNEG: r = "(vec4(1.0) - 2.0 * " + r + ")"; break;
        case D3DSPSM_COMP: r = "(vec4(1.0) - " + r + ")"; break;
        case D3DSPSM_X2: r = "(2.0 * " + r + ")"; break;
        case D3DSPSM_X2NEG: r = "(-2.0 * " + r + ")"; break;
        default: return Fail("source modifier " + S((int)((tok & D3DSP_SRCMOD_MASK) >> D3DSP_SRCMOD_SHIFT)));
        }
        out = r;
        return true;
    }

    // Queues the write of expr to the destination. Coissued instructions read the registers before both writes.
    bool Write(DWORD tok, const std::string &expr)
    {
        const std::string dst = Reg(tok, true);
        if (dst.empty() || RegNum(tok) > 7)
            return Fail("destination register type " + S(RegType(tok)));
        std::string v = expr;
        switch ((int)((tok & D3DSP_DSTSHIFT_MASK) >> D3DSP_DSTSHIFT_SHIFT))
        {
        case 0: break;
        case 1: v = "2.0 * (" + v + ")"; break;
        case 2: v = "4.0 * (" + v + ")"; break;
        case 3: v = "8.0 * (" + v + ")"; break;
        case 15: v = "0.5 * (" + v + ")"; break;
        case 14: v = "0.25 * (" + v + ")"; break;
        case 13: v = "0.125 * (" + v + ")"; break;
        default: return Fail("destination shift");
        }
        if (tok & D3DSPDM_SATURATE)
            v = "clamp(" + v + ", 0.0, 1.0)";
        std::string mask;
        static const char kComp[] = "xyzw";
        for (int c = 0; c < 4; ++c)
            if (tok & (D3DSP_WRITEMASK_0 << c))
                mask += kComp[c];
        const std::string tmp = "_i" + S(m_nTemp++);
        m_code += "  vec4 " + tmp + " = " + v + ";\n";
        if (mask.size() == 4)
            m_pending += "  " + dst + " = " + tmp + ";\n";
        else
            m_pending += "  " + dst + "." + mask + " = " + tmp + "." + mask + ";\n";
        return true;
    }

    bool Instruction(int op, const DWORD *p, size_t &i)
    {
        std::string a, b, c;
        int nSrc = 0;
        switch (op)
        {
        case D3DSIO_NOP: i += 1; return true;
        case D3DSIO_DEF:
        {
            float f[4];
            memcpy(f, p + 1, sizeof(f));
            const int n = RegNum(p[0]);
            m_out.defMask |= 1u << n;
            m_decl += "  c" + S(n) + " = vec4(" + Float(f[0]) + ", " + Float(f[1]) + ", " + Float(f[2]) + ", " + Float(f[3]) + ");\n";
            i += 6;
            return true;
        }
        case D3DSIO_TEX:
        {
            const int n = RegNum(p[0]);
            if (RegType(p[0]) != D3DSPR_TEXTURE || n > 3)
                return Fail("tex destination");
            m_out.samplerMask |= 1u << n;
            m_code += "  t" + S(n) + " = PsSample" + S(n) + "();\n";
            i += 2;
            return true;
        }
        case D3DSIO_TEXCOORD:
        {
            const int n = RegNum(p[0]);
            if (RegType(p[0]) != D3DSPR_TEXTURE || n > 3)
                return Fail("texcoord destination");
            m_out.coordMask |= 1u << n;
            m_code += "  t" + S(n) + " = vec4(clamp(PsCoord" + S(n) + "().xyz, 0.0, 1.0), 1.0);\n";
            i += 2;
            return true;
        }
        case D3DSIO_TEXKILL:
        {
            const int n = RegNum(p[0]);
            if (RegType(p[0]) != D3DSPR_TEXTURE || n > 3)
                return Fail("texkill destination");
            m_out.coordMask |= 1u << n;
            m_code += "  if (any(lessThan(PsCoord" + S(n) + "().xyz, vec3(0.0)))) discard;\n";
            i += 2;
            return true;
        }
        case D3DSIO_MOV: case D3DSIO_RCP: case D3DSIO_RSQ: nSrc = 1; break;
        case D3DSIO_ADD: case D3DSIO_SUB: case D3DSIO_MUL: case D3DSIO_DP3: case D3DSIO_DP4:
        case D3DSIO_MIN: case D3DSIO_MAX: case D3DSIO_SLT: case D3DSIO_SGE: nSrc = 2; break;
        case D3DSIO_MAD: case D3DSIO_LRP: case D3DSIO_CND: case D3DSIO_CMP: nSrc = 3; break;
        default: return Fail("opcode " + S(op));
        }
        if (nSrc >= 1 && !Source(p[1], a)) return false;
        if (nSrc >= 2 && !Source(p[2], b)) return false;
        if (nSrc >= 3 && !Source(p[3], c)) return false;
        std::string e;
        switch (op)
        {
        case D3DSIO_MOV: e = a; break;
        case D3DSIO_RCP: e = "vec4(1.0 / " + a + ".w)"; break;
        case D3DSIO_RSQ: e = "vec4(inversesqrt(abs(" + a + ".w)))"; break;
        case D3DSIO_ADD: e = a + " + " + b; break;
        case D3DSIO_SUB: e = a + " - " + b; break;
        case D3DSIO_MUL: e = a + " * " + b; break;
        case D3DSIO_DP3: e = "vec4(dot(" + a + ".xyz, " + b + ".xyz))"; break;
        case D3DSIO_DP4: e = "vec4(dot(" + a + ", " + b + "))"; break;
        case D3DSIO_MIN: e = "min(" + a + ", " + b + ")"; break;
        case D3DSIO_MAX: e = "max(" + a + ", " + b + ")"; break;
        case D3DSIO_SLT: e = "vec4(lessThan(" + a + ", " + b + "))"; break;
        case D3DSIO_SGE: e = "vec4(greaterThanEqual(" + a + ", " + b + "))"; break;
        case D3DSIO_MAD: e = a + " * " + b + " + " + c; break;
        case D3DSIO_LRP: e = "mix(" + c + ", " + b + ", " + a + ")"; break;
        // ps 1.1 to 1.3 compare the alpha of the first source, which must be r0.a.
        case D3DSIO_CND: e = "(" + a + ".w > 0.5 ? " + b + " : " + c + ")"; break;
        case D3DSIO_CMP: e = "mix(" + c + ", " + b + ", vec4(greaterThanEqual(" + a + ", vec4(0.0))))"; break;
        }
        if (!Write(p[0], e))
            return false;
        i += 2 + nSrc;
        return true;
    }
};

std::mutex g_shaderMutex;
std::unordered_map<uint32_t, PSTranslation> g_shaders;
} // namespace

bool TranslatePixelShader(const DWORD *pCode, PSTranslation &out)
{
    out = PSTranslation();
    Translator t(pCode, out);
    out.bOk = t.Run();
    if (out.bOk)
    {
        uint32_t h = 2166136261u;
        const uint8_t *p = (const uint8_t *)pCode;
        for (size_t i = 0; i < out.tokens * sizeof(DWORD); ++i)
            h = (h ^ p[i]) * 16777619u;
        out.hash = h ? h : 1;
        std::lock_guard<std::mutex> lock(g_shaderMutex);
        g_shaders[out.hash] = out;
    }
    return out.bOk;
}

const PSTranslation *FindPixelShader(uint32_t hash)
{
    std::lock_guard<std::mutex> lock(g_shaderMutex);
    auto it = g_shaders.find(hash);
    return it == g_shaders.end() ? nullptr : &it->second;
}

PixelShader::PixelShader(Device *pDevice, const PSTranslation &t, const DWORD *pCode)
    : m_pDevice(pDevice), m_translation(t), m_code(pCode, pCode + t.tokens)
{
    m_pDevice->AddRef();
}

PixelShader::~PixelShader() { m_pDevice->Release(); }

HRESULT STDMETHODCALLTYPE PixelShader::GetDevice(IDirect3DDevice9 **ppDevice)
{
    m_pDevice->AddRef();
    *ppDevice = m_pDevice;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE PixelShader::GetFunction(void *pData, UINT *pSizeOfData)
{
    const UINT size = (UINT)(m_code.size() * sizeof(DWORD));
    if (!pData)
    {
        *pSizeOfData = size;
        return D3D_OK;
    }
    if (*pSizeOfData < size)
        return D3DERR_INVALIDCALL;
    memcpy(pData, m_code.data(), size);
    return D3D_OK;
}
} // namespace d3dgl
