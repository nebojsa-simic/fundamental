#ifndef ENV_FALLBACK_TEST_H
#define ENV_FALLBACK_TEST_H

#include "fundamental/console/console.h"

/*
 * Platform unit for the environment-fallback regression test (issue #9).
 *
 * Implemented once per platform (test_env_fallback_<platform>.c) and
 * called from main() in test_config.c. Each unit prints its own result
 * lines with the helpers below and folds its results into the caller's
 * counters, so the suite summary sees them.
 *
 * The Linux unit re-executes the suite binary with custom environment
 * blocks (straddling name, straddling value, small block) and therefore
 * needs argc/argv to recognise the child invocations. Children print
 * advisory per-check lines and exit with their failure count without
 * re-entering the suite; the parent records one result per child run.
 */
void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed);

#define ENV_FALLBACK_GREEN_CHECK "\033[0;32m✓\033[0m"
#define ENV_FALLBACK_RED_CROSS "\033[0;31m✗\033[0m"

/* One counted result line, shared by both platform units. */
static inline void fun_test_env_fallback_report(const char *name, int ok,
												int *passed, int *failed)
{
	if (ok) {
		fun_console_write(ENV_FALLBACK_GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		(*passed)++;
	} else {
		fun_console_write(ENV_FALLBACK_RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(name);
		(*failed)++;
	}
}

#endif /* ENV_FALLBACK_TEST_H */