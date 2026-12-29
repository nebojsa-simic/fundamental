#ifndef TESTS_FILESYSTEM_SEAM_H
#define TESTS_FILESYSTEM_SEAM_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Fixture file creation/deletion for the filesystem suite. Directory,
 * existence, size and walk operations use the library primitives; only the
 * native content fixture and its removal live in the platform units.
 */
bool test_filesystem_write_fixture(const char *path, const char *data,
								   size_t size);
void test_filesystem_remove_fixture(const char *path);

#endif /* TESTS_FILESYSTEM_SEAM_H */
