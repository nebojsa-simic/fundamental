/* Error taxonomy suite platform fixtures - Windows AMD64. */
#include "test_error_seam.h"

#include <windows.h>

void test_error_remove_if_present(const char *path)
{
	(void)SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
	(void)DeleteFileA(path);
}

bool test_error_create_file(const char *path, const char *data, size_t size)
{
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							  FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	DWORD written = 0;
	bool ok = size == 0 ||
			  (WriteFile(file, data, (DWORD)size, &written, NULL) &&
			   written == (DWORD)size);
	CloseHandle(file);
	return ok;
}

bool test_error_create_unreadable_file(const char *path, const char *data,
									   size_t size)
{
	if (!test_error_create_file(path, data, size))
		return false;
	(void)SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY);
	return true;
}
