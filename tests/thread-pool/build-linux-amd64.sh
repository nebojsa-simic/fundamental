#!/bin/sh
# Linux build for the thread-pool tests. The test uses the console module for
# reporting, so console and the string units it relies on must be linked too.
# Hosted build: arch TLS keeps the C runtime's thread-local storage.

gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    test_thread_pool_seam_linux-amd64.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../arch/sync/linux-amd64/sync.c \
    ../../src/thread_pool/thread_pool.c \
    ../../arch/thread_pool/linux-amd64/thread_pool.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringOperations.c \
    -no-pie -o test

strip --strip-unneeded test
