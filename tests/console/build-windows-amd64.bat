@ECHO OFF

REM Compile console module tests
gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os ^
    -I ../../include ^
    test.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    ../../src/string/stringTemplate.c ^
    ../../src/string/stringValidation.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    -o test.exe -lkernel32

REM Strip unnecessary symbols
strip --strip-unneeded test.exe
