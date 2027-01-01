#!/bin/bash
# Build script for config module tests - Linux AMD64
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR/../.."

# Compiler flags
CC=gcc
CFLAGS="-I$PROJECT_ROOT/include -DFUN_INI_TEST_SEAMS -Wall -Wextra -g -Os"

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
$CC -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../tests/test_sys_linux-amd64.c $CFLAGS "${SOURCES[@]}" -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"