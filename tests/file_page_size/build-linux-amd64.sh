#!/bin/sh
gcc \
    --std=c17 -Os \
    -I ../../include \
    test.c \
    test_page_size_seam_linux-amd64.c \
    ../../src/string/stringOperations.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    -o test

strip --strip-unneeded test
