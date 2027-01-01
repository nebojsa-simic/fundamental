#!/bin/bash
# Build script for platform tests - Linux AMD64

set -e

# Get the directory of this script
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

# Compiler
CC=gcc

# Compiler flags
CFLAGS="-I$PROJECT_ROOT/include -Wall -Wextra -g -Os"

# Source files
SOURCES="
    $SCRIPT_DIR/test_platform.c
    $PROJECT_ROOT/src/platform/platform.c
    $PROJECT_ROOT/arch/platform/linux-amd64/platform.c
    $PROJECT_ROOT/src/string/stringOperations.c
    $PROJECT_ROOT/src/string/stringConversion.c
    $PROJECT_ROOT/src/string/stringTemplate.c
    $PROJECT_ROOT/src/console/console.c
    $PROJECT_ROOT/arch/console/linux-amd64/console.c
    $PROJECT_ROOT/arch/memory/linux-amd64/memory.c
"

# Build
echo "Building platform tests..."
$CC -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c $CFLAGS $SOURCES -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
