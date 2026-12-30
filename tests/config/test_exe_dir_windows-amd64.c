/*
 * Executable-directory regression test - Windows AMD64.
 *
 * Verifies the UTF-8 executable-directory lookup and that {app}.ini beside an
 * executable in a short non-ASCII directory is loaded from a re-executed copy
 * of the test binary. The re-executed child exits before the env-fallback hook
 * and the suite banner run.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stddef.h>
#include <stdint.h>

#include "fundamental/async/async.h"
#include "fundamental/config/config.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../seam_path.h"
#include "platform_tests.h"

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

/* Internal to the config module; no public header exposes it. */
extern void fun_arch_set_envp(const char **envp);

#define EXE_DIR_CHILD_FLAG "--exe-dir-child"
#define EXE_DIR_APP_NAME "uapp"
#define EXE_DIR_INI_TEXT "greeting = hello\n"
/* UTF-8 bytes for "café-日本". */
#define EXE_DIR_NAME_UTF8 \
	"caf\xC3\xA9"         \
	"-\xE6\x97\xA5\xE6\x9C\xAC"
#define EXE_DIR_WIDE_CAPACITY 2048
#define EXE_DIR_CANARY_BYTE 0xA5u

static int win_oracle_executable_dir(char *out, size_t out_capacity)
{
	if (out == NULL || out_capacity == 0 || out_capacity > (size_t)0x7FFFFFFF)
		return 0;
	wchar_t wide[32768];
	DWORD capacity = (DWORD)(sizeof(wide) / sizeof(wide[0]));
	DWORD len = GetModuleFileNameW(NULL, wide, capacity);
	if (len == 0 || len >= capacity)
		return 0;

	int last_sep = -1;
	for (DWORD i = 0; i < len; i++) {
		if (wide[i] == L'\\' || wide[i] == L'/')
			last_sep = (int)i;
	}
	if (last_sep < 0) {
		wide[0] = L'.';
		wide[1] = L'\0';
	} else {
		wide[last_sep] = L'\0';
	}

	int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
	if (needed <= 0 || (size_t)needed > out_capacity)
		return 0;
	return WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)out_capacity,
							   NULL, NULL) > 0;
}

/*
 * Deletion right after a child exits can transiently fail while the image
 * tears down or an indexer/AV scan holds the copied exe. Retry transient
 * errors briefly; absent paths are already clean.
 */
#define WIN_CLEANUP_RETRY_ATTEMPTS 40
#define WIN_CLEANUP_RETRY_SLEEP_MS 25

static int win_cleanup_should_retry(DWORD err)
{
	return err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION ||
		   err == ERROR_LOCK_VIOLATION || err == ERROR_DIR_NOT_EMPTY;
}

static int win_delete_file_tolerant(const wchar_t *path)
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

static int win_remove_dir_tolerant(const wchar_t *path)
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

static int win_write_text_file(const wchar_t *path, const char *text)
{
	HANDLE handle = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
								FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE)
		return 0;
	DWORD len = (DWORD)fun_string_length(text);
	DWORD written = 0;
	int ok = WriteFile(handle, text, len, &written, NULL) && written == len;
	CloseHandle(handle);
	return ok;
}

