/*
 * Test-only file fixtures - Linux AMD64.
 *
 * Lives directly under tests/ (test scaffolding, not vendored into the
 * library) and is compiled only by the build scripts of the suites that need
 * it. The portable interface is tests/file_fixture.h; shared test code
 * contains no platform guard, no file-descriptor type and no create or delete
 * call.
 */

/* open()/unlink() are POSIX; the suite build scripts pass no feature macro. */
#define _POSIX_C_SOURCE 200809L

#include "file_fixture.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

bool test_fixture_create(const char *path)
{
	int descriptor = open(path, O_RDWR | O_CREAT, 0600);
	if (descriptor < 0)
		return false;
	close(descriptor);
	return true;
}

bool test_fixture_remove(const char *path)
{
	if (unlink(path) == 0)
		return true;
	return errno == ENOENT;
}