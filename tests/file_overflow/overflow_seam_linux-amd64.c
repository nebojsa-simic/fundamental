/* File overflow seam - Linux AMD64: wraps the arch overflow_check helpers. */
#include "overflow_seam.h"

#include "../../arch/file/linux-amd64/overflow_check.h"

bool test_overflow_add(uint64_t a, uint64_t b, uint64_t *result)
{
	return check_overflow_add(a, b, result);
}

bool test_overflow_sub(uint64_t a, uint64_t b, uint64_t *result)
{
	return check_overflow_sub(a, b, result);
}

bool test_overflow_mul(uint64_t a, uint64_t b, uint64_t *result)
{
	return check_overflow_mul(a, b, result);
}
