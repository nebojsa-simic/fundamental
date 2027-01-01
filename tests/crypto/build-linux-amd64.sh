#!/bin/bash
# Build crypto tests - Linux AMD64
set -e
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/../.."
gcc --std=c17 -D_POSIX_C_SOURCE=200809L -Os \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    -I "$ROOT/include" \
    "$SCRIPT_DIR/test_crypto.c" \
    "$ROOT/src/crypto/sha256.c" \
    "$ROOT/src/crypto/sha384.c" \
    "$ROOT/src/crypto/hmac.c" \
    "$ROOT/src/crypto/aes.c" \
    "$ROOT/src/crypto/aes_gcm.c" \
    "$ROOT/src/crypto/ec_p256.c" \
    "$ROOT/src/crypto/ec_p384.c" \
    "$ROOT/src/crypto/x509.c" \
    "$ROOT/src/crypto/pem.c" \
    "$ROOT/src/crypto/rsa.c" \
    "$ROOT/src/bignumber/bignumber.c" \
    "$ROOT/arch/memory/linux-amd64/memory.c" \
    "$ROOT/arch/timing/linux-amd64/timing.c" \
    "$ROOT/src/console/console.c" \
    "$ROOT/arch/console/linux-amd64/console.c" \
    "$ROOT/src/string/stringConversion.c" \
    "$ROOT/src/string/stringOperations.c" \
    -no-pie -o "$SCRIPT_DIR/test"
echo "Build successful!"