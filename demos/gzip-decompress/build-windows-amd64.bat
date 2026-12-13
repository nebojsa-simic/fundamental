@ECHO OFF

REM gzip-decompress demo - Windows AMD64 build
REM Dependencies: compression, file (read/write), filesystem (path, file_size),
REM               async, console, memory, string

gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    demo.c ^
    ../../src/compression/crc32.c ^
    ../../src/compression/adler32.c ^
    ../../src/compression/inflate.c ^
    ../../src/compression/zlib.c ^
    ../../src/compression/gzip.c ^
    ../../src/compression/compression.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/file_size.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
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
    -o gzip-decompress.exe

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

strip --strip-unneeded gzip-decompress.exe

echo Build successful! Run: gzip-decompress.exe input.tar.gz output.tar
exit /b 0