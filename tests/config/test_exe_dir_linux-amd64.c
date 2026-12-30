/*
 * Executable-directory platform hook - Linux AMD64.
 *
 * The non-ASCII executable-directory fix is Windows-specific; Linux reports
 * nothing here.
 */

#include "platform_tests.h"

void fun_test_executable_dir_run(int argc, const char **argv, int *passed,
								 int *failed)
{
	(void)argc;
	(void)argv;
	(void)passed;
	(void)failed;
}
