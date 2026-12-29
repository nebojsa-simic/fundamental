#ifndef TESTS_ARCHIVE_SEAM_H
#define TESTS_ARCHIVE_SEAM_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Platform seam for the archive suite. Filesystem operations use the library
 * primitives (directory creation/removal, existence, tree walk, file open and
 * read/write); only native file deletion remains in the platform unit.
 */
bool test_archive_read_file(const char *path, char *output, size_t capacity,
							size_t *length);
bool test_archive_file_exists(const char *path);
bool test_archive_create_directory(const char *path);
bool test_archive_write_fixture(const char *path, const char *data,
								size_t size);
void test_archive_remove_tree(const char *path);

#endif /* TESTS_ARCHIVE_SEAM_H */
