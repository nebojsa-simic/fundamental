#ifndef PLATFORM_TESTS_H
#define PLATFORM_TESTS_H

#include "fundamental/console/console.h"

/*
 * Platform unit hooks for the config suite. Implemented once per platform
 * (test_<name>_<platform>.c) and called from main() in test_config.c.
 */

/*
 * Environment-fallback regression test (issue #9).
 *
 * The Linux unit re-executes the suite binary with custom environment
 * blocks (straddling name, straddling value, small block) and therefore
 * needs argc/argv to recognise the child invocations. Children print
 * advisory per-check lines and exit with their failure count without
 * re-entering the suite; the parent records one result per child run.
 */
void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed);

/*
 * INI file-access hardening: reads, size queries and writes must only
 * touch regular files and must not follow links. Linux creates a symlink,
 * a directory and a FIFO to prove the refusals; Windows round-trips a
 * regular file to prove FILE_FLAG_OPEN_REPARSE_POINT did not break normal
 * access.
 */
void fun_test_file_access_run(int *passed, int *failed);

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

#endif /* PLATFORM_TESTS_H */