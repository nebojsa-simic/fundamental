#!/bin/sh
# Fail when a test build script can rewrite a failed compiler or linker status
# as success. See openspec/specs/build-script-hygiene/spec.md, "Test build
# scripts propagate a failed build".
#
# A trailing `echo` (or, in sh/bash without `set -e`, a trailing `if ... fi`)
# returns success even when the compile failed, which lets a test runner mistake
# a broken suite for one with nothing to run.
#
# Two rules are enforced:
#   1. the last executed line is not a command that discards the status
#      (`echo`, `printf`, `true`, `:`, `rm`, `mv`, `cp`, `if ... fi` or `fi`)
#      unless the script runs under `set -e`;
#   2. a Windows build script never uses a bare `exit`, which would terminate
#      the runner before it can print a summary.

cd "$(dirname "$0")" || exit 1

status=0
audited=0

# The last executed command: drop blank lines, CR (a CRLF .sh would otherwise
# evade the patterns) and leading whitespace (an indented tail still runs).
last_line() {
    grep -v '^[[:space:]]*$' "$1" | tail -n 1 | tr -d '\r' | sed 's/^[[:space:]]*//'
}

flag() {
    file=$1
    line=$2
    echo "masking build script: $file"
    echo "  last line: $line"
    status=1
}

for f in tests/*/build-*-amd64*.sh; do
    [ -f "$f" ] || continue
    audited=$((audited + 1))

    if [ ! -r "$f" ]; then
        echo "unreadable build script: $f"
        status=1
        continue
    fi

    # `set -e` (or any `set -<flags>e`) propagates the failure instead.
    if grep -qE '^[[:space:]]*set[[:space:]]+-[a-zA-Z]*e' "$f"; then
        continue
    fi

    line=$(last_line "$f")
    lower=$(echo "$line" | tr 'A-Z' 'a-z')

    case "$lower" in
        echo* | printf* | true | : | rm* | mv* | cp* | fi | if*fi)
            flag "$f" "$line"
            ;;
    esac
done

for f in tests/*/build-*-amd64*.bat; do
    [ -f "$f" ] || continue
    audited=$((audited + 1))

    if [ ! -r "$f" ]; then
        echo "unreadable build script: $f"
        status=1
        continue
    fi

    # A bare `exit` kills the calling runner; `exit /b` returns to it. Compare
    # on a lowercased, whitespace-tolerant copy so `EXIT`, `exit /B` and
    # `exit  /b` are all handled.
    bare=$(tr 'A-Z' 'a-z' <"$f" |
        grep -nE '^[[:space:]]*exit([[:space:]]|$)' |
        grep -vE '^[0-9]+:[[:space:]]*exit[[:space:]]+/b([[:space:]]|$)')
    if [ -n "$bare" ]; then
        echo "bare exit in build script: $f"
        echo "$bare" | sed 's/^/  /'
        status=1
    fi

    line=$(last_line "$f")
    lower=$(echo "$line" | tr 'A-Z' 'a-z')

    case "$lower" in
        echo* | printf* | true | : | rm* | mv* | cp* | fi | if*fi)
            flag "$f" "$line"
            ;;
    esac
done

if [ "$audited" -eq 0 ]; then
    echo "no test build scripts found to audit under tests/" >&2
    exit 1
fi

if [ "$status" -eq 0 ]; then
    echo "Build-script check passed ($audited scripts audited)"
fi

exit "$status"