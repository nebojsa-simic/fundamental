#!/bin/bash
# glTF Parser Demo (Streaming) — Build Script
# Dependencies: stream, string, console, async, memory, json

gcc --std=c17 -Os -nostdlib -ffreestanding -I ../../include demo.c \
    ../../arch/startup/linux-amd64/linux.c \
    ../../src/json/tokenizer.c \
    ../../src/stream/streamFromFile.c \
    ../../src/stream/streamFromMemory.c \
    ../../src/stream/streamRead.c \
    ../../arch/file/linux-amd64/fileRead.c \
    ../../arch/file/linux-amd64/fileHandle.c \
    ../../arch/file/linux-amd64/fileReadMmap.c \
    ../../arch/file/linux-amd64/fileReadRing.c \
    ../../src/string/stringOperations.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringValidation.c \
    ../../src/string/stringTemplate.c \
    ../../src/console/console.c \
    ../../src/async/async.c \
    ../../arch/console/linux-amd64/console.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../arch/async/linux-amd64/async.c \
    ../../arch/config/linux-amd64/env.c \
    -o demo
