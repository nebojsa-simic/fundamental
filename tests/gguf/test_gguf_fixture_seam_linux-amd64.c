/* GGUF fixture seam - Linux AMD64. */
#include "test_gguf_fixture_seam.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

bool test_gguf_write_fixture(const char *path, const uint8_t *data,
							 size_t length)
{
	(void)unlink(path);
	int descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (descriptor < 0)
		return false;
	size_t written = 0;
	bool ok = true;
	while (written < length) {
		ssize_t count = write(descriptor, data + written, length - written);
		if (count <= 0) {
			ok = false;
			break;
		}
		written += (size_t)count;
	}
	close(descriptor);
	if (!ok)
		(void)unlink(path);
	return ok;
}

void test_gguf_remove_fixture(const char *path)
{
	(void)unlink(path);
}
