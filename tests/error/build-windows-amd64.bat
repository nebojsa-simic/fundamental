@ECHO OFF

REM Compile
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    test_error_seam_windows-amd64.c ^
    test_map_windows-amd64.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/file/windows-amd64/fileAppend.c ^
    ../../arch/file/windows-amd64/fileLock.c ^
    ../../arch/file/windows-amd64/fileNotification.c ^
    ../../src/filesystem/path.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../src/stream/streamFromFile.c ^
    ../../src/stream/streamFromMemory.c ^
    ../../src/stream/streamRead.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringTemplate.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -lkernel32 ^
    -o test.exe

strip --strip-unneeded test.exe