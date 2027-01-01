#!/bin/bash
# Build script for filesystem module tests - Linux AMD64

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR/../.."

# Compiler flags
CC=gcc
CFLAGS="-I$PROJECT_ROOT/include -I$PROJECT_ROOT/arch/filesystem/linux-amd64 -DFUNDAMENTAL_TEST_FILE_CREATE_SEAMS -Wall -Wextra -g -Os"

# Source files
SOURCES=(
    "$SCRIPT_DIR/test_filesystem.c"
    "$PROJECT_ROOT/tests/filesystem/test_filesystem_seam_linux-amd64.c"
    "$PROJECT_ROOT/src/filesystem/directory.c"
    "$PROJECT_ROOT/src/filesystem/file_create.c"
    "$PROJECT_ROOT/src/filesystem/file_exists.c"
    "$PROJECT_ROOT/src/filesystem/file_size.c"
    "$PROJECT_ROOT/src/filesystem/path.c"
    "$PROJECT_ROOT/src/filesystem/walk.c"
    "$PROJECT_ROOT/src/tsv/tsv.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/directory.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/file_create.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/file_exists.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/file_size.c"
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/path.c"
    "$PROJECT_ROOT/arch/memory/linux-amd64/memory.c"
    "$PROJECT_ROOT/src/string/stringValidation.c"
    "$PROJECT_ROOT/src/string/stringOperations.c"
    "$PROJECT_ROOT/src/string/stringConversion.c"
    "$PROJECT_ROOT/src/console/console.c"
    "$PROJECT_ROOT/arch/console/linux-amd64/console.c"
)

# Build
echo "Building filesystem tests..."
$CC -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c $CFLAGS "${SOURCES[@]}" -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
