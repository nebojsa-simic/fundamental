/*
 * Linux AMD64 platform scenarios for the streaming INI writer.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fundamental/config/config.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

#include "../../arch/config/linux-amd64/iniReplace.h"
#include "../../arch/file/linux-amd64/fileHandle.h"
#include "../../src/config/iniWriter.h"
#include "platform_tests.h"

static int plat_forge_config(Config *cfg, const char *path)
{
	*cfg = (Config){ 0 };
	size_t len = strlen(path);
	if (len >= CONFIG_PATH_MAX)
		return 0;
	memcpy(cfg->ini_path_buf, path, len + 1);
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
	FILE *file = fopen(path, "wb");
	if (!file)
		return 0;
	size_t len = strlen(text);
	int ok = fwrite(text, 1, len, file) == len;
	fclose(file);
	return ok;
}

static int plat_read_text(const char *path, char *out, size_t out_size)
{
	FILE *file = fopen(path, "rb");
	if (!file)
		return 0;
	size_t got = fread(out, 1, out_size - 1, file);
	fclose(file);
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
			continue;
		if (plat_file_exists(candidate))
			return 0;
	}
	return 1;
}

static void plat_make_tmpdir(char *out, size_t out_size, const char *name)
{
	snprintf(out, out_size, "/tmp/funi_ini_%s_%llu", name,
			 (unsigned long long)getpid());
	(void)fun_test_ini_write_remove_tree(out);
	(void)fun_test_ini_write_make_dir(out);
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
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "owner");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	(void)plat_write_text(target, "k = v\n");

	const FunIniWriterOps *ops = fun_ini_platform_default_ops();
	FunIniTemp temp = { 0 };
	FileHandle source_handle = { 0 };
	int source_ok = plat_open_source(target, &source_handle);
	ErrorResult create_err =
		ops->create_temp(&source_handle, target, NULL, &temp);
	FunIniSourceInfo source = { 0 };
	source.has_posix_metadata = true;
	source.uid = (uint32_t)getuid();
	source.gid = (uint32_t)getgid();

	int ok = source_ok && fun_error_is_ok(create_err) && temp.open &&
			 temp.created;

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
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_owner_seam", ok, passed,
							 failed);
}

static void test_platform_naming_collision_symlink(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "names");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	(void)plat_write_text(target, "k = v1\n");

	char cand0[512];
	char cand1[512];
	int ok =
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1)) &&
		fun_test_ini_write_candidate_len(target, 0) == strlen(cand0);

	/* Exact basename shape and formula. */
	if (ok) {
		const char *base = strrchr(cand0, '/');
		base = base ? base + 1 : cand0;
		char expected[128];
		snprintf(expected, sizeof(expected), ".funi-%llu-0.tmp",
				 (unsigned long long)getpid());
		ok = strcmp(base, expected) == 0 &&
			 fun_test_ini_write_candidate_len(target, 10) ==
				 fun_test_ini_write_candidate_len(target, 0) + 1;
	}

	/* Sentinel at candidate 0 is preserved and full write retries to 1. */
	if (ok) {
		(void)plat_write_text(cand0, "SENTINEL");
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 &&
			 plat_read_text(cand0, buf, sizeof(buf)) &&
			 strcmp(buf, "SENTINEL") == 0 && !plat_file_exists(cand1);
		unlink(cand0);
	}

	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_naming_collision", ok,
							 passed, failed);
}

