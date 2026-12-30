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

static void win_fill_repeated(char *buffer, size_t count, char value)
{
	for (size_t i = 0; i < count; i++)
		buffer[i] = value;
	buffer[count] = '\0';
}

static int win_process_sibling_path(const char *name, char *out,
									size_t capacity)
{
	if (out == NULL || capacity == 0 || capacity > 0xFFFFFFFFu || name == NULL)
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
	return fun_error_is_ok(
			   fun_string_copy(name, out + name_offset, capacity - name_offset)
				   .error) ?
			   1 :
			   0;
}

int test_process_argv_child_path(char *out, size_t capacity)
{
	return win_process_sibling_path("argv_child.exe", out, capacity);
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
	int passed = ar.status == ASYNC_ERROR && ar.error.code == expected_code &&
				 proc._handle == NULL && proc.stdout_length == 0;
	if (!passed && proc._handle != NULL) {
		fun_async_await(&ar, -1);
		fun_process_free(&proc);
	}
	return passed;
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
				test_process_append_text(expected, sizeof(expected),
										 "argc=1\n") &&
				test_process_append_text(expected, sizeof(expected), "arg=") &&
				test_process_append_text(expected, sizeof(expected),
										 exact_arg) &&
				test_process_append_text(expected, sizeof(expected), "\n");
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

/*
 * Cleanup right after a child exits can transiently fail with access denied,
 * sharing violation or directory-not-empty while the image tears down or an
 * indexer/AV scan holds the copied exe. Retry these errors briefly; absent
 * paths are already clean.
 */
#define WIN_CLEANUP_RETRY_ATTEMPTS 40
#define WIN_CLEANUP_RETRY_SLEEP_MS 25

static int win_cleanup_should_retry(DWORD err)
{
	return err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION ||
		   err == ERROR_LOCK_VIOLATION || err == ERROR_DIR_NOT_EMPTY;
}

static int win_delete_file_a_tolerant(const char *path)
{
	for (int attempt = 0; attempt < WIN_CLEANUP_RETRY_ATTEMPTS; attempt++) {
		if (DeleteFileA(path))
			return 1;
		DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
			return 1;
		if (!win_cleanup_should_retry(err))
			return 0;
		if (attempt + 1 < WIN_CLEANUP_RETRY_ATTEMPTS)
			Sleep(WIN_CLEANUP_RETRY_SLEEP_MS);
	}
	return 0;
}

static int win_remove_dir_a_tolerant(const char *path)
{
	for (int attempt = 0; attempt < WIN_CLEANUP_RETRY_ATTEMPTS; attempt++) {
		if (RemoveDirectoryA(path))
			return 1;
		DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
			return 1;
		if (!win_cleanup_should_retry(err))
			return 0;
		if (attempt + 1 < WIN_CLEANUP_RETRY_ATTEMPTS)
			Sleep(WIN_CLEANUP_RETRY_SLEEP_MS);
	}
	return 0;
}

static int win_delete_file_w_tolerant(const wchar_t *path)
{
	for (int attempt = 0; attempt < WIN_CLEANUP_RETRY_ATTEMPTS; attempt++) {
		if (DeleteFileW(path))
			return 1;
		DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
			return 1;
		if (!win_cleanup_should_retry(err))
			return 0;
		if (attempt + 1 < WIN_CLEANUP_RETRY_ATTEMPTS)
			Sleep(WIN_CLEANUP_RETRY_SLEEP_MS);
	}
	return 0;
}

static int win_remove_dir_w_tolerant(const wchar_t *path)
{
	for (int attempt = 0; attempt < WIN_CLEANUP_RETRY_ATTEMPTS; attempt++) {
		if (RemoveDirectoryW(path))
			return 1;
		DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
			return 1;
		if (!win_cleanup_should_retry(err))
			return 0;
		if (attempt + 1 < WIN_CLEANUP_RETRY_ATTEMPTS)
			Sleep(WIN_CLEANUP_RETRY_SLEEP_MS);
	}
	return 0;
}

static int win_remove_fixture(const char *target, const char *directory)
{
	int passed = win_delete_file_a_tolerant(target);
	if (!win_remove_dir_a_tolerant(directory))
		passed = 0;
	return passed;
}

static int win_build_temp_dir_path(const char *prefix, char *out,
								   size_t capacity);

int test_process_argv_executable_space_check(void)
{
	char helper[1024];
	if (!test_process_argv_child_path(helper, sizeof(helper)))
		return 0;

	char dir_path[1024];
	if (!win_build_temp_dir_path("fundamental process probe ", dir_path,
								 sizeof(dir_path)))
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
				int built = test_process_append_text(expected, sizeof(expected),
													 "argc=1\n") &&
							test_process_append_text(expected, sizeof(expected),
													 "arg=") &&
							test_process_append_text(expected, sizeof(expected),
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

static int win_utf8_to_wide(const char *utf8, wchar_t *out, size_t capacity)
{
	if (utf8 == NULL || out == NULL || capacity == 0 || capacity > 0x7FFFFFFF)
		return 0;
	return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, (int)capacity) != 0;
}

static int win_wide_is_ascii(const wchar_t *wide)
{
	if (wide == NULL)
		return 0;
	for (const wchar_t *p = wide; *p != L'\0'; p++) {
		if (*p > 0x7F)
			return 0;
	}
	return 1;
}

static int win_ascii_from_wide(const wchar_t *wide, char *out, size_t out_size)
{
	if (!win_wide_is_ascii(wide) || out == NULL || out_size == 0 ||
		out_size > 0x7FFFFFFF)
		return 0;
	return WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)out_size, NULL,
							   NULL) > 0;
}

