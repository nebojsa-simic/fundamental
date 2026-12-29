/*
 * Linux AMD64 platform scenarios for the streaming INI writer.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fundamental/async/async.h"
#include "fundamental/config/config.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../arch/config/linux-amd64/iniReplace.h"
#include "../../arch/file/linux-amd64/fileHandle.h"
#include "../../src/config/iniWriter.h"
#include "platform_tests.h"

static int plat_join2(char *out, size_t out_size, const char *a, const char *b)
{
	if (out_size == 0)
		return 0;
	out[0] = '\0';
	return fun_error_is_ok(fun_string_join(a, b, out, out_size).error);
}

static int plat_join3(char *out, size_t out_size, const char *a, const char *b,
					  const char *c)
{
	char temp[1024];
	if (!plat_join2(temp, sizeof(temp), a, b))
		return 0;
	return plat_join2(out, out_size, temp, c);
}

static int plat_linux_component_is_dot(const char *start, size_t len)
{
	return (len == 1 && start[0] == '.') ||
		   (len == 2 && start[0] == '.' && start[1] == '.');
}

static int plat_linux_components_safe(const char *path, size_t start,
									  size_t len, size_t min_components)
{
	if (start >= len)
		return 0;
	size_t count = 0;
	size_t i = start;
	while (i < len) {
		size_t comp_start = i;
		while (i < len && path[i] != '/')
			i++;
		size_t comp_len = i - comp_start;
		if (comp_len == 0 ||
			plat_linux_component_is_dot(path + comp_start, comp_len))
			return 0;
		count++;
		if (i < len) {
			i++;
			if (i >= len)
				return 0;
		}
	}
	return count >= min_components;
}

static int plat_linux_path_safe(const char *path, int want_target)
{
	if (path == NULL || path[0] == '\0')
		return 0;
	size_t len = (size_t)fun_string_length(path);
	size_t min_components = want_target ? 2 : 1;
	if (path[0] == '/') {
		if (len >= 2 && path[1] == '/')
			return 0;
		return plat_linux_components_safe(path, 1, len, min_components);
	}
	return plat_linux_components_safe(path, 0, len, min_components);
}

static int plat_dir_is_safe(const char *dir)
{
	return plat_linux_path_safe(dir, 0);
}

static int plat_target_is_safe(const char *path)
{
	return plat_linux_path_safe(path, 1);
}

static int plat_linux_leaf_is_valid(const char *leaf)
{
	if (leaf == NULL || leaf[0] == '\0' || leaf[0] != '/')
		return 0;
	const char *name = leaf + 1;
	if (name[0] == '\0')
		return 0;
	size_t name_len = (size_t)fun_string_length(name);
	for (size_t i = 0; i < name_len; i++) {
		if (name[i] == '/')
			return 0;
	}
	if (plat_linux_component_is_dot(name, name_len))
		return 0;
	return 1;
}

static int plat_make_target(char *out, size_t out_size, const char *dir,
							const char *leaf)
{
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	if (out == NULL || out_size == 0)
		return 0;
	if (!plat_dir_is_safe(dir) || !plat_linux_leaf_is_valid(leaf))
		return 0;
	if (!plat_join2(out, out_size, dir, leaf))
		return 0;
	if (!plat_target_is_safe(out)) {
		out[0] = '\0';
		return 0;
	}
	return 1;
}

static int plat_forge_config(Config *cfg, const char *path)
{
	if (cfg == NULL)
		return 0;
	*cfg = (Config){ 0 };
	if (!plat_target_is_safe(path))
		return 0;
	size_t len = (size_t)fun_string_length(path);
	if (len >= CONFIG_PATH_MAX)
		return 0;
	fun_memory_copy((Memory)path, (Memory)cfg->ini_path_buf, len + 1);
	cfg->ini_path_valid = true;
	return 1;
}

static int plat_open_source(const char *path, FileHandle *handle)
{
	ErrorResult err = fun_async_await_result(
		fun_file_open(handle, path, FUN_FILE_READ, FILE_MODE_AUTO), -1);
	return fun_error_is_ok(err);
}

static void plat_close_source(FileHandle *handle)
{
	(void)fun_async_await_result(fun_file_close(handle), -1);
}

static int plat_identity_for_path(const char *path, FileHandleIdentity *id)
{
	FileHandle handle = { 0 };
	if (!plat_open_source(path, &handle))
		return 0;
	ErrorResult err = file_handle_identity(&handle, id);
	plat_close_source(&handle);
	return fun_error_is_ok(err);
}

static int plat_write_text(const char *path, const char *text)
{
	if (!plat_target_is_safe(path))
		return 0;
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path,
						  FUN_FILE_WRITE | FUN_FILE_FOLLOW_LINKS |
							  FUN_FILE_TRUNCATE,
						  FILE_MODE_MMAP),
			-1)))
		return 0;
	size_t len = (size_t)fun_string_length(text);
	int ok = len == 0 || fun_error_is_ok(fun_async_await_result(
							 fun_file_write_at(&handle, 0, text, len), -1));
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	return ok;
}

static int plat_read_text(const char *path, char *out, size_t out_size)
{
	if (!plat_target_is_safe(path) || out == NULL || out_size == 0)
		return 0;
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return 0;
	size_t got = 0;
	int ok = fun_error_is_ok(fun_async_await_result(
		fun_file_read_at(&handle, 0, out, out_size - 1, &got), -1));
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	if (!ok)
		return 0;
	out[got] = '\0';
	return 1;
}

static int plat_file_exists(const char *path)
{
	struct stat st;
	return lstat(path, &st) == 0;
}

static int plat_no_candidate_leftover(const char *target)
{
	for (unsigned attempt = 0; attempt < 64; attempt++) {
		char candidate[1024];
		if (!fun_test_ini_write_candidate_path(target, attempt, candidate,
											   sizeof(candidate)))
			return 0;
		if (plat_file_exists(candidate))
			return 0;
	}
	return 1;
}

static int plat_build_tmpdir_path(const char *name, char *out, size_t out_size)
{
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	if (out == NULL || out_size == 0 || name == NULL || name[0] == '\0')
		return 0;
	char pid_text[32] = { 0 };
	char part[512] = { 0 };
	char part2[512] = { 0 };
	if (fun_error_is_error(fun_string_from_int((int64_t)getpid(), 10, pid_text,
											   sizeof(pid_text))
							   .error))
		return 0;
	if (!plat_join2(part, sizeof(part), "/tmp/funi_ini_", name) ||
		!plat_join2(part2, sizeof(part2), part, "_") ||
		!plat_join2(out, out_size, part2, pid_text))
		return 0;
	if (out[0] == '\0')
		return 0;
	return 1;
}

static int plat_make_tmpdir(char *out, size_t out_size, const char *name)
{
	if (out != NULL && out_size > 0)
		out[0] = '\0';
	if (out == NULL || out_size == 0 || name == NULL || name[0] == '\0')
		return 0;
	if (!plat_build_tmpdir_path(name, out, out_size))
		return 0;
	if (!fun_test_ini_write_remove_tree(out)) {
		out[0] = '\0';
		return 0;
	}
	if (!fun_test_ini_write_make_dir(out)) {
		out[0] = '\0';
		return 0;
	}
	return 1;
}

static void test_platform_classifier(int *passed, int *failed)
{
	int ok =
		fun_ini_linux_classify_dir_sync(0) == FUN_INI_DIR_SYNC_OK &&
		fun_ini_linux_classify_dir_sync(22) == FUN_INI_DIR_SYNC_UNSUPPORTED &&
		fun_ini_linux_classify_dir_sync(-22) == FUN_INI_DIR_SYNC_UNSUPPORTED &&
		fun_ini_linux_classify_dir_sync(95) == FUN_INI_DIR_SYNC_UNSUPPORTED &&
		fun_ini_linux_classify_dir_sync(38) == FUN_INI_DIR_SYNC_UNSUPPORTED &&
		fun_ini_linux_classify_dir_sync(5) == FUN_INI_DIR_SYNC_FAILED &&
		fun_ini_linux_classify_dir_sync(28) == FUN_INI_DIR_SYNC_FAILED &&
		fun_ini_linux_classify_dir_sync(13) == FUN_INI_DIR_SYNC_FAILED &&
		fun_ini_linux_classify_dir_sync(1) == FUN_INI_DIR_SYNC_FAILED;
	fun_test_platform_report("test_ini_write_linux_dir_sync_classifier", ok,
							 passed, failed);
}

static void test_platform_owner_seam(int *passed, int *failed, int *skipped)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "owner");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v\n");

	const FunIniWriterOps *ops = fun_ini_platform_default_ops();
	FunIniTemp temp = { 0 };
	FileHandle source_handle = { 0 };
	int source_ok = ok && plat_open_source(target, &source_handle);
	ErrorResult create_err =
		source_ok ? ops->create_temp(&source_handle, target, NULL, &temp) :
					ERROR_RESULT_NULL_POINTER;
	FunIniSourceInfo source = { 0 };
	source.has_posix_metadata = true;
	source.uid = (uint32_t)getuid();
	source.gid = (uint32_t)getgid();

	ok = source_ok && fun_error_is_ok(create_err) && temp.open && temp.created;

	if (ok) {
		/* Unprivileged fchown failure: mode still applied, request captured. */
		source.mode = 04740;
		fun_ini_linux_set_owner_test_mode(FUN_INI_LINUX_OWNER_FAIL);
		ErrorResult meta = ops->apply_metadata(&temp, &source, NULL);
		uint32_t uid = 0, gid = 0, mode = 0;
		unsigned calls = 0;
		fun_ini_linux_get_owner_test_capture(&uid, &gid, &calls);
		ok = fun_error_is_ok(meta) && calls == 1 && uid == source.uid &&
			 gid == source.gid &&
			 fun_test_ini_write_get_mode(temp.path, &mode) && mode == 04740;
	}
	if (ok) {
		/* Privileged preserve: request captured, mode preserved. */
		source.mode = 04740;
		fun_ini_linux_set_owner_test_mode(FUN_INI_LINUX_OWNER_PRESERVE);
		ErrorResult meta = ops->apply_metadata(&temp, &source, NULL);
		uint32_t uid = 0, gid = 0, mode = 0;
		unsigned calls = 0;
		fun_ini_linux_get_owner_test_capture(&uid, &gid, &calls);
		ok = fun_error_is_ok(meta) && calls == 1 && uid == source.uid &&
			 gid == source.gid &&
			 fun_test_ini_write_get_mode(temp.path, &mode) && mode == 04740;
	}
	if (ok) {
		/* Real path: fchown runs before fchmod, so special bits survive.
		 * Start from 0600 so only fchmod after a real same-owner fchown
		 * (which clears setuid bits) can restore 04740. */
		source.mode = 04740;
		ok = fun_test_ini_write_set_mode(temp.path, 0600);
		fun_ini_linux_set_owner_test_mode(FUN_INI_LINUX_OWNER_REAL);
		ErrorResult meta = ops->apply_metadata(&temp, &source, NULL);
		uint32_t uid = 0, gid = 0, mode = 0;
		unsigned calls = 0;
		fun_ini_linux_get_owner_test_capture(&uid, &gid, &calls);
		ok = fun_error_is_ok(meta) && calls == 1 && uid == source.uid &&
			 gid == source.gid &&
			 fun_test_ini_write_get_mode(temp.path, &mode) && mode == 04740;
	}
	if (ok && fun_test_ini_write_is_privileged()) {
		fun_test_platform_skip(
			"test_ini_write_linux_owner_unprivileged_foreign_change "
			"(root bypasses owner change)",
			skipped);
	} else if (ok) {
		/* Simulated foreign source metadata on the unprivileged runner:
		 * fchown is attempted with the foreign ids, fails, and the replacement
		 * stays owned by the caller with its mode preserved. */
		source.uid = (uint32_t)getuid() + 4242u;
		source.gid = (uint32_t)getgid() + 4242u;
		source.mode = 04740;
		fun_ini_linux_set_owner_test_mode(FUN_INI_LINUX_OWNER_REAL);
		ErrorResult meta = ops->apply_metadata(&temp, &source, NULL);
		uint32_t uid = 0, gid = 0, mode = 0, owner_uid = 0, owner_gid = 0;
		unsigned calls = 0;
		fun_ini_linux_get_owner_test_capture(&uid, &gid, &calls);
		ok = fun_error_is_ok(meta) && calls == 1 && uid == source.uid &&
			 gid == source.gid &&
			 fun_test_ini_write_get_owner(temp.path, &owner_uid, &owner_gid) &&
			 owner_uid == (uint32_t)getuid() &&
			 owner_gid == (uint32_t)getgid() &&
			 fun_test_ini_write_get_mode(temp.path, &mode) && mode == 04740;
		fun_test_platform_report(
			"test_ini_write_linux_owner_unprivileged_foreign_change", ok,
			passed, failed);
	}
	fun_ini_linux_set_owner_test_mode(FUN_INI_LINUX_OWNER_REAL);
	if (temp.open)
		(void)ops->close_temp(&temp, NULL);
	if (temp.created)
		ops->remove_temp(&temp, NULL);
	if (source_ok)
		plat_close_source(&source_handle);
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_owner_seam", ok, passed,
							 failed);
}

