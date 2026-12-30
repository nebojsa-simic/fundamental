@echo off
setlocal enabledelayedexpansion

set SCRIPT_DIR=%~dp0
set PROJECT_ROOT=%SCRIPT_DIR%..\..

set CC=gcc
set CFLAGS=-I%PROJECT_ROOT%\include -Wall -Wextra -g -Os

set SOURCES=^
    %SCRIPT_DIR%test_json.c ^
    %PROJECT_ROOT%\src\json\tokenizer.c ^
    %PROJECT_ROOT%\src\string\stringOperations.c ^
    %PROJECT_ROOT%\src\console\console.c ^
    %PROJECT_ROOT%\arch\console\windows-amd64\console.c ^
    %PROJECT_ROOT%\arch\memory\windows-amd64\memory.c ^
    %PROJECT_ROOT%\src\string\stringConversion.c ^
    %PROJECT_ROOT%\arch\timing\windows-amd64\timing.c

echo Building json tests...
%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SOURCES% -o %SCRIPT_DIR%test.exe -lkernel32
if errorlevel 1 exit /b 1

echo Build complete: test.exe
exit /b 0
