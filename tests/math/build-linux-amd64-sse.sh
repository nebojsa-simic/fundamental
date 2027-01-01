#!/bin/bash
gcc \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -nostdlib ../../arch/startup/linux-amd64/linux.c ../../arch/config/linux-amd64/env.c \
    --std=c17 -Os -fno-math-errno -DFUN_MATH_TEST_ISA_SCALAR=1 \
    -I ../../include \
    test_main.c \
    test_scalar_accuracy.c \
    test_vector_accuracy.c \
    test_edge_cases.c \
    test_consistency.c \
    test_performance.c \
    test_harness_self.c \
    test_dispatch.c \
    ../../src/math/math_scalar.c \
    ../../src/math/math_kernels.c \
    ../../src/math/math_init.c \
    ../../arch/math/scalar/vector.c \
    ../../arch/math/scalar/vector_mxfp4.c \
    ../../arch/math/linux-amd64/cpu_features.c \
    ../../src/console/console.c \
    ../../arch/console/linux-amd64/console.c \
    ../../arch/memory/linux-amd64/memory.c \
    ../../src/string/stringConversion.c \
    ../../src/string/stringOperations.c \
    -no-pie -o test || exit 1

echo "Build complete: test"
exit 0
