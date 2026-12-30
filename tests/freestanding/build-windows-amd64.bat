@ECHO OFF
REM Freestanding runtime regression test - Windows AMD64.
REM Built without libc/libgcc/CRT: arch TLS uses TlsAlloc and the clock uses
REM QueryPerformanceCounter, so no C runtime is needed.

gcc --std=c17 -Os -nostdlib -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Wl,--subsystem,console ^
    -I ../../include ^
    test.c ^
    ../../arch/startup/windows-amd64/windows.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../arch/timing/windows-amd64/timing.c ^
    ../../arch/tls/windows-amd64/tls.c ^
    ../../arch/sync/windows-amd64/sync.c ^
    ../../arch/thread_pool/windows-amd64/thread_pool.c ^
    ../../src/thread_pool/thread_pool.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringTemplate.c ^
    -lkernel32 ^
    -o test.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0
