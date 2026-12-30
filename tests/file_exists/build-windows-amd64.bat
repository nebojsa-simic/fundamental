@echo off
REM Build script for file_exists tests - Windows AMD64

setlocal enabledelayedexpansion

REM Get the directory of this script
set SCRIPT_DIR=%~dp0
set PROJECT_ROOT=%SCRIPT_DIR%..\..

REM Compiler (use gcc from mingw which has its own toolchain)
set CC=gcc

REM Compiler flags
set CFLAGS=-I%PROJECT_ROOT%\include -I%PROJECT_ROOT%\arch\filesystem\windows-amd64 -Wall -Wextra -g -Os

REM Source files
set SOURCES=^
    %SCRIPT_DIR%test_file_exists.c ^
    %SCRIPT_DIR%test_file_exists_seam_windows-amd64.c ^
    %PROJECT_ROOT%\tests\file_fixture_windows-amd64.c ^
    %PROJECT_ROOT%\src\filesystem\file_exists.c ^
    %PROJECT_ROOT%\src\filesystem\directory.c ^
    %PROJECT_ROOT%\src\filesystem\path.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\file_exists.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\directory.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\path.c ^
    %PROJECT_ROOT%\arch\memory\windows-amd64\memory.c ^
    %PROJECT_ROOT%\src\string\stringValidation.c ^
    %PROJECT_ROOT%\src\string\stringOperations.c ^
    %PROJECT_ROOT%\src\console\console.c ^
    %PROJECT_ROOT%\arch\console\windows-amd64\console.c ^
    %PROJECT_ROOT%\src\string\stringConversion.c

REM Build
echo Building file_exists tests...
%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SOURCES% -o %SCRIPT_DIR%test.exe -lkernel32

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0
