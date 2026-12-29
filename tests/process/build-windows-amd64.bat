@ECHO OFF

REM Compile helper child
gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    argv_child.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o argv_child.exe
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded argv_child.exe
if errorlevel 1 exit /b 1

REM Compile
gcc ^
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
    -o test.exe
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded test.exe
