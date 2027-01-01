#!/bin/bash
# Build script for file_exists tests - Linux AMD64

set -e

# Get the directory of this script
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

# Compiler
CC=gcc

# Compiler flags
CFLAGS="-I$PROJECT_ROOT/include -I$PROJECT_ROOT/arch/filesystem/linux-amd64 -Wall -Wextra -g -Os"

# Source files
SOURCES="
    $SCRIPT_DIR/test_file_exists.c
    $SCRIPT_DIR/test_file_exists_seam_linux-amd64.c
    $PROJECT_ROOT/tests/file_fixture_linux-amd64.c
    $PROJECT_ROOT/src/filesystem/file_exists.c
    $PROJECT_ROOT/src/filesystem/directory.c
    $PROJECT_ROOT/src/filesystem/path.c
    $PROJECT_ROOT/arch/filesystem/linux-amd64/file_exists.c
    $PROJECT_ROOT/arch/filesystem/linux-amd64/directory.c
    $PROJECT_ROOT/arch/filesystem/linux-amd64/path.c
    $PROJECT_ROOT/arch/memory/linux-amd64/memory.c
    $PROJECT_ROOT/src/string/stringValidation.c
    $PROJECT_ROOT/src/string/stringOperations.c
    $PROJECT_ROOT/src/console/console.c
    $PROJECT_ROOT/arch/console/linux-amd64/console.c
    $PROJECT_ROOT/src/string/stringConversion.c
"

# Build
echo "Building file_exists tests..."
$CC -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c $CFLAGS $SOURCES -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
