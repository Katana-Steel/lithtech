# Initial cache for the browser build (cmake -C).
set(BUILD_NOLF2 OFF CACHE BOOL "")
set(BUILD_TRON ON CACHE BOOL "")
set(ENABLE_OPENGL OFF CACHE BOOL "")
set(ENABLE_VULKAN OFF CACHE BOOL "")
# The D3D9 code path (USE_DXVK) is the one that runs Tron on Linux. The browser build compiles it
# against the dxvk-native headers. By default it links LIB_D3DRender on the GL ES shim (WebGL 2);
# -DENABLE_NULL_RENDER=ON links the null renderer instead (Node boots).
set(ENABLE_DXVK ON CACHE BOOL "")
set(ENABLE_D3D ON CACHE BOOL "")
set(ENABLE_NULL_RENDER OFF CACHE BOOL "")
set(ENABLE_OPENAL ON CACHE BOOL "")
set(JSON_BuildTests OFF CACHE BOOL "")
