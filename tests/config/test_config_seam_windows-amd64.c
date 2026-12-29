/* Config shared-case seam - Windows AMD64. */
#include "test_config_seam.h"

#include "../seam_path.h"

#include <windows.h>

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

int test_config_get_executable_dir(char *out_dir, size_t buf_size)
{
	return fun_platform_get_executable_dir(out_dir, buf_size);
}

int test_config_remove_file(const char *path)
{
	return test_seam_delete_file_utf8(path) ? 0 : -1;
}

int test_config_delete_open_effective(void)
{
	static int cached = -1;
	static unsigned long probe_counter;
	if (cached >= 0)
		return cached;

	char temp[1024];
	if (!test_seam_get_temp_path_utf8(temp, sizeof(temp))) {
		cached = 1;
		return cached;
	}
	probe_counter++;
	char pid_text[32];
	char counter_text[32];
	char name[128];
	char path[1200];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error) ||
		fun_error_is_error(fun_string_from_int((int64_t)probe_counter, 10,
											   counter_text,
											   sizeof(counter_text))
							   .error) ||
		fun_error_is_error(
			fun_string_join("fun_cfg_delprobe_", pid_text, name, sizeof(name))
				.error) ||
		fun_error_is_error(
			fun_string_join(name, "_", name, sizeof(name)).error) ||
		fun_error_is_error(
			fun_string_join(name, counter_text, name, sizeof(name)).error) ||
		fun_error_is_error(
			fun_string_join(name, ".tmp", name, sizeof(name)).error) ||
		fun_error_is_error(
			fun_string_join(temp, name, path, sizeof(path)).error)) {
		cached = 1;
		return cached;
	}
	wchar_t wide[1200];
	if (!test_seam_utf8_to_wide(path, wide, 1200)) {
		cached = 1;
		return cached;
	}
	HANDLE create =
		CreateFileW(wide, GENERIC_WRITE,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (create == INVALID_HANDLE_VALUE) {
		cached = 1;
		return cached;
	}
	CloseHandle(create);
	HANDLE open =
		CreateFileW(wide, GENERIC_READ,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	int effective = 0;
	if (open != INVALID_HANDLE_VALUE) {
		BOOL deleted = DeleteFileW(wide);
		DWORD attrs = GetFileAttributesW(wide);
		DWORD attrs_error = GetLastError();
		effective = deleted && attrs == INVALID_FILE_ATTRIBUTES &&
					(attrs_error == ERROR_FILE_NOT_FOUND ||
					 attrs_error == ERROR_PATH_NOT_FOUND);
		CloseHandle(open);
	}
	if (GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES)
		(void)DeleteFileW(wide);
	cached = effective ? 1 : 0;
	return cached;
}
