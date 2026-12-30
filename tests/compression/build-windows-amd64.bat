@ECHO OFF

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test_compression.c ^
    ../../src/compression/crc32.c ^
    ../../src/compression/adler32.c ^
    ../../src/compression/inflate.c ^
    ../../src/compression/zlib.c ^
    ../../src/compression/gzip.c ^
    ../../src/compression/compression.c ^
    ../../src/string/stringOperations.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o test.exe -lkernel32

if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
exit /b 0