#!/bin/bash
# GGUF suite - Linux AMD64.
# test runs the model-free malformed-input suite plus the mmap close check.
# The model-dependent suite is Windows-only because the GPT-OSS model fixture
# is not distributed.
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."

gcc --std=c17 -Os \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test_gguf_close_linux.c" \
    "$SCRIPT_DIR/test_gguf_malformed.c" \
    "$SCRIPT_DIR/test_gguf_fixture_seam_linux-amd64.c" \
    "$ROOT/src/gguf/gguf.c" \
    "$ROOT/src/gguf/gguf_dequant.c" \
    "$ROOT/arch/gguf/linux-amd64/mmap.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    "$ROOT/src/math/math_scalar.c" \
    "$ROOT/src/math/math_init.c" \
    "$ROOT/arch/math/linux-amd64/cpu_features.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringOperations.c" \
    -no-pie -o "$SCRIPT_DIR/test"

echo "Build successful!"
