/* Process test seam - Windows AMD64. */
#include "test_process_seam.h"

#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

AsyncResult test_process_spawn_exit_cmd(ProcessResult *proc, int code)
{
	char number[16];
	fun_string_from_int((int64_t)code, 10, number, sizeof(number));
	const char *arguments[] = { "cmd.exe", "/c", "exit", number, NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_echo_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "echo", "Hello", NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_stderr_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "dir", "nonexistent_file",
								NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_sleep_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "timeout", "60", NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_many_lines_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c",
								"for /L %i in (1,1,100) do @echo Line %i",
								NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

static int win_append_text(char *buffer, size_t capacity, const char *text)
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

static void win_fill_repeated(char *buffer, size_t count, char value)
{
	for (size_t i = 0; i < count; i++)
		buffer[i] = value;
	buffer[count] = '\0';
}

int test_process_argv_child_path(char *out, size_t capacity)
{
	if (out == NULL || capacity == 0 || capacity > 0xFFFFFFFFu)
		return 0;
	DWORD length = GetModuleFileNameA(NULL, out, (DWORD)capacity);
	if (length == 0 || (size_t)length >= capacity)
		return 0;

	StringPosition last_separator = -1;
	StringPosition at = fun_string_index_of(out, "\\", 0);
	while (at >= 0) {
		last_separator = at;
		at = fun_string_index_of(out, "\\", at + 1);
	}
	at = fun_string_index_of(out, "/", 0);
	while (at >= 0) {
		if (at > last_separator)
			last_separator = at;
		at = fun_string_index_of(out, "/", at + 1);
	}
	if (last_separator < 0)
		return 0;

	size_t name_offset = (size_t)last_separator + 1;
	return fun_error_is_ok(fun_string_copy("argv_child.exe", out + name_offset,
										   capacity - name_offset)
							   .error) ?
			   1 :
			   0;
}

int test_process_command_line_limit_applies(void)
{
	return 1;
}

static int win_process_warmup(const char *executable, const char **args,
							  uint16_t expected_code)
{
	char out_buf[64], err_buf[64];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };
	proc._handle = (void *)&proc;

	AsyncResult ar = fun_process_spawn(executable, args, NULL, &proc);
	if (ar.status != ASYNC_ERROR || ar.error.code != expected_code)
		return 0;
	if (proc._handle != NULL || proc.stdout_length != 0)
		return 0;
	return 1;
}

static int win_process_failure_attempt(const char *executable,
									   const char **args,
									   uint16_t expected_code, DWORD baseline)
{
	char out_buf[64], err_buf[64];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };
	proc._handle = (void *)&proc;

	AsyncResult ar = fun_process_spawn(executable, args, NULL, &proc);
	if (ar.status != ASYNC_ERROR || ar.error.code != expected_code)
		return 0;
	if (proc._handle != NULL || proc.stdout_length != 0)
		return 0;

	DWORD handle_count = 0;
	if (!GetProcessHandleCount(GetCurrentProcess(), &handle_count))
		return 0;
	if (handle_count != baseline)
		return 0;
	return 1;
}

static int win_process_record_baseline(DWORD *baseline)
{
	return GetProcessHandleCount(GetCurrentProcess(), baseline) ? 1 : 0;
}

int test_process_spawn_failure_handle_check(void)
{
	char helper[1024];
	if (!test_process_argv_child_path(helper, sizeof(helper)))
		return 0;

	/* Raw-overlong command line class. */
	char long_arg[5000];
	win_fill_repeated(long_arg, 4999, 'x');
	const char *raw_args[] = { helper, long_arg, NULL };

	if (!win_process_warmup(helper, raw_args, ERROR_CODE_BUFFER_TOO_SMALL))
		return 0;
	DWORD baseline = 0;
	if (!win_process_record_baseline(&baseline))
		return 0;
	for (int i = 0; i < 64; i++) {
		if (!win_process_failure_attempt(helper, raw_args,
										 ERROR_CODE_BUFFER_TOO_SMALL, baseline))
			return 0;
	}

	/* Escaped-expansion class: raw length fits but trailing backslashes
	 * double past the capacity. */
	char escaped_arg[2 + 2048 + 1];
	escaped_arg[0] = 'a';
	escaped_arg[1] = ' ';
	for (size_t i = 0; i < 2048; i++)
		escaped_arg[2 + i] = '\\';
	escaped_arg[2 + 2048] = '\0';
	const char *escaped_args[] = { helper, escaped_arg, NULL };

	if (!win_process_warmup(helper, escaped_args, ERROR_CODE_BUFFER_TOO_SMALL))
		return 0;
	if (!win_process_record_baseline(&baseline))
		return 0;
	for (int i = 0; i < 64; i++) {
		if (!win_process_failure_attempt(helper, escaped_args,
										 ERROR_CODE_BUFFER_TOO_SMALL, baseline))
			return 0;
	}

	/* Executable-not-found class. */
	const char *not_found_args[] = { "nonexistent_executable_xyz123", NULL };
	if (!win_process_warmup("nonexistent_executable_xyz123", not_found_args,
							ERROR_CODE_PROCESS_NOT_FOUND))
		return 0;
	if (!win_process_record_baseline(&baseline))
		return 0;
	for (int i = 0; i < 64; i++) {
		if (!win_process_failure_attempt(
				"nonexistent_executable_xyz123", not_found_args,
				ERROR_CODE_PROCESS_NOT_FOUND, baseline))
			return 0;
	}

	return 1;
}