static void test_platform_naming_collision_symlink(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "names");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n");

	char cand0[512] = { 0 };
	char cand1[512] = { 0 };
	int cand_ok =
		path_ok &&
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1)) &&
		plat_target_is_safe(cand0) && plat_target_is_safe(cand1);
	ok = ok && cand_ok &&
		 fun_test_ini_write_candidate_len(target, 0) ==
			 (size_t)fun_string_length(cand0);

	/* Exact basename shape and formula. */
	if (ok) {
		char path_scratch[CONFIG_PATH_MAX];
		const char *path_components[FUN_PATH_MAX_COMPONENTS];
		Path cand_path = { .components = path_components,
						   .count = 0,
						   .is_absolute = false,
						   .capacity = FUN_PATH_MAX_COMPONENTS,
						   .root = NULL };
		const char *name_components[1];
		Path name_path = { .components = name_components,
						   .count = 0,
						   .is_absolute = false,
						   .capacity = 1,
						   .root = NULL };
		char base[128] = { 0 };
		ok = fun_error_is_ok(fun_path_from_cstr(
				 cand0, path_scratch, sizeof path_scratch, &cand_path)) &&
			 fun_error_is_ok(fun_path_get_filename(cand_path, &name_path));
		name_path.is_absolute = false;
		name_path.root = NULL;
		ok = ok &&
			 fun_error_is_ok(fun_path_to_string(name_path, base, sizeof base));
		char expected[128] = { 0 };
		char pid_text[32] = { 0 };
		char part[128] = { 0 };
		ok = ok &&
			 fun_error_is_ok(fun_string_from_int((int64_t)getpid(), 10,
												 pid_text, sizeof(pid_text))
								 .error) &&
			 plat_join2(part, sizeof(part), ".funi-", pid_text) &&
			 plat_join2(expected, sizeof(expected), part, "-0.tmp");
		ok = ok && fun_string_compare(base, expected) == 0 &&
			 fun_test_ini_write_candidate_len(target, 10) ==
				 fun_test_ini_write_candidate_len(target, 0) + 1;
	}

	/* Sentinel at candidate 0 is preserved and full write retries to 1. */
	if (ok) {
		(void)plat_write_text(cand0, "SENTINEL");
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64] = { 0 };
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_read_text(cand0, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "SENTINEL") == 0 &&
			 !plat_file_exists(cand1);
	}
	if (cand_ok && plat_target_is_safe(cand0))
		unlink(cand0);

	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_naming_collision", ok,
							 passed, failed);
}

