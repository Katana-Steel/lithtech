# Runs right after project(Lithtech).

# Emscripten's toolchain turns SHARED libraries into static ones. The game modules must stay
# separate side modules, so allow shared libraries again.
set_property(GLOBAL PROPERTY TARGET_SUPPORTS_SHARED_LIBS TRUE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_SHARED_LIBRARY_SUFFIX ".so")
# Emscripten links side modules with --whole-archive, so a static library must appear only once on a
# side module's link line: a second copy defines each member twice.
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -sSIDE_MODULE=1 -Wl,-Bsymbolic --profiling-funcs")
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -sMAIN_MODULE=2 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB \
  -sSTACK_SIZE=8MB -sENVIRONMENT=web,worker,node -sFORCE_FILESYSTEM=1 -lnodefs.js -lworkerfs.js -lidbfs.js -lGL -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 \
  --profiling-funcs \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createLithtech -sEXPORTED_RUNTIME_METHODS=FS,NODEFS,WORKERFS,IDBFS,callMain,ENV,addRunDependency,removeRunDependency,specialHTMLTargets,stringToNewUTF8")
option(WEB_DEBUG "Link with Emscripten's runtime assertions and stack overflow checks" OFF)
if(WEB_DEBUG)
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -sASSERTIONS=2 -sSTACK_OVERFLOW_CHECK=2")
endif()
# Optimisation level of the release build: O3 (speed) or Os (size).
set(WEB_OPT "O3" CACHE STRING "Optimisation level of the web release build")
foreach(_lang C CXX)
  set(CMAKE_${_lang}_FLAGS_RELEASE "-${WEB_OPT} -DNDEBUG" CACHE STRING "" FORCE)
endforeach()
option(WEB_SAFE_HEAP "Check every memory access (slow, for debugging)" OFF)
if(WEB_SAFE_HEAP)
  set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -sSAFE_HEAP=2")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -sSAFE_HEAP=2")
endif()
option(WEB_LINE_TABLES "Keep DWARF line tables, for emsymbolizer" OFF)
if(WEB_LINE_TABLES)
  add_compile_options(-gline-tables-only)
  set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -gline-tables-only")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -gline-tables-only")
endif()
add_compile_options(-fPIC -sUSE_SDL=2)
# Wasm exceptions in all modules: a throw must reach the catch sites in RegMgr (base64 of a
# registry value) instead of aborting. All modules must use the same exception model.
option(WEB_WASM_EXCEPTIONS "Compile and link all modules with -fwasm-exceptions" ON)
if(WEB_WASM_EXCEPTIONS)
  add_compile_options(-fwasm-exceptions)
  set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -fwasm-exceptions")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fwasm-exceptions")
endif()
# The mpg123 build is outside the Emscripten sysroot.
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL include "${LITHTECH_WEB_DIR}/main-module.cmake")

# pkg-config files for the OpenAL headers (web/engine/web_al.cpp implements the functions) and the wasm build of mpg123.
if(NOT MPG123_PREFIX)
  message(FATAL_ERROR "Set MPG123_PREFIX to a wasm build of mpg123 (see web/spikes/mp3-decode).")
endif()
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/openal.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/openal.pc" @ONLY)
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/libmpg123.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/libmpg123.pc" @ONLY)
if(NOT DXVK_NATIVE_PREFIX)
  message(FATAL_ERROR "Set DXVK_NATIVE_PREFIX to the dxvk-native source tree (see web/scripts/container-build.sh).")
endif()
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/dxvk-d3d9.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/dxvk-d3d9.pc" @ONLY)
set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig")
set(ENV{PKG_CONFIG_LIBDIR} "${CMAKE_BINARY_DIR}/pkgconfig")
