#!/bin/sh
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringValidation.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringTemplate.c \
    -no-pie -o test

strip --strip-unneeded test