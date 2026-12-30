#!/bin/bash
set -e

gcc \
    -ffreestanding -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os \
    -I ../../include \
    test_dns.c \
    ../../src/dns/dns.c \
    ../../arch/network/linux-amd64/network.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    ../../arch/memory/linux-amd64/memory.c \
    -o test

echo "Build successful!"