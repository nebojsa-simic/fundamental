/*
 * Linux AMD64 fixtures for the config INI writer tests.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "platform_tests.h"

int fun_test_ini_write_is_privileged(void)
{
	return geteuid() == 0;
}

int fun_test_ini_write_can_symlink(void)
{
	return 1;
}

int fun_test_ini_write_can_fifo(void)
{
	return 1;
}

int fun_test_ini_write_can_foreign_owner(void)
{
	return geteuid() == 0;
}

int fun_test_ini_write_path_exists(const char *path)
{
	if (!path)
		return 0;
	struct stat st;
	return lstat(path, &st) == 0;
}

int fun_test_ini_write_make_scratch_dir(const char *name, char *out,
										size_t out_size)
{
	if (!name || !out || out_size == 0)
		return 0;
	int n = snprintf(out, out_size, "/tmp/funiint_%s_%llu", name,
					 (unsigned long long)getpid());
	if (n <= 0 || (size_t)n >= out_size)
		return 0;
	(void)fun_test_ini_write_remove_tree(out);
	return fun_test_ini_write_make_dir(out);
}

int fun_test_ini_write_make_dir(const char *path)
{
	if (!path)
		return 0;
	if (mkdir(path, 0755) == 0)
		return 1;
	return errno == EEXIST;
}

static int fun_test_ini_write_make_dirs(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	char buffer[1024];
	size_t len = strlen(path);
	if (len >= sizeof(buffer))
		return 0;
	memcpy(buffer, path, len + 1);
	for (size_t i = 1; i <= len; i++) {
		if (buffer[i] == '/' || buffer[i] == '\0') {
			char saved = buffer[i];
			buffer[i] = '\0';
			if (buffer[0] != '\0' && mkdir(buffer, 0755) != 0 &&
				errno != EEXIST)
				return 0;
			buffer[i] = saved;
		}
	}
	return 1;
}

int fun_test_ini_write_remove_tree(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	struct stat st;
	if (lstat(path, &st) != 0)
		return errno == ENOENT;
	if (!S_ISDIR(st.st_mode)) {
		(void)chmod(path, 0600);
		return unlink(path) == 0 || errno == ENOENT;
	}
	(void)chmod(path, 0755);
	DIR *dir = opendir(path);
	if (!dir)
		return 0;
	int ok = 1;
	struct dirent *entry;
	while ((entry = readdir(dir)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		char child[1024];
		int n = snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
		if (n <= 0 || (size_t)n >= sizeof(child) ||
			!fun_test_ini_write_remove_tree(child))
			ok = 0;
	}
	closedir(dir);
	if (rmdir(path) != 0 && errno != ENOENT)
		ok = 0;
	return ok;
}

int fun_test_ini_write_set_dir_readonly(const char *path, int readonly)
{
	if (!path)
		return 0;
	return chmod(path, readonly ? 0555 : 0755) == 0;
}

int fun_test_ini_write_set_mode(const char *path, uint32_t mode)
{
	if (!path)
		return 0;
	return chmod(path, (mode_t)mode) == 0;
}

int fun_test_ini_write_get_mode(const char *path, uint32_t *mode)
{
	if (!path || !mode)
		return 0;
	struct stat st;
	if (stat(path, &st) != 0)
		return 0;
	*mode = (uint32_t)(st.st_mode & 07777u);
	return 1;
}

int fun_test_ini_write_set_owner(const char *path, uint32_t uid, uint32_t gid)
{
	if (!path)
		return 0;
	return chown(path, (uid_t)uid, (gid_t)gid) == 0;
}

int fun_test_ini_write_get_owner(const char *path, uint32_t *uid, uint32_t *gid)
{
	if (!path || !uid || !gid)
		return 0;
	struct stat st;
	if (stat(path, &st) != 0)
		return 0;
	*uid = (uint32_t)st.st_uid;
	*gid = (uint32_t)st.st_gid;
	return 1;
}

int fun_test_ini_write_make_unreadable(const char *path)
{
	if (!path)
		return 0;
	return chmod(path, 0000) == 0;
}

int fun_test_ini_write_restore_readable(const char *path)
{
	if (!path)
		return 0;
	return chmod(path, 0644) == 0;
}

int fun_test_ini_write_make_fifo(const char *path)
{
	if (!path)
		return 0;
	return mkfifo(path, 0600) == 0;
}

int fun_test_ini_write_make_symlink(const char *target, const char *link_path)
{
	if (!target || !link_path)
		return 0;
	return symlink(target, link_path) == 0;
}

int fun_test_ini_write_make_hidden_dacl(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_make_alt_dacl(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_set_writable_no_delete_file(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_set_create_no_delete_dir(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_directory_identity_is_nonregular(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_check_hidden_dacl(const char *path)
{
	(void)path;
	return 0;
}

int fun_test_ini_write_dacl_equal(const char *first, const char *second)
{
	(void)first;
	(void)second;
	return 0;
}

int fun_test_ini_write_make_near_limit_dir(const char *base_dir,
										   size_t target_len, char *out,
										   size_t out_size)
{
	if (!base_dir || !out || out_size == 0)
		return 0;
	size_t base_len = strlen(base_dir);
	if (base_len == 0 || base_len >= target_len || target_len + 1 > out_size ||
		target_len + 1 > 4096)
		return 0;
	size_t pos = base_len;
	memcpy(out, base_dir, base_len);
	if (out[pos - 1] != '/') {
		if (pos + 1 > target_len)
			return 0;
		out[pos++] = '/';
	}
	size_t remaining = target_len - pos;
	while (remaining > 0) {
		size_t comp_len = remaining > 255 ? 200 : remaining;
		if (pos + comp_len >= out_size)
			return 0;
		for (size_t i = 0; i < comp_len; i++)
			out[pos + i] = 'a';
		pos += comp_len;
		remaining -= comp_len;
		if (remaining > 0) {
			out[pos++] = '/';
			remaining--;
		}
	}
	out[pos] = '\0';
	if (!fun_test_ini_write_make_dirs(out))
		return 0;
	return 1;
}

uint64_t fun_test_ini_write_current_pid(void)
{
	return (uint64_t)getpid();
}

static size_t decimal_digits(uint64_t value)
{
	size_t digits = 1;
	while (value >= 10) {
		value /= 10;
		digits++;
	}
	return digits;
}

static int candidate_prefix_len(const char *target_path, size_t *prefix_len)
{
	if (!target_path)
		return 0;
	size_t len = strlen(target_path);
	size_t last = 0;
	int found = 0;
	for (size_t i = 0; i < len; i++) {
		if (target_path[i] == '/' || target_path[i] == '\\') {
			last = i;
			found = 1;
		}
	}
	if (!found)
		return 0;
	*prefix_len = last + 1;
	return 1;
}

size_t fun_test_ini_write_candidate_len(const char *target_path,
										unsigned attempt)
{
	size_t prefix_len = 0;
	if (!candidate_prefix_len(target_path, &prefix_len))
		return (size_t)-1;
	uint64_t pid = (uint64_t)getpid();
	return prefix_len + decimal_digits(pid) + decimal_digits(attempt) + 11;
}

int fun_test_ini_write_candidate_path(const char *target_path, unsigned attempt,
									  char *out, size_t out_size)
{
	size_t prefix_len = 0;
	if (!out || !candidate_prefix_len(target_path, &prefix_len))
		return 0;
	uint64_t pid = (uint64_t)getpid();
	if (prefix_len >= out_size)
		return 0;
	int n = snprintf(out, out_size, "%.*s.funi-%llu-%u.tmp", (int)prefix_len,
					 target_path, (unsigned long long)pid, attempt);
	return n > 0 && (size_t)n < out_size &&
		   (size_t)n == fun_test_ini_write_candidate_len(target_path, attempt);
}
