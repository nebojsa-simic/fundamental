#!/bin/bash
set -e
gcc --std=c17 -D_POSIX_C_SOURCE=200809L -Os \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    -I ../../include \
    test_tls.c \
    ../../src/tls/tls_prf.c \
    ../../src/tls/tls_record.c \
    ../../src/tls/tls_keys.c \
    ../../src/tls/tls_handshake.c \
    ../../src/crypto/tls_root_certs.c \
    ../../src/crypto/sha256.c \
    ../../src/crypto/sha384.c \
    ../../src/crypto/hmac.c \
    ../../src/crypto/aes.c \
    ../../src/crypto/aes_gcm.c \
    ../../src/crypto/ec_p256.c \
    ../../src/crypto/ec_p384.c \
    ../../src/crypto/rsa.c \
    ../../src/crypto/x509.c \
    ../../src/crypto/pem.c \
    ../../src/bignumber/bignumber.c \
    ../../src/random/random.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../arch/timing/linux-amd64/timing.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringOperations.c \
    -no-pie -o test

echo "Build successful!"