// Generates GLSL ES 3.00 programs that do the Direct3D 9 fixed-function pipeline for one FFPKey.
#include "d3d9_gles.h"

#include <SDL.h>

#include <cstdlib>
#include <cstring>
#include <string>

namespace d3dgl
{
bool FFPKey::operator==(const FFPKey &o) const { return memcmp(this, &o, sizeof(*this)) == 0; }

size_t FFPKeyHash::operator()(const FFPKey &k) const
{
    const uint8_t *p = (const uint8_t *)&k;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < sizeof(k); ++i)
        h = (h ^ p[i]) * 1099511628211ull;
    return (size_t)h;
}

namespace
{
const char *const kAttrNames[] = {"aPos", "aWeights", "aNormal", "aDiffuse", "aSpecular", "aPSize",
                                  "aTex0", "aTex1", "aTex2", "aTex3", "aTex4", "aTex5", "aTex6", "aTex7"};

std::string S(int i) { return std::to_string(i); }

// Components after the last given one are 1, then 0, as in Direct3D.
std::string PadTexCoord(const std::string &name, int size)
{
    switch (size)
    {
    case 1: return "vec4(" + name + ".x, 1.0, 0.0, 0.0)";
    case 2: return "vec4(" + name + ".xy, 1.0, 0.0)";
    case 3: return "vec4(" + name + ".xyz, 1.0)";
    default: return name;
    }
}

std::string GenVertexShader(const FFPKey &k)
{
    std::string s = "#version 300 es\nprecision highp float;\n";
    s += "in vec4 aPos;\n";
    if (k.numWeights) s += "in vec4 aWeights;\n";
    if (k.bNormal) s += "in vec3 aNormal;\n";
    if (k.bDiffuse) s += "in vec4 aDiffuse;\n";
    if (k.bSpecular) s += "in vec4 aSpecular;\n";
    for (int i = 0; i < k.numTex; ++i) s += "in vec4 aTex" + S(i) + ";\n";
    s += "uniform mat4 uWorldView0, uWorldView1, uWorldView2, uWorldView3, uProj;\n";
    s += "uniform vec4 uViewport;\nuniform vec2 uHalfPixel;\nuniform vec4 uFogParams;\n";
    for (int i = 0; i < k.numStages; ++i)
        if (k.texTransform[i] & 0xFF) s += "uniform mat4 uTexMatrix" + S(i) + ";\n";
    if (k.bLighting)
    {
        s += "uniform vec4 uGlobalAmbient, uMatDiffuse, uMatAmbient, uMatSpecular, uMatEmissive;\nuniform float uMatPower;\n";
        for (int i = 0; i < 8; ++i)
            if (k.lightType[i])
                s += "uniform vec4 uLightDiffuse" + S(i) + ", uLightSpecular" + S(i) + ", uLightAmbient" + S(i) +
                     ", uLightPos" + S(i) + ", uLightDir" + S(i) + ", uLightAtt" + S(i) + ", uLightSpot" + S(i) + ";\n";
    }
    std::string flat = k.shadeFlat ? "flat " : "";
    s += flat + "out vec4 vDiffuse;\n" + flat + "out vec4 vSpecular;\nout float vFog;\n";
    for (int i = 0; i < k.numStages; ++i)
        if (k.texType[i]) s += "out vec4 vTex" + S(i) + ";\n";

    s += "void main() {\n";
    // Direct3D vertex colors are BGRA bytes.
    s += std::string("  vec4 inDiffuse = ") + (k.bDiffuse ? "aDiffuse.bgra" : "vec4(1.0)") + ";\n";
    s += std::string("  vec4 inSpecular = ") + (k.bSpecular ? "aSpecular.bgra" : "vec4(0.0)") + ";\n";
    s += "  vec3 N = vec3(0.0, 0.0, 1.0);\n";
    if (k.bRHW)
    {
        s += "  float w = aPos.w != 0.0 ? 1.0 / aPos.w : 1.0;\n";
        s += "  vec3 ndc = vec3((aPos.x - uViewport.x) / uViewport.z * 2.0 - 1.0, 1.0 - (aPos.y - uViewport.y) / uViewport.w * 2.0, aPos.z);\n";
        s += "  ndc.xy += uHalfPixel;\n";
        s += "  vec4 clip = vec4(ndc * w, w);\n";
        s += "  vec3 P = vec3(0.0, 0.0, w);\n";
    }
    else
    {
        s += "  vec4 p = vec4(aPos.xyz, 1.0);\n";
        if (k.vertexBlend > 1)
        {
            s += "  float wsum = 0.0;\n  vec4 bp = vec4(0.0);\n  vec3 bn = vec3(0.0);\n";
            for (int i = 0; i < k.vertexBlend; ++i)
            {
                std::string w = i + 1 < k.vertexBlend ? std::string("aWeights[") + S(i) + "]" : "(1.0 - wsum)";
                if (i + 1 < k.vertexBlend && i >= k.numWeights)
                    w = "0.0";
                s += "  { float wi = " + w + "; wsum += wi; bp += wi * (uWorldView" + S(i) + " * p);";
                if (k.bNormal)
                    s += " bn += wi * (mat3(uWorldView" + S(i) + ") * aNormal);";
                s += " }\n";
            }
            s += "  vec3 P = bp.xyz;\n";
            if (k.bNormal) s += "  N = normalize(bn);\n";
        }
        else
        {
            s += "  vec3 P = (uWorldView0 * p).xyz;\n";
            if (k.bNormal) s += "  N = normalize(mat3(uWorldView0) * aNormal);\n";
        }
        s += "  vec4 clip = uProj * vec4(P, 1.0);\n";
        s += "  clip.xy += uHalfPixel * clip.w;\n";
    }

    if (k.bLighting && !k.bRHW)
    {
        auto src = [&](int which, const char *mat) -> std::string {
            if (!k.bColorVertex) return mat;
            if (which == D3DMCS_COLOR1) return k.bDiffuse ? "inDiffuse" : mat;
            if (which == D3DMCS_COLOR2) return k.bSpecular ? "inSpecular" : mat;
            return mat;
        };
        s += "  vec4 mDiff = " + src(k.diffuseSrc, "uMatDiffuse") + ";\n";
        s += "  vec4 mAmb = " + src(k.ambientSrc, "uMatAmbient") + ";\n";
        s += "  vec4 mSpec = " + src(k.specularSrc, "uMatSpecular") + ";\n";
        s += "  vec4 mEmis = " + src(k.emissiveSrc, "uMatEmissive") + ";\n";
        s += "  vec3 lDiff = vec3(0.0), lAmb = uGlobalAmbient.rgb, lSpec = vec3(0.0);\n";
        s += std::string("  vec3 V = ") + (k.bLocalViewer ? "normalize(-P)" : "vec3(0.0, 0.0, -1.0)") + ";\n";
        for (int i = 0; i < 8; ++i)
        {
            if (!k.lightType[i]) continue;
            std::string n = S(i);
            s += "  {\n    vec3 L; float att = 1.0;\n";
            if (k.lightType[i] == D3DLIGHT_DIRECTIONAL)
                s += "    L = -uLightDir" + n + ".xyz;\n";
            else
            {
                s += "    vec3 d = uLightPos" + n + ".xyz - P; float dist = length(d); L = d / max(dist, 1e-6);\n";
                s += "    att = dist > uLightAtt" + n + ".x ? 0.0 : 1.0 / max(uLightAtt" + n + ".y + uLightAtt" + n + ".z * dist + uLightAtt" + n + ".w * dist * dist, 1e-6);\n";
                if (k.lightType[i] == D3DLIGHT_SPOT)
                {
                    s += "    float rho = dot(-L, uLightDir" + n + ".xyz);\n";
                    s += "    float spot = rho > uLightSpot" + n + ".x ? 1.0 : (rho <= uLightSpot" + n + ".y ? 0.0 : pow((rho - uLightSpot" + n + ".y) / max(uLightSpot" + n + ".x - uLightSpot" + n + ".y, 1e-6), uLightSpot" + n + ".z));\n";
                    s += "    att *= spot;\n";
                }
            }
            s += "    float ndl = max(dot(N, L), 0.0);\n";
            s += "    lAmb += uLightAmbient" + n + ".rgb * att;\n";
            s += "    lDiff += uLightDiffuse" + n + ".rgb * ndl * att;\n";
            if (k.bSpecularEnable)
                s += "    if (ndl > 0.0) lSpec += uLightSpecular" + n + ".rgb * pow(max(dot(N, normalize(L + V)), 0.0), uMatPower) * att;\n";
            s += "  }\n";
        }
        s += "  vDiffuse = clamp(vec4(mEmis.rgb + lAmb * mAmb.rgb + lDiff * mDiff.rgb, mDiff.a), 0.0, 1.0);\n";
        s += "  vSpecular = clamp(vec4(lSpec * mSpec.rgb, mSpec.a), 0.0, 1.0);\n";
    }
    else
    {
        s += "  vDiffuse = inDiffuse;\n  vSpecular = inSpecular;\n";
    }

    // Fog: vFog is the fog factor for vertex fog, or the eye depth for table fog.
    if (k.fogMode == 4)
        s += "  vFog = inSpecular.a;\n";
    else if (k.fogMode && k.bFogTable)
        s += "  vFog = P.z;\n";
    else if (k.fogMode)
    {
        s += std::string("  float fd = ") + (k.bFogRange ? "length(P)" : "P.z") + ";\n";
        if (k.fogMode == D3DFOG_LINEAR)
            s += "  vFog = (uFogParams.y - fd) / max(uFogParams.y - uFogParams.x, 1e-6);\n";
        else if (k.fogMode == D3DFOG_EXP)
            s += "  vFog = exp(-uFogParams.z * fd);\n";
        else
            s += "  vFog = exp(-(uFogParams.z * fd) * (uFogParams.z * fd));\n";
    }
    else
        s += "  vFog = 1.0;\n";

    for (int i = 0; i < k.numStages; ++i)
    {
        if (!k.texType[i]) continue;
        std::string tc;
        int idx = k.texCoordIndex[i];
        switch (k.texGen[i])
        {
        case 0:
            tc = idx < k.numTex ? PadTexCoord("aTex" + S(idx), k.texSize[idx]) : "vec4(0.0, 0.0, 1.0, 0.0)";
            break;
        case D3DTSS_TCI_CAMERASPACENORMAL >> 16:
            tc = "vec4(N, 1.0)";
            break;
        case D3DTSS_TCI_CAMERASPACEPOSITION >> 16:
            tc = "vec4(P, 1.0)";
            break;
        case D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR >> 16:
            tc = "vec4(reflect(normalize(P), N), 1.0)";
            break;
        case D3DTSS_TCI_SPHEREMAP >> 16:
            s += "  vec3 sr" + S(i) + " = reflect(normalize(P), N);\n";
            s += "  float sm" + S(i) + " = 2.0 * length(sr" + S(i) + " + vec3(0.0, 0.0, 1.0));\n";
            tc = "vec4(sr" + S(i) + ".xy / sm" + S(i) + " + 0.5, 0.0, 1.0)";
            break;
        default:
            LogOnce("texgen" + S(k.texGen[i]), "unsupported texture coordinate generation %d: the stage uses the camera-space normal", k.texGen[i]);
            tc = "vec4(N, 1.0)";
            break;
        }
        s += "  vTex" + S(i) + " = " + tc + ";\n";
        if (k.texTransform[i] & 0xFF)
            s += "  vTex" + S(i) + " = uTexMatrix" + S(i) + " * vTex" + S(i) + ";\n";
    }
    // Direct3D clip space has y up and z in [0, w]. The shim renders upside down, so rows go top to bottom.
    s += "  gl_Position = vec4(clip.x, -clip.y, 2.0 * clip.z - clip.w, clip.w);\n";
    s += "  gl_PointSize = 1.0;\n";
    s += "}\n";
    return s;
}

std::string ArgBase(int arg, int stage)
{
    switch (arg & D3DTA_SELECTMASK)
    {
    case D3DTA_DIFFUSE: return "diffuse";
    case D3DTA_CURRENT: return "current";
    case D3DTA_TEXTURE: return "tex" + S(stage);
    case D3DTA_TFACTOR: return "uTFactor";
    case D3DTA_SPECULAR: return "specular";
    case D3DTA_TEMP: return "temp";
    case D3DTA_CONSTANT: return "uConst" + S(stage);
    default: return "current";
    }
}

std::string ArgColor(int arg, int stage)
{
    std::string v = ArgBase(arg, stage) + ((arg & D3DTA_ALPHAREPLICATE) ? ".aaa" : ".rgb");
    return (arg & D3DTA_COMPLEMENT) ? "(vec3(1.0) - " + v + ")" : v;
}

std::string ArgAlpha(int arg, int stage)
{
    std::string v = ArgBase(arg, stage) + ".a";
    return (arg & D3DTA_COMPLEMENT) ? "(1.0 - " + v + ")" : v;
}

// Returns the expression of op on arguments a0, a1, a2 of type T (vec3 or float).
std::string OpExpr(int op, int stage, const std::string &a0, const std::string &a1, const std::string &a2,
                   const std::string &alpha1, bool bColor)
{
    std::string one = bColor ? "vec3(1.0)" : "1.0";
    std::string half = bColor ? "vec3(0.5)" : "0.5";
    switch (op)
    {
    case D3DTOP_SELECTARG1: return a1;
    case D3DTOP_SELECTARG2: return a2;
    case D3DTOP_MODULATE: return a1 + " * " + a2;
    case D3DTOP_MODULATE2X: return "2.0 * " + a1 + " * " + a2;
    case D3DTOP_MODULATE4X: return "4.0 * " + a1 + " * " + a2;
    case D3DTOP_ADD: return a1 + " + " + a2;
    case D3DTOP_ADDSIGNED: return a1 + " + " + a2 + " - " + half;
    case D3DTOP_ADDSIGNED2X: return "2.0 * (" + a1 + " + " + a2 + " - " + half + ")";
    case D3DTOP_SUBTRACT: return a1 + " - " + a2;
    case D3DTOP_ADDSMOOTH: return a1 + " + " + a2 + " - " + a1 + " * " + a2;
    case D3DTOP_BLENDDIFFUSEALPHA: return "mix(" + a2 + ", " + a1 + ", diffuse.a)";
    case D3DTOP_BLENDTEXTUREALPHA: return "mix(" + a2 + ", " + a1 + ", tex" + S(stage) + ".a)";
    case D3DTOP_BLENDFACTORALPHA: return "mix(" + a2 + ", " + a1 + ", uTFactor.a)";
    case D3DTOP_BLENDCURRENTALPHA: return "mix(" + a2 + ", " + a1 + ", current.a)";
    case D3DTOP_BLENDTEXTUREALPHAPM: return a1 + " + " + a2 + " * (1.0 - tex" + S(stage) + ".a)";
    case D3DTOP_MODULATEALPHA_ADDCOLOR: return bColor ? a1 + " + " + alpha1 + " * " + a2 : a1;
    case D3DTOP_MODULATECOLOR_ADDALPHA: return bColor ? a1 + " * " + a2 + " + " + alpha1 : a1;
    case D3DTOP_MODULATEINVALPHA_ADDCOLOR: return bColor ? "(1.0 - " + alpha1 + ") * " + a2 + " + " + a1 : a1;
    case D3DTOP_MODULATEINVCOLOR_ADDALPHA: return bColor ? "(" + one + " - " + a1 + ") * " + a2 + " + " + alpha1 : a1;
    case D3DTOP_DOTPRODUCT3:
        return bColor ? "vec3(4.0 * dot(" + a1 + " - vec3(0.5), " + a2 + " - vec3(0.5)))"
                      : "4.0 * (" + a1 + " - 0.5) * (" + a2 + " - 0.5)";
    case D3DTOP_MULTIPLYADD: return a0 + " + " + a1 + " * " + a2;
    case D3DTOP_LERP: return "mix(" + a2 + ", " + a1 + ", " + a0 + ")";
    default:
        LogOnce("texop" + S(op), "unsupported texture op %d: the stage passes the current color", op);
        return bColor ? "current.rgb" : "current.a";
    }
}

bool StageUsesTexture(const FFPKey &k, int i)
{
    auto uses = [&](int arg) { return (arg & D3DTA_SELECTMASK) == D3DTA_TEXTURE; };
    int cop = k.colorOp[i], aop = k.alphaOp[i];
    if (cop == D3DTOP_BLENDTEXTUREALPHA || cop == D3DTOP_BLENDTEXTUREALPHAPM || aop == D3DTOP_BLENDTEXTUREALPHA ||
        aop == D3DTOP_BLENDTEXTUREALPHAPM)
        return true;
    return uses(k.colorArg1[i]) || uses(k.colorArg2[i]) || uses(k.colorArg0[i]) ||
           (aop != D3DTOP_DISABLE && (uses(k.alphaArg1[i]) || uses(k.alphaArg2[i]) || uses(k.alphaArg0[i])));
}

// Wine is_invalid_op: the op reads the texture argument of a stage that has no texture.
bool OpReadsMissingTexture(int op, int arg0, int arg1, int arg2)
{
    auto tex = [](int arg) { return (arg & D3DTA_SELECTMASK) == D3DTA_TEXTURE; };
    if (op == D3DTOP_DISABLE)
        return false;
    if (op == D3DTOP_BLENDTEXTUREALPHA || op == D3DTOP_BLENDTEXTUREALPHAPM)
        return true;
    if (tex(arg1) && op != D3DTOP_SELECTARG2)
        return true;
    if (tex(arg2) && op != D3DTOP_SELECTARG1)
        return true;
    return tex(arg0) && (op == D3DTOP_MULTIPLYADD || op == D3DTOP_LERP);
}

// The texture read of stage i with the coordinates of the stage, or the Direct3D value of a stage without a texture.
bool IsBumpOp(int op) { return op == D3DTOP_BUMPENVMAP || op == D3DTOP_BUMPENVMAPLUMINANCE; }

// After a bump env-map stage, DXVK projects the coordinates first, then adds the bump offset (bump<n-1>).
std::string SampleExpr(const FFPKey &k, int i)
{
    const std::string n = S(i);
    const bool bAfterBump = i > 0 && k.numStages > i - 1 && IsBumpOp(k.colorOp[i - 1]) && !k.psHash;
    const std::string offset = bAfterBump ? " + vec2(dot(uBumpMat" + S(i - 1) + ".xy, bump" + S(i - 1) + ".xy), dot(uBumpMat" + S(i - 1) + ".zw, bump" + S(i - 1) + ".xy))" : "";
    if (k.texType[i] == 2)
    {
        if (bAfterBump)
            return "texture(uSampler" + n + ", vec3(vTex" + n + ".xy" + offset + ", vTex" + n + ".z), uLodBias" + n + ")";
        return "texture(uSampler" + n + ", vTex" + n + ".xyz, uLodBias" + n + ")";
    }
    if (k.texType[i] == 1)
    {
        const int count = k.texTransform[i] & 0xFF;
        if ((k.texTransform[i] & D3DTTFF_PROJECTED) && count >= 2)
            return "texture(uSampler" + n + ", vTex" + n + ".xy / vTex" + n + "[" + S(count - 1) + "]" + offset + ", uLodBias" + n + ")";
        return "texture(uSampler" + n + ", vTex" + n + ".xy" + offset + ", uLodBias" + n + ")";
    }
    return "vec4(0.0, 0.0, 0.0, 1.0)";
}

// Alpha test and fog: Direct3D 9 applies both after the texture stages or after a ps 1.x shader.
std::string GenFragmentTail(const FFPKey &k)
{
    std::string s;
    if (k.alphaFunc)
    {
        static const char *const ops[] = {"", "false", "<", "==", "<=", ">", "!=", ">=", "true"};
        s += "  float a8 = floor(color.a * 255.0 + 0.5);\n";
        if (k.alphaFunc == D3DCMP_NEVER)
            s += "  discard;\n";
        else
            s += std::string("  if (!(a8 ") + ops[k.alphaFunc] + " uAlphaRef)) discard;\n";
    }
    if (k.fogMode)
    {
        if (k.bFogTable && k.fogMode != 4)
        {
            if (k.fogMode == D3DFOG_LINEAR)
                s += "  float f = (uFogParams.y - vFog) / max(uFogParams.y - uFogParams.x, 1e-6);\n";
            else if (k.fogMode == D3DFOG_EXP)
                s += "  float f = exp(-uFogParams.z * vFog);\n";
            else
                s += "  float f = exp(-(uFogParams.z * vFog) * (uFogParams.z * vFog));\n";
        }
        else
            s += "  float f = vFog;\n";
        s += "  color.rgb = mix(uFogColor.rgb, color.rgb, clamp(f, 0.0, 1.0));\n";
    }
    if (getenv("LT_DEBUG_GL_SOLID") && !k.bRHW)
        s += "  color = vec4(1.0, 0.0, 1.0, 1.0);\n";
    s += "  fragColor = color;\n}\n";
    return s;
}

std::string GenPixelShaderProgram(const FFPKey &k)
{
    std::string s = "#version 300 es\nprecision highp float;\n";
    std::string flat = k.shadeFlat ? "flat " : "";
    s += flat + "in vec4 vDiffuse;\n" + flat + "in vec4 vSpecular;\nin float vFog;\n";
    s += "uniform vec4 uFogColor, uFogParams;\nuniform float uAlphaRef;\nuniform vec4 uPsC[8];\n";
    for (int i = 0; i < 4; ++i)
    {
        const std::string n = S(i);
        if (i < k.numStages && k.texType[i])
        {
            s += "in vec4 vTex" + n + ";\n";
            s += std::string("uniform ") + (k.texType[i] == 2 ? "samplerCube" : "sampler2D") + " uSampler" + n + ";\n";
            s += "uniform float uLodBias" + n + ";\n";
            s += "vec4 PsSample" + n + "() { return " + SampleExpr(k, i) + "; }\n";
            s += "vec4 PsCoord" + n + "() { return vTex" + n + "; }\n";
        }
        else
        {
            s += "vec4 PsSample" + n + "() { return vec4(0.0, 0.0, 0.0, 1.0); }\n";
            s += "vec4 PsCoord" + n + "() { return vec4(0.0); }\n";
        }
    }
    s += "out vec4 fragColor;\n";
    s += "void main() {\n";
    s += "  vec4 r0 = vec4(0.0), r1 = vec4(0.0), t0 = vec4(0.0), t1 = vec4(0.0), t2 = vec4(0.0), t3 = vec4(0.0);\n";
    s += "  vec4 c0 = uPsC[0], c1 = uPsC[1], c2 = uPsC[2], c3 = uPsC[3], c4 = uPsC[4], c5 = uPsC[5], c6 = uPsC[6], c7 = uPsC[7];\n";
    const PSTranslation *t = FindPixelShader(k.psHash);
    if (t)
        s += t->body;
    else
        Log("no pixel shader with the hash %08x: the program draws black", k.psHash);
    s += "  vec4 color = clamp(r0, 0.0, 1.0);\n";
    return s + GenFragmentTail(k);
}

std::string GenFragmentShader(const FFPKey &k)
{
    if (k.psHash)
        return GenPixelShaderProgram(k);
    std::string s = "#version 300 es\nprecision highp float;\n";
    std::string flat = k.shadeFlat ? "flat " : "";
    s += flat + "in vec4 vDiffuse;\n" + flat + "in vec4 vSpecular;\nin float vFog;\n";
    s += "uniform vec4 uTFactor, uFogColor, uFogParams;\nuniform float uAlphaRef;\n";
    for (int i = 0; i < k.numStages; ++i)
    {
        s += "uniform vec4 uConst" + S(i) + ";\n";
        if (IsBumpOp(k.colorOp[i]))
            s += "uniform vec4 uBumpMat" + S(i) + ";\nuniform vec2 uBumpLum" + S(i) + ";\n";
        if (k.texType[i])
        {
            s += "in vec4 vTex" + S(i) + ";\n";
            s += std::string("uniform ") + (k.texType[i] == 2 ? "samplerCube" : "sampler2D") + " uSampler" + S(i) + ";\n";
            s += "uniform float uLodBias" + S(i) + ";\n";
        }
    }
    s += "out vec4 fragColor;\n";
    s += "void main() {\n";
    s += "  vec4 diffuse = vDiffuse, specular = vSpecular, current = diffuse, temp = vec4(0.0);\n";
    for (int i = 0; i < k.numStages; ++i)
    {
        std::string n = S(i);
        int cop = k.colorOp[i], aop = k.alphaOp[i];
        if (StageUsesTexture(k, i) || IsBumpOp(cop))
            s += "  vec4 tex" + n + " = " + SampleExpr(k, i) + ";\n";
        if (i > 0 && k.colorOp[i - 1] == D3DTOP_BUMPENVMAPLUMINANCE && (StageUsesTexture(k, i) || IsBumpOp(cop)))
            s += "  tex" + n + " *= clamp(bump" + S(i - 1) + ".z * uBumpLum" + S(i - 1) + ".x + uBumpLum" + S(i - 1) + ".y, 0.0, 1.0);\n";
        if (IsBumpOp(cop))
        {
            // As DXVK: the bump stage keeps the colour of current (or temp) and gives its texture to the next stage.
            s += "  vec4 bump" + n + " = tex" + n + ";\n";
            if (aop == D3DTOP_DISABLE || IsBumpOp(aop))
                continue;
            const std::string dst = k.resultArg[i] == D3DTA_TEMP ? "temp" : "current";
            s += "  " + dst + ".a = clamp(" + OpExpr(aop, i, ArgAlpha(k.alphaArg0[i], i), ArgAlpha(k.alphaArg1[i], i), ArgAlpha(k.alphaArg2[i], i),
                                                   ArgAlpha(k.alphaArg1[i], i), false) + ", 0.0, 1.0);\n";
            continue;
        }
        // Without a texture, a channel whose op reads the texture passes current through, as Wine does
        // (MSDN: the missing texture argument defaults to D3DTA_DIFFUSE). A colour-only GUI quad keeps its colour.
        bool bColorPass = !k.texType[i] && OpReadsMissingTexture(cop, k.colorArg0[i], k.colorArg1[i], k.colorArg2[i]);
        bool bAlphaPass = !k.texType[i] && OpReadsMissingTexture(aop, k.alphaArg0[i], k.alphaArg1[i], k.alphaArg2[i]);
        std::string c = bColorPass ? std::string("current.rgb") : OpExpr(cop, i, ArgColor(k.colorArg0[i], i), ArgColor(k.colorArg1[i], i), ArgColor(k.colorArg2[i], i),
                               ArgAlpha(k.colorArg1[i], i), true);
        std::string a;
        if (cop == D3DTOP_DOTPRODUCT3 && !bColorPass)
            a = "res.r";
        else if (aop == D3DTOP_DISABLE || bAlphaPass)
            a = "current.a";
        else
            a = OpExpr(aop, i, ArgAlpha(k.alphaArg0[i], i), ArgAlpha(k.alphaArg1[i], i), ArgAlpha(k.alphaArg2[i], i),
                       ArgAlpha(k.alphaArg1[i], i), false);
        s += "  { vec3 res = clamp(" + c + ", 0.0, 1.0);\n";
        s += "    float resA = clamp(" + a + ", 0.0, 1.0);\n";
        s += std::string("    ") + (k.resultArg[i] == D3DTA_TEMP ? "temp" : "current") + " = vec4(res, resA); }\n";
    }
    s += "  vec4 color = current;\n";
    if (k.bSpecularEnable)
        s += "  color.rgb = clamp(color.rgb + specular.rgb, 0.0, 1.0);\n";
    return s + GenFragmentTail(k);
}

GLuint Compile(GLenum type, const std::string &src)
{
    GLuint sh = glCreateShader(type);
    const char *p = src.c_str();
    glShaderSource(sh, 1, &p, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[4096];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        Log("shader compile failed:\n%s\n--- source ---\n%s", log, src.c_str());
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}
} // namespace

FFPCache::~FFPCache()
{
    Clear();
    if (m_pKeyList)
        fclose(m_pKeyList);
}

void FFPCache::Clear()
{
    for (auto &it : m_programs)
    {
        if (it.second->program)
            glDeleteProgram(it.second->program);
        delete it.second;
    }
    m_programs.clear();
}

FFPProgram *FFPCache::Get(const FFPKey &key)
{
    auto it = m_programs.find(key);
    FFPProgram *p = nullptr;
    if (it != m_programs.end())
    {
        p = it->second;
        if (p->bReady || !p->program)
            return p->program ? p : nullptr;
    }
    const double fStart = NowMs();
    if (!p)
    {
        p = Start(key);
        Remember(key);
    }
    const bool bOk = Finish(p, key);
    FrameStats &stats = CurrentFrameStats();
    ++stats.nPrograms;
    stats.fProgramMs += NowMs() - fStart;
    if (TraceEnabled())
        Log("program %zu: %d stages, fvf rhw=%d tex=%d lighting=%d fog=%d", m_programs.size(), key.numStages, key.bRHW,
            key.numTex, key.bLighting, key.fogMode);
    return bOk ? p : nullptr;
}

// Compiles and links without a status query, so with KHR_parallel_shader_compile the work runs on ANGLE workers.
FFPProgram *FFPCache::Start(const FFPKey &key)
{
    FFPProgram *p = new FFPProgram();
    m_programs[key] = p;
    const std::string vs = GenVertexShader(key), fs = GenFragmentShader(key);
    GLuint prog = glCreateProgram();
    for (int i = 0; i < 2; ++i)
    {
        GLuint sh = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char *src = i ? fs.c_str() : vs.c_str();
        glShaderSource(sh, 1, &src, nullptr);
        glCompileShader(sh);
        glAttachShader(prog, sh);
        glDeleteShader(sh);
    }
    for (int i = 0; i < 14; ++i)
        glBindAttribLocation(prog, i, kAttrNames[i]);
    glLinkProgram(prog);
    p->program = prog;
    return p;
}

bool FFPCache::Finish(FFPProgram *p, const FFPKey &key)
{
    p->bReady = true;
    GLuint prog = p->program;
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[4096];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        // The program log can omit the compile errors, so compile the sources again to log them.
        const std::string vs = GenVertexShader(key), fs = GenFragmentShader(key);
        GLuint v = Compile(GL_VERTEX_SHADER, vs), f = Compile(GL_FRAGMENT_SHADER, fs);
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        Log("program link failed:\n%s\n--- vertex ---\n%s\n--- fragment ---\n%s", log, vs.c_str(), fs.c_str());
        glDeleteProgram(prog);
        p->program = 0;
        return false;
    }
    auto loc = [&](const std::string &name) { return glGetUniformLocation(prog, name.c_str()); };
    for (int i = 0; i < 4; ++i) p->uWorldView[i] = loc("uWorldView" + S(i));
    p->uProj = loc("uProj");
    p->uViewport = loc("uViewport");
    p->uHalfPixel = loc("uHalfPixel");
    p->uTFactor = loc("uTFactor");
    p->uAlphaRef = loc("uAlphaRef");
    p->uFogColor = loc("uFogColor");
    p->uFogParams = loc("uFogParams");
    p->uGlobalAmbient = loc("uGlobalAmbient");
    p->uMatDiffuse = loc("uMatDiffuse");
    p->uMatAmbient = loc("uMatAmbient");
    p->uMatSpecular = loc("uMatSpecular");
    p->uMatEmissive = loc("uMatEmissive");
    p->uMatPower = loc("uMatPower");
    for (int i = 0; i < 8; ++i)
    {
        std::string n = S(i);
        p->uTexMatrix[i] = loc("uTexMatrix" + n);
        p->uSampler[i] = loc("uSampler" + n);
        p->uTexStageConst[i] = loc("uConst" + n);
        p->uLodBias[i] = loc("uLodBias" + n);
        p->uPSConst[i] = loc("uPsC[" + n + "]");
        p->uBumpMat[i] = loc("uBumpMat" + n);
        p->uBumpLum[i] = loc("uBumpLum" + n);
        p->uLightDiffuse[i] = loc("uLightDiffuse" + n);
        p->uLightSpecular[i] = loc("uLightSpecular" + n);
        p->uLightAmbient[i] = loc("uLightAmbient" + n);
        p->uLightPos[i] = loc("uLightPos" + n);
        p->uLightDir[i] = loc("uLightDir" + n);
        p->uLightAtt[i] = loc("uLightAtt" + n);
        p->uLightSpot[i] = loc("uLightSpot" + n);
    }
    // The caller compares this program with the current one, so restore the current program after the sampler setup.
    GLint current = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &current);
    glUseProgram(prog);
    for (int i = 0; i < 8; ++i)
        if (p->uSampler[i] >= 0)
            glUniform1i(p->uSampler[i], i);
    glUseProgram((GLuint)current);
    CheckGL("FFPCache::Finish");
    return true;
}

