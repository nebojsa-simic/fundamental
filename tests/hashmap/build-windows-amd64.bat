@echo off
set CC=gcc
set CFLAGS=-I../../include -std=c11 -Wall -Wextra -g -Os
set SOURCES=test.c
set CORE_FILES=../../src/hashmap/hashmap.c ../../arch/memory/windows-amd64/memory.c
set STRING_FILES=../../src/string/stringOperations.c
set CONSOLE_FILES=../../src/console/console.c ../../arch/console/windows-amd64/console.c
set INCLUDES=-I../../include
set OUTPUT=test.exe
set LIBS=-lkernel32 -ladvapi32

%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %INCLUDES% %SOURCES% %CORE_FILES% %STRING_FILES% %CONSOLE_FILES% %LIBS% -o %OUTPUT%
