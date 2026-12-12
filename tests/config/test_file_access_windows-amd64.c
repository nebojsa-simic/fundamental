/*
 * INI file-access hardening tests - Windows AMD64.
 *
 * Windows refuses symbolic links without privilege, so there is no
 * automated link case here: the security property is that every config
 * handle is opened with FILE_FLAG_OPEN_REPARSE_POINT and checked. What this
 * unit does cover is the regression risk of that flag: normal regular-file
 * reads, size queries and writes must still work through the config
 * helpers.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stddef.h>
#include <string.h>

#include "fundamental/console/console.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
int fun_platform_read_text_file(const char *path, char *buffer, size_t max_size,
								size_t *out_bytes_read);
int fun_platform_get_file_size(const char *path, size_t *out_size);
int fun_platform_write_text_file(const char *path, const char *data,
								 size_t len);

static int create_file(const char *path, const char *text)
{
	HANDLE handle = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
								FILE_ATTRIBUTE_NORMAL, NULL);
	DWORD written = 0;
	DWORD len = (DWORD)strlen(text);
	BOOL ok;

	if (handle == INVALID_HANDLE_VALUE)
		return -1;
	ok = WriteFile(handle, text, len, &written, NULL);
	CloseHandle(handle);
	return (ok && written == len) ? 0 : -1;
}

void fun_test_file_access_run(int *passed, int *failed)
{
	char dir[MAX_PATH];
	char path[MAX_PATH];
	char buffer[64];
	size_t bytes = 0;
	size_t size = 0;
	size_t dir_len;
	int ok;

	if (GetTempPathA((DWORD)sizeof(dir), dir) == 0) {
		fun_test_platform_report("test_file_access_setup", 0, passed, failed);
		return;
	}

	dir_len = strlen(dir);
	(void)memcpy(path, dir, dir_len);
	(void)strcpy(path + dir_len, "fun_cfg_access_test.ini");

	ok = create_file(path, "first\n") == 0;
	fun_test_platform_report("test_file_access_setup", ok, passed, failed);
	if (!ok)
		return;

	ok = fun_platform_get_file_size(path, &size) == 0 && size == 6;
	fun_test_platform_report("test_file_access_regular_size", ok, passed,
							 failed);

	ok = fun_platform_read_text_file(path, buffer, sizeof(buffer) - 1,
									 &bytes) == 0 &&
		 bytes == 6 && strcmp(buffer, "first\n") == 0;
	fun_test_platform_report("test_file_access_regular_read", ok, passed,
							 failed);

	ok = fun_platform_write_text_file(path, "second\n", 7) == 0 &&
		 fun_platform_read_text_file(path, buffer, sizeof(buffer) - 1,
									 &bytes) == 0 &&
		 bytes == 7 && strcmp(buffer, "second\n") == 0;
	fun_test_platform_report("test_file_access_regular_write", ok, passed,
							 failed);

	DeleteFileA(path);

	ok = fun_platform_read_text_file(path, buffer, sizeof(buffer) - 1,
									 &bytes) != 0 &&
		 fun_platform_get_file_size(path, &size) != 0;
	fun_test_platform_report("test_file_access_missing_refused", ok, passed,
							 failed);
}