static void test_platform_symlink_and_exhaustion(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "sym");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");

	const FunIniWriterOps *ops = fun_ini_platform_default_ops();
	char cand0[512] = { 0 };
	char victim[512] = { 0 };
	char buf[64] = { 0 };
	int victim_ok =
		path_ok && plat_make_target(victim, sizeof(victim), dir, "/victim.ini");
	int cand_ok =
		path_ok &&
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		plat_target_is_safe(cand0);
	int ok = path_ok && victim_ok && cand_ok &&
			 plat_write_text(target, "k = v1\n") &&
			 plat_write_text(victim, "VICTIM-DATA") &&
			 fun_test_ini_write_make_symlink(victim, cand0);

	if (ok) {
		/* Direct create_temp skips the symlink candidate. */
		FunIniTemp temp = { 0 };
		FileHandle source_handle = { 0 };
		int source_ok = plat_open_source(target, &source_handle);
		ErrorResult create_err =
			source_ok ? ops->create_temp(&source_handle, target, NULL, &temp) :
						ERROR_RESULT_NULL_POINTER;
		char expected1[512] = { 0 };
		ok = source_ok && fun_error_is_ok(create_err) && temp.created &&
			 fun_test_ini_write_candidate_path(target, 1, expected1,
											   sizeof(expected1)) &&
			 plat_target_is_safe(expected1) &&
			 fun_string_compare(temp.path, expected1) == 0;
		if (source_ok)
			plat_close_source(&source_handle);
		if (temp.open)
			(void)ops->close_temp(&temp, NULL);
		if (temp.created)
			ops->remove_temp(&temp, NULL);
		if (ok) {
			ok = plat_read_text(victim, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "VICTIM-DATA") == 0 &&
				 plat_file_exists(cand0);
		}
	}
	if (cand_ok && plat_target_is_safe(cand0))
		unlink(cand0);

	/* Full write succeeds using another candidate and preserves victim. */
	if (ok) {
		int ok_sym = fun_test_ini_write_make_symlink(victim, cand0);
		Config cfg = { 0 };
		ok = ok_sym && plat_forge_config(&cfg, target);
		if (ok) {
			boolResult set = fun_config_set_ini(&cfg, "k", "v2");
			ok = fun_error_is_ok(set.error) && set.value &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "k = v2\n") == 0 &&
				 plat_read_text(victim, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "VICTIM-DATA") == 0 &&
				 plat_file_exists(cand0);
		}
		if (cand_ok && plat_target_is_safe(cand0))
			unlink(cand0);
	}

	/* 64 collisions fail cleanly without touching any candidate. */
	if (ok) {
		char paths[64][512];
		int created_all = 1;
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!plat_write_text(paths[attempt], "SENTINEL")) {
				created_all = 0;
				break;
			}
		}
		ok = created_all;
		if (ok) {
			(void)plat_write_text(target, "k = v1\n");
			FunIniTemp temp = { 0 };
			FileHandle source_handle = { 0 };
			int source_ok = plat_open_source(target, &source_handle);
			ErrorResult err =
				!source_ok ?
					ERROR_RESULT_NULL_POINTER :
					ops->create_temp(&source_handle, target, NULL, &temp);
			if (source_ok)
				plat_close_source(&source_handle);
			ok = source_ok && fun_error_is_error(err) && !temp.created &&
				 !temp.open && plat_read_text(target, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "k = v1\n") == 0;
			for (unsigned attempt = 0; ok && attempt < 64; attempt++) {
				if (!plat_read_text(paths[attempt], buf, sizeof(buf)) ||
					fun_string_compare(buf, "SENTINEL") != 0)
					ok = 0;
			}
		}
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			char p[512] = { 0 };
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)) &&
				plat_target_is_safe(p))
				unlink(p);
		}
	}

	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_symlink_exhaustion", ok,
							 passed, failed);
}

