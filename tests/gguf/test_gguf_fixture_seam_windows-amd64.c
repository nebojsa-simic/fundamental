/* GGUF fixture seam - Windows AMD64. */
#include "test_gguf_fixture_seam.h"

#include <windows.h>

bool test_gguf_write_fixture(const char *path, const uint8_t *data,
							 size_t length)
{
	(void)DeleteFileA(path);
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
							  FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	bool ok = length == 0 ||
			  (WriteFile(file, data, (DWORD)length, &written, NULL) &&
			   written == (DWORD)length);
	CloseHandle(file);
	if (!ok)
		(void)DeleteFileA(path);
	return ok;
}

void test_gguf_remove_fixture(const char *path)
{
	(void)DeleteFileA(path);
}
