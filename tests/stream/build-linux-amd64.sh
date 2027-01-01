#!/bin/sh
# Compile - no arch/stream unit: reads go through the handle API.
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    ../../src/stream/streamFromFile.c \
    ../../src/stream/streamFromMemory.c \
    ../../src/stream/streamRead.c \
    ../../arch/file/linux-amd64/fileReadMmap.c \
    ../../arch/file/linux-amd64/fileRead.c \
    ../../arch/file/linux-amd64/fileHandle.c \
    ../../arch/file/linux-amd64/fileReadRing.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    ../../src/async/async.c \
    ../../arch/async/linux-amd64/async.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -no-pie -o test || exit 1

strip --strip-unneeded test || exit 1

echo "Stream module tests built successfully!"
exit 0