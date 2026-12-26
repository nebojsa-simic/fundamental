@ECHO OFF
REM INI config end-to-end demo - Build Script
REM Dependencies: config, hashmap, filesystem, console, string, memory
gcc --std=c17 -Os -nostdlib -ffreestanding ^
    -Wl,--subsystem,console ^
    -I ../../include ^
    demo.c ^
    ../../arch/startup/windows-amd64/windows.c ^
    ../../src/config/config.c ^
    ../../src/stream/streamFromFile.c ^
    ../../src/stream/streamRead.c ^
    ../../src/async/async.c ^
    ../../arch/async/windows-amd64/async.c ^
    ../../arch/file/windows-amd64/fileRead.c ^
    ../../arch/file/windows-amd64/fileReadMmap.c ^
    ../../arch/file/windows-amd64/fileReadRing.c ^
    ../../arch/file/windows-amd64/fileWrite.c ^
    ../../arch/file/windows-amd64/fileWriteMmap.c ^
    ../../arch/file/windows-amd64/fileWriteRing.c ^
    ../../arch/file/windows-amd64/fileHandle.c ^
    ../../src/config/iniParser.c ^
    ../../src/config/iniWriter.c ^
    ../../arch/config/windows-amd64/iniReplace.c ^
    ../../src/config/cliParser.c ^
    ../../arch/config/windows-amd64/env.c ^
    ../../src/hashmap/hashmap.c ^
    ../../src/filesystem/path.c ^
    ../../src/filesystem/file_exists.c ^
    ../../arch/filesystem/windows-amd64/path.c ^
    ../../arch/filesystem/windows-amd64/file_exists.c ^
    ../../arch/filesystem/windows-amd64/directory.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringValidation.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringTemplate.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    -lkernel32 ^
    -ladvapi32 ^
    -o demo.exe
if %ERRORLEVEL% neq 0 (
    echo Build failed!
    exit /b 1
)

strip --strip-unneeded demo.exe
