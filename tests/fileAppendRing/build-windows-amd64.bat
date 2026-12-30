@ECHO OFF

REM Windows-only suite: the append IoRing strategy only exists on Windows.
REM The shared tests/fileAppend/test.c stays platform-neutral.

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test_windows-amd64.c ^
    ../../arch/file/windows-amd64/fileAppend.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringTemplate.c ^
    -lkernel32 -ladvapi32 ^
    -o test.exe

strip --strip-unneeded test.exe