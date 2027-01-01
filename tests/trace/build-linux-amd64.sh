#!/bin/bash

gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -D_POSIX_C_SOURCE=200809L -Os \
    -I ../../include \
    test.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/trace/trace.c \
    ../../arch/timing/linux-amd64/timing.c \
    ../../arch/tls/linux-amd64/tls.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringTemplate.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o test

strip --strip-unneeded test
