#ifndef TESTS_ARCHIVE_SEAM_H
#define TESTS_ARCHIVE_SEAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Platform seam for the archive suite. Existing extract tests use the library
 * primitives for filesystem operations; create-file fixture paths, probes,
 * cwd and test-hook helpers are native and independent of library Path code.
 */

typedef enum {
	TEST_ARCHIVE_FIXTURE_ABSOLUTE = 0,
	TEST_ARCHIVE_FIXTURE_EXTENDED,
	TEST_ARCHIVE_FIXTURE_DEVICE,
	TEST_ARCHIVE_FIXTURE_UNC,
	TEST_ARCHIVE_FIXTURE_ROOT_DRIVE,
	TEST_ARCHIVE_FIXTURE_ROOT_UNC
} TestArchiveFixtureKind;

bool test_archive_read_file(const char *path, char *output, size_t capacity,
							size_t *length);
bool test_archive_file_exists(const char *path);
bool test_archive_create_directory(const char *path);
bool test_archive_write_fixture(const char *path, const char *data,
								size_t size);
void test_archive_remove_tree(const char *path);

/* Unique per-run/PID/counter fixture path under temp or at the drive/share
 * root, with an optional suffix using the platform separator. */
bool test_archive_seam_fixture_path(TestArchiveFixtureKind kind,
									const char *suffix, char *out,
									size_t out_size);

/* Unique root-level multi-component fixture for rootless create-file cases:
 * dir_out = <root>\<unique_dir>, file_out = <root>\<unique_dir>\<unique_file>. */
bool test_archive_seam_root_fixture_paths(TestArchiveFixtureKind kind,
										  char *dir_out, size_t dir_size,
										  char *file_out, size_t file_size);

/* Unique relative fixture name under the current directory. */
bool test_archive_seam_relative_fixture_name(char *out, size_t out_size);

/* Unique per-run relative fixture directory name (PID + counter). */
bool test_archive_seam_unique_relative_dir(const char *prefix, char *out,
										   size_t out_size);

bool test_archive_seam_append(const char *base, const char *suffix, char *out,
							  size_t out_size);
bool test_archive_seam_expected_root(TestArchiveFixtureKind kind, char *out,
									 size_t out_size);
bool test_archive_seam_root_with_separator(TestArchiveFixtureKind kind,
										   char *out, size_t out_size);

/* Independent native probes. */
bool test_archive_seam_fixture_available(TestArchiveFixtureKind kind);
bool test_archive_seam_root_available(TestArchiveFixtureKind kind);

/* Native file/directory helpers (create/write/truncate/size/delete/exists). */
bool test_archive_seam_native_exists(const char *path);
bool test_archive_seam_native_file_size(const char *path, uint64_t *size);
bool test_archive_seam_native_write_file(const char *path, const char *data,
										 size_t size);
bool test_archive_seam_native_delete_file(const char *path);
bool test_archive_seam_native_remove_dir(const char *path);

/* CWD save/set/restore helpers. */
bool test_archive_seam_cwd_supported(void);
bool test_archive_seam_get_cwd(char *out, size_t out_size);
bool test_archive_seam_set_cwd(const char *path);
bool test_archive_seam_restore_cwd(const char *saved);

/* Forced current-root-failure test hook wrapper. */
bool test_archive_seam_hooks_supported(void);
void test_archive_seam_set_current_root_failure(bool enabled);
void test_archive_seam_reset_hooks(void);

#endif /* TESTS_ARCHIVE_SEAM_H */
