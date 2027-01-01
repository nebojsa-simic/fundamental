#!/bin/bash
# Build bignumber tests - Linux AMD64
set -e
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."
gcc --std=c17 -Os \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test_bignumber.c" \
    "$ROOT/src/bignumber/bignumber.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringConversion.c" \
    "$ROOT/src/string/stringOperations.c" \
    -no-pie -o "$SCRIPT_DIR/test"
echo "Build successful!"