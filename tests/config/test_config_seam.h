#ifndef TESTS_CONFIG_SEAM_H
#define TESTS_CONFIG_SEAM_H

#include <stddef.h>

/*
 * Platform seam hooks for the shared config suite cases: executable-directory
 * lookup and fixture deletion. Implemented once per platform by
 * test_config_seam_<platform>-amd64.c.
 */
int test_config_get_executable_dir(char *out_dir, size_t buf_size);
int test_config_remove_file(const char *path);
int test_config_delete_open_effective(void);

#endif /* TESTS_CONFIG_SEAM_H */
