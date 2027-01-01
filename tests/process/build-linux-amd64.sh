#!/bin/bash

set -e

# Compile helper child
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os \
    -I ../../include \
    argv_child.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o argv_child

strip --strip-unneeded argv_child

# Compile
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../tests/test_sys_linux-amd64.c \
    --std=c17 -Os \
    -I ../../include \
    test_process.c \
    test_process_seam_linux-amd64.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../src/process/process.c \
    ../../arch/process/linux-amd64/process.c \
    ../../arch/config/linux-amd64/env.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o test

strip --strip-unneeded test
