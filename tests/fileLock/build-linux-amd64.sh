#!/bin/sh
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    ../file_fixture_linux-amd64.c \
    ../../arch/file/linux-amd64/fileLock.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../arch/file/linux-amd64/fileRead.c \
    ../../arch/file/linux-amd64/fileHandle.c \
    ../../arch/file/linux-amd64/fileReadMmap.c \
    ../../arch/file/linux-amd64/fileReadRing.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o test

strip --strip-unneeded test