@ECHO OFF
REM Freestanding stack-probe regression test - Windows AMD64.
REM Deliberately omits -mno-stack-arg-probe: this link MUST resolve
REM ___chkstk_ms from the library without libgcc.

gcc --std=c17 -Os -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Wl,--subsystem,console ^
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

echo Build successful!
exit /b 0