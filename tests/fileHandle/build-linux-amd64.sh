#!/bin/sh
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c ../../tests/test_sys_linux-amd64.c \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    platform_linux-amd64.c \
    ../../arch/file/linux-amd64/fileReadMmap.c \
    ../../arch/file/linux-amd64/fileReadRing.c \
    ../../arch/file/linux-amd64/fileRead.c \
    ../../arch/file/linux-amd64/fileWriteMmap.c \
    ../../arch/file/linux-amd64/fileWriteRing.c \
    ../../arch/file/linux-amd64/fileWrite.c \
    ../../arch/file/linux-amd64/fileAppend.c \
    ../../arch/file/linux-amd64/fileHandle.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    ../../src/filesystem/directory.c \
    ../../src/filesystem/path.c \
    ../../arch/filesystem/linux-amd64/directory.c \
    ../../arch/filesystem/linux-amd64/path.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o test

strip --strip-unneeded test