namespace
{
struct KeyListHeader
{
    char magic[8];
    uint32_t nVersion;
    uint32_t nKeySize;
};
const KeyListHeader kKeyListHeader = {{'D', '3', 'D', 'G', 'L', 'K', 'E', 'Y'}, 1, (uint32_t)sizeof(FFPKey)};

// LT_GL_PROGRAM_LIST=<file> sets the file of the program list. "0" turns the list off.
std::string KeyListPath()
{
    if (const char *p = getenv("LT_GL_PROGRAM_LIST"))
        return strcmp(p, "0") == 0 ? std::string() : std::string(p);
    char *pDir = SDL_GetPrefPath("LithTech", "d3dgl");
    if (!pDir)
    {
        Log("no preference folder (%s): the program list is off", SDL_GetError());
        return std::string();
    }
    std::string path = std::string(pDir) + "programs.bin";
    SDL_free(pDir);
    return path;
}
} // namespace

void FFPCache::OpenKeyList(std::vector<FFPKey> &keys)
{
    const std::string path = KeyListPath();
    if (path.empty())
        return;
    if (FILE *pIn = fopen(path.c_str(), "rb"))
    {
        KeyListHeader header;
        fseek(pIn, 0, SEEK_END);
        const long nSize = ftell(pIn);
        fseek(pIn, 0, SEEK_SET);
        const bool bWholeKeys = nSize >= (long)sizeof(header) && (nSize - (long)sizeof(header)) % (long)sizeof(FFPKey) == 0;
        if (bWholeKeys && fread(&header, sizeof(header), 1, pIn) == 1 && memcmp(&header, &kKeyListHeader, sizeof(header)) == 0)
        {
            FFPKey key;
            while (fread(&key, sizeof(key), 1, pIn) == 1)
                keys.push_back(key);
        }
        else
            Log("program list %s has another format or a cut key: the shim starts a new list", path.c_str());
        fclose(pIn);
    }
    if (keys.empty())
    {
        m_pKeyList = fopen(path.c_str(), "wb");
        if (m_pKeyList)
            fwrite(&kKeyListHeader, sizeof(kKeyListHeader), 1, m_pKeyList);
    }
    else
        m_pKeyList = fopen(path.c_str(), "ab");
    if (!m_pKeyList)
        Log("cannot write the program list %s: the next start builds each program at its first draw", path.c_str());
    else
        fflush(m_pKeyList);
}

