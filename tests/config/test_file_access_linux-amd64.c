/*
 * INI file-access hardening tests - Linux AMD64.
 *
 * Verifies that the config file helpers only touch regular files and never
 * follow a symbolic link: a link, directory or FIFO under the executable
 * directory must not be readable through the config API, must not block,
 * and must never become a write target. Also covers the directory path from
 * issue #12 (size query on a directory must fail as WRITE_FAILED, not
 * BUFFER_TOO_SMALL).
 */

#include <fcntl.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "fundamental/config/config.h"
#include "fundamental/console/console.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
int fun_platform_read_text_file(const char *path, char *buffer, size_t max_size,
								size_t *out_bytes_read);
int fun_platform_get_file_size(const char *path, size_t *out_size);
int fun_platform_write_text_file(const char *path, const char *data,
								 size_t len);

#define PATH_BUFFER 512

static int create_file(const char *path, const char *text)
{
	int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0600);
	size_t len = strlen(text);
	ssize_t written;

	if (fd < 0)
		return -1;
	written = write(fd, text, len);
	close(fd);
	return written == (ssize_t)len ? 0 : -1;
}

static void join_path(char *out, size_t out_size, const char *dir,
					  const char *name)
{
	size_t i = 0;

	while (dir[i] && i + 1 < out_size) {
		out[i] = dir[i];
		i++;
	}
	if (i + 1 < out_size)
		out[i++] = '/';
	while (*name && i + 1 < out_size)
		out[i++] = *name++;
	out[i] = '\0';
}

void fun_test_file_access_run(int *passed, int *failed)
{
	char dir[] = "/tmp/fun_file_access_XXXXXX";
	char file_path[PATH_BUFFER];
	char link_path[PATH_BUFFER];
	char subdir_path[PATH_BUFFER];
	char fifo_path[PATH_BUFFER];
	char buffer[64];
	size_t bytes = 0;
	size_t size = 0;
	int ok;
	boolResult set;

	if (!mkdtemp(dir)) {
		fun_test_platform_report("test_file_access_setup", 0, passed, failed);
		return;
	}

	join_path(file_path, sizeof(file_path), dir, "regular.ini");
	join_path(link_path, sizeof(link_path), dir, "linked.ini");
	join_path(subdir_path, sizeof(subdir_path), dir, "subdir");
	join_path(fifo_path, sizeof(fifo_path), dir, "pipe.ini");

	ok = create_file(file_path, "regular\n") == 0;
	if (ok)
		ok = symlink(file_path, link_path) == 0;
	if (ok)
		ok = mkdir(subdir_path, 0700) == 0;
	if (ok)
		ok = mkfifo(fifo_path, 0600) == 0;
	fun_test_platform_report("test_file_access_setup", ok, passed, failed);
	if (!ok)
		return;

	/* Regular file still works through all three helpers. */
	ok = fun_platform_read_text_file(file_path, buffer, sizeof(buffer) - 1,
									 &bytes) == 0 &&
		 bytes == 8 && strcmp(buffer, "regular\n") == 0;
	fun_test_platform_report("test_file_access_regular_read", ok, passed,
							 failed);

	ok = fun_platform_get_file_size(file_path, &size) == 0 && size == 8;
	fun_test_platform_report("test_file_access_regular_size", ok, passed,
							 failed);

	/* Symlink: read and size refuse, write does not touch the target. */
	ok = fun_platform_read_text_file(link_path, buffer, sizeof(buffer) - 1,
									 &bytes) != 0;
	fun_test_platform_report("test_file_access_symlink_read_refused", ok,
							 passed, failed);

	ok = fun_platform_get_file_size(link_path, &size) != 0;
	fun_test_platform_report("test_file_access_symlink_size_refused", ok,
							 passed, failed);

	ok = fun_platform_write_text_file(link_path, "hacked\n", 7) != 0 &&
		 fun_platform_read_text_file(file_path, buffer, sizeof(buffer) - 1,
									 &bytes) == 0 &&
		 strcmp(buffer, "regular\n") == 0;
	fun_test_platform_report("test_file_access_symlink_write_refused", ok,
							 passed, failed);

	/* Directory: never read, never sized. */
	ok = fun_platform_read_text_file(subdir_path, buffer, sizeof(buffer) - 1,
									 &bytes) != 0;
	fun_test_platform_report("test_file_access_directory_read_refused", ok,
							 passed, failed);

	ok = fun_platform_get_file_size(subdir_path, &size) != 0;
	fun_test_platform_report("test_file_access_directory_size_refused", ok,
							 passed, failed);

	/* FIFO: must return immediately instead of blocking. */
	ok = fun_platform_read_text_file(fifo_path, buffer, sizeof(buffer) - 1,
									 &bytes) != 0;
	fun_test_platform_report("test_file_access_fifo_read_refused", ok, passed,
							 failed);

	ok = fun_platform_get_file_size(fifo_path, &size) != 0;
	fun_test_platform_report("test_file_access_fifo_size_refused", ok, passed,
							 failed);

	/* Issue #12: a directory as the write target reports WRITE_FAILED. */
	{
		Config config = { 0 };
		size_t dir_len = strlen(subdir_path);

		memcpy(config.ini_path_buf, subdir_path, dir_len + 1);
		config.ini_path_valid = true;
		set = fun_config_set_ini(&config, "k", "v");
		fun_test_platform_report(
			"test_file_access_directory_write_reports_write_failed",
			set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED, passed,
			failed);
	}

	/* Cleanup; ignore failures, the assertions above are what matter. */
	unlink(link_path);
	unlink(fifo_path);
	unlink(file_path);
	rmdir(subdir_path);
	rmdir(dir);
}