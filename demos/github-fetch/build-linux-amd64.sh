#!/bin/bash
set -e

# github-fetch demo - Linux AMD64 build

gcc \
    --std=c17 -D_POSIX_C_SOURCE=200809L -O2 \
    -I ../../include \
    demo.c \
    ../../src/dns/dns.c \
    ../../src/http/http.c \
    ../../src/network/network.c \
    ../../arch/network/linux-amd64/network.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../src/config/config.c \
    ../../src/stream/streamFromFile.c \
    ../../src/stream/streamRead.c \
    ../../arch/file/linux-amd64/fileRead.c \
    ../../arch/file/linux-amd64/fileReadMmap.c \
    ../../arch/file/linux-amd64/fileReadRing.c \
    ../../arch/file/linux-amd64/fileWrite.c \
    ../../arch/file/linux-amd64/fileWriteMmap.c \
    ../../arch/file/linux-amd64/fileWriteRing.c \
    ../../arch/file/linux-amd64/fileHandle.c \
    ../../src/config/iniParser.c \
    ../../src/config/iniWriter.c \
    ../../arch/config/linux-amd64/iniReplace.c \
    ../../src/config/cliParser.c \
    ../../arch/config/linux-amd64/env.c \
    ../../src/filesystem/path.c \
    ../../src/filesystem/file_exists.c \
    ../../src/filesystem/directory.c \
    ../../arch/filesystem/linux-amd64/path.c \
    ../../arch/filesystem/linux-amd64/file_exists.c \
    ../../arch/filesystem/linux-amd64/directory.c \
    ../../src/hashmap/hashmap.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringValidation.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/tls/tls_prf.c \
    ../../src/tls/tls_record.c \
    ../../src/tls/tls_keys.c \
    ../../src/tls/tls_handshake.c \
    ../../src/tls/tls_default_roots.c \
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
    ../../arch/timing/linux-amd64/timing.c \
    -o github-fetch

echo "Build successful! Run: ./github-fetch [host]"