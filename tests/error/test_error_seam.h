#ifndef TESTS_ERROR_SEAM_H
#define TESTS_ERROR_SEAM_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Platform-only fixtures for the error taxonomy suite. Implemented once per
 * platform (test_error_seam_<platform>-amd64.c); the shared source contains no
 * OS include or permission/mode calls.
 */
void test_error_remove_if_present(const char *path);
bool test_error_create_file(const char *path, const char *data, size_t size);
bool test_error_create_unreadable_file(const char *path, const char *data,
									   size_t size);

#endif /* TESTS_ERROR_SEAM_H */
