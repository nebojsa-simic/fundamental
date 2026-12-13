@ECHO OFF

REM untar demo - Windows AMD64 build
REM Dependencies: archive, file (read/write), filesystem (path, directory,
REM               file_create, file_size), async, console, memory, string

gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    demo.c ^
    ../../src/archive/tar.c ^
    ../../src/archive/extract.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/directory.c ^
    ../../src/filesystem/file_create.c ^
    ../../src/filesystem/file_size.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../arch/filesystem/windows-amd64/directory.c ^
    ../../arch/filesystem/windows-amd64/file_create.c ^
    ../../arch/filesystem/windows-amd64/file_size.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringTemplate.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    -lkernel32 ^
    -o untar.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

strip --strip-unneeded untar.exe

echo Build successful! Run: untar.exe input.tar [dest-dir]
exit /b 0