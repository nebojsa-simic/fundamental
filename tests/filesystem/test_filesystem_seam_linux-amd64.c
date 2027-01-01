/* Filesystem test seam - Linux AMD64. */
#include "test_filesystem_seam.h"

#include "fundamental/string/string.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef FUNDAMENTAL_TEST_FILE_CREATE_SEAMS
#include "file_create_test_hooks.h"
#endif

#define SEAM_CAPACITY 1024

extern const char **fun_arch_get_envp(void);
extern int fun_platform_file_create(const char *path);

static unsigned long g_fixture_counter;
static int g_posix_probe_state = -1;

bool test_filesystem_seam_windows_grammar(void)
{
	return false;
}

static bool seam_copy(const char *source, char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	if (source == NULL) {
		out[0] = '\0';
		return true;
	}
	return fun_error_is_ok(fun_string_copy(source, out, out_size).error);
}

static bool seam_join(const char *left, const char *right, char *out,
					  size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	return fun_error_is_ok(fun_string_join(left, right, out, out_size).error);
}

static bool seam_temp_root(char *out, size_t out_size)
{
	const char *value = NULL;
	const char **envp = fun_arch_get_envp();
	if (envp != NULL) {
		for (size_t i = 0; envp[i] != NULL; i++) {
			if (fun_string_index_of(envp[i], "TMPDIR=", 0) == 0) {
				size_t len = (size_t)fun_string_length(envp[i]);
				if (len > 7 && envp[i][7] != '\0')
					value = envp[i] + 7;
				break;
			}
		}
	}
	if (value == NULL)
		value = "/tmp";
	if (!seam_copy(value, out, out_size))
		return false;
	size_t len = (size_t)fun_string_length(out);
	while (len > 0 && out[len - 1] == '/')
		len--;
	out[len] = '\0';
	return out[0] != '\0';
}

static bool seam_unique_component(char *out, size_t out_size)
{
	g_fixture_counter++;
	char pid_text[32];
	char counter_text[64];
	char part[128];
	if (fun_error_is_error(fun_string_from_int((int64_t)getpid(), 10, pid_text,
											   sizeof(pid_text))
							   .error) ||
		fun_error_is_error(fun_string_from_int((int64_t)g_fixture_counter, 10,
											   counter_text,
											   sizeof(counter_text))
							   .error) ||
		!seam_join("fun_fs_", pid_text, part, sizeof(part)) ||
		!seam_join(part, "_", part, sizeof(part)) ||
		!seam_join(part, counter_text, out, out_size))
		return false;
	return true;
}

static bool seam_append_normalized(const char *base, const char *suffix,
								   char *out, size_t out_size)
{
	char normalized[SEAM_CAPACITY];
	normalized[0] = '\0';
	if (suffix != NULL) {
		size_t i = 0;
		while (suffix[i] != '\0') {
			if (i + 1 >= sizeof(normalized))
				return false;
			char c = suffix[i];
			if (c == '/' || c == '\\')
				c = '/';
			normalized[i] = c;
			i++;
		}
		normalized[i] = '\0';
	}
	char combined[SEAM_CAPACITY];
	if (!seam_copy(base, combined, sizeof(combined)))
		return false;
	if (normalized[0] != '\0') {
		size_t len = (size_t)fun_string_length(combined);
		if (len == 0 || combined[len - 1] != '/') {
			if (!seam_join(combined, "/", combined, sizeof(combined)))
				return false;
		}
		if (!seam_join(combined, normalized, combined, sizeof(combined)))
			return false;
	}
	return seam_copy(combined, out, out_size);
}

static bool seam_build_posix_double_slash(const char *suffix, char *out,
										  size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	out[0] = '\0';

	char temp[SEAM_CAPACITY];
	if (!seam_temp_root(temp, sizeof(temp)))
		return false;
	size_t temp_len = (size_t)fun_string_length(temp);
	size_t start = 0;
	while (start < temp_len && temp[start] == '/')
		start++;
	char relative_root[SEAM_CAPACITY];
	if (start == temp_len) {
		if (!seam_join("//", "", relative_root, sizeof(relative_root)))
			return false;
	} else {
		if (fun_error_is_error(fun_string_substring(
								   temp, start, temp_len - start,
								   relative_root + 2, sizeof(relative_root) - 2)
								   .error))
			return false;
		relative_root[0] = '/';
		relative_root[1] = '/';
	}

	char component[128];
	if (!seam_unique_component(component, sizeof(component)))
		return false;
	char base[SEAM_CAPACITY];
	if (!seam_join(relative_root, "/", base, sizeof(base)) ||
		!seam_join(base, component, base, sizeof(base)))
		return false;
	return seam_append_normalized(base, suffix, out, out_size);
}

