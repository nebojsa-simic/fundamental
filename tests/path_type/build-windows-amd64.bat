@echo off
REM Build script for path_type tests - Windows AMD64
setlocal enabledelayedexpansion

set SCRIPT_DIR=%~dp0
set PROJECT_ROOT=%SCRIPT_DIR%..\..
set CC=gcc
set CFLAGS=-I%PROJECT_ROOT%\include -Wall -Wextra -g -Os

set SOURCES=^
    %PROJECT_ROOT%\src\filesystem\path.c ^
    %PROJECT_ROOT%\arch\filesystem\windows-amd64\path.c ^
    %PROJECT_ROOT%\arch\memory\windows-amd64\memory.c ^
    %PROJECT_ROOT%\src\string\stringValidation.c ^
    %PROJECT_ROOT%\src\string\stringOperations.c ^
    %PROJECT_ROOT%\src\console\console.c ^
    %PROJECT_ROOT%\arch\console\windows-amd64\console.c ^
    %PROJECT_ROOT%\src\string\stringConversion.c

echo Building path_type tests...

%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SCRIPT_DIR%test_path_conversion.c %SOURCES% -o %SCRIPT_DIR%test.exe -lkernel32
if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SCRIPT_DIR%test_path_operations.c %SOURCES% -o %SCRIPT_DIR%test_path_operations.exe -lkernel32
if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

%CC% -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c %CFLAGS% %SCRIPT_DIR%test_path_component_access.c %SOURCES% -o %SCRIPT_DIR%test_path_component_access.exe -lkernel32
if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0
