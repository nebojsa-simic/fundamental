#!/bin/bash
# Fail when a tracked C source or header does not match the committed
# clang-format style. clang-format runs in dry-run mode, so no file is
# written; the script is the gate a commit hook or CI job can call.
#
# See openspec/specs/format-gate/spec.md.

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! cd "$SCRIPT_DIR"; then
    echo "Cannot enter the repository root: $SCRIPT_DIR"
    exit 1
fi

if ! command -v clang-format >/dev/null 2>&1; then
    echo "clang-format is not installed or not on PATH"
    exit 1
fi

total=0
unclean=0
while IFS= read -r -d '' file; do
    total=$((total + 1))
    if [ ! -f "$file" ]; then
        echo "Missing from worktree: $file"
        unclean=$((unclean + 1))
        continue
    fi
    if ! clang-format --dry-run --Werror -style=file -- "$file" >/dev/null 2>&1; then
        echo "Not clang-format clean: $file"
        unclean=$((unclean + 1))
    fi
done < <(git ls-files -z -- '*.c' '*.h')

if [ "$total" -eq 0 ]; then
    echo "No tracked C sources or headers found - is this a Git checkout?"
    exit 1
fi

if [ "$unclean" -ne 0 ]; then
    echo "$unclean of $total files need clang-format - run code-format.sh"
    exit 1
fi

echo "Format check passed ($total files)"
exit 0
