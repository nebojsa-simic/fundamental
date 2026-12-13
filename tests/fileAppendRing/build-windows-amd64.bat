@ECHO OFF

REM Windows-only suite: the append IoRing strategy only exists on Windows.
REM The shared tests/fileAppend/test.c stays platform-neutral.

gcc ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    ../../arch/file/windows-amd64/fileAppend.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringTemplate.c ^
    -lkernel32 -ladvapi32 ^
    -o test.exe

strip --strip-unneeded test.exe