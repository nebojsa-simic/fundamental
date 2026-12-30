@echo off
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    test_file_permission_seam_windows-amd64.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch\file\windows-amd64\fileAppend.c ^
    ../../arch\file\windows-amd64\fileLock.c ^
    ../../src\string\stringOperations.c ^
    ../../src\string\stringConversion.c ^
    ../../src\string\stringTemplate.c ^
    ../../src\async\async.c ^
    ../../arch\async\windows-amd64\async.c ^
    ../../arch\memory\windows-amd64\memory.c ^
    ../../src\console\console.c ^
    ../../arch\console\windows-amd64\console.c ^
    -o test.exe -lkernel32