static int win_normalize_trailing_separator(char *path, size_t capacity)
{
	size_t len = (size_t)fun_string_length(path);
	if (len == 0)
		return 0;
	if (path[len - 1] == '\\' || path[len - 1] == '/')
		return 1;
	if (len + 2 > capacity)
		return 0;
	path[len] = '\\';
	path[len + 1] = '\0';
	return 1;
}

/*
 * Resolve a temp base directory whose narrow path is guaranteed ASCII, so
 * fixtures passed to fun_process_spawn() (CreateProcessA) stay launchable when
 * the ambient TEMP/TMP path contains non-ASCII characters.
 */
static int win_get_ascii_temp_root(char *out, size_t out_size)
{
	wchar_t temp[MAX_PATH];
	DWORD length = GetTempPathW(MAX_PATH, temp);
	if (length == 0 || length >= MAX_PATH)
		return 0;
	if (win_ascii_from_wide(temp, out, out_size))
		return win_normalize_trailing_separator(out, out_size);

	wchar_t short_temp[MAX_PATH];
	DWORD short_len = GetShortPathNameW(temp, short_temp, MAX_PATH);
	if (short_len > 0 && short_len < MAX_PATH &&
		win_ascii_from_wide(short_temp, out, out_size) &&
		win_normalize_trailing_separator(out, out_size))
		return 1;

	wchar_t self[MAX_PATH];
	DWORD self_len = GetModuleFileNameW(NULL, self, MAX_PATH);
	if (self_len == 0 || self_len >= MAX_PATH)
		return 0;
	int last_sep = -1;
	for (DWORD i = 0; i < self_len; i++) {
		if (self[i] == L'\\' || self[i] == L'/')
			last_sep = (int)i;
	}
	if (last_sep < 0)
		return 0;
	self[last_sep] = L'\0';
	if (!win_ascii_from_wide(self, out, out_size))
		return 0;
	return win_normalize_trailing_separator(out, out_size);
}

static int win_build_temp_dir_path(const char *prefix, char *out,
								   size_t capacity)
{
	char temp[1024];
	if (!win_get_ascii_temp_root(temp, sizeof(temp)))
		return 0;
	char pid_text[32];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error))
		return 0;
	char part[1024];
	if (fun_error_is_error(
			fun_string_join(prefix, pid_text, part, sizeof(part)).error))
		return 0;
	return fun_error_is_ok(fun_string_join(temp, part, out, capacity).error);
}

int test_process_spawn_failed_branch_check(void)
{
	char dir_path[1024];
	if (!win_build_temp_dir_path("fundamental spawn fail probe ", dir_path,
								 sizeof(dir_path)))
		return 0;
	if (!CreateDirectoryA(dir_path, NULL))
		return 0;

	int passed = 1;
	const char *args[] = { dir_path, NULL };
	if (!win_process_warmup(dir_path, args, ERROR_CODE_PROCESS_SPAWN_FAILED)) {
		passed = 0;
	} else {
		DWORD baseline = 0;
		if (!win_process_record_baseline(&baseline)) {
			passed = 0;
		} else {
			for (int i = 0; i < 64 && passed; i++) {
				if (!win_process_failure_attempt(
						dir_path, args, ERROR_CODE_PROCESS_SPAWN_FAILED,
						baseline))
					passed = 0;
			}
		}
	}

	if (!win_remove_dir_a_tolerant(dir_path))
		passed = 0;
	return passed;
}

