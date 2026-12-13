@ECHO OFF

gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    test_archive.c ^
    ../../src/archive/tar.c ^
    ../../src/archive/extract.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/directory.c ^
    ../../src/filesystem/file_create.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../arch/filesystem/windows-amd64/directory.c ^
    ../../arch/filesystem/windows-amd64/file_create.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/string/stringOperations.c ^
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