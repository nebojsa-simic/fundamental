@echo off
REM GGUF suite - Windows AMD64.
REM This directory builds the model-dependent suite here (test_gguf.c needs the
REM GPT-OSS model under models/) and the model-free close suite on Linux
REM (build-linux-amd64.sh). Both are intentional.
gcc --std=c17 -Os -I ../../include test_gguf.c ^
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
    -o test.exe
if %ERRORLEVEL% EQU 0 echo Build complete: test.exe
