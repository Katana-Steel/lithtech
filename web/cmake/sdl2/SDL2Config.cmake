# Emscripten ships SDL2 as a port. The compile and link flag -sUSE_SDL=2 brings headers and library.
set(SDL2_FOUND TRUE)
set(SDL2_INCLUDE_DIRS "${EMSCRIPTEN_SYSROOT}/include/SDL2")
set(SDL2_LIBRARIES "-sUSE_SDL=2")