static int win_expect_buffer_too_small(const char *executable,
									   const char **args)
{
	char out_buf[256], err_buf[128];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };

	AsyncResult ar = fun_process_spawn(executable, args, NULL, &proc);
	int passed = ar.status == ASYNC_ERROR &&
				 ar.error.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 proc._handle == NULL && proc.stdout_length == 0;
	if (!passed && proc._handle != NULL) {
		fun_async_await(&ar, -1);
		fun_process_free(&proc);
	}
	return passed;
}

int test_process_command_line_boundary_check(void)
{
	char helper[1024];
	if (!test_process_argv_child_path(helper, sizeof(helper)))
		return 0;

	size_t quoted_length = (size_t)fun_string_length(helper) + 2;
	if (quoted_length + 1 >= 4095)
		return 0;
	size_t exact_length = 4095 - (quoted_length + 1);

	/* Exact-fit command line: content is 4095 bytes plus NUL = 4096. */
	char exact_arg[4200];
	char over_arg[4200];
	win_fill_repeated(exact_arg, exact_length, 'x');
	win_fill_repeated(over_arg, exact_length + 1, 'x');

	char out_buf[8192], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };
	const char *exact_args[] = { helper, exact_arg, NULL };
	AsyncResult ar = fun_process_spawn(helper, exact_args, NULL, &proc);
	int exact_passed = 0;
	if (fun_error_is_ok(ar.error) && ar.status == ASYNC_PENDING &&
		proc._handle != NULL) {
		fun_async_await(&ar, -1);
		if (ar.status == ASYNC_COMPLETED && proc.exit_code == 0) {
			char expected[8192];
			expected[0] = '\0';
			int built =
				win_append_text(expected, sizeof(expected), "argc=1\n") &&
				win_append_text(expected, sizeof(expected), "arg=") &&
				win_append_text(expected, sizeof(expected), exact_arg) &&
				win_append_text(expected, sizeof(expected), "\n");
			size_t expected_length = (size_t)fun_string_length(expected);
			exact_passed =
				built && proc.stdout_length == expected_length &&
				fun_memory_compare(out_buf, expected, expected_length).value ==
					0;
		}
		fun_process_free(&proc);
	}

	/* One byte over: content is 4096 bytes plus NUL = 4097. */
	const char *over_args[] = { helper, over_arg, NULL };
	int over_passed = win_expect_buffer_too_small(helper, over_args);

	/* Separator spaces push the content over 4095 bytes. */
	size_t y_length = (4095 - quoted_length) / 64;
	char y_arg[256];
	if (y_length == 0 || y_length + 1 > sizeof(y_arg))
		return 0;
	win_fill_repeated(y_arg, y_length, 'y');
	const char *separator_args[66];
	separator_args[0] = helper;
	for (int i = 1; i <= 64; i++)
		separator_args[i] = y_arg;
	separator_args[65] = NULL;
	int separator_passed = win_expect_buffer_too_small(helper, separator_args);

	return exact_passed && over_passed && separator_passed;
}

static int win_remove_fixture(const char *target, const char *directory)
{
	int passed = 1;
	if (!DeleteFileA(target)) {
		DWORD err = GetLastError();
		if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND)
			passed = 0;
	}
	if (!RemoveDirectoryA(directory)) {
		DWORD err = GetLastError();
		if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND)
			passed = 0;
	}
	return passed;
}

int test_process_argv_executable_space_check(void)
{
	char helper[1024];
	if (!test_process_argv_child_path(helper, sizeof(helper)))
		return 0;

	char temp_root[1024];
	DWORD temp_length = GetTempPathA((DWORD)sizeof(temp_root), temp_root);
	if (temp_length == 0 || (size_t)temp_length >= sizeof(temp_root))
		return 0;

	char pid_text[32];
	fun_string_from_int((int64_t)GetCurrentProcessId(), 10, pid_text,
						sizeof(pid_text));
	char dir_name[256];
	if (fun_error_is_error(fun_string_join("fundamental process probe ",
										   pid_text, dir_name, sizeof(dir_name))
							   .error))
		return 0;

	char dir_path[1024];
	if (fun_error_is_error(
			fun_string_join(temp_root, dir_name, dir_path, sizeof(dir_path))
				.error))
		return 0;

	char target[1024];
	if (fun_error_is_error(fun_string_join(dir_path, "\\argv_child.exe", target,
										   sizeof(target))
							   .error))
		return 0;

	if (!CreateDirectoryA(dir_path, NULL))
		return 0;

	int passed = 0;
	if (CopyFileA(helper, target, FALSE)) {
		char out_buf[512], err_buf[256];
		ProcessResult proc = { .stdout_data = out_buf,
							   .stdout_capacity = sizeof(out_buf),
							   .stderr_data = err_buf,
							   .stderr_capacity = sizeof(err_buf) };
		const char *args[] = { target, "arg with space", NULL };
		AsyncResult ar = fun_process_spawn(target, args, NULL, &proc);
		if (fun_error_is_ok(ar.error) && ar.status == ASYNC_PENDING &&
			proc._handle != NULL) {
			fun_async_await(&ar, -1);
			if (ar.status == ASYNC_COMPLETED && proc.exit_code == 0) {
				char expected[512];
				expected[0] = '\0';
				int built =
					win_append_text(expected, sizeof(expected), "argc=1\n") &&
					win_append_text(expected, sizeof(expected), "arg=") &&
					win_append_text(expected, sizeof(expected),
									"arg with space\n");
				size_t expected_length = (size_t)fun_string_length(expected);
				passed = built && proc.stdout_length == expected_length &&
						 fun_memory_compare(out_buf, expected, expected_length)
								 .value == 0;
			}
			fun_process_free(&proc);
		}
	}

	if (!win_remove_fixture(target, dir_path))
		passed = 0;
	return passed;
}