static void test_platform_path_limit(int *passed, int *failed)
{
	char base[256] = { 0 };
	char dir[1024] = { 0 };
	char target[1200] = { 0 };
	int created = plat_make_tmpdir(base, sizeof(base), "limit");

	uint64_t pid = fun_test_ini_write_current_pid();
	size_t digits = 1;
	for (uint64_t v = pid; v >= 10; v /= 10)
		digits++;
	/* (dir_len + 1) + digits(pid) + digits(0) + 11 == 259 */
	size_t dir_len = 259 - 13 - digits;
	int ok =
		created && plat_dir_is_safe(base) &&
		fun_test_ini_write_make_near_limit_dir(base, dir_len, dir, sizeof(dir));
	if (ok) {
		ok = plat_make_target(target, sizeof(target), dir, "/app.ini") &&
			 (size_t)fun_string_length(target) < CONFIG_PATH_MAX &&
			 fun_test_ini_write_candidate_len(target, 0) == 259 &&
			 fun_test_ini_write_candidate_len(target, 10) == 260 &&
			 plat_write_text(target, "k = v1\n");
	}

	if (ok) {
		const FunIniWriterOps *ops = fun_ini_platform_default_ops();
		FunIniTemp temp = { 0 };
		FileHandle source_handle = { 0 };
		int source_ok = plat_open_source(target, &source_handle);
		ErrorResult create_err =
			source_ok ? ops->create_temp(&source_handle, target, NULL, &temp) :
						ERROR_RESULT_NULL_POINTER;
		ok = source_ok && fun_error_is_ok(create_err) && temp.created;
		if (temp.open)
			(void)ops->close_temp(&temp, NULL);
		if (temp.created)
			ops->remove_temp(&temp, NULL);
		if (source_ok)
			plat_close_source(&source_handle);
	}
	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64] = { 0 };
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0;
	}
	if (ok) {
		/* Occupying attempts 0..9 makes attempt 10 exceed 260. */
		char paths[10][1024];
		int all = 1;
		for (unsigned attempt = 0; attempt < 10; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!plat_write_text(paths[attempt], "SENTINEL")) {
				all = 0;
				break;
			}
		}
		ok = all;
		if (ok) {
			(void)plat_write_text(target, "k = v3\n");
			Config cfg = { 0 };
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v4");
			char buf[64] = { 0 };
			char tenth[1024] = { 0 };
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "k = v3\n") == 0 &&
				 fun_test_ini_write_candidate_path(target, 10, tenth,
												   sizeof(tenth)) &&
				 plat_target_is_safe(tenth) && !plat_file_exists(tenth);
		}
		for (unsigned attempt = 0; attempt < 10; attempt++) {
			char p[1024] = { 0 };
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)) &&
				plat_target_is_safe(p))
				unlink(p);
		}
	}
	if (created && plat_dir_is_safe(base))
		(void)fun_test_ini_write_remove_tree(base);
	fun_test_platform_report("test_ini_write_linux_path_limit_per_attempt", ok,
							 passed, failed);
}

