#!/bin/sh
set -e
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os \
    -D_POSIX_C_SOURCE=200809L \
    -I ../../include \
    test.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringOperations.c \
    ../../arch/timing/linux-amd64/timing.c \
    -no-pie -o test

strip --strip-unneeded test