bool test_filesystem_seam_fixture_path(TestFilesystemFixtureKind kind,
									   const char *suffix, char *out,
									   size_t out_size)
{
	if (kind != TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH)
		return false;
	return seam_build_posix_double_slash(suffix, out, out_size);
}

bool test_filesystem_seam_root_fixture_path(TestFilesystemFixtureKind kind,
											const char *suffix, char *out,
											size_t out_size)
{
	(void)kind;
	(void)suffix;
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	return false;
}

bool test_filesystem_seam_append(const char *base, const char *suffix,
								 char *out, size_t out_size)
{
	return seam_append_normalized(base, suffix, out, out_size);
}

bool test_filesystem_seam_expected_root(TestFilesystemFixtureKind kind,
										char *out, size_t out_size)
{
	(void)kind;
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	return false;
}

bool test_filesystem_seam_root_with_separator(TestFilesystemFixtureKind kind,
											  char *out, size_t out_size)
{
	(void)kind;
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	return false;
}

static bool seam_native_probe_posix(const char *path)
{
	if (mkdir(path, 0700) != 0)
		return false;
	bool ok = false;
	DIR *dir = opendir(path);
	if (dir != NULL) {
		ok = true;
		while (readdir(dir) != NULL) {
		}
		closedir(dir);
	}
	if (rmdir(path) != 0)
		ok = false;
	return ok;
}

bool test_filesystem_seam_fixture_available(TestFilesystemFixtureKind kind)
{
	if (kind != TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH)
		return false;
	if (g_posix_probe_state >= 0)
		return g_posix_probe_state != 0;
	char path[SEAM_CAPACITY];
	bool ok = seam_build_posix_double_slash("", path, sizeof(path)) &&
			  seam_native_probe_posix(path);
	g_posix_probe_state = ok ? 1 : 0;
	return ok;
}

bool test_filesystem_seam_root_available(TestFilesystemFixtureKind kind)
{
	(void)kind;
	return false;
}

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

bool test_filesystem_seam_native_exists(const char *path)
{
	return access(path, F_OK) == 0;
}

bool test_filesystem_seam_native_remove_dir(const char *path)
{
	return rmdir(path) == 0;
}

bool test_filesystem_seam_file_mode_supported(void)
{
	return true;
}

bool test_filesystem_seam_set_umask(unsigned int mask, unsigned int *previous)
{
	mode_t old_mask = umask((mode_t)mask);
	if (previous != NULL)
		*previous = (unsigned int)old_mask;
	return true;
}

bool test_filesystem_seam_file_mode(const char *path, unsigned int *mode)
{
	if (path == NULL || mode == NULL)
		return false;
	struct stat info;
	if (stat(path, &info) != 0)
		return false;
	*mode = (unsigned int)(info.st_mode & 0777);
	return true;
}

bool test_filesystem_seam_platform_file_create_null_supported(void)
{
	return true;
}

bool test_filesystem_seam_platform_file_create_null_rejected(void)
{
	return fun_platform_file_create(NULL) == -1;
}

bool test_filesystem_seam_platform_file_create_close_failure_supported(void)
{
#ifdef FUNDAMENTAL_TEST_FILE_CREATE_SEAMS
	return true;
#else
	return false;
#endif
}

bool test_filesystem_seam_set_platform_file_create_close_failure(bool enabled)
{
#ifdef FUNDAMENTAL_TEST_FILE_CREATE_SEAMS
	fun_test_file_create_set_close_failure(enabled ? 1 : 0);
	return true;
#else
	(void)enabled;
	return false;
#endif
}

bool test_filesystem_seam_cwd_supported(void)
{
	return false;
}

bool test_filesystem_seam_get_cwd(char *out, size_t out_size)
{
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	return false;
}

bool test_filesystem_seam_set_cwd(const char *path)
{
	(void)path;
	return false;
}

bool test_filesystem_seam_restore_cwd(const char *saved)
{
	(void)saved;
	return false;
}

bool test_filesystem_seam_hooks_supported(void)
{
	return false;
}

void test_filesystem_seam_set_current_root(const char *root)
{
	(void)root;
}

void test_filesystem_seam_set_current_root_failure(bool enabled)
{
	(void)enabled;
}

void test_filesystem_seam_reset_hooks(void)
{
}
