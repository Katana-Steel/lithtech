#include "d3d9_gles_platform.h"

#include "d3d9_gles.h"

#include <SDL.h>
#include <cstdint>

namespace d3dgl
{
namespace platform
{
bool NeedsWindow()
{
    return true;
}

void *CreateContext(void *pWindow)
{
    return SDL_GL_CreateContext((SDL_Window *)pWindow);
}

void DeleteContext(void *pWindow, void *pContext)
{
    SDL_GL_MakeCurrent((SDL_Window *)pWindow, nullptr);
    SDL_GL_DeleteContext((SDL_GLContext)pContext);
}

void MakeCurrent(void *pWindow, void *pContext)
{
    if (SDL_GL_GetCurrentContext() != pContext)
        SDL_GL_MakeCurrent((SDL_Window *)pWindow, (SDL_GLContext)pContext);
}

bool HasCurrentContext()
{
    return SDL_GL_GetCurrentContext() != nullptr;
}

void SetSwapInterval(int interval)
{
    SDL_GL_SetSwapInterval(interval);
}

void GetWindowSize(void *pWindow, int &w, int &h)
{
    SDL_GetWindowSize((SDL_Window *)pWindow, &w, &h);
}

void SetWindowSize(void *pWindow, int w, int h)
{
    SDL_SetWindowSize((SDL_Window *)pWindow, w, h);
}

// SDL reports an EGL window in points. On a Retina display, ANGLE makes
// the surface in pixels, so the EGL surface gives the real size.
void GetDrawableSize(void *pWindow, int &w, int &h)
{
    SDL_GL_GetDrawableSize((SDL_Window *)pWindow, &w, &h);
#ifdef __APPLE__
    typedef void *(*GetCurrentDisplayFn)();
    typedef void *(*GetCurrentSurfaceFn)(int32_t);
    typedef unsigned (*QuerySurfaceFn)(void *, void *, int32_t, int32_t *);
    static auto pGetDisplay = (GetCurrentDisplayFn)SDL_GL_GetProcAddress("eglGetCurrentDisplay");
    static auto pGetSurface = (GetCurrentSurfaceFn)SDL_GL_GetProcAddress("eglGetCurrentSurface");
    static auto pQuery = (QuerySurfaceFn)SDL_GL_GetProcAddress("eglQuerySurface");
    if (!pGetDisplay || !pGetSurface || !pQuery)
    {
        LogOnce("eglsize", "EGL surface query not found: the shim uses the SDL drawable size");
        return;
    }
    const int32_t kEglHeight = 0x3056, kEglWidth = 0x3057, kEglDraw = 0x3059;
    void *pDisplay = pGetDisplay();
    void *pSurface = pGetSurface(kEglDraw);
    int32_t ew = 0, eh = 0;
    if (pDisplay && pSurface && pQuery(pDisplay, pSurface, kEglWidth, &ew) && pQuery(pDisplay, pSurface, kEglHeight, &eh) && ew > 0 && eh > 0)
    {
        if (ew != w || eh != h)
            LogOnce("eglscale", "EGL surface is larger than the SDL drawable (Retina): the shim presents to the full surface");
        w = ew;
        h = eh;
    }
#endif
}

void Swap(void *pWindow)
{
    SDL_GL_SwapWindow((SDL_Window *)pWindow);
}

double NowMs()
{
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

bool GetDesktopMode(int &w, int &h, int &refreshRate)
{
    SDL_DisplayMode mode;
    if (SDL_GetDesktopDisplayMode(0, &mode) != 0)
        return false;
    w = mode.w;
    h = mode.h;
    refreshRate = mode.refresh_rate;
    return true;
}
} // namespace platform
} // namespace d3dgl
