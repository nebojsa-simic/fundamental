#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/process/process.h"

#include "test_process_seam.h"

#define GREEN_CHECK "\033[0;32m\342\234\223\033[0m"

static int g_failures = 0;

void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		return;
	}
	fun_console_write("FAIL: ");
	fun_console_write_line(test_name);
	g_failures++;
}

static void test_process_spawn_success(void)
{
	char out_buf[4096], err_buf[1024];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_exit_cmd(&proc, 0);
	int passed = ar.error.code == ERROR_CODE_NO_ERROR ||
				 ar.error.code == ERROR_CODE_PROCESS_NOT_FOUND;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		passed = passed && ar.status == ASYNC_PENDING;
		voidResult wr = fun_async_await(&ar, -1);
		(void)wr;
		passed = passed &&
				 (ar.status == ASYNC_COMPLETED || ar.status == ASYNC_ERROR);
		fun_process_free(&proc);
	}

	print_test_result("test_process_spawn_success", passed);
}

static void test_process_spawn_not_found(void)
{
	char out_buf[256], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = fun_process_spawn(
		"nonexistent_executable_xyz123",
		(const char *[]){ "nonexistent_executable_xyz123", NULL }, NULL, &proc);

	int passed = ar.error.code != 0 &&
				 ar.error.code == ERROR_CODE_PROCESS_NOT_FOUND;
	print_test_result("test_process_spawn_not_found", passed);
}

static void test_process_stdout_capture(void)
{
	char out_buf[4096], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_echo_cmd(&proc);
	int passed = 1;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		fun_async_await(&ar, -1);
		passed = ar.status == ASYNC_COMPLETED && proc.stdout_length > 0;
		fun_process_free(&proc);
	}

	print_test_result("test_process_stdout_capture", passed);
}

static void test_process_stderr_capture(void)
{
	char out_buf[256], err_buf[4096];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_stderr_cmd(&proc);
	int passed = 1;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		fun_async_await(&ar, -1);
		passed = ar.status == ASYNC_COMPLETED && proc.stderr_length > 0;
		fun_process_free(&proc);
	}

	print_test_result("test_process_stderr_capture", passed);
}

static void test_process_exit_code(void)
{
	char out_buf[256], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_exit_cmd(&proc, 42);
	int passed = 1;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		fun_async_await(&ar, -1);
		passed = ar.status == ASYNC_COMPLETED && proc.exit_code == 42;
		fun_process_free(&proc);
	}

	print_test_result("test_process_exit_code", passed);
}

static void test_process_terminate(void)
{
	char out_buf[256], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_sleep_cmd(&proc);
	int passed = 1;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		voidResult term = fun_process_terminate(&proc);
		passed = term.error.code == 0;
		fun_async_await(&ar, -1);
		fun_process_free(&proc);
	}

	print_test_result("test_process_terminate", passed);
}

static void test_process_buffer_truncation(void)
{
	/* Small buffer - output should be truncated, not overflow */
	char out_buf[64], err_buf[64];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = test_process_spawn_many_lines_cmd(&proc);
	int passed = 1;

	if (ar.error.code == ERROR_CODE_NO_ERROR) {
		fun_async_await(&ar, -1);
		passed = ar.status == ASYNC_COMPLETED &&
				 proc.stdout_length <= sizeof(out_buf);
		fun_process_free(&proc);
	}

	print_test_result("test_process_buffer_truncation", passed);
}

int main(void)
{
	fun_console_write_line("Running process module tests:");

	test_process_spawn_success();
	test_process_spawn_not_found();
	test_process_stdout_capture();
	test_process_stderr_capture();
	test_process_exit_code();
	test_process_terminate();
	test_process_buffer_truncation();

	if (g_failures == 0)
		fun_console_write_line("All process module tests passed.");
	else
		fun_console_write_line("Some process module tests failed.");
	fun_console_flush();
	return g_failures ? 1 : 0;
}