static int win_create_dir_utf8(const char *path)
{
	wchar_t wide[2048];
	if (!win_utf8_to_wide(path, wide, 2048))
		return 0;
	return CreateDirectoryW(wide, NULL) != 0;
}

static int win_copy_file_utf8(const char *from, const char *to)
{
	wchar_t wide_from[2048];
	wchar_t wide_to[2048];
	if (!win_utf8_to_wide(from, wide_from, 2048) ||
		!win_utf8_to_wide(to, wide_to, 2048))
		return 0;
	return CopyFileW(wide_from, wide_to, FALSE) != 0;
}

static int win_delete_file_utf8_tolerant(const char *path)
{
	wchar_t wide[2048];
	if (!win_utf8_to_wide(path, wide, 2048))
		return 0;
	return win_delete_file_w_tolerant(wide);
}

static int win_remove_dir_utf8_tolerant(const char *path)
{
	wchar_t wide[2048];
	if (!win_utf8_to_wide(path, wide, 2048))
		return 0;
	return win_remove_dir_w_tolerant(wide);
}

static int win_count_arguments(const char *const *args)
{
	int count = 0;
	if (args != NULL) {
		while (args[count] != NULL)
			count++;
	}
	return count;
}

static int win_build_startup_transcript(const char *argv0,
										const char *const *arguments,
										int argument_count, char *out,
										size_t capacity)
{
	if (capacity == 0)
		return 0;
	out[0] = '\0';
	char argc_text[16];
	if (fun_error_is_error(fun_string_from_int((int64_t)(argument_count + 1),
											   10, argc_text, sizeof(argc_text))
							   .error))
		return 0;
	if (!test_process_append_text(out, capacity, "argc=") ||
		!test_process_append_text(out, capacity, argc_text) ||
		!test_process_append_text(out, capacity, "\n"))
		return 0;
	if (!test_process_append_text(out, capacity, "argv0=") ||
		!test_process_append_text(out, capacity, argv0) ||
		!test_process_append_text(out, capacity, "\n"))
		return 0;
	for (int i = 0; i < argument_count; i++) {
		if (!test_process_append_text(out, capacity, "arg=") ||
			!test_process_append_text(out, capacity, arguments[i]) ||
			!test_process_append_text(out, capacity, "\n"))
			return 0;
	}
	return 1;
}

