// What the GL ES shim needs from the platform: a context on the window, its size, and the swap.
// d3d9_gles_platform_sdl.cpp implements it with SDL (macOS), d3d9_gles_platform_web.cpp with an
// Emscripten WebGL 2 context on Module.canvas (browser).
#pragma once

namespace d3dgl
{
namespace platform
{
// False if the device can start without a window handle (the browser draws on Module.canvas).
bool NeedsWindow();
void *CreateContext(void *pWindow);
void DeleteContext(void *pWindow, void *pContext);
void MakeCurrent(void *pWindow, void *pContext);
bool HasCurrentContext();
void SetSwapInterval(int interval);
void GetWindowSize(void *pWindow, int &w, int &h);
void SetWindowSize(void *pWindow, int w, int h);
void GetDrawableSize(void *pWindow, int &w, int &h);
void Swap(void *pWindow);
// Returns false if the platform has no display mode to report.
bool GetDesktopMode(int &w, int &h, int &refreshRate);
double NowMs();
} // namespace platform
} // namespace d3dgl