static void test_platform_mode_and_special_bits(int *passed, int *failed,
												int *skipped)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "mode");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n") &&
			 fun_test_ini_write_set_mode(target, 0640);

	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		uint32_t mode = 0;
		char buf[64] = { 0 };
		ok = ok && fun_error_is_ok(set.error) &&
			 fun_test_ini_write_get_mode(target, &mode) && mode == 0640 &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0;
	}
	if (ok) {
		ok = fun_test_ini_write_set_mode(target, 04740);
		if (ok) {
			Config cfg = { 0 };
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v3");
			uint32_t mode = 0;
			char buf[64] = { 0 };
			ok = ok && fun_error_is_ok(set.error) &&
				 fun_test_ini_write_get_mode(target, &mode) && mode == 04740 &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 fun_string_compare(buf, "k = v3\n") == 0;
		}
	}
	fun_test_platform_report("test_ini_write_linux_mode_special_bits", ok,
							 passed, failed);

	/* Optional end-to-end foreign-owner fixture. */
	if (!path_ok || !ok) {
		fun_test_platform_report("test_ini_write_linux_foreign_owner_preserved",
								 0, passed, failed);
	} else if (!fun_test_ini_write_can_foreign_owner()) {
		fun_test_platform_skip("test_ini_write_linux_foreign_owner "
							   "(seam tests ran)",
							   skipped);
	} else {
		int fok = fun_test_ini_write_set_owner(target, 65534, 65534);
		uint32_t uid = 0, gid = 0, mode = 0;
		if (fok) {
			Config cfg = { 0 };
			fok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v4");
			fok = fok && fun_error_is_ok(set.error) &&
				  fun_test_ini_write_get_owner(target, &uid, &gid) &&
				  uid == 65534 && gid == 65534 &&
				  fun_test_ini_write_get_mode(target, &mode) && mode == 04740;
		}
		fun_test_platform_report("test_ini_write_linux_foreign_owner_preserved",
								 fok, passed, failed);
	}
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_non_regular_refusal(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char path[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "nonreg");
	int setup = created && plat_dir_is_safe(dir);

	/* Directory target. */
	int path_ok = setup &&
				  plat_make_target(path, sizeof(path), dir, "/dir.ini");
	int ok = path_ok && fun_test_ini_write_make_dir(path);
	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
	}
	fun_test_platform_report("test_ini_write_linux_refuses_directory", ok,
							 passed, failed);

	/* FIFO target does not block and is rejected. */
	path_ok = setup && plat_make_target(path, sizeof(path), dir, "/fifo.ini");
	ok = path_ok && fun_test_ini_write_can_fifo() &&
		 fun_test_ini_write_make_fifo(path);
	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 lstat(path, &st) == 0 && S_ISFIFO(st.st_mode);
	}
	fun_test_platform_report("test_ini_write_linux_refuses_fifo", ok, passed,
							 failed);
	if (path_ok && plat_target_is_safe(path))
		unlink(path);

	/* Symlink target is refused without touching victim or link. */
	path_ok = setup && plat_make_target(path, sizeof(path), dir, "/link.ini");
	char victim[512] = { 0 };
	char buf[64] = { 0 };
	int victim_ok =
		setup && plat_make_target(victim, sizeof(victim), dir, "/victim.ini");
	ok = path_ok && victim_ok && plat_write_text(victim, "v = old\n") &&
		 fun_test_ini_write_make_symlink(victim, path);
	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 lstat(path, &st) == 0 && S_ISLNK(st.st_mode) &&
			 plat_read_text(victim, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "v = old\n") == 0;
	}
	fun_test_platform_report("test_ini_write_linux_refuses_symlink", ok, passed,
							 failed);

	/* Missing target is never created. */
	path_ok = setup &&
			  plat_make_target(path, sizeof(path), dir, "/missing.ini");
	ok = path_ok;
	Config cfg = { 0 };
	if (ok)
		ok = plat_forge_config(&cfg, path);
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !plat_file_exists(path);
	}
	fun_test_platform_report("test_ini_write_linux_missing_not_created", ok,
							 passed, failed);

	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	FunIniDirSyncStatus status;
	int calls;
} SyncHook;

static FunIniDirSyncStatus plat_sync_hook(const char *target_path,
										  void *context)
{
	(void)target_path;
	SyncHook *hook = (SyncHook *)context;
	hook->calls++;
	return hook->status;
}

