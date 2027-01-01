#!/bin/bash
# Build script for tsv module tests - Linux AMD64

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR/../.."

# Compiler flags
CC=gcc
CFLAGS="-I$PROJECT_ROOT/include -Wall -Wextra -g -Os"

# Source files
SOURCES=(
    "$SCRIPT_DIR/test_tsv.c"
    "$PROJECT_ROOT/src/tsv/tsv.c"
    "$PROJECT_ROOT/src/string/stringOperations.c"
    "$PROJECT_ROOT/src/string/stringValidation.c"
    "$PROJECT_ROOT/src/string/stringConversion.c"
    "$PROJECT_ROOT/src/string/stringTemplate.c"
    "$PROJECT_ROOT/src/console/console.c"
    "$PROJECT_ROOT/arch/console/linux-amd64/console.c"
    "$PROJECT_ROOT/arch/memory/linux-amd64/memory.c"
)

# Build
echo "Building tsv tests..."
$CC -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c $CFLAGS "${SOURCES[@]}" -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
