# Toolchain for the browser build. It chains Emscripten's toolchain and leaves the engine's CMake files unchanged.
#   cmake -S . -B build-web -DCMAKE_TOOLCHAIN_FILE=web/cmake/emscripten-toolchain.cmake -C web/cmake/web-cache.cmake \
#         -DMPG123_PREFIX=<wasm mpg123 install>
if(NOT DEFINED ENV{EMSDK})
  message(FATAL_ERROR "EMSDK is not set. Use the emscripten/emsdk image.")
endif()
include("$ENV{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake")

set(LITHTECH_WEB_DIR "${CMAKE_CURRENT_LIST_DIR}")
list(APPEND CMAKE_FIND_ROOT_PATH "${LITHTECH_WEB_DIR}/sdl2")
list(APPEND CMAKE_PREFIX_PATH "${LITHTECH_WEB_DIR}/sdl2")
set(CMAKE_PROJECT_Lithtech_INCLUDE "${LITHTECH_WEB_DIR}/lithtech-project.cmake")
