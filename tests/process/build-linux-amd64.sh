#!/bin/bash

gcc \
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
    -o test

strip --strip-unneeded test