static void test_platform_symlink_and_exhaustion(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "sym");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	(void)plat_write_text(target, "k = v1\n");

	const FunIniWriterOps *ops = fun_ini_platform_default_ops();
	char cand0[512];
	char victim[512];
	char buf[64];
	snprintf(victim, sizeof(victim), "%s/victim.ini", dir);
	int ok =
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		plat_write_text(victim, "VICTIM-DATA") &&
		fun_test_ini_write_make_symlink(victim, cand0);

	if (ok) {
		/* Direct create_temp skips the symlink candidate. */
		FunIniTemp temp = { 0 };
		FileHandle source_handle = { 0 };
		int source_ok = plat_open_source(target, &source_handle);
		ErrorResult create_err =
			ops->create_temp(&source_handle, target, NULL, &temp);
		char expected1[512];
		ok = source_ok && fun_error_is_ok(create_err) && temp.created &&
			 fun_test_ini_write_candidate_path(target, 1, expected1,
											   sizeof(expected1)) &&
			 strcmp(temp.path, expected1) == 0;
		if (source_ok)
			plat_close_source(&source_handle);
		if (temp.open)
			(void)ops->close_temp(&temp, NULL);
		if (temp.created)
			ops->remove_temp(&temp, NULL);
		if (ok) {
			ok = plat_read_text(victim, buf, sizeof(buf)) &&
				 strcmp(buf, "VICTIM-DATA") == 0 && plat_file_exists(cand0);
		}
	}
	unlink(cand0);

	/* Full write succeeds using another candidate and preserves victim. */
	if (ok) {
		int ok_sym = fun_test_ini_write_make_symlink(victim, cand0);
		Config cfg;
		ok = ok_sym && plat_forge_config(&cfg, target);
		if (ok) {
			boolResult set = fun_config_set_ini(&cfg, "k", "v2");
			ok = fun_error_is_ok(set.error) && set.value &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 strcmp(buf, "k = v2\n") == 0 &&
				 plat_read_text(victim, buf, sizeof(buf)) &&
				 strcmp(buf, "VICTIM-DATA") == 0 && plat_file_exists(cand0);
		}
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
				 strcmp(buf, "k = v1\n") == 0;
			for (unsigned attempt = 0; ok && attempt < 64; attempt++) {
				if (!plat_read_text(paths[attempt], buf, sizeof(buf)) ||
					strcmp(buf, "SENTINEL") != 0)
					ok = 0;
			}
		}
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			char p[512];
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)))
				unlink(p);
		}
	}

	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_symlink_exhaustion", ok,
							 passed, failed);
}

static void test_platform_path_limit(int *passed, int *failed)
{
	char base[256];
	char dir[1024];
	char target[1200];
	plat_make_tmpdir(base, sizeof(base), "limit");

	uint64_t pid = fun_test_ini_write_current_pid();
	size_t digits = 1;
	for (uint64_t v = pid; v >= 10; v /= 10)
		digits++;
	/* (dir_len + 1) + digits(pid) + digits(0) + 11 == 259 */
	size_t dir_len = 259 - 13 - digits;
	int ok =
		fun_test_ini_write_make_near_limit_dir(base, dir_len, dir, sizeof(dir));
	if (ok) {
		snprintf(target, sizeof(target), "%s/app.ini", dir);
		ok = strlen(target) < CONFIG_PATH_MAX &&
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
			ops->create_temp(&source_handle, target, NULL, &temp);
		ok = source_ok && fun_error_is_ok(create_err) && temp.created;
		if (temp.open)
			(void)ops->close_temp(&temp, NULL);
		if (temp.created)
			ops->remove_temp(&temp, NULL);
		if (source_ok)
			plat_close_source(&source_handle);
	}
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0;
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
			Config cfg;
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v4");
			char buf[64];
			char tenth[1024];
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 strcmp(buf, "k = v3\n") == 0 &&
				 fun_test_ini_write_candidate_path(target, 10, tenth,
												   sizeof(tenth)) &&
				 !plat_file_exists(tenth);
		}
		for (unsigned attempt = 0; attempt < 10; attempt++) {
			char p[1024];
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)))
				unlink(p);
		}
	}
	(void)fun_test_ini_write_remove_tree(base);
	fun_test_platform_report("test_ini_write_linux_path_limit_per_attempt", ok,
							 passed, failed);
}

