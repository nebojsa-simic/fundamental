@echo off
REM GGUF suite - Windows AMD64.
REM test.exe runs the model-free malformed-input suite and, when the GPT-OSS
REM model is present under models/, the model-dependent suite. The malformed
REM suite is shared with the Linux binary (build-linux-amd64.sh) and needs no
REM model fixture.
gcc --std=c17 -Os -I ../../include test_main_windows-amd64.c test_gguf_malformed.c test_gguf_fixture_seam_windows-amd64.c test_gguf.c ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    ../../src/gguf/gguf.c ^
    ../../src/gguf/gguf_dequant.c ^
    ../../arch/gguf/windows-amd64/mmap.c ^
    ../../src/math/math_scalar.c ^
    ../../src/math/math_init.c ^
    ../../arch/math/windows-amd64/cpu_features.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    -o test.exe -lkernel32
if %ERRORLEVEL% EQU 0 echo Build complete: test.exe
