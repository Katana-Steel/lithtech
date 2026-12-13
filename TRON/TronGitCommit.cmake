# Script mode: cmake -DSOURCE_DIR=<repository> -DOUTPUT=<header> -P TronGitCommit.cmake
# Writes LT_GIT_COMMIT, the short commit of the source with a -dirty mark, to the header.
# LT_GIT_COMMIT in the environment wins: a Docker build cannot read the .git of a worktree.
# The header changes only when the commit changes, so only its users compile again.

if(DEFINED ENV{LT_GIT_COMMIT} AND NOT "$ENV{LT_GIT_COMMIT}" STREQUAL "")
    set(commit "$ENV{LT_GIT_COMMIT}")
else()
    execute_process(COMMAND git -C "${SOURCE_DIR}" rev-parse --short=9 HEAD
        OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE res)
    if(res EQUAL 0 AND NOT commit STREQUAL "")
        execute_process(COMMAND git -C "${SOURCE_DIR}" status --porcelain
            OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT changes STREQUAL "")
            string(APPEND commit "-dirty")
        endif()
    else()
        set(commit "unknown")
        message(WARNING "TronGitCommit: git cannot read ${SOURCE_DIR}, the build commit is 'unknown'. "
            "Give it with LT_GIT_COMMIT=$(TRON/tools/build/git-commit.sh) in the environment of the build.")
    endif()
endif()

set(content "#define LT_GIT_COMMIT \"${commit}\"\n")
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" old)
endif()
if(NOT old STREQUAL content)
    file(WRITE "${OUTPUT}" "${content}")
    message(STATUS "TronGitCommit: ${commit}")
endif()