static void test_platform_mode_and_special_bits(int *passed, int *failed,
												int *skipped)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "mode");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	(void)plat_write_text(target, "k = v1\n");
	int ok = fun_test_ini_write_set_mode(target, 0640);

	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		uint32_t mode = 0;
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) &&
			 fun_test_ini_write_get_mode(target, &mode) && mode == 0640 &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0;
	}
	if (ok) {
		ok = fun_test_ini_write_set_mode(target, 04740);
		if (ok) {
			Config cfg;
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v3");
			uint32_t mode = 0;
			char buf[64];
			ok = ok && fun_error_is_ok(set.error) &&
				 fun_test_ini_write_get_mode(target, &mode) && mode == 04740 &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 strcmp(buf, "k = v3\n") == 0;
		}
	}
	fun_test_platform_report("test_ini_write_linux_mode_special_bits", ok,
							 passed, failed);

	/* Optional end-to-end foreign-owner fixture. */
	if (ok) {
		if (!fun_test_ini_write_can_foreign_owner()) {
			fun_test_platform_skip(
				"test_ini_write_linux_foreign_owner (seam tests ran)", skipped);
		} else {
			int fok = fun_test_ini_write_set_owner(target, 65534, 65534);
			uint32_t uid = 0, gid = 0, mode = 0;
			if (fok) {
				Config cfg;
				fok = plat_forge_config(&cfg, target);
				boolResult set = fun_config_set_ini(&cfg, "k", "v4");
				fok = fok && fun_error_is_ok(set.error) &&
					  fun_test_ini_write_get_owner(target, &uid, &gid) &&
					  uid == 65534 && gid == 65534 &&
					  fun_test_ini_write_get_mode(target, &mode) &&
					  mode == 04740;
			}
			fun_test_platform_report(
				"test_ini_write_linux_foreign_owner_preserved", fok, passed,
				failed);
		}
	}
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_non_regular_refusal(int *passed, int *failed)
{
	char dir[256];
	char path[512];
	plat_make_tmpdir(dir, sizeof(dir), "nonreg");

	/* Directory target. */
	snprintf(path, sizeof(path), "%s/dir.ini", dir);
	int ok = fun_test_ini_write_make_dir(path);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
	}
	fun_test_platform_report("test_ini_write_linux_refuses_directory", ok,
							 passed, failed);

	/* FIFO target does not block and is rejected. */
	snprintf(path, sizeof(path), "%s/fifo.ini", dir);
	ok = fun_test_ini_write_can_fifo() && fun_test_ini_write_make_fifo(path);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 lstat(path, &st) == 0 && S_ISFIFO(st.st_mode);
	}
	fun_test_platform_report("test_ini_write_linux_refuses_fifo", ok, passed,
							 failed);
	unlink(path);

	/* Symlink target is refused without touching victim or link. */
	snprintf(path, sizeof(path), "%s/link.ini", dir);
	char victim[512];
	char buf[64];
	snprintf(victim, sizeof(victim), "%s/victim.ini", dir);
	ok = plat_write_text(victim, "v = old\n") &&
		 fun_test_ini_write_make_symlink(victim, path);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		struct stat st;
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 lstat(path, &st) == 0 && S_ISLNK(st.st_mode) &&
			 plat_read_text(victim, buf, sizeof(buf)) &&
			 strcmp(buf, "v = old\n") == 0;
	}
	fun_test_platform_report("test_ini_write_linux_refuses_symlink", ok, passed,
							 failed);

	/* Missing target is never created. */
	snprintf(path, sizeof(path), "%s/missing.ini", dir);
	Config cfg;
	ok = plat_forge_config(&cfg, path);
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !plat_file_exists(path);
	}
	fun_test_platform_report("test_ini_write_linux_missing_not_created", ok,
							 passed, failed);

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
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "sync");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");

	SyncHook hook = { .status = FUN_INI_DIR_SYNC_FAILED, .calls = 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.sync_directory = plat_sync_hook;
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);

	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 hook.calls == 1 && plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	if (ok) {
		boolResult retry = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = fun_error_is_ok(retry.error) && retry.value && hook.calls == 1 &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	fun_test_platform_report("test_ini_write_linux_sync_failed_after_rename",
							 ok, passed, failed);
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_file_handle_identity(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	char subdir[512];
	char fifo_path[512];
	plat_make_tmpdir(dir, sizeof(dir), "ident");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	snprintf(subdir, sizeof(subdir), "%s/sub", dir);
	snprintf(fifo_path, sizeof(fifo_path), "%s/fifo", dir);
	int ok = plat_write_text(target, "k = v1\n") &&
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
	ErrorResult dir_open = fun_async_await_result(
		fun_file_open(&dir_handle, subdir,
					  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS, FILE_MODE_AUTO),
		-1);
	FileHandleIdentity dir_id = { 0 };
	ErrorResult dir_err = fun_error_is_ok(dir_open) ?
							  file_handle_identity(&dir_handle, &dir_id) :
							  dir_open;
	if (fun_error_is_ok(dir_open))
		plat_close_source(&dir_handle);
	ok = ok && dir_err.code == ERROR_CODE_FILE_NOT_REGULAR;

	FileHandle fifo_handle = { 0 };
	ErrorResult fifo_open = fun_async_await_result(
		fun_file_open(&fifo_handle, fifo_path,
					  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS, FILE_MODE_AUTO),
		-1);
	FileHandleIdentity fifo_id = { 0 };
	ErrorResult fifo_err = fun_error_is_ok(fifo_open) ?
							   file_handle_identity(&fifo_handle, &fifo_id) :
							   fifo_open;
	if (fun_error_is_ok(fifo_open))
		plat_close_source(&fifo_handle);
	ok = ok && fifo_err.code == ERROR_CODE_FILE_NOT_REGULAR;

	if (handle.is_open)
		plat_close_source(&handle);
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
						strcmp(buf, "k = v1\n") == 0;
	hook->have_identity = plat_identity_for_path(target_path, &hook->identity);
}

static void test_platform_replacement_identity(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "ident_replace");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	FileHandleIdentity original = { 0 };
	ok = ok && plat_identity_for_path(target, &original);
	ReplaceIdentityHook hook = { 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.on_before_replace = replace_identity_on_before;
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);
	FileHandleIdentity after = { 0 };
	char buf[64];
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value && hook.called == 1 &&
			 hook.old_content && hook.have_identity &&
			 hook.identity.dev == original.dev &&
			 hook.identity.ino == original.ino &&
			 plat_identity_for_path(target, &after) &&
			 (after.dev != original.dev || after.ino != original.ino) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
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
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "order");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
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
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = fun_error_is_ok(set.error) && set.value &&
			 hook.metadata_step > 0 && hook.flush_step > hook.metadata_step &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_metadata_before_flush", ok,
							 passed, failed);
}

