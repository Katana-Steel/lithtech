#!/bin/bash
# Usage: TRON/tools/build/check-save-versions.sh [base ref] [--fix]
# Checks that the save version list of the base ref (default main) is the start of the list
# in the working tree, so that the versions of the base keep their numbers. Prints the numbers.
# A "git merge main" into a branch puts the lines of the branch before the new lines of
# main. --fix moves the lines that the base does not have to the end.
set -uo pipefail
cd "$(dirname "$0")/../../.." || exit 1
list=TRON/Shared/TronSaveVersionList.h
# The path of the list before the move to game/ (2026-12-04), for a base ref older than the move.
old_list=NOLF2/Shared/TRON/TronSaveVersionList.h
first=72
base=main
fix=0
for arg in "$@"; do
    case "$arg" in
        --fix) fix=1 ;;
        *) base=$arg ;;
    esac
done

# Prints the entries of the list on stdin, one per line, without spaces at the end.
entries() { grep -E '^[[:space:]]*TRON_SAVE_VERSION\(' | sed -E 's/[[:space:]]+$//'; }

if ! base_file=$(git show "$base:$list" 2>/dev/null) && ! base_file=$(git show "$base:$old_list" 2>/dev/null); then
    echo "error: $base has no $list" >&2
    exit 1
fi
base_lines=$(printf '%s\n' "$base_file" | entries)
head_lines=$(entries < "$list")

dups=$(printf '%s\n' "$head_lines" | grep . | sort | uniq -d)
if [ -n "$dups" ]; then
    printf 'error: %s has the same entry more than once:\n%s\n' "$list" "$dups" >&2
    exit 1
fi

missing=$(comm -23 <(printf '%s\n' "$base_lines" | grep . | sort) <(printf '%s\n' "$head_lines" | grep . | sort))
if [ -n "$missing" ]; then
    printf 'error: %s lacks entries of %s. Merge or rebase on %s first:\n%s\n' "$list" "$base" "$base" "$missing" >&2
    exit 1
fi

n_base=$(printf '%s\n' "$base_lines" | grep -c .)
prefix=$(printf '%s\n' "$head_lines" | grep . | awk -v n="$n_base" 'NR <= n')
if [ "$prefix" != "$base_lines" ]; then
    if [ "$fix" = 0 ]; then
        echo "error: the entries of $base are not first in $list: the numbers of $base change." >&2
        echo "Run: TRON/tools/build/check-save-versions.sh $base --fix" >&2
        exit 1
    fi
    {
        grep -vE '^[[:space:]]*TRON_SAVE_VERSION\(' "$list"
        printf '%s\n' "$base_lines" | grep .
        printf '%s\n' "$head_lines" | grep . | grep -vxF -f <(printf '%s\n' "$base_lines" | grep .)
    } > "$list.tmp"
    mv "$list.tmp" "$list"
    echo "fixed: the entries of $base are first again"
    head_lines=$(entries < "$list")
fi

printf '%s\n' "$head_lines" | grep . | awk -v first="$first" -v n="$n_base" -v base="$base" \
    '{ print first + NR - 1, $0, (NR <= n ? "in " base : "new") }'
echo "ok: the entries of $base keep their numbers"
