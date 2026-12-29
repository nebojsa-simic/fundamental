/* Error taxonomy suite platform fixtures - Linux AMD64. */
#include "test_error_seam.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static bool create_with_mode(const char *path, const char *data, size_t size,
							 mode_t mode)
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
	if (ok && mode != 0600)
		ok = chmod(path, mode) == 0;
	return ok;
}

void test_error_remove_if_present(const char *path)
{
	(void)chmod(path, 0666);
	(void)unlink(path);
}

bool test_error_create_file(const char *path, const char *data, size_t size)
{
	return create_with_mode(path, data, size, 0600);
}

bool test_error_create_unreadable_file(const char *path, const char *data,
									   size_t size)
{
	return create_with_mode(path, data, size, 0000);
}