static int win_run_startup_helper(const char *executable,
								  const char *expected_argv0,
								  const char *const *args,
								  int expected_argument_count)
{
	char out_buf[8192], err_buf[256];
	ProcessResult proc = { .stdout_data = out_buf,
						   .stdout_capacity = sizeof(out_buf),
						   .stderr_data = err_buf,
						   .stderr_capacity = sizeof(err_buf) };
	AsyncResult ar =
		fun_process_spawn(executable, (const char **)args, NULL, &proc);
	if (!fun_error_is_ok(ar.error) || ar.status != ASYNC_PENDING)
		return 0;
	fun_async_await(&ar, -1);
	int passed = 0;
	if (ar.status == ASYNC_COMPLETED && proc.exit_code == 0) {
		int total = win_count_arguments(args);
		int argument_count =
			expected_argument_count >= 0 ? expected_argument_count : total - 1;
		char expected[8192];
		if (total > 0 && argument_count >= 0 &&
			win_build_startup_transcript(expected_argv0, args + 1,
										 argument_count, expected,
										 sizeof(expected))) {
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

static int win_run_startup_corpus(const char *executable,
								  const char *expected_argv0)
{
	const char *args[] = { executable,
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
	return win_run_startup_helper(executable, expected_argv0, args, -1);
}

static int win_startup_argv_copied_space(const char *helper)
{
	char dir_path[1024];
	if (!win_build_temp_dir_path("fundamental startup probe ", dir_path,
								 sizeof(dir_path)))
		return 0;
	char target[1024];
	if (fun_error_is_error(fun_string_join(dir_path, "\\startup_argv_child.exe",
										   target, sizeof(target))
							   .error))
		return 0;
	if (!win_create_dir_utf8(dir_path))
		return 0;
	int passed = 0;
	if (win_copy_file_utf8(helper, target))
		passed = win_run_startup_corpus(target, target);
	if (!win_delete_file_utf8_tolerant(target))
		passed = 0;
	if (!win_remove_dir_utf8_tolerant(dir_path))
		passed = 0;
	return passed;
}

static int win_run_unquoted_child(const char *helper_path)
{
	wchar_t wide_helper[2048];
	if (!win_utf8_to_wide(helper_path, wide_helper, 2048))
		return 0;
	wchar_t cmdline[] = L"startup_argv_child.exe \"hello world\" \"\"";

	SECURITY_ATTRIBUTES sa = { 0 };
	sa.nLength = sizeof(sa);
	sa.bInheritHandle = TRUE;
	HANDLE read_end = NULL, write_end = NULL;
	if (!CreatePipe(&read_end, &write_end, &sa, 0))
		return 0;
	if (!SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0)) {
		CloseHandle(read_end);
		CloseHandle(write_end);
		return 0;
	}

	STARTUPINFOW si = { 0 };
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	si.hStdOutput = write_end;
	si.hStdError = write_end;

	PROCESS_INFORMATION pi = { 0 };
	if (!CreateProcessW(wide_helper, cmdline, NULL, NULL, TRUE, 0, NULL, NULL,
						&si, &pi)) {
		CloseHandle(read_end);
		CloseHandle(write_end);
		return 0;
	}
	CloseHandle(write_end);

	char captured[1024];
	DWORD total = 0;
	int read_ok = 1;
	for (;;) {
		if (total >= sizeof(captured)) {
			read_ok = 0;
			break;
		}
		DWORD got = 0;
		if (!ReadFile(read_end, captured + total,
					  (DWORD)(sizeof(captured) - total), &got, NULL)) {
			DWORD err = GetLastError();
			if (err != ERROR_BROKEN_PIPE)
				read_ok = 0;
			break;
		}
		if (got == 0)
			break;
		total += got;
	}
	CloseHandle(read_end);

	DWORD wait_result = WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD exit_code = 1;
	int exit_ok = wait_result == WAIT_OBJECT_0 &&
				  GetExitCodeProcess(pi.hProcess, &exit_code) && exit_code == 0;
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);

	const char *const unquoted_args[] = { "hello world", "", NULL };
	char expected[512];
	int passed = 0;
	if (read_ok && exit_ok &&
		win_build_startup_transcript("startup_argv_child.exe", unquoted_args, 2,
									 expected, sizeof(expected))) {
		size_t expected_length = (size_t)fun_string_length(expected);
		passed =
			total == expected_length &&
			fun_memory_compare(captured, expected, expected_length).value == 0;
	}
	return passed;
}

static int win_startup_unquoted_argv0(const char *helper)
{
	char dir_path[1024];
	if (!win_build_temp_dir_path("fundamental startup unq ", dir_path,
								 sizeof(dir_path)))
		return 0;
	char target[1024];
	if (fun_error_is_error(fun_string_join(dir_path, "\\startup_argv_child.exe",
										   target, sizeof(target))
							   .error))
		return 0;
	if (!win_create_dir_utf8(dir_path))
		return 0;
	int passed = 0;
	if (win_copy_file_utf8(helper, target))
		passed = win_run_unquoted_child(target);
	if (!win_delete_file_utf8_tolerant(target))
		passed = 0;
	if (!win_remove_dir_utf8_tolerant(dir_path))
		passed = 0;
	return passed;
}

static int win_startup_argv_cap(const char *helper)
{
	char storage[70][16];
	const char *args[72];
	args[0] = helper;
	for (int i = 0; i < 70; i++) {
		char number[16];
		if (fun_error_is_error(fun_string_from_int((int64_t)(i + 1), 10, number,
												   sizeof(number))
								   .error))
			return 0;
		if (fun_error_is_error(
				fun_string_join("arg", number, storage[i], sizeof(storage[i]))
					.error))
			return 0;
		args[i + 1] = storage[i];
	}
	args[71] = NULL;
	return win_run_startup_helper(helper, helper, args, 62);
}

int test_process_startup_argv_applies(void)
{
	return 1;
}

int test_process_startup_argv_check(void)
{
	char helper[1024];
	if (!win_process_sibling_path("startup_argv_child.exe", helper,
								  sizeof(helper)))
		return 0;
	if (!win_run_startup_corpus(helper, helper))
		return 0;
	if (!win_startup_argv_copied_space(helper))
		return 0;
	if (!win_startup_unquoted_argv0(helper))
		return 0;
	if (!win_startup_argv_cap(helper))
		return 0;
	return 1;
}