void FFPCache::Remember(const FFPKey &key)
{
    // A pixel shader exists only after the engine creates it, so the warm-up at start cannot build its programs.
    if (!m_pKeyList || key.psHash)
        return;
    fwrite(&key, sizeof(key), 1, m_pKeyList);
    fflush(m_pKeyList);
}

void FFPCache::Warm()
{
    const double fStart = NowMs();
    std::vector<FFPKey> keys;
    OpenKeyList(keys);
    typedef void(GL_APIENTRY * MaxThreadsFn)(GLuint);
    MaxThreadsFn pMaxThreads = HasExtension("GL_KHR_parallel_shader_compile")
                                   ? (MaxThreadsFn)SDL_GL_GetProcAddress("glMaxShaderCompilerThreadsKHR")
                                   : nullptr;
    if (pMaxThreads)
        pMaxThreads(0xffffffffu);
    else
        Log("no GL_KHR_parallel_shader_compile: the program warm-up builds on the render thread");
    size_t nStarted = 0;
    for (const FFPKey &key : keys)
        if (m_programs.find(key) == m_programs.end())
        {
            Start(key);
            ++nStarted;
        }
    CheckGL("FFPCache::Warm");
    Log("program warm-up: %zu programs started in %.1f ms", nStarted, NowMs() - fStart);
}

} // namespace d3dgl
