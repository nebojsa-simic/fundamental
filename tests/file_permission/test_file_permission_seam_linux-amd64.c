/* File permission test seam - Linux AMD64. */
#include "test_file_permission_seam.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

bool test_permission_create_file(const char *path, uint32_t mode)
{
	int descriptor = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (descriptor < 0)
		return false;
	close(descriptor);
	return chmod(path, (mode_t)mode) == 0;
}

void test_permission_delete_file(const char *path)
{
	(void)chmod(path, 0666);
	(void)unlink(path);
}

bool test_permission_can_read(const char *path)
{
	return access(path, R_OK) == 0;
}

bool test_permission_can_write(const char *path)
{
	return access(path, W_OK) == 0;
}
