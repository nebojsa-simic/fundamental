@ECHO OFF

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/trace/trace.c ^
    ../../arch/timing/windows-amd64/timing.c ^
    ../../arch/tls/windows-amd64/tls.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringTemplate.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o test.exe -lkernel32

strip --strip-unneeded test.exe
