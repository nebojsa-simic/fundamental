#ifndef TESTS_FILE_OVERFLOW_SEAM_H
#define TESTS_FILE_OVERFLOW_SEAM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Portable seam over the Linux arch overflow_check.h helpers. The shared test
 * never includes arch headers; build-linux-amd64.sh compiles the matching
 * platform unit.
 */
bool test_overflow_add(uint64_t a, uint64_t b, uint64_t *result);
bool test_overflow_sub(uint64_t a, uint64_t b, uint64_t *result);
bool test_overflow_mul(uint64_t a, uint64_t b, uint64_t *result);

#endif /* TESTS_FILE_OVERFLOW_SEAM_H */
