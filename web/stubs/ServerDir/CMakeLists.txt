# Browser build: the WON/Titan server directory needs sockets and threads. Multiplayer is out of scope,
# so this static library only gives the factory, which returns NULL.
project(ServerDir)
add_library(${PROJECT_NAME} STATIC serverdir_stub.cpp)
target_include_directories(${PROJECT_NAME} PRIVATE ../../../sdk/inc ../../../libs/ServerDir ${DXVK_INCLUDE_DIRS})
