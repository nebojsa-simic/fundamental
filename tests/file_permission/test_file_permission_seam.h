#ifndef TESTS_FILE_PERMISSION_SEAM_H
#define TESTS_FILE_PERMISSION_SEAM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Platform seam for permission fixture setup and access checks. Shared test
 * code contains no permission or file creation calls of its own.
 */
bool test_permission_create_file(const char *path, uint32_t mode);
void test_permission_delete_file(const char *path);
bool test_permission_can_read(const char *path);
bool test_permission_can_write(const char *path);

#endif /* TESTS_FILE_PERMISSION_SEAM_H */
