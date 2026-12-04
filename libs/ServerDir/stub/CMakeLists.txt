# The WON/Titan server directory needs the Linux socket layer of WONAPI. Online play is out of
# scope on macOS, so this library only gives the factory, which returns NULL.
project(ServerDir)
add_library(${PROJECT_NAME} STATIC serverdir_stub.cpp)
target_include_directories(${PROJECT_NAME} PRIVATE ../../../sdk/inc .. ${DXVK_INCLUDE_DIRS})
