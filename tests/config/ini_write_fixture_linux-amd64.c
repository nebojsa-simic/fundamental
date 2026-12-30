/*
 * Linux AMD64 fixtures for the config INI writer tests.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "platform_tests.h"

static int seam_join(char *out, size_t out_size, const char *a, const char *b)
{
	return fun_error_is_ok(fun_string_join(a, b, out, out_size).error);
}

static int seam_path_from_cstr(const char *text, Path *path, char *scratch,
							   size_t scratch_size, const char **components)
{
	*path = (Path){ .components = components,
					.count = 0,
					.is_absolute = false,
					.capacity = FUN_PATH_MAX_COMPONENTS,
					.root = NULL };
	return fun_error_is_ok(
		fun_path_from_cstr(text, scratch, scratch_size, path));
}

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
	StringTemplateParam params[] = {
		{ "name", { .stringValue = name } },
		{ "pid", { .intValue = (int64_t)getpid() } },
	};
	if (fun_error_is_error(fun_string_template("/tmp/funiint_${name}_#{pid}",
											   params, 2, out, out_size)
							   .error))
		return 0;
	(void)fun_test_ini_write_remove_tree(out);
	return fun_test_ini_write_make_dir(out);
}

int fun_test_ini_write_make_dir(const char *path)
{
	if (!path || path[0] == '\0')
		return 0;
	char scratch[1024];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path parsed;
	if (!seam_path_from_cstr(path, &parsed, scratch, sizeof(scratch),
							 components))
		return 0;
	return fun_error_is_ok(fun_filesystem_create_directory(parsed));
}

static int fun_test_ini_write_make_dirs(const char *path)
{
	return fun_test_ini_write_make_dir(path);
}

#define SEAM_REMOVE_MAX_DIRS 128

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

	char scratch[1024];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path root;
	if (!seam_path_from_cstr(path, &root, scratch, sizeof(scratch), components))
		return 0;

	static char dirs[SEAM_REMOVE_MAX_DIRS][1024];
	int dir_count = 0;
	fun_string_copy(path, dirs[dir_count], sizeof(dirs[dir_count]));
	dir_count++;

	MemoryResult work = fun_memory_allocate(fun_filesystem_walk_memory_size());
	if (fun_error_is_error(work.error))
		return 0;
	int ok = 1;
	FunWalkState state;
	if (fun_error_is_ok(fun_filesystem_walk_init(&state, work.value, root))) {
		FileEntry entry;
		boolResult next;
		while ((next = fun_filesystem_walk_next(&state, &entry, false)).value) {
			char entry_path[1024];
			if (fun_error_is_error(fun_path_to_string(entry.path, entry_path,
													  sizeof(entry_path)))) {
				ok = 0;
				continue;
			}
			if (entry.is_directory) {
				(void)chmod(entry_path, 0755);
				if (dir_count < SEAM_REMOVE_MAX_DIRS) {
					fun_string_copy(entry_path, dirs[dir_count],
									sizeof(dirs[dir_count]));
					dir_count++;
				} else {
					ok = 0;
				}
			} else {
				(void)chmod(entry_path, 0600);
				if (unlink(entry_path) != 0 && errno != ENOENT)
					ok = 0;
			}
		}
		fun_filesystem_walk_close(&state);
	} else {
		ok = 0;
	}
	fun_memory_free(&work.value);

	for (int i = dir_count - 1; i >= 0; i--) {
		char dir_scratch[1024];
		const char *dir_components[FUN_PATH_MAX_COMPONENTS];
		Path dir_path;
		if (!seam_path_from_cstr(dirs[i], &dir_path, dir_scratch,
								 sizeof(dir_scratch), dir_components) ||
			!fun_error_is_ok(fun_filesystem_remove_directory(dir_path)))
			ok = 0;
	}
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
	size_t base_len = (size_t)fun_string_length(base_dir);
	if (base_len == 0 || base_len >= target_len || target_len + 1 > out_size ||
		target_len + 1 > 4096)
		return 0;
	char pid_text[32];
	if (fun_error_is_error(fun_string_from_int((int64_t)getpid(), 10, pid_text,
											   sizeof(pid_text))
							   .error))
		return 0;
	size_t pid_len = (size_t)fun_string_length(pid_text);
	size_t pos = base_len;
	fun_memory_copy((Memory)base_dir, (Memory)out, base_len);
	if (out[pos - 1] != '/') {
		if (pos + 1 > target_len)
			return 0;
		out[pos++] = '/';
	}
	size_t remaining = target_len - pos;
	int first_component = 1;
	while (remaining > 0) {
		size_t comp_len = remaining > 255 ? 200 : remaining;
		if (pos + comp_len >= out_size)
			return 0;
		for (size_t i = 0; i < comp_len; i++)
			out[pos + i] = 'a';
		if (first_component) {
			if (comp_len < pid_len)
				return 0;
			fun_memory_copy((Memory)pid_text, (Memory)(out + pos), pid_len);
			first_component = 0;
		}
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
	size_t len = (size_t)fun_string_length(target_path);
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
	if (prefix_len >= out_size || prefix_len >= 1024)
		return 0;
	char prefix[1024];
	fun_memory_copy((Memory)target_path, (Memory)prefix, prefix_len);
	prefix[prefix_len] = '\0';
	char pid_text[32];
	char attempt_text[32];
	char part1[1024];
	char part2[1024];
	char part3[1024];
	char part4[1024];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)pid, 10, pid_text, sizeof(pid_text))
				.error) ||
		fun_error_is_error(fun_string_from_int((int64_t)attempt, 10,
											   attempt_text,
											   sizeof(attempt_text))
							   .error))
		return 0;
	if (!seam_join(part1, sizeof(part1), prefix, ".funi-") ||
		!seam_join(part2, sizeof(part2), part1, pid_text) ||
		!seam_join(part3, sizeof(part3), part2, "-") ||
		!seam_join(part4, sizeof(part4), part3, attempt_text) ||
		!seam_join(out, out_size, part4, ".tmp"))
		return 0;
	return fun_string_length(out) ==
		   fun_test_ini_write_candidate_len(target_path, attempt);
}
