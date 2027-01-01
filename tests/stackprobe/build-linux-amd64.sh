#!/bin/bash
# Freestanding stack-probe regression test - Linux AMD64.
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."

gcc --std=c17 -Os -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test.c" \
    "$ROOT/arch/startup/linux-amd64/linux.c" \
    "$ROOT/arch/config/linux-amd64/env.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringOperations.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"