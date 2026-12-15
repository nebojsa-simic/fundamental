/*
 * Test-only file fixtures - Windows AMD64.
 *
 * Lives directly under tests/ (test scaffolding, not vendored into the
 * library) and is compiled only by the build scripts of the suites that need
 * it. The portable interface is tests/file_fixture.h; shared test code
 * contains no platform guard, no file-descriptor type and no create or delete
 * call.
 */

#include "file_fixture.h"

#include <windows.h>

bool test_fixture_create(const char *path)
{
	HANDLE file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE,
							  FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
							  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	return true;
}

bool test_fixture_remove(const char *path)
{
	if (DeleteFileA(path))
		return true;
	return GetLastError() == ERROR_FILE_NOT_FOUND;
}