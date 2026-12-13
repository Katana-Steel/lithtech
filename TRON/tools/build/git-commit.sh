#!/bin/sh
# Prints the short commit of the repository, with -dirty if a file has a change or is new and not ignored.
# Same text as TRON/TronGitCommit.cmake. For a Docker build: -e LT_GIT_COMMIT="$(TRON/tools/build/git-commit.sh)".
cd "$(dirname "$0")/../../.." || exit 1
commit=$(git rev-parse --short=9 HEAD) || exit 1
if [ -n "$(git status --porcelain)" ]; then
    commit="$commit-dirty"
fi
echo "$commit"
