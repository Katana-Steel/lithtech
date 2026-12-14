// WebGL 2 on Module.canvas. In the browser build, the engine Worker sets Module.canvas to the
// OffscreenCanvas that the page transferred. The browser shows the frame when the Worker returns to
// its event loop, once per emscripten_set_main_loop iteration, so Swap does nothing.
#include "d3d9_gles_platform.h"
#include "d3d9_gles.h"

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <cstdint>

// The masked RENDERER string is "WebKit WebGL" on every GPU. The debug extension tells a real GPU
// from SwiftShader or llvmpipe.
EM_JS(void, d3dgl_web_log_gpu, (), {
    var gl = GLctx;
    var ext = gl.getExtension('WEBGL_debug_renderer_info');
    var renderer = ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : 'unknown (no WEBGL_debug_renderer_info)';
    var vendor = ext ? gl.getParameter(ext.UNMASKED_VENDOR_WEBGL) : 'unknown';
    var s3tc = !!gl.getExtension('WEBGL_compressed_texture_s3tc');
    out('d3dgl: GPU ' + vendor + ' | ' + renderer + ', S3TC ' + (s3tc ? 'yes' : 'no'));
});

namespace d3dgl
{
namespace platform
{
namespace
{
const char *const kCanvas = "#canvas";
}

bool NeedsWindow()
{
    return false;
}

void *CreateContext(void *)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.minorVersion = 0;
    // An alpha channel lets the page show through the D3D-style blending.
    attrs.alpha = EM_FALSE;
    // The shim draws into its own framebuffer and blits it at Present.
    attrs.depth = EM_FALSE;
    attrs.stencil = EM_FALSE;
    attrs.antialias = EM_FALSE;
    attrs.premultipliedAlpha = EM_FALSE;
    attrs.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    attrs.enableExtensionsByDefault = EM_TRUE;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context(kCanvas, &attrs);
    if (ctx <= 0)
    {
        Log("emscripten_webgl_create_context(%s) failed: %d", kCanvas, (int)ctx);
        return nullptr;
    }
    emscripten_webgl_make_context_current(ctx);
    d3dgl_web_log_gpu();
    return (void *)(intptr_t)ctx;
}

void DeleteContext(void *, void *pContext)
{
    emscripten_webgl_destroy_context((EMSCRIPTEN_WEBGL_CONTEXT_HANDLE)(intptr_t)pContext);
}

void MakeCurrent(void *, void *pContext)
{
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = (EMSCRIPTEN_WEBGL_CONTEXT_HANDLE)(intptr_t)pContext;
    if (emscripten_webgl_get_current_context() != ctx)
        emscripten_webgl_make_context_current(ctx);
}

bool HasCurrentContext()
{
    return emscripten_webgl_get_current_context() != 0;
}

void SetSwapInterval(int interval)
{
    if (interval != 1)
        LogOnce("swapinterval", "swap interval %d ignored: the browser shows one frame per animation frame", interval);
}

void GetWindowSize(void *, int &w, int &h)
{
    emscripten_get_canvas_element_size(kCanvas, &w, &h);
}

void SetWindowSize(void *, int w, int h)
{
    emscripten_set_canvas_element_size(kCanvas, w, h);
}

void GetDrawableSize(void *, int &w, int &h)
{
    emscripten_get_canvas_element_size(kCanvas, &w, &h);
}

void Swap(void *)
{
}

double NowMs()
{
    return emscripten_get_now();
}

bool GetDesktopMode(int &, int &, int &)
{
    return false;
}
} // namespace platform
} // namespace d3dgl