static void test_platform_post_rename_sync_failed(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "sync");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n");

	SyncHook hook = { .status = FUN_INI_DIR_SYNC_FAILED, .calls = 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.sync_directory = plat_sync_hook;
	Config cfg = { 0 };
	ok = ok && plat_forge_config(&cfg, target);

	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64] = { 0 };
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 hook.calls == 1 && plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_no_candidate_leftover(target);
	}
	if (ok) {
		boolResult retry = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64] = { 0 };
		ok = fun_error_is_ok(retry.error) && retry.value && hook.calls == 1 &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_no_candidate_leftover(target);
	}
	fun_test_platform_report("test_ini_write_linux_sync_failed_after_rename",
							 ok, passed, failed);
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_file_handle_identity(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	char subdir[512] = { 0 };
	char fifo_path[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "ident");
	int paths_ok = created && plat_dir_is_safe(dir) &&
				   plat_make_target(target, sizeof(target), dir, "/app.ini") &&
				   plat_make_target(subdir, sizeof(subdir), dir, "/sub") &&
				   plat_make_target(fifo_path, sizeof(fifo_path), dir, "/fifo");
	int ok = paths_ok && plat_write_text(target, "k = v1\n") &&
			 fun_test_ini_write_set_mode(target, 0640) &&
			 fun_test_ini_write_make_dir(subdir) &&
			 fun_test_ini_write_make_fifo(fifo_path);
	struct stat st;
	ok = ok && stat(target, &st) == 0;
	FileHandle handle = { 0 };
	ok = ok && plat_open_source(target, &handle);
	FileHandleIdentity id = { 0 };
	FileHandleIdentity closed_id = { 0 };
	FileHandle closed_handle = { 0 };
	ErrorResult null_handle = file_handle_identity(NULL, &id);
	ErrorResult null_out = file_handle_identity(&handle, NULL);
	ErrorResult closed_err = file_handle_identity(&closed_handle, &closed_id);
	ErrorResult id_err = file_handle_identity(&handle, &id);
	ok = ok && null_handle.code == ERROR_CODE_NULL_POINTER &&
		 null_out.code == ERROR_CODE_NULL_POINTER &&
		 closed_err.code == ERROR_CODE_FILE_NOT_OPEN &&
		 fun_error_is_ok(id_err) && id.has_posix_metadata &&
		 id.volume_serial == 0 && id.file_index == 0 &&
		 id.dev == (uint64_t)st.st_dev && id.ino == (uint64_t)st.st_ino &&
		 id.mode == (uint32_t)(st.st_mode & 07777u) && id.mode == 0640 &&
		 id.uid == (uint32_t)st.st_uid && id.gid == (uint32_t)st.st_gid;
	FunIniSourceInfo info = { 0 };
	ErrorResult info_err =
		fun_ini_platform_default_ops()->source_info(&handle, NULL, &info);
	ok = ok && fun_error_is_ok(info_err) && info.dev == id.dev &&
		 info.ino == id.ino && info.volume_serial == id.volume_serial &&
		 info.file_index == id.file_index && info.mode == id.mode &&
		 info.uid == id.uid && info.gid == id.gid &&
		 info.has_posix_metadata == id.has_posix_metadata;

	FileHandle dir_handle = { 0 };
	ErrorResult dir_open =
		paths_ok ? fun_async_await_result(
					   fun_file_open(&dir_handle, subdir,
									 FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
									 FILE_MODE_AUTO),
					   -1) :
				   ERROR_RESULT_NULL_POINTER;
	FileHandleIdentity dir_id = { 0 };
	ErrorResult dir_err = fun_error_is_ok(dir_open) ?
							  file_handle_identity(&dir_handle, &dir_id) :
							  dir_open;
	if (fun_error_is_ok(dir_open))
		plat_close_source(&dir_handle);
	ok = ok && dir_err.code == ERROR_CODE_FILE_NOT_REGULAR;

	FileHandle fifo_handle = { 0 };
	ErrorResult fifo_open =
		paths_ok ? fun_async_await_result(
					   fun_file_open(&fifo_handle, fifo_path,
									 FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
									 FILE_MODE_AUTO),
					   -1) :
				   ERROR_RESULT_NULL_POINTER;
	FileHandleIdentity fifo_id = { 0 };
	ErrorResult fifo_err = fun_error_is_ok(fifo_open) ?
							   file_handle_identity(&fifo_handle, &fifo_id) :
							   fifo_open;
	if (fun_error_is_ok(fifo_open))
		plat_close_source(&fifo_handle);
	ok = ok && fifo_err.code == ERROR_CODE_FILE_NOT_REGULAR;

	if (handle.is_open)
		plat_close_source(&handle);
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_file_handle_identity", ok,
							 passed, failed);
}

typedef struct {
	int called;
	int old_content;
	int have_identity;
	FileHandleIdentity identity;
} ReplaceIdentityHook;

static void replace_identity_on_before(const FunIniTemp *temp,
									   const char *target_path, void *context)
{
	(void)temp;
	ReplaceIdentityHook *hook = (ReplaceIdentityHook *)context;
	hook->called++;
	char buf[64];
	hook->old_content = plat_read_text(target_path, buf, sizeof(buf)) &&
						fun_string_compare(buf, "k = v1\n") == 0;
	hook->have_identity = plat_identity_for_path(target_path, &hook->identity);
}

