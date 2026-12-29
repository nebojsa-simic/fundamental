#!/bin/bash

gcc \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    test_sync_seam_linux-amd64.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../arch/sync/linux-amd64/sync.c \
    -lpthread \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../src/string/stringOperations.c \
    -o test

strip --strip-unneeded test
