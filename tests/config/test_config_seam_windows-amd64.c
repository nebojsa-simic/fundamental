/* Config shared-case seam - Windows AMD64. */
#include "test_config_seam.h"

#include "../seam_path.h"

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

int test_config_get_executable_dir(char *out_dir, size_t buf_size)
{
	return fun_platform_get_executable_dir(out_dir, buf_size);
}

int test_config_remove_file(const char *path)
{
	return test_seam_delete_file_utf8(path) ? 0 : -1;
}