static void test_platform_replacement_identity(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "ident_replace");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n");
	FileHandleIdentity original = { 0 };
	ok = ok && plat_identity_for_path(target, &original);
	ReplaceIdentityHook hook = { 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.on_before_replace = replace_identity_on_before;
	Config cfg = { 0 };
	ok = ok && plat_forge_config(&cfg, target);
	FileHandleIdentity after = { 0 };
	char buf[64] = { 0 };
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value && hook.called == 1 &&
			 hook.old_content && hook.have_identity &&
			 hook.identity.dev == original.dev &&
			 hook.identity.ino == original.ino &&
			 plat_identity_for_path(target, &after) &&
			 (after.dev != original.dev || after.ino != original.ino) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_no_candidate_leftover(target);
	}
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_replacement_identity", ok,
							 passed, failed);
}

typedef struct {
	const FunIniWriterOps *base;
	int step;
	int metadata_step;
	int flush_step;
} MetadataOrderHook;

static ErrorResult order_apply_metadata(FunIniTemp *temp,
										const FunIniSourceInfo *source,
										void *context)
{
	MetadataOrderHook *hook = (MetadataOrderHook *)context;
	ErrorResult err = hook->base->apply_metadata(temp, source, NULL);
	if (fun_error_is_ok(err))
		hook->metadata_step = ++hook->step;
	return err;
}

static ErrorResult order_flush_temp(FunIniTemp *temp, void *context)
{
	MetadataOrderHook *hook = (MetadataOrderHook *)context;
	ErrorResult err = hook->base->flush_temp(temp, NULL);
	if (fun_error_is_ok(err))
		hook->flush_step = ++hook->step;
	return err;
}

static void test_platform_metadata_before_flush(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "order");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n");
	MetadataOrderHook hook = {
		.base = fun_ini_platform_default_ops(),
		.step = 0,
		.metadata_step = 0,
		.flush_step = 0,
	};
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.apply_metadata = order_apply_metadata;
	ops.flush_temp = order_flush_temp;
	Config cfg = { 0 };
	ok = ok && plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64] = { 0 };
		ok = fun_error_is_ok(set.error) && set.value &&
			 hook.metadata_step > 0 && hook.flush_step > hook.metadata_step &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_no_candidate_leftover(target);
	}
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_metadata_before_flush", ok,
							 passed, failed);
}

static void test_platform_create_temp_no_separator(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "nosep");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	int ok = path_ok && plat_write_text(target, "k = v1\n");
	FileHandle source_handle = { 0 };
	int source_ok = ok && plat_open_source(target, &source_handle);
	FunIniTemp temp = { 0 };
	ErrorResult err = source_ok ?
						  fun_ini_platform_default_ops()->create_temp(
							  &source_handle, "noseparator.ini", NULL, &temp) :
						  ERROR_RESULT_NULL_POINTER;
	if (source_ok)
		plat_close_source(&source_handle);
	ok = source_ok && err.code == ERROR_CODE_FILE_IO_FAILED && !temp.open &&
		 !temp.created;
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_create_temp_no_separator",
							 ok, passed, failed);
}

static void test_platform_stale_temp(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	int created = plat_make_tmpdir(dir, sizeof(dir), "stale");
	int path_ok = created && plat_dir_is_safe(dir) &&
				  plat_make_target(target, sizeof(target), dir, "/app.ini");
	char stale[1024] = { 0 };
	char dir_prefix[512] = { 0 };
	char pid_text[32] = { 0 };
	char stale_part[1024] = { 0 };
	int stale_ok =
		path_ok && plat_join2(dir_prefix, sizeof(dir_prefix), dir, "/") &&
		fun_error_is_ok(fun_string_from_int((int64_t)(getpid() + 777), 10,
											pid_text, sizeof(pid_text))
							.error) &&
		plat_join3(stale_part, sizeof(stale_part), dir_prefix, ".funi-",
				   pid_text) &&
		plat_join2(stale, sizeof(stale), stale_part, "-0.tmp") &&
		plat_target_is_safe(stale);
	int ok = path_ok && stale_ok && plat_write_text(target, "k = v1\n") &&
			 plat_write_text(stale, "STALE");
	if (ok) {
		Config cfg = { 0 };
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64] = { 0 };
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "k = v2\n") == 0 &&
			 plat_read_text(stale, buf, sizeof(buf)) &&
			 fun_string_compare(buf, "STALE") == 0 &&
			 plat_no_candidate_leftover(target);
	}
	if (stale_ok && plat_target_is_safe(stale))
		unlink(stale);
	if (created && plat_dir_is_safe(dir))
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_stale_temp", ok, passed,
							 failed);
}

static void plat_probe_expect(int *ok, int condition)
{
	if (!condition)
		*ok = 0;
}

