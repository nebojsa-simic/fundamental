/* Config shared-case seam - Linux AMD64. */
#include "test_config_seam.h"

#include <unistd.h>

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

int test_config_get_executable_dir(char *out_dir, size_t buf_size)
{
	return fun_platform_get_executable_dir(out_dir, buf_size);
}

int test_config_remove_file(const char *path)
{
	return unlink(path) == 0 ? 0 : -1;
}

int test_config_delete_open_effective(void)
{
	return 1;
}
