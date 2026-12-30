@echo off
gcc -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -c --std=c17 -Os -fno-math-errno -mavx512f -mavx512bw -mavx512dq -mavx512vl -mfma -I ../../include ../../arch/math/avx512/vector.c -o vector_avx512.o

gcc -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -c --std=c17 -Os -fno-math-errno -mavx2 -mfma -I ../../include ../../arch/math/avx2/vector.c -o vector_avx2.o

gcc ^
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib -Wl,--subsystem,console ..\..\arch\startup\windows-amd64\windows.c ^
    --std=c17 -Os -fno-math-errno -mavx512f -mavx512bw -mavx512dq -mavx512vl -mfma ^
    -I ../../include ^
    test_main.c ^
    test_scalar_accuracy.c ^
    test_vector_accuracy.c ^
    test_edge_cases.c ^
    test_consistency.c ^
    test_performance.c ^
    test_harness_self.c ^
    test_dispatch.c ^
    ../../src/math/math_scalar.c ^
    ../../src/math/math_kernels.c ^
    ../../src/math/math_init.c ^
    ../../arch/math/windows-amd64/cpu_features.c ^
    ../../src/console/console.c ^
    ../../arch/console/windows-amd64/console.c ^
    ../../arch/memory/windows-amd64/memory.c ^
    ../../src/string/stringConversion.c ^
    ../../src/string/stringOperations.c ^
    vector_avx512.o ^
    vector_avx2.o ^
    -o test.exe -lkernel32

if %ERRORLEVEL% EQU 0 echo Build complete: test.exe
