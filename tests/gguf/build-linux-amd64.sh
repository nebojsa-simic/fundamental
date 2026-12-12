#!/bin/bash
# GGUF close regression test - Linux AMD64.
# This directory builds the model-dependent suite on Windows (test_gguf.c needs
# the GPT-OSS model under models/) and the model-free close suite here, because
# the model fixture is not distributed. Both are intentional.
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."

gcc --std=c17 -Os \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test_gguf_close_linux.c" \
    "$ROOT/src/gguf/gguf.c" \
    "$ROOT/arch/gguf/linux-amd64/mmap.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringOperations.c" \
    -o "$SCRIPT_DIR/test"

echo "Build successful!"
