#!/bin/bash
# Freestanding runtime regression test - Linux AMD64.
# Built without libc/libgcc/CRT: the startup unit installs %fs, the thread
# pool installs per-worker TLS blocks, and the clock uses a raw syscall.
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."

gcc --std=c17 -Os -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test.c" \
    "$ROOT/arch/startup/linux-amd64/linux.c" \
    "$ROOT/arch/config/linux-amd64/env.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    "$ROOT/arch/timing/linux-amd64/timing.c" \
    "$ROOT/arch/tls/linux-amd64/tls.c" \
    "$ROOT/arch/sync/linux-amd64/sync.c" \
    "$ROOT/arch/thread_pool/linux-amd64/thread_pool.c" \
    "$ROOT/src/thread_pool/thread_pool.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringConversion.c" \
    "$ROOT/src/string/stringOperations.c" \
    "$ROOT/src/string/stringTemplate.c" \
    -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
