#ifndef TESTS_FILESYSTEM_SEAM_H
#define TESTS_FILESYSTEM_SEAM_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Platform seam for the filesystem suite. Directory, existence, size and walk
 * operations use the library primitives; native content fixture creation,
 * fixture-path generation and independent availability probes live here.
 */

typedef enum {
	TEST_FS_FIXTURE_UNC = 0,
	TEST_FS_FIXTURE_EXTENDED,
	TEST_FS_FIXTURE_DEVICE,
	TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH,
	TEST_FS_FIXTURE_DRIVE_ROOT,
	TEST_FS_FIXTURE_UNC_ROOT,
	TEST_FS_FIXTURE_EXTENDED_UNC
} TestFilesystemFixtureKind;

/* True when this platform uses Windows path grammar. */
bool test_filesystem_seam_windows_grammar(void);

/* Native content fixture (file create/truncate and delete). */
bool test_filesystem_write_fixture(const char *path, const char *data,
								   size_t size);
void test_filesystem_remove_fixture(const char *path);

/* Unique per-run/PID/counter fixture path under the platform temp root (or
 * at the drive/share root for DRIVE_ROOT/UNC_ROOT), with an optional suffix
 * whose '/' segments are converted to the platform separator. */
bool test_filesystem_seam_fixture_path(TestFilesystemFixtureKind kind,
									   const char *suffix, char *out,
									   size_t out_size);
bool test_filesystem_seam_root_fixture_path(TestFilesystemFixtureKind kind,
											const char *suffix, char *out,
											size_t out_size);

/* Append a suffix to an existing fixture base using the platform separator. */
bool test_filesystem_seam_append(const char *base, const char *suffix,
								 char *out, size_t out_size);

/* Expected root prefix for the fixture kind ("C:", "\\localhost\\C$",
 * "\\?\C:", "\\.\C:"). */
bool test_filesystem_seam_expected_root(TestFilesystemFixtureKind kind,
										char *out, size_t out_size);

/* Expected root prefix plus platform separator for root-only paths. */
bool test_filesystem_seam_root_with_separator(TestFilesystemFixtureKind kind,
											  char *out, size_t out_size);

/* Independent native probes: create/verify/remove a unique directory under
 * the fixture kind's root and verify native directory open/listing. */
bool test_filesystem_seam_fixture_available(TestFilesystemFixtureKind kind);

/* Independent native root-level probe: root-level directory create/remove,
 * in-directory file create/delete, and native directory open/listing. */
bool test_filesystem_seam_root_available(TestFilesystemFixtureKind kind);

/* Native existence check and directory removal fallback for cleanup. */
bool test_filesystem_seam_native_exists(const char *path);
bool test_filesystem_seam_native_remove_dir(const char *path);

/* Creation mode/umask probes (Linux only; unsupported on Windows). */
bool test_filesystem_seam_file_mode_supported(void);
bool test_filesystem_seam_set_umask(unsigned int mask, unsigned int *previous);
bool test_filesystem_seam_file_mode(const char *path, unsigned int *mode);

/* Direct platform NULL-path probe (Linux only). */
bool test_filesystem_seam_platform_file_create_null_supported(void);
bool test_filesystem_seam_platform_file_create_null_rejected(void);

/* Compile-time close-failure hook probe (Linux only). */
bool test_filesystem_seam_platform_file_create_close_failure_supported(void);
bool test_filesystem_seam_set_platform_file_create_close_failure(bool enabled);

/* Working directory save/set/restore (Windows; unsupported on POSIX). */
bool test_filesystem_seam_cwd_supported(void);
bool test_filesystem_seam_get_cwd(char *out, size_t out_size);
bool test_filesystem_seam_set_cwd(const char *path);
bool test_filesystem_seam_restore_cwd(const char *saved);

/* Synthetic current-root / failure test hooks (Windows only). */
bool test_filesystem_seam_hooks_supported(void);
void test_filesystem_seam_set_current_root(const char *root);
void test_filesystem_seam_set_current_root_failure(bool enabled);
void test_filesystem_seam_reset_hooks(void);

#endif /* TESTS_FILESYSTEM_SEAM_H */