static void test_ini_write_linux_tmpdir_setup_guard_probe(int *passed,
														  int *failed)
{
	int ok = 1;
	char name300[301];
	for (size_t i = 0; i < 300; i++)
		name300[i] = 'n';
	name300[300] = '\0';
	char name1200[1201];
	for (size_t i = 0; i < 1200; i++)
		name1200[i] = 'n';
	name1200[1200] = '\0';
	const char *long_names[2] = { name300, name1200 };
	char out[256] = { 0 };
	for (size_t n = 0; n < 2; n++) {
		out[0] = 'X';
		plat_probe_expect(&ok, !plat_build_tmpdir_path(long_names[n], out,
													   sizeof(out)) &&
								   out[0] == '\0');
		out[0] = 'X';
		plat_probe_expect(&ok,
						  !plat_make_tmpdir(out, sizeof(out), long_names[n]) &&
							  out[0] == '\0');
	}

	out[0] = 'X';
	plat_probe_expect(&ok, !plat_build_tmpdir_path(NULL, out, sizeof(out)) &&
							   out[0] == '\0');
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_build_tmpdir_path("", out, sizeof(out)) &&
							   out[0] == '\0');
	plat_probe_expect(&ok, !plat_build_tmpdir_path("probe", NULL, sizeof(out)));
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_build_tmpdir_path("probe", out, 0) &&
							   out[0] == 'X');
	plat_probe_expect(&ok, !plat_make_tmpdir(NULL, sizeof(out), "probe"));
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_make_tmpdir(out, 0, "probe") && out[0] == 'X');
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_make_tmpdir(out, sizeof(out), NULL) &&
							   out[0] == '\0');
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_make_tmpdir(out, sizeof(out), "") &&
							   out[0] == '\0');

	plat_probe_expect(&ok, !plat_no_candidate_leftover(""));
	plat_probe_expect(&ok,
					  !plat_make_target(NULL, sizeof(out),
										"/tmp/funi_ini_probe", "/app.ini"));
	out[0] = 'X';
	plat_probe_expect(&ok, !plat_make_target(out, 0, "/tmp/funi_ini_probe",
											 "/app.ini") &&
							   out[0] == 'X');

	const char *invalid_leaves[] = { NULL,	   "",	   "app.ini", ".",	"..",
									 "\\a\\b", "/a/b", "/.",	  "/.." };
	for (size_t i = 0; i < sizeof(invalid_leaves) / sizeof(invalid_leaves[0]);
		 i++) {
		out[0] = 'X';
		plat_probe_expect(&ok, !plat_make_target(out, sizeof(out),
												 "/tmp/funi_ini_probe",
												 invalid_leaves[i]) &&
								   out[0] == '\0');
	}
	const char *invalid_dirs[] = { NULL, "", "/", ".", "..", "/tmp/.." };
	for (size_t i = 0; i < sizeof(invalid_dirs) / sizeof(invalid_dirs[0]);
		 i++) {
		out[0] = 'X';
		plat_probe_expect(&ok, !plat_make_target(out, sizeof(out),
												 invalid_dirs[i], "/app.ini") &&
								   out[0] == '\0');
	}
	const char *unsafe_targets[] = {
		"",
		"/",
		"/app.ini",
		"app.ini",
		"/tmp/../app.ini",
		"/tmp/.",
		"/tmp/..",
		"//tmp/app.ini",
		"scratch\\run\\app.ini",
	};
	for (size_t i = 0; i < sizeof(unsafe_targets) / sizeof(unsafe_targets[0]);
		 i++)
		plat_probe_expect(&ok, !plat_target_is_safe(unsafe_targets[i]));
	const char *safe_targets[] = {
		"/tmp/funi_ini_probe/app.ini",
		"scratch/run/app.ini",
	};
	for (size_t i = 0; i < sizeof(safe_targets) / sizeof(safe_targets[0]); i++)
		plat_probe_expect(&ok, plat_target_is_safe(safe_targets[i]));

	Config cfg = { 0 };
	cfg.app_name_buf[0] = 'a';
	cfg.ini_path_buf[0] = 'p';
	cfg.ini_path_valid = true;
	cfg.cli_map_valid = true;
	cfg.ini_map_valid = true;
	cfg.env_map_valid = true;
	cfg.ini_stream = (struct ConfigIniStream *)&cfg;
	plat_probe_expect(&ok, !plat_forge_config(&cfg, "/app.ini"));
	plat_probe_expect(&ok, !cfg.ini_path_valid && cfg.ini_path_buf[0] == '\0' &&
							   cfg.app_name_buf[0] == '\0' &&
							   cfg.ini_stream == NULL && !cfg.cli_map_valid &&
							   !cfg.ini_map_valid && !cfg.env_map_valid);

	char target[512] = { 0 };
	plat_probe_expect(&ok, plat_dir_is_safe("scratch/run"));
	plat_probe_expect(
		&ok,
		plat_make_target(target, sizeof(target), "scratch/run", "/app.ini") &&
			target[0] != '\0' && plat_target_is_safe(target) &&
			fun_string_compare(target, "scratch/run/app.ini") == 0);
	plat_probe_expect(&ok,
					  plat_make_target(target, sizeof(target),
									   "/tmp/funi_ini_probe", "/app.ini") &&
						  target[0] != '\0' && plat_target_is_safe(target));

	fun_test_platform_report("test_ini_write_linux_tmpdir_setup_guard_probe",
							 ok, passed, failed);
}

void fun_test_ini_write_platform_run(int *passed, int *failed, int *skipped)
{
	test_ini_write_linux_tmpdir_setup_guard_probe(passed, failed);
	test_platform_classifier(passed, failed);
	test_platform_owner_seam(passed, failed, skipped);
	test_platform_naming_collision_symlink(passed, failed);
	test_platform_symlink_and_exhaustion(passed, failed);
	test_platform_path_limit(passed, failed);
	test_platform_mode_and_special_bits(passed, failed, skipped);
	test_platform_non_regular_refusal(passed, failed);
	test_platform_post_rename_sync_failed(passed, failed);
	test_platform_stale_temp(passed, failed);
	test_platform_file_handle_identity(passed, failed);
	test_platform_replacement_identity(passed, failed);
	test_platform_metadata_before_flush(passed, failed);
	test_platform_create_temp_no_separator(passed, failed);
}
