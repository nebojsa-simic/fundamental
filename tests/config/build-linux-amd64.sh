#!/bin/bash
# Build script for config module tests - Linux AMD64
#
# CFLAGS_EXTRA / LDFLAGS_EXTRA are appended to the single compile/link line
# for the whole unit, so flags such as -fsanitize=address also instrument
# arch/config/linux-amd64/env.c (the unit under test). When an ASan request
# is made, the script fails unless the binary really contains instrumented
# code, so a silent no-op cannot produce a "clean" sanitizer run.
#
# Sanitizer flags belong in CFLAGS_EXTRA: LDFLAGS only links the runtime and
# would leave every source uninstrumented (a false pass for this gate).
# Run the resulting binary with ASAN_OPTIONS=detect_leaks=0 to avoid leak
# reports from unrelated, pre-existing suites.

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR/../.."

# Compiler flags
CC=gcc
CFLAGS="-I$PROJECT_ROOT/include -DFUN_INI_TEST_SEAMS -Wall -Wextra -g -O0 $CFLAGS_EXTRA"
LDFLAGS="$LDFLAGS_EXTRA"

# Source files
SOURCES=(
    "$SCRIPT_DIR/test_config.c"
    "$SCRIPT_DIR/test_config_seam_linux-amd64.c"
    "$SCRIPT_DIR/test_env_fallback_linux-amd64.c"
    "$SCRIPT_DIR/test_exe_dir_linux-amd64.c"
    "$SCRIPT_DIR/ini_write_fixture_linux-amd64.c"
    "$SCRIPT_DIR/test_ini_write_linux-amd64.c"
    "$PROJECT_ROOT/src/config/config.c"
    "$PROJECT_ROOT/src/config/iniWriter.c"
    "$PROJECT_ROOT/arch/config/linux-amd64/iniReplace.c"
    "$PROJECT_ROOT/src/stream/streamFromFile.c"
    "$PROJECT_ROOT/src/stream/streamRead.c"
    "$PROJECT_ROOT/src/async/async.c"
    "$PROJECT_ROOT/arch/async/linux-amd64/async.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileRead.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileReadMmap.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileReadRing.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWrite.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWriteMmap.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWriteRing.c"
    "$PROJECT_ROOT/arch/file/linux-amd64/fileHandle.c"
    "$PROJECT_ROOT/src/config/iniParser.c"
    "$PROJECT_ROOT/src/config/cliParser.c"
    "$PROJECT_ROOT/arch/config/linux-amd64/env.c"
    "$PROJECT_ROOT/arch/memory/linux-amd64/memory.c"
    "$PROJECT_ROOT/src/hashmap/hashmap.c"
    "$PROJECT_ROOT/src/string/stringOperations.c"
    "$PROJECT_ROOT/src/string/stringValidation.c"
    "$PROJECT_ROOT/src/filesystem/path.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/path.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/file_exists.c"
    "$PROJECT_ROOT/src/filesystem/file_exists.c"
    "$PROJECT_ROOT/src/filesystem/directory.c"
    "$PROJECT_ROOT/src/filesystem/walk.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/directory.c"
    "$PROJECT_ROOT/src/console/console.c"
    "$PROJECT_ROOT/arch/console/linux-amd64/console.c"
    "$PROJECT_ROOT/src/string/stringConversion.c"
    "$PROJECT_ROOT/src/string/stringTemplate.c"
)

# Build
echo "Building config tests..."
$CC $CFLAGS "${SOURCES[@]}" $LDFLAGS -o "$SCRIPT_DIR/test"

# A sanitizer request must actually instrument the sources. Linking only
# (-fsanitize in LDFLAGS_EXTRA) would satisfy a naive symbol check, so
# reject it explicitly and look for a symbol only instrumented code emits.
case "$LDFLAGS_EXTRA" in
    *-fsanitize=*)
        if [[ "$CFLAGS_EXTRA" != *-fsanitize=* ]]; then
            echo "ERROR: sanitizer flags must be in CFLAGS_EXTRA (got them in LDFLAGS_EXTRA)" >&2
            exit 1
        fi
        ;;
esac

case "$CFLAGS_EXTRA" in
    *-fsanitize=address*)
        if ! nm "$SCRIPT_DIR/test" 2>/dev/null | grep -q '__asan_report_store1'; then
            echo "ERROR: -fsanitize=address was requested but no source was instrumented" >&2
            exit 1
        fi
        echo "NOTE: run with ASAN_OPTIONS=detect_leaks=0 (other suites leak)."
        ;;
esac

echo "Build successful!"