#!/bin/bash
set -e

PROJECT_ROOT=../..

gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../tests/test_sys_linux-amd64.c \
    --std=c17 -D_POSIX_C_SOURCE=200809L -Os -g -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
    -I "$PROJECT_ROOT/include" \
    -I "$PROJECT_ROOT/tests" \
    test_http.c \
    http_test_doubles.c \
    "$PROJECT_ROOT/tests/test_peer_linux-amd64.c" \
    "$PROJECT_ROOT/src/http/http.c" \
    "$PROJECT_ROOT/src/network/network.c" \
    "$PROJECT_ROOT/arch/network/linux-amd64/network.c" \
    "$PROJECT_ROOT/src/async/async.c" \
    "$PROJECT_ROOT/arch/async/linux-amd64/async.c" \
    "$PROJECT_ROOT/src/config/config.c" \
    "$PROJECT_ROOT/src/stream/streamFromFile.c" \
    "$PROJECT_ROOT/src/stream/streamRead.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileRead.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileReadMmap.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileReadRing.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWrite.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWriteMmap.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileWriteRing.c" \
    "$PROJECT_ROOT/arch/file/linux-amd64/fileHandle.c" \
    "$PROJECT_ROOT/src/config/iniParser.c" \
    "$PROJECT_ROOT/src/config/iniWriter.c" \
    "$PROJECT_ROOT/arch/config/linux-amd64/iniReplace.c" \
    "$PROJECT_ROOT/src/config/cliParser.c" \
    "$PROJECT_ROOT/arch/config/linux-amd64/env.c" \
    "$PROJECT_ROOT/src/filesystem/path.c" \
    "$PROJECT_ROOT/src/filesystem/file_exists.c" \
    "$PROJECT_ROOT/src/filesystem/directory.c" \
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/path.c" \
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/file_exists.c" \
    "$PROJECT_ROOT/arch/filesystem/linux-amd64/directory.c" \
    "$PROJECT_ROOT/src/hashmap/hashmap.c" \
    "$PROJECT_ROOT/arch/memory/linux-amd64/memory.c" \
    "$PROJECT_ROOT/src/string/stringConversion.c" \
    "$PROJECT_ROOT/src/string/stringOperations.c" \
    "$PROJECT_ROOT/src/string/stringValidation.c" \
    "$PROJECT_ROOT/arch/timing/linux-amd64/timing.c" \
    "$PROJECT_ROOT/src/console/console.c" \
    "$PROJECT_ROOT/arch/console/linux-amd64/console.c" \
    -no-pie -o test

echo "Build successful!"