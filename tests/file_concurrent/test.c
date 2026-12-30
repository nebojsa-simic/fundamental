#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/error/error.h"
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"

#include "../file_fixture.h"

/* Lock targets are scratch space: created before the first case, removed
   after the last one, so a clean tree can run the suite. The null-handle case
   needs no target: fun_lock_file rejects a NULL handle before it touches the
   path. */
static const char *const g_lock_targets[] = { "test_concurrent_lock.txt",
											  "test_concurrent_timeout.txt",
											  "test_concurrent_held.txt",
											  "test_concurrent_relock.txt" };
#define LOCK_TARGET_COUNT (sizeof g_lock_targets / sizeof g_lock_targets[0])

static bool test_lock_file_basic(void)
{
	FileLockHandle handle = { .state = NULL };
	ErrorResult result = fun_lock_file("test_concurrent_lock.txt", &handle);

	bool success = fun_error_is_ok(result);
	if (success)
		fun_unlock_file(handle);

	if (success)
		fun_console_write_line("✓ test_lock_file_basic passed");
	return success;
}

static bool test_lock_file_with_timeout(void)
{
	FileLockHandle handle = { .state = NULL };
	ErrorResult result = fun_file_lock_with_timeout(
		"test_concurrent_timeout.txt", 2000, &handle);

	bool success = fun_error_is_ok(result);
	if (success)
		fun_unlock_file(handle);

	if (success)
		fun_console_write_line("✓ test_lock_file_with_timeout passed");
	return success;
}

static bool test_lock_already_locked_file(void)
{
	FileLockHandle handle1 = { .state = NULL };
	ErrorResult lock1 =
		fun_file_lock_with_timeout("test_concurrent_held.txt", 5000, &handle1);
	if (fun_error_is_error(lock1)) {
		return false;
	}

	FileLockHandle handle2 = { .state = NULL };
	ErrorResult lock2 =
		fun_file_lock_with_timeout("test_concurrent_held.txt", 200, &handle2);

	bool success = fun_error_is_error(lock2);

	fun_unlock_file(handle1);

	if (success)
		fun_console_write_line("✓ test_lock_already_locked_file passed");
	return success;
}

static bool test_lock_after_unlock(void)
{
	FileLockHandle handle1 = { .state = NULL };
	ErrorResult lock1 = fun_lock_file("test_concurrent_relock.txt", &handle1);
	if (fun_error_is_error(lock1)) {
		return false;
	}

	ErrorResult unlock = fun_unlock_file(handle1);
	if (fun_error_is_error(unlock)) {
		return false;
	}

	FileLockHandle handle2 = { .state = NULL };
	ErrorResult lock2 = fun_lock_file("test_concurrent_relock.txt", &handle2);

	bool success = fun_error_is_ok(lock2);
	if (success)
		fun_unlock_file(handle2);

	if (success)
		fun_console_write_line("✓ test_lock_after_unlock passed");
	return success;
}

static bool test_unlock_invalid_handle(void)
{
	FileLockHandle handle = { .state = NULL };
	ErrorResult result = fun_unlock_file(handle);

	bool success = fun_error_is_error(result);

	if (success)
		fun_console_write_line("✓ test_unlock_invalid_handle passed");
	return success;
}

static bool test_lock_file_null_path(void)
{
	FileLockHandle handle = { .state = NULL };
	ErrorResult result = fun_lock_file(NULL, &handle);

	bool success = fun_error_is_error(result);

	if (success)
		fun_console_write_line("✓ test_lock_file_null_path passed");
	return success;
}

static bool test_lock_file_null_handle(void)
{
	ErrorResult result = fun_lock_file("test_concurrent_null_handle.txt", NULL);

	/* The handle is validated before the path is touched, so the code is
	   NULL_POINTER and not FILE_NOT_FOUND for the absent target. */
	bool success = fun_error_is_error(result) &&
				   result.code == ERROR_CODE_NULL_POINTER;

	if (success)
		fun_console_write_line("✓ test_lock_file_null_handle passed");
	return success;
}

static void remove_lock_targets(void)
{
	for (size_t index = 0; index < LOCK_TARGET_COUNT; ++index)
		(void)test_fixture_remove(g_lock_targets[index]);
}

static bool create_lock_targets(void)
{
	for (size_t index = 0; index < LOCK_TARGET_COUNT; ++index) {
		if (!test_fixture_create(g_lock_targets[index])) {
			/* Do not leave the fixtures this call already made behind. */
			remove_lock_targets();
			return false;
		}
	}
	return true;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	int exit_code = 0;

	fun_console_write_line("Running concurrent file tests:");

	if (!create_lock_targets()) {
		fun_console_write_line("Creating the lock targets failed");
		exit_code = 1;
	} else if (!test_lock_file_basic()) {
		fun_console_write_line("Basic lock test failed");
		exit_code = 1;
	} else if (!test_lock_file_with_timeout()) {
		fun_console_write_line("Lock with timeout test failed");
		exit_code = 1;
	} else if (!test_lock_already_locked_file()) {
		fun_console_write_line("Already-locked file test failed");
		exit_code = 1;
	} else if (!test_lock_after_unlock()) {
		fun_console_write_line("Lock after unlock test failed");
		exit_code = 1;
	} else if (!test_unlock_invalid_handle()) {
		fun_console_write_line("Unlock invalid handle test failed");
		exit_code = 1;
	} else if (!test_lock_file_null_path()) {
		fun_console_write_line("Lock null path test failed");
		exit_code = 1;
	} else if (!test_lock_file_null_handle()) {
		fun_console_write_line("Lock null handle test failed");
		exit_code = 1;
	}

	/* Single cleanup path: every exit above reaches it. */
	remove_lock_targets();

	if (exit_code == 0)
		fun_console_write_line("All concurrent file tests passed!");
	return exit_code;
}
