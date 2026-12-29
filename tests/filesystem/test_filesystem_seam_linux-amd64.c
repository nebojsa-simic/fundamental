/* Filesystem test seam - Linux AMD64. */
#include "test_filesystem_seam.h"

#include <fcntl.h>
#include <unistd.h>

bool test_filesystem_write_fixture(const char *path, const char *data,
								   size_t size)
{
	int descriptor = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (descriptor < 0)
		return false;

	size_t written = 0;
	bool ok = true;
	while (written < size) {
		ssize_t count = write(descriptor, data + written, size - written);
		if (count <= 0) {
			ok = false;
			break;
		}
		written += (size_t)count;
	}
	close(descriptor);
	return ok;
}

void test_filesystem_remove_fixture(const char *path)
{
	(void)unlink(path);
}