static void test_platform_create_temp_no_separator(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "nosep");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	FileHandle source_handle = { 0 };
	int source_ok = plat_open_source(target, &source_handle);
	FunIniTemp temp = { 0 };
	ErrorResult err = source_ok ?
						  fun_ini_platform_default_ops()->create_temp(
							  &source_handle, "noseparator.ini", NULL, &temp) :
						  ERROR_RESULT_NULL_POINTER;
	if (source_ok)
		plat_close_source(&source_handle);
	ok = ok && source_ok && err.code == ERROR_CODE_FILE_IO_FAILED &&
		 !temp.open && !temp.created;
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_create_temp_no_separator",
							 ok, passed, failed);
}

static void test_platform_stale_temp(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "stale");
	snprintf(target, sizeof(target), "%s/app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	char stale[1024];
	char dir_prefix[512];
	snprintf(dir_prefix, sizeof(dir_prefix), "%s/", dir);
	snprintf(stale, sizeof(stale), "%s.funi-%llu-0.tmp", dir_prefix,
			 (unsigned long long)(getpid() + 777));
	ok = ok && plat_write_text(stale, "STALE");
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 &&
			 plat_read_text(stale, buf, sizeof(buf)) &&
			 strcmp(buf, "STALE") == 0 && plat_no_candidate_leftover(target);
	}
	unlink(stale);
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_linux_stale_temp", ok, passed,
							 failed);
}

void fun_test_ini_write_platform_run(int *passed, int *failed, int *skipped)
{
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
