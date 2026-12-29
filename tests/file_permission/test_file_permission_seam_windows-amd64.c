/* File permission test seam - Windows AMD64. */
#include "test_file_permission_seam.h"

#include <windows.h>

bool test_permission_create_file(const char *path, uint32_t mode)
{
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							  FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	if (mode == 0 || mode == 0444) {
		if (!SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY))
			return false;
	}
	return true;
}

void test_permission_delete_file(const char *path)
{
	(void)SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
	(void)DeleteFileA(path);
}

bool test_permission_can_read(const char *path)
{
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
							  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	return true;
}

bool test_permission_can_write(const char *path)
{
	DWORD attributes = GetFileAttributesA(path);
	if (attributes == INVALID_FILE_ATTRIBUTES)
		return false;
	return (attributes & FILE_ATTRIBUTE_READONLY) == 0;
}
