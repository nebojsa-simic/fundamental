@ECHO OFF
REM Freestanding stack-probe regression test - Windows AMD64.
REM Deliberately omits -mno-stack-arg-probe: this link MUST resolve
REM ___chkstk_ms from the library without libgcc.

gcc --std=c17 -Os -nostdlib -ffreestanding -Wl,--subsystem,console ^
    -DFUNDAMENTAL_TEST_STACK_PROBE_ABI ^
    -I ../../include ^
    test.c ^
    test_stack_probe_abi_windows.c ^
    ../../arch/startup/windows-amd64/windows.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringOperations.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    -lkernel32 ^
    -o test.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

REM Guard against a compiler/flag change that stops emitting the probe: the
REM test would then link and pass while exercising nothing.
nm test.exe | findstr /C:"___chkstk_ms" >nul
if %ERRORLEVEL% neq 0 (
    echo Build failed: test.exe does not reference ___chkstk_ms!
    exit /b 1
)

echo Build successful!
exit /b 0