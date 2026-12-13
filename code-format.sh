#!/bin/bash
# Rewrite every tracked C source and header in the committed clang-format
# style. The file list comes from the Git index, so untracked, ignored and
# vendored trees are never touched, and the script can be run at any time
# without mixing unrelated formatting into the change in progress.
#
# For the non-destructive gate use ./check-format.sh.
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

status=0
total=0
while IFS= read -r -d '' file; do
    total=$((total + 1))
    if [ ! -f "$file" ]; then
        echo "Missing from worktree: $file"
        status=1
        continue
    fi
    if ! clang-format -i -style=file -- "$file"; then
        echo "Formatting failed: $file"
        status=1
    fi
done < <(git ls-files -z -- '*.c' '*.h')

if [ "$total" -eq 0 ]; then
    echo "No tracked C sources or headers found - is this a Git checkout?"
    exit 1
fi

if [ "$status" -ne 0 ]; then
    echo "Some files could not be formatted"
    exit 1
fi

echo "Formatted $total files"
exit 0
