# Tron 2.0 game code. tools/sync-tron.mjs copies it from the tron-2.0 repository: change it there.
# The game modules need the libraries of the top CMakeLists.txt (MFCStub, ButeMgr, LTGUIMgr, ServerDir...).

# TronVersionMgr.cpp logs the commit of the build and writes it next to each save.
set(TRON_GIT_COMMIT_DIR "${CMAKE_BINARY_DIR}/generated/TronGitCommit")
add_custom_target(TronGitCommit
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${TRON_GIT_COMMIT_DIR}/TronGitCommit.h
        -P ${CMAKE_CURRENT_SOURCE_DIR}/TronGitCommit.cmake
    BYPRODUCTS ${TRON_GIT_COMMIT_DIR}/TronGitCommit.h
    VERBATIM)

add_subdirectory(ClientFxDLL)		# ClientFx.fxd
add_subdirectory(ClientRes)			# CRes
add_subdirectory(ClientShellDLL)	# CShell
add_subdirectory(ObjectDLL)			# Object.lto
add_subdirectory(ServerRes)			# SRes
