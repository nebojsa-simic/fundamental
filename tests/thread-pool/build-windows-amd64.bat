@ECHO OFF

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    test_thread_pool_seam_windows-amd64.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../arch/sync/windows-amd64/sync.c ^
    ../../src/thread_pool/thread_pool.c ^
    ../../arch/thread_pool/windows-amd64/thread_pool.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    -o test.exe -lkernel32

strip --strip-unneeded test.exe
