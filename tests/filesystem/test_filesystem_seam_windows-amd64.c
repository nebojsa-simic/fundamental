/* Filesystem test seam - Windows AMD64. */
#include "test_filesystem_seam.h"

#include <windows.h>

bool test_filesystem_write_fixture(const char *path, const char *data,
								   size_t size)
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

void test_filesystem_remove_fixture(const char *path)
{
	(void)DeleteFileA(path);
}
