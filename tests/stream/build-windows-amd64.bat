@ECHO OFF

REM Compile - no arch/stream unit: reads go through the handle API.
gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    ../../src/stream/streamFromFile.c ^
    ../../src/stream/streamFromMemory.c ^
    ../../src/stream/streamRead.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    -lkernel32 ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringTemplate.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    -o test.exe
if errorlevel 1 exit /b 1

REM Strip unnecessary symbols
strip --strip-unneeded test.exe
if errorlevel 1 exit /b 1

echo Stream module tests built successfully!
exit /b 0