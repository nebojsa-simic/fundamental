@ECHO OFF

REM Compile helper child
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    argv_child.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o argv_child.exe -lkernel32
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded argv_child.exe
if errorlevel 1 exit /b 1

REM Compile freestanding startup argv helper (links arch startup parser)
gcc ^
    --std=c17 -Os -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Wl,--subsystem,console ^
    -I ../../include ^
    startup_argv_child_windows-amd64.c ^
    ../../arch/startup/windows-amd64/windows.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -lkernel32 ^
    -o startup_argv_child.exe
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded startup_argv_child.exe
if errorlevel 1 exit /b 1

REM Compile
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test_process.c ^
    test_process_seam_windows-amd64.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/process/process.c ^
    ../../arch/process/windows-amd64/process.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o test.exe -lkernel32
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded test.exe