static void run_exe_dir_child(int argc, char **argv)
{
	int passed = 0;
	int failed = 0;
	char oracle[CONFIG_PATH_MAX];
	int oracle_ok = win_oracle_executable_dir(oracle, sizeof(oracle));

	const char *empty_env[] = { NULL };
	fun_arch_set_envp(empty_env);
	Config config = { 0 };
	ErrorResult init_error = fun_async_await_result(
		fun_config_init(&config, EXE_DIR_APP_NAME, argc, (const char **)argv),
		-1);
	int init_ok = fun_error_is_ok(init_error);
	int greeting_ok = 0;
	int ini_path_ok = 0;
	if (init_ok) {
		StringResult greeting = fun_config_get_string(&config, "greeting");
		greeting_ok = fun_error_is_ok(greeting.error) &&
					  greeting.value != NULL &&
					  fun_string_compare(greeting.value, "hello") == 0;
		ini_path_ok =
			config.ini_path_valid && oracle_ok &&
			fun_string_index_of(config.ini_path_buf, oracle, 0) >= 0 &&
			fun_string_index_of(config.ini_path_buf, "uapp.ini", 0) >= 0;
		fun_config_destroy(&config);
	}
	fun_test_platform_report("test_exe_dir_child_ini_loaded",
							 init_ok && greeting_ok, &passed, &failed);
	fun_test_platform_report("test_exe_dir_child_ini_path", ini_path_ok,
							 &passed, &failed);

	char actual[CONFIG_PATH_MAX];
	int dir_ok = oracle_ok &&
				 fun_platform_get_executable_dir(actual, sizeof(actual)) == 0 &&
				 fun_string_compare(actual, oracle) == 0;
	fun_test_platform_report("test_exe_dir_child_lookup_utf8", dir_ok, &passed,
							 &failed);

	int too_small_ok = 0;
	int exact_fit_ok = 0;
	if (oracle_ok) {
		uint64_t pattern =
			(uint64_t)EXE_DIR_CANARY_BYTE * 0x0101010101010101ULL;
		MemoryResult canary_mem = fun_memory_allocate(CONFIG_PATH_MAX);
		MemoryResult unchanged_mem = fun_memory_allocate(CONFIG_PATH_MAX);
		int alloc_ok =
			fun_error_is_ok(canary_mem.error) && canary_mem.value != NULL &&
			fun_error_is_ok(unchanged_mem.error) && unchanged_mem.value != NULL;
		if (alloc_ok) {
			int fill_ok =
				fun_error_is_ok(
					fun_memory_fill(canary_mem.value, CONFIG_PATH_MAX, pattern)
						.error) &&
				fun_error_is_ok(fun_memory_fill(unchanged_mem.value,
												CONFIG_PATH_MAX, pattern)
									.error);
			if (fill_ok) {
				size_t path_len = (size_t)fun_string_length(oracle);
				too_small_ok =
					fun_platform_get_executable_dir((char *)canary_mem.value,
													path_len) == -1 &&
					fun_memory_compare(canary_mem.value, unchanged_mem.value,
									   CONFIG_PATH_MAX)
							.value == 0;
			}
		}
		if (canary_mem.value != NULL)
			(void)fun_memory_free(&canary_mem.value);
		if (unchanged_mem.value != NULL)
			(void)fun_memory_free(&unchanged_mem.value);
		size_t path_len = (size_t)fun_string_length(oracle);
		char exact_out[CONFIG_PATH_MAX];
		exact_fit_ok =
			fun_platform_get_executable_dir(exact_out, path_len + 1) == 0 &&
			fun_string_compare(exact_out, oracle) == 0;
	}
	fun_test_platform_report("test_exe_dir_child_too_small", too_small_ok,
							 &passed, &failed);
	fun_test_platform_report("test_exe_dir_child_exact_fit", exact_fit_ok,
							 &passed, &failed);

	char invalid_out[CONFIG_PATH_MAX];
	int invalid_ok =
		fun_platform_get_executable_dir(NULL, sizeof(invalid_out)) == -1 &&
		fun_platform_get_executable_dir(invalid_out, 0) == -1 &&
		fun_platform_get_executable_dir(invalid_out, 1) == -1 &&
		fun_platform_get_executable_dir(invalid_out, (size_t)0x7FFFFFFF + 1) ==
			-1;
	fun_test_platform_report("test_exe_dir_child_invalid_args", invalid_ok,
							 &passed, &failed);

	fun_console_flush();
	ExitProcess((UINT)(failed > 0 ? 1 : 0));
}

