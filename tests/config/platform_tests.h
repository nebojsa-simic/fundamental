#ifndef PLATFORM_TESTS_H
#define PLATFORM_TESTS_H

#include <stddef.h>
#include <stdint.h>

#include "fundamental/console/console.h"

/*
 * Platform unit hooks for the config suite. Implemented once per platform
 * (test_<name>_<platform>.c) and called from cli_main() in test_config.c.
 */

/*
 * Executable-directory lookup test (Windows non-ASCII UTF-8 path and
 * strip/buffer semantics).
 *
 * Called from cli_main() BEFORE fun_test_env_fallback_run and before the suite
 * banner. On Windows the unit re-executes the suite binary with
 * --exe-dir-child, so the re-exec'd child must exit before the env-fallback
 * hook runs or prints anything. The Linux unit is a no-op that reports
 * nothing.
 */
void fun_test_executable_dir_run(int argc, const char **argv, int *passed,
								 int *failed);

/*
 * Environment-fallback regression test (issue #9).
 *
 * The Linux unit re-executes the suite binary with custom environment
 * blocks (straddling name, straddling value, small block) and therefore
 * needs argc/argv to recognise the child invocations. Children print
 * advisory per-check lines and exit with their failure count without
 * re-entering the suite; the parent records one result per child run.
 */
void fun_test_env_fallback_run(int argc, const char **argv, int *passed,
							   int *failed);

/*
 * INI write platform scenarios (temp naming/replace/metadata/sync/owner);
 * implemented in tests/config/test_ini_write_<platform>.c.
 */
void fun_test_ini_write_platform_run(int *passed, int *failed, int *skipped);

/* Fixture API implemented in tests/config/ini_write_fixture_<platform>.c. */
int fun_test_ini_write_is_privileged(void);
int fun_test_ini_write_can_symlink(void);
int fun_test_ini_write_can_fifo(void);
int fun_test_ini_write_can_foreign_owner(void);

int fun_test_ini_write_path_exists(const char *path);
int fun_test_ini_write_make_scratch_dir(const char *name, char *out,
										size_t out_size);
int fun_test_ini_write_make_dir(const char *path);
int fun_test_ini_write_remove_tree(const char *path);
int fun_test_ini_write_set_dir_readonly(const char *path, int readonly);
int fun_test_ini_write_set_mode(const char *path, uint32_t mode);
int fun_test_ini_write_get_mode(const char *path, uint32_t *mode);
int fun_test_ini_write_set_owner(const char *path, uint32_t uid, uint32_t gid);
int fun_test_ini_write_get_owner(const char *path, uint32_t *uid,
								 uint32_t *gid);
int fun_test_ini_write_make_unreadable(const char *path);
int fun_test_ini_write_restore_readable(const char *path);
int fun_test_ini_write_make_fifo(const char *path);
int fun_test_ini_write_make_symlink(const char *target, const char *link_path);
int fun_test_ini_write_make_hidden_dacl(const char *path);
int fun_test_ini_write_make_alt_dacl(const char *path);
int fun_test_ini_write_set_writable_no_delete_file(const char *path);
int fun_test_ini_write_set_create_no_delete_dir(const char *path);
int fun_test_ini_write_directory_identity_is_nonregular(const char *path);
int fun_test_ini_write_check_hidden_dacl(const char *path);
int fun_test_ini_write_dacl_equal(const char *first, const char *second);
int fun_test_ini_write_make_near_limit_dir(const char *base_dir,
										   size_t target_len, char *out,
										   size_t out_size);

uint64_t fun_test_ini_write_current_pid(void);
size_t fun_test_ini_write_candidate_len(const char *target_path,
										unsigned attempt);
int fun_test_ini_write_candidate_path(const char *target_path, unsigned attempt,
									  char *out, size_t out_size);

#define PLATFORM_TEST_GREEN_CHECK "\033[0;32m✓\033[0m"
#define PLATFORM_TEST_RED_CROSS "\033[0;31m✗\033[0m"

/* One counted result line, shared by the platform units. */
static inline void fun_test_platform_report(const char *name, int ok,
											int *passed, int *failed)
{
	if (ok) {
		fun_console_write(PLATFORM_TEST_GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		(*passed)++;
	} else {
		fun_console_write(PLATFORM_TEST_RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(name);
		(*failed)++;
	}
}

/* Explicit skip reporter; skips are counted separately, never as passes. */
static inline void fun_test_platform_skip(const char *name, int *skipped)
{
	fun_console_write("SKIP ");
	fun_console_write_line(name);
	if (skipped)
		(*skipped)++;
}

#endif /* PLATFORM_TESTS_H */
