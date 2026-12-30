@ECHO OFF

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -DFUNDAMENTAL_TEST_PATH_HOOKS ^
    -I ../../include ^
    -I ../../arch/filesystem/windows-amd64 ^
    test_archive.c ^
    test_archive_seam_windows-amd64.c ^
    ../../src/archive/tar.c ^
    ../../src/archive/extract.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/directory.c ^
    ../../src/filesystem/file_exists.c ^
    ../../src/filesystem/file_create.c ^
    ../../src/filesystem/walk.c ^
    ../../src/tsv/tsv.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../arch/filesystem/windows-amd64/directory.c ^
    ../../arch/filesystem/windows-amd64/file_exists.c ^
    ../../arch/filesystem/windows-amd64/file_create.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    -lkernel32 ^
    -o test.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0