static int run_parent_exe_dir_child_scenario(void)
{
	char temp_root[MAX_PATH * 3 + 1];
	if (!test_seam_get_temp_path_utf8(temp_root, sizeof(temp_root)))
		return 0;
	char pid_text[32];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error))
		return 0;
	char dir_name[128];
	if (fun_error_is_error(fun_string_join(EXE_DIR_NAME_UTF8, pid_text,
										   dir_name, sizeof(dir_name))
							   .error))
		return 0;
	char dir_path[CONFIG_PATH_MAX];
	if (fun_error_is_error(
			fun_string_join(temp_root, dir_name, dir_path, sizeof(dir_path))
				.error))
		return 0;

	size_t dir_len = (size_t)fun_string_length(dir_path);
	size_t ini_name_len = (size_t)fun_string_length("uapp.ini");
	size_t exe_name_len = (size_t)fun_string_length("cfgtest.exe");
	if (dir_len + 1 + ini_name_len >= CONFIG_INI_PATH_MAX ||
		dir_len + 1 + ini_name_len >= CONFIG_PATH_MAX ||
		dir_len + 1 + exe_name_len >= CONFIG_INI_PATH_MAX)
		return 0;

	char exe_path[CONFIG_PATH_MAX];
	char ini_path[CONFIG_PATH_MAX];
	if (fun_error_is_error(fun_string_join(dir_path, "\\cfgtest.exe", exe_path,
										   sizeof(exe_path))
							   .error) ||
		fun_error_is_error(
			fun_string_join(dir_path, "\\uapp.ini", ini_path, sizeof(ini_path))
				.error))
		return 0;

	wchar_t dir_wide[CONFIG_PATH_MAX];
	wchar_t exe_wide[CONFIG_PATH_MAX];
	wchar_t ini_wide[CONFIG_PATH_MAX];
	if (!test_seam_utf8_to_wide(dir_path, dir_wide, CONFIG_PATH_MAX) ||
		!test_seam_utf8_to_wide(exe_path, exe_wide, CONFIG_PATH_MAX) ||
		!test_seam_utf8_to_wide(ini_path, ini_wide, CONFIG_PATH_MAX))
		return 0;
	wchar_t self_wide[EXE_DIR_WIDE_CAPACITY];
	DWORD self_len = GetModuleFileNameW(NULL, self_wide, EXE_DIR_WIDE_CAPACITY);
	if (self_len == 0 || self_len >= EXE_DIR_WIDE_CAPACITY)
		return 0;
	if (!CreateDirectoryW(dir_wide, NULL))
		return 0;

	int ok = 1;
	if (!CopyFileW(self_wide, exe_wide, FALSE))
		ok = 0;
	if (ok && !win_write_text_file(ini_wide, EXE_DIR_INI_TEXT))
		ok = 0;

	char cmdline_utf8[EXE_DIR_WIDE_CAPACITY];
	if (ok) {
		StringTemplateParam params[] = { { "exe",
										   { .stringValue = exe_path } } };
		if (fun_error_is_error(fun_string_template("\"${exe}\" --exe-dir-child",
												   params, 1, cmdline_utf8,
												   sizeof(cmdline_utf8))
								   .error))
			ok = 0;
	}
	wchar_t cmdline_wide[EXE_DIR_WIDE_CAPACITY];
	if (ok && !test_seam_utf8_to_wide(cmdline_utf8, cmdline_wide,
									  EXE_DIR_WIDE_CAPACITY))
		ok = 0;

	if (ok) {
		STARTUPINFOW si = { 0 };
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi = { 0 };
		if (!CreateProcessW(exe_wide, cmdline_wide, NULL, NULL, FALSE, 0, NULL,
							NULL, &si, &pi)) {
			ok = 0;
		} else {
			DWORD wait_result = WaitForSingleObject(pi.hProcess, 60000);
			DWORD exit_code = 1;
			if (wait_result != WAIT_OBJECT_0 ||
				!GetExitCodeProcess(pi.hProcess, &exit_code) ||
				exit_code != 0) {
				if (wait_result == WAIT_TIMEOUT)
					TerminateProcess(pi.hProcess, 1);
				ok = 0;
			}
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
		}
	}

	if (!win_delete_file_tolerant(exe_wide))
		ok = 0;
	if (!win_delete_file_tolerant(ini_wide))
		ok = 0;
	if (!win_remove_dir_tolerant(dir_wide))
		ok = 0;
	return ok;
}

void fun_test_executable_dir_run(int argc, char **argv, int *passed,
								 int *failed)
{
	if (argc >= 2 && argv[1] != NULL &&
		fun_string_compare(argv[1], EXE_DIR_CHILD_FLAG) == 0)
		run_exe_dir_child(argc, argv);

	char oracle[CONFIG_PATH_MAX];
	int oracle_ok = win_oracle_executable_dir(oracle, sizeof(oracle));
	char actual[CONFIG_PATH_MAX];
	int parent_ok = oracle_ok &&
					fun_platform_get_executable_dir(actual, sizeof(actual)) ==
						0 &&
					fun_string_compare(actual, oracle) == 0;
	fun_test_platform_report("test_exe_dir_parent_oracle", parent_ok, passed,
							 failed);

	int child_ok = run_parent_exe_dir_child_scenario();
	fun_test_platform_report("test_exe_dir_non_ascii_child", child_ok, passed,
							 failed);
}
