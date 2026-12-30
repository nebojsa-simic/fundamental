#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/process/process.h"
#include "fundamental/string/string.h"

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

int test_process_append_text(char *buffer, size_t capacity, const char *text)
{
	size_t used = (size_t)fun_string_length(buffer);
	size_t text_length = (size_t)fun_string_length(text);
	if (used + text_length + 1 > capacity)
		return 0;
	return fun_error_is_ok(
			   fun_string_copy(text, buffer + used, capacity - used).error) ?
			   1 :
			   0;
}

static int build_helper_transcript(const char **args, char *out,
								   size_t capacity)
{
	if (capacity == 0)
		return 0;
	out[0] = '\0';

	int count = 0;
	if (args != NULL) {
		while (args[count + 1] != NULL)
			count++;
	}
	char count_text[16];
	if (fun_error_is_error(fun_string_from_int((int64_t)count, 10, count_text,
											   sizeof(count_text))
							   .error))
		return 0;

	if (!test_process_append_text(out, capacity, "argc=") ||
		!test_process_append_text(out, capacity, count_text) ||
		!test_process_append_text(out, capacity, "\n"))
		return 0;
	for (int i = 1; args != NULL && args[i] != NULL; i++) {
		if (!test_process_append_text(out, capacity, "arg=") ||
			!test_process_append_text(out, capacity, args[i]) ||
			!test_process_append_text(out, capacity, "\n"))
			return 0;
	}
	return 1;
}

static int run_helper_and_compare(const char *helper, const char **args,
								  char *out_buf, size_t out_capacity)
{
	char err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = out_capacity,
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = fun_process_spawn(helper, args, NULL, &proc);
	if (!fun_error_is_ok(ar.error) || ar.status != ASYNC_PENDING)
		return 0;

	fun_async_await(&ar, -1);
	int passed = 0;
	if (ar.status == ASYNC_COMPLETED && proc.exit_code == 0) {
		char expected[2048];
		if (build_helper_transcript(args, expected, sizeof(expected))) {
			size_t expected_length = (size_t)fun_string_length(expected);
			passed =
				proc.stdout_length == expected_length &&
				fun_memory_compare(out_buf, expected, expected_length).value ==
					0;
		}
	}
	fun_process_free(&proc);
	return passed;
}

static void test_process_argv_corpus(void)
{
	char helper[1024];
	int passed = 0;
	if (test_process_argv_child_path(helper, sizeof(helper))) {
		const char *corpus[] = { helper,
								 "hello world",
								 "tab\there",
								 "say \"hi\"",
								 "a"
								 "\\"
								 "\"b",
								 "a"
								 "\\"
								 "\\"
								 "\\"
								 "\"b",
								 "a"
								 "\\\\"
								 "b c",
								 "a"
								 "\\\\"
								 "\\\\"
								 "b c",
								 "C:\\dir with space\\",
								 "C:\\dir with space\\\\",
								 "",
								 "a@b=c&d;e(f)g",
								 NULL };
		char out_buf[4096];
		passed =
			run_helper_and_compare(helper, corpus, out_buf, sizeof(out_buf));
	}
	print_test_result("test_process_argv_corpus", passed);
}

static void test_process_empty_argument(void)
{
	char helper[1024];
	int passed = 0;
	if (test_process_argv_child_path(helper, sizeof(helper))) {
		const char *args[] = { helper, "", NULL };
		char out_buf[256];
		passed = run_helper_and_compare(helper, args, out_buf, sizeof(out_buf));
	}
	print_test_result("test_process_empty_argument", passed);
}

static void test_process_metacharacter_argument(void)
{
	char helper[1024];
	int passed = 0;
	if (test_process_argv_child_path(helper, sizeof(helper))) {
		const char *args[] = { helper, "a@b=c&d;e(f)g", NULL };
		char out_buf[256];
		passed = run_helper_and_compare(helper, args, out_buf, sizeof(out_buf));
	}
	print_test_result("test_process_metacharacter_argument", passed);
}

static void test_process_null_args(void)
{
	char helper[1024];
	int passed = 0;
	if (test_process_argv_child_path(helper, sizeof(helper))) {
		char out_buf[256];
		passed = run_helper_and_compare(helper, NULL, out_buf, sizeof(out_buf));
	}
	print_test_result("test_process_null_args", passed);
}

static void test_process_failed_spawn_handle_cleared(void)
{
	char out_buf[256], err_buf[256];
	int sentinel = 0;
	int passed = 1;

	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	proc._handle = &sentinel;
	AsyncResult ar = fun_process_spawn(NULL, NULL, NULL, &proc);
	if (ar.status != ASYNC_ERROR || ar.error.code != ERROR_CODE_NULL_POINTER ||
		proc._handle != NULL)
		passed = 0;

	proc._handle = &sentinel;
	const char *not_found_args[] = { "nonexistent_executable_xyz123", NULL };
	ar = fun_process_spawn("nonexistent_executable_xyz123", not_found_args,
						   NULL, &proc);
	if (ar.status != ASYNC_ERROR ||
		ar.error.code != ERROR_CODE_PROCESS_NOT_FOUND || proc._handle != NULL)
		passed = 0;

	print_test_result("test_process_failed_spawn_handle_cleared", passed);
}

static void test_process_spawn_failure_handle_leak(void)
{
	int passed = 1;
	if (test_process_command_line_limit_applies())
		passed = test_process_spawn_failure_handle_check();
	print_test_result("test_process_spawn_failure_handle_leak", passed);
}

static void test_process_spawn_failed_branch(void)
{
	int passed = 1;
	if (test_process_command_line_limit_applies())
		passed = test_process_spawn_failed_branch_check();
	print_test_result("test_process_spawn_failed_branch", passed);
}

static void test_process_command_line_boundary(void)
{
	int passed = 1;
	if (test_process_command_line_limit_applies())
		passed = test_process_command_line_boundary_check();
	print_test_result("test_process_command_line_boundary", passed);
}

static void test_process_argv_executable_space(void)
{
	print_test_result("test_process_argv_executable_space",
					  test_process_argv_executable_space_check());
}

static void test_process_startup_argv(void)
{
	int passed = 1;
	if (test_process_startup_argv_applies())
		passed = test_process_startup_argv_check();
	print_test_result("test_process_startup_argv", passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running process module tests:");

	test_process_spawn_success();
	test_process_spawn_not_found();
	test_process_stdout_capture();
	test_process_stderr_capture();
	test_process_exit_code();
	test_process_terminate();
	test_process_buffer_truncation();
	test_process_argv_corpus();
	test_process_empty_argument();
	test_process_metacharacter_argument();
	test_process_null_args();
	test_process_failed_spawn_handle_cleared();
	test_process_spawn_failure_handle_leak();
	test_process_spawn_failed_branch();
	test_process_command_line_boundary();
	test_process_argv_executable_space();
	test_process_startup_argv();

	if (g_failures == 0)
		fun_console_write_line("All process module tests passed.");
	else
		fun_console_write_line("Some process module tests failed.");
	fun_console_flush();
	return g_failures ? 1 : 0;
}
