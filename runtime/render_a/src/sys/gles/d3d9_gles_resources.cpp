#include "d3d9_gles.h"

#include <algorithm>
#include <cstring>

namespace d3dgl
{
GLTextureObject *AsGLTexture(IDirect3DBaseTexture9 *pTexture)
{
    return pTexture ? dynamic_cast<GLTextureObject *>(pTexture) : nullptr;
}

Surface *AsSurface(IDirect3DSurface9 *pSurface)
{
    return pSurface ? static_cast<Surface *>(pSurface) : nullptr;
}

static HRESULT ReturnDevice(Device *pDevice, IDirect3DDevice9 **ppDevice)
{
    *ppDevice = pDevice;
    pDevice->AddRef();
    return D3D_OK;
}

Surface::Surface(Device *pDevice, Kind kind, UINT w, UINT h, D3DFORMAT fmt, D3DPOOL pool, DWORD usage, UINT nScale)
    : m_pDevice(pDevice), m_kind(kind), m_nWidth(w), m_nHeight(h), m_nScale(nScale), m_format(fmt), m_pool(pool), m_usage(usage)
{
    m_nPitch = RowPitch(fmt, w);
    if (kind == kDepthStencil)
    {
        m_pDevice->MakeCurrent();
        glGenRenderbuffers(1, &m_glRenderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, m_glRenderbuffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, PixelWidth(), PixelHeight());
        CheckGL("CreateDepthStencilSurface");
    }
    else if (kind == kRenderTarget && !m_glRenderTex)
    {
        // A render target surface without a texture: a texture keeps StretchRect and read back simple.
        m_pDevice->MakeCurrent();
        glGenTextures(1, &m_glRenderTex);
        glBindTexture(GL_TEXTURE_2D, m_glRenderTex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        m_glTexTarget = GL_TEXTURE_2D;
        m_bOwnTex = true;
        CheckGL("CreateRenderTarget");
    }
}

Surface::~Surface()
{
    m_pDevice->ForgetSurface(this);
    if (m_glRenderbuffer)
        glDeleteRenderbuffers(1, &m_glRenderbuffer);
    if (m_bOwnTex && m_glRenderTex)
        glDeleteTextures(1, &m_glRenderTex);
    if (m_bHoldsDevice)
        m_pDevice->Release();
}

ULONG STDMETHODCALLTYPE Surface::AddRef()
{
    if (m_pContainer)
        return m_pContainer->AddRef();
    return ++m_nRefCount;
}

ULONG STDMETHODCALLTYPE Surface::Release()
{
    if (m_pContainer)
        return m_pContainer->Release();
    ULONG n = --m_nRefCount;
    if (!n)
        delete this;
    return n;
}

HRESULT STDMETHODCALLTYPE Surface::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE Surface::GetDesc(D3DSURFACE_DESC *pDesc)
{
    pDesc->Format = m_format;
    pDesc->Type = D3DRTYPE_SURFACE;
    pDesc->Usage = m_usage;
    pDesc->Pool = m_pool;
    pDesc->MultiSampleType = D3DMULTISAMPLE_NONE;
    pDesc->MultiSampleQuality = 0;
    pDesc->Width = m_nWidth;
    pDesc->Height = m_nHeight;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Surface::GetContainer(REFIID, void **ppContainer)
{
    if (!m_pContainer)
    {
        *ppContainer = nullptr;
        return E_NOINTERFACE;
    }
    m_pContainer->AddRef();
    *ppContainer = m_pContainer;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Surface::LockRect(D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags)
{
    if (m_bLocked || m_kind == kDepthStencil)
    {
        LogOnce("lockds", "LockRect on a locked or depth-stencil surface");
        return D3DERR_INVALIDCALL;
    }
    if (m_data.empty())
        m_data.resize((size_t)m_nPitch * RowCount(m_format, m_nHeight));
    if (IsRenderable() && !(Flags & D3DLOCK_DISCARD))
        ReadBack();
    size_t offset = 0;
    if (pRect)
    {
        bool dxt = RowCount(m_format, 4) == 1;
        UINT bpp = dxt ? 0 : m_nPitch / m_nWidth;
        offset = dxt ? (size_t)(pRect->top / 4) * m_nPitch + (pRect->left / 4) * (m_format == D3DFMT_DXT1 ? 8 : 16)
                     : (size_t)pRect->top * m_nPitch + pRect->left * bpp;
    }
    m_lockRect = pRect ? *pRect : RECT{0, 0, (LONG)m_nWidth, (LONG)m_nHeight};
    pLockedRect->pBits = m_data.data() + offset;
    pLockedRect->Pitch = m_nPitch;
    m_bLocked = true;
    m_bLockReadOnly = (Flags & D3DLOCK_READONLY) != 0;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Surface::UnlockRect()
{
    if (!m_bLocked)
        return D3DERR_INVALIDCALL;
    m_bLocked = false;
    if (!m_bLockReadOnly)
        Upload(&m_lockRect);
    return D3D_OK;
}

void Surface::Upload(const RECT *pRect)
{
    if (!m_glRenderTex || m_data.empty())
        return;
    FormatInfo info;
    if (!GetFormatInfo(m_format, info))
    {
        LogOnce("fmt" + std::to_string(m_format), "unsupported texture format %d", m_format);
        return;
    }
    m_pDevice->MakeCurrent();
    const double fStart = NowMs();
    glBindTexture(m_glTexTarget == GL_TEXTURE_2D ? GL_TEXTURE_2D : GL_TEXTURE_CUBE_MAP, m_glRenderTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    UINT rows = RowCount(m_format, m_nHeight);
    if (info.bCompressed)
    {
        glCompressedTexSubImage2D(m_glTexTarget, m_nLevel, 0, 0, m_nWidth, m_nHeight, info.internalFormat,
                                  (GLsizei)(m_nPitch * rows), m_data.data());
    }
    else if (m_format == D3DFMT_X8L8V8U8)
    {
        std::vector<float> uvl((size_t)m_nWidth * m_nHeight * 4);
        for (UINT y = 0; y < m_nHeight; ++y)
            for (UINT x = 0; x < m_nWidth; ++x)
            {
                const uint8_t *s = &m_data[(size_t)y * m_nPitch + x * 4];
                float *d = &uvl[((size_t)y * m_nWidth + x) * 4];
                d[0] = std::max((int8_t)s[0] / 127.0f, -1.0f);
                d[1] = std::max((int8_t)s[1] / 127.0f, -1.0f);
                d[2] = s[2] / 255.0f;
                d[3] = 1.0f;
            }
        glTexSubImage2D(m_glTexTarget, m_nLevel, 0, 0, m_nWidth, m_nHeight, GL_RGBA, GL_FLOAT, uvl.data());
    }
    else if (info.format == GL_RGBA && info.type == GL_UNSIGNED_BYTE && (m_kind == kRenderTarget || m_kind == kBackBuffer || info.nBlockBytes != 4 || m_format != D3DFMT_A8B8G8R8))
    {
        std::vector<uint8_t> rgba((size_t)m_nWidth * m_nHeight * 4);
        ConvertToGL(m_format, m_data.data(), m_nPitch, rgba.data(), m_nWidth, m_nHeight);
        if (m_nScale > 1)
            m_pDevice->UploadScaled(this, rgba.data(), pRect ? *pRect : RECT{0, 0, (LONG)m_nWidth, (LONG)m_nHeight});
        else
            glTexSubImage2D(m_glTexTarget, m_nLevel, 0, 0, m_nWidth, m_nHeight, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }
    else
    {
        glTexSubImage2D(m_glTexTarget, m_nLevel, 0, 0, m_nWidth, m_nHeight, info.format, info.type, m_data.data());
    }
    m_pDevice->BackBufferWritten(this);
    CheckGL("Surface::Upload");
    FrameStats &stats = CurrentFrameStats();
    ++stats.nUploads;
    stats.nUploadBytes += m_data.size();
    stats.fUploadMs += NowMs() - fStart;
}

void Surface::ReadBack()
{
    if (!IsRenderable())
        return;
    m_pDevice->MakeCurrent();
    if (m_nScale > 1)
        m_pDevice->BindScaledCopyFor(this);
    else
        m_pDevice->BindFramebufferFor(this);
    std::vector<uint8_t> rgba((size_t)m_nWidth * m_nHeight * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_nWidth, m_nHeight, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    CheckGL("Surface::ReadBack");
    m_pDevice->RestoreRenderTarget();
    if (m_data.empty())
        m_data.resize((size_t)m_nPitch * m_nHeight);
    ConvertFromRGBA(m_format, rgba.data(), m_data.data(), m_nPitch, m_nWidth, m_nHeight);
}

static GLsizei LevelSize(UINT size, UINT level) { return std::max<GLsizei>(1, (GLsizei)(size >> level)); }

static UINT FullMipCount(UINT w, UINT h)
{
    UINT n = 1;
    while ((w | h) >> n)
        ++n;
    return n;
}

Texture::Texture(Device *pDevice, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool)
    : m_pDevice(pDevice), m_nWidth(w), m_nHeight(h), m_usage(usage), m_format(fmt), m_pool(pool)
{
    m_pDevice->AddRef();
    m_nLevels = levels ? levels : FullMipCount(w, h);
    if (usage & D3DUSAGE_AUTOGENMIPMAP)
    {
        LogOnce("autogenmip", "D3DUSAGE_AUTOGENMIPMAP: the shim keeps level 0 only");
        m_nLevels = 1;
    }
}

bool Texture::Create()
{
    FormatInfo info;
    if (!GetFormatInfo(m_format, info) || m_format == D3DFMT_D24S8 || m_format == D3DFMT_D16 || m_format == D3DFMT_D24X8)
    {
        LogOnce("texfmt" + std::to_string(m_format), "CreateTexture: unsupported format %d", m_format);
        return false;
    }
    bool bRT = (m_usage & D3DUSAGE_RENDERTARGET) != 0;
    if (m_pool != D3DPOOL_SYSTEMMEM && m_pool != D3DPOOL_SCRATCH)
    {
        m_pDevice->MakeCurrent();
        glGenTextures(1, &m_glTex);
        glBindTexture(GL_TEXTURE_2D, m_glTex);
        glTexStorage2D(GL_TEXTURE_2D, m_nLevels, bRT ? GL_RGBA8 : info.internalFormat, m_nWidth, m_nHeight);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, m_nLevels - 1);
        CheckGL("CreateTexture");
    }
    for (UINT i = 0; i < m_nLevels; ++i)
    {
        Surface *s = new Surface(m_pDevice, bRT ? Surface::kTextureLevel : Surface::kTextureLevel,
                                 LevelSize(m_nWidth, i), LevelSize(m_nHeight, i), m_format, m_pool, m_usage);
        s->m_pContainer = this;
        s->m_glRenderTex = m_glTex;
        s->m_glTexTarget = GL_TEXTURE_2D;
        s->m_nLevel = i;
        s->m_bRenderTarget = bRT;
        m_levels.push_back(s);
    }
    return true;
}

Texture::~Texture()
{
    for (Surface *s : m_levels)
    {
        s->m_pContainer = nullptr;
        delete s;
    }
    m_pDevice->ForgetTexture(this);
    if (m_glTex)
        glDeleteTextures(1, &m_glTex);
    m_pDevice->Release();
}

HRESULT STDMETHODCALLTYPE Texture::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE Texture::GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc)
{
    if (Level >= m_nLevels)
        return D3DERR_INVALIDCALL;
    m_levels[Level]->GetDesc(pDesc);
    pDesc->Type = D3DRTYPE_TEXTURE;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Texture::GetSurfaceLevel(UINT Level, IDirect3DSurface9 **ppSurfaceLevel)
{
    if (Level >= m_nLevels)
    {
        *ppSurfaceLevel = nullptr;
        return D3DERR_INVALIDCALL;
    }
    *ppSurfaceLevel = m_levels[Level];
    AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE Texture::LockRect(UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags)
{
    if (Level >= m_nLevels)
        return D3DERR_INVALIDCALL;
    return m_levels[Level]->LockRect(pLockedRect, pRect, Flags);
}

HRESULT STDMETHODCALLTYPE Texture::UnlockRect(UINT Level)
{
    if (Level >= m_nLevels)
        return D3DERR_INVALIDCALL;
    return m_levels[Level]->UnlockRect();
}

CubeTexture::CubeTexture(Device *pDevice, UINT size, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool)
    : m_pDevice(pDevice), m_nSize(size), m_usage(usage), m_format(fmt), m_pool(pool)
{
    m_pDevice->AddRef();
    m_glTarget = GL_TEXTURE_CUBE_MAP;
    m_nLevels = levels ? levels : FullMipCount(size, size);
}

bool CubeTexture::Create()
{
    FormatInfo info;
    if (!GetFormatInfo(m_format, info))
    {
        LogOnce("cubefmt" + std::to_string(m_format), "CreateCubeTexture: unsupported format %d", m_format);
        return false;
    }
    bool bRT = (m_usage & D3DUSAGE_RENDERTARGET) != 0;
    m_pDevice->MakeCurrent();
    glGenTextures(1, &m_glTex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_glTex);
    glTexStorage2D(GL_TEXTURE_CUBE_MAP, m_nLevels, bRT ? GL_RGBA8 : info.internalFormat, m_nSize, m_nSize);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, m_nLevels - 1);
    CheckGL("CreateCubeTexture");
    for (UINT level = 0; level < m_nLevels; ++level)
    {
        for (UINT face = 0; face < 6; ++face)
        {
            Surface *s = new Surface(m_pDevice, Surface::kCubeFace, LevelSize(m_nSize, level), LevelSize(m_nSize, level),
                                     m_format, m_pool, m_usage);
            s->m_pContainer = this;
            s->m_glRenderTex = m_glTex;
            s->m_glTexTarget = GL_TEXTURE_CUBE_MAP_POSITIVE_X + face;
            s->m_nLevel = level;
            s->m_bRenderTarget = bRT;
            m_faces.push_back(s);
        }
    }
    return true;
}

CubeTexture::~CubeTexture()
{
    for (Surface *s : m_faces)
    {
        s->m_pContainer = nullptr;
        delete s;
    }
    m_pDevice->ForgetTexture(this);
    if (m_glTex)
        glDeleteTextures(1, &m_glTex);
    m_pDevice->Release();
}

HRESULT STDMETHODCALLTYPE CubeTexture::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE CubeTexture::GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc)
{
    if (Level >= m_nLevels)
        return D3DERR_INVALIDCALL;
    m_faces[Level * 6]->GetDesc(pDesc);
    pDesc->Type = D3DRTYPE_CUBETEXTURE;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE CubeTexture::GetCubeMapSurface(D3DCUBEMAP_FACES Face, UINT Level, IDirect3DSurface9 **ppSurface)
{
    if (Level >= m_nLevels || (UINT)Face >= 6)
    {
        *ppSurface = nullptr;
        return D3DERR_INVALIDCALL;
    }
    *ppSurface = m_faces[Level * 6 + Face];
    AddRef();
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE CubeTexture::LockRect(D3DCUBEMAP_FACES Face, UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags)
{
    if (Level >= m_nLevels || (UINT)Face >= 6)
        return D3DERR_INVALIDCALL;
    return m_faces[Level * 6 + Face]->LockRect(pLockedRect, pRect, Flags);
}

HRESULT STDMETHODCALLTYPE CubeTexture::UnlockRect(D3DCUBEMAP_FACES Face, UINT Level)
{
    if (Level >= m_nLevels || (UINT)Face >= 6)
        return D3DERR_INVALIDCALL;
    return m_faces[Level * 6 + Face]->UnlockRect();
}

VertexBuffer::VertexBuffer(Device *pDevice, UINT length, DWORD usage, DWORD fvf, D3DPOOL pool)
    : m_pDevice(pDevice), m_usage(usage), m_fvf(fvf), m_pool(pool), m_data(length), m_dirtyBegin(length), m_dirtyEnd(0)
{
    m_pDevice->AddRef();
    m_pDevice->MakeCurrent();
    glGenBuffers(1, &m_glBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_glBuffer);
    glBufferData(GL_ARRAY_BUFFER, length, nullptr, (usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    CheckGL("CreateVertexBuffer");
}

VertexBuffer::~VertexBuffer()
{
    m_pDevice->UnbindBuffer(this, nullptr);
    glDeleteBuffers(1, &m_glBuffer);
    m_pDevice->Release();
}

HRESULT STDMETHODCALLTYPE VertexBuffer::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE VertexBuffer::Lock(UINT Offset, UINT Size, void **ppbData, DWORD Flags)
{
    UINT length = (UINT)m_data.size();
    if (Offset > length)
        return D3DERR_INVALIDCALL;
    if (!Size || Offset + Size > length)
        Size = length - Offset;
    *ppbData = m_data.data() + Offset;
    if (!(Flags & D3DLOCK_READONLY))
    {
        if (Flags & D3DLOCK_DISCARD)
            m_dirtyBegin = 0, m_dirtyEnd = length;
        m_dirtyBegin = std::min(m_dirtyBegin, Offset);
        m_dirtyEnd = std::max(m_dirtyEnd, Offset + Size);
    }
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE VertexBuffer::Unlock()
{
    if (m_dirtyEnd > m_dirtyBegin)
    {
        m_pDevice->MakeCurrent();
        glBindBuffer(GL_ARRAY_BUFFER, m_glBuffer);
        if (m_dirtyBegin == 0 && m_dirtyEnd == m_data.size())
            glBufferData(GL_ARRAY_BUFFER, m_data.size(), m_data.data(), (m_usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
        else
            glBufferSubData(GL_ARRAY_BUFFER, m_dirtyBegin, m_dirtyEnd - m_dirtyBegin, m_data.data() + m_dirtyBegin);
        CheckGL("VertexBuffer::Unlock");
        CurrentFrameStats().nBufferBytes += m_dirtyEnd - m_dirtyBegin;
    }
    m_dirtyBegin = (UINT)m_data.size();
    m_dirtyEnd = 0;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE VertexBuffer::GetDesc(D3DVERTEXBUFFER_DESC *pDesc)
{
    pDesc->Format = D3DFMT_VERTEXDATA;
    pDesc->Type = D3DRTYPE_VERTEXBUFFER;
    pDesc->Usage = m_usage;
    pDesc->Pool = m_pool;
    pDesc->Size = (UINT)m_data.size();
    pDesc->FVF = m_fvf;
    return D3D_OK;
}

IndexBuffer::IndexBuffer(Device *pDevice, UINT length, DWORD usage, D3DFORMAT fmt, D3DPOOL pool)
    : m_pDevice(pDevice), m_usage(usage), m_format(fmt), m_pool(pool), m_data(length), m_dirtyBegin(length), m_dirtyEnd(0)
{
    m_pDevice->AddRef();
    m_pDevice->MakeCurrent();
    glGenBuffers(1, &m_glBuffer);
    // WebGL 2 binds a buffer to one kind of target for its life. This buffer stays an index buffer.
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_glBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, length, nullptr, (usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    CheckGL("CreateIndexBuffer");
}

IndexBuffer::~IndexBuffer()
{
    m_pDevice->UnbindBuffer(nullptr, this);
    glDeleteBuffers(1, &m_glBuffer);
    m_pDevice->Release();
}

HRESULT STDMETHODCALLTYPE IndexBuffer::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE IndexBuffer::Lock(UINT Offset, UINT Size, void **ppbData, DWORD Flags)
{
    UINT length = (UINT)m_data.size();
    if (Offset > length)
        return D3DERR_INVALIDCALL;
    if (!Size || Offset + Size > length)
        Size = length - Offset;
    *ppbData = m_data.data() + Offset;
    if (!(Flags & D3DLOCK_READONLY))
    {
        if (Flags & D3DLOCK_DISCARD)
            m_dirtyBegin = 0, m_dirtyEnd = length;
        m_dirtyBegin = std::min(m_dirtyBegin, Offset);
        m_dirtyEnd = std::max(m_dirtyEnd, Offset + Size);
    }
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE IndexBuffer::Unlock()
{
    if (m_dirtyEnd > m_dirtyBegin)
    {
        m_pDevice->MakeCurrent();
        // The element buffer binding is VAO state. Bind it on the device VAO only.
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_glBuffer);
        if (m_dirtyBegin == 0 && m_dirtyEnd == m_data.size())
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, m_data.size(), m_data.data(), (m_usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
        else
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, m_dirtyBegin, m_dirtyEnd - m_dirtyBegin, m_data.data() + m_dirtyBegin);
        CheckGL("IndexBuffer::Unlock");
        CurrentFrameStats().nBufferBytes += m_dirtyEnd - m_dirtyBegin;
    }
    m_dirtyBegin = (UINT)m_data.size();
    m_dirtyEnd = 0;
    return D3D_OK;
}

HRESULT STDMETHODCALLTYPE IndexBuffer::GetDesc(D3DINDEXBUFFER_DESC *pDesc)
{
    pDesc->Format = m_format;
    pDesc->Type = D3DRTYPE_INDEXBUFFER;
    pDesc->Usage = m_usage;
    pDesc->Pool = m_pool;
    pDesc->Size = (UINT)m_data.size();
    return D3D_OK;
}

Query::Query(Device *pDevice, D3DQUERYTYPE type) : m_pDevice(pDevice), m_type(type) { m_pDevice->AddRef(); }
Query::~Query() { m_pDevice->Release(); }

HRESULT STDMETHODCALLTYPE Query::GetDevice(IDirect3DDevice9 **ppDevice) { return ReturnDevice(m_pDevice, ppDevice); }

HRESULT STDMETHODCALLTYPE Query::GetData(void *pData, DWORD dwSize, DWORD)
{
    // GL ES runs the commands in order. An event query is always done.
    if (pData && dwSize >= sizeof(BOOL))
        *(BOOL *)pData = TRUE;
    return S_OK;
}

} // namespace d3dgl
