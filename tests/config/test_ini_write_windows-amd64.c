/*
 * Windows AMD64 platform scenarios for the streaming INI writer.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fundamental/config/config.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

#include "../../arch/file/windows-amd64/fileHandle.h"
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
	DWORD attrs = GetFileAttributesA(path);
	return attrs != INVALID_FILE_ATTRIBUTES;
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
	char temp[MAX_PATH];
	DWORD n = GetTempPathA(MAX_PATH, temp);
	if (n == 0 || n >= MAX_PATH)
		temp[0] = '\0';
	snprintf(out, out_size, "%sfuni_ini_%s_%lu", temp, name,
			 (unsigned long)GetCurrentProcessId());
	(void)fun_test_ini_write_remove_tree(out);
	(void)fun_test_ini_write_make_dir(out);
}

typedef struct {
	char target_path[CONFIG_PATH_MAX];
	char temp_path[CONFIG_INI_PATH_MAX];
	int temp_existed;
	int calls;
} InspectHook;

static void plat_on_before_replace(const FunIniTemp *temp,
								   const char *target_path, void *context)
{
	InspectHook *hook = (InspectHook *)context;
	hook->calls++;
	snprintf(hook->target_path, sizeof(hook->target_path), "%s", target_path);
	snprintf(hook->temp_path, sizeof(hook->temp_path), "%s", temp->path);
	hook->temp_existed = plat_file_exists(temp->path);
}

static ErrorResult plat_fail_read(FileHandle *s, uint64_t offset, void *dest,
								  size_t cap, size_t *got, void *context)
{
	(void)s;
	(void)offset;
	(void)dest;
	(void)cap;
	(void)got;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult plat_fail_write(FunIniTemp *temp, const void *data,
								   size_t len, void *context)
{
	(void)temp;
	(void)data;
	(void)len;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult plat_fail_flush(FunIniTemp *temp, void *context)
{
	(void)temp;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult plat_fail_replace(FunIniTemp *temp, const char *target_path,
									 void *context)
{
	(void)temp;
	(void)target_path;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static void test_platform_naming_and_hook(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "hook");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");

	InspectHook hook = { 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.on_before_replace = plat_on_before_replace;
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);
	char expected[512];
	char buf[64];
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value && hook.calls == 1 &&
			 hook.temp_existed &&
			 fun_test_ini_write_candidate_path(target, 0, expected,
											   sizeof(expected)) &&
			 strcmp(hook.temp_path, expected) == 0 &&
			 strcmp(hook.target_path, target) == 0 &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_naming_and_hook", ok, passed,
							 failed);
}

static void test_platform_collision(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "collision");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	char cand0[512];
	char cand1[512];
	ok = ok &&
		 fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		 fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1)) &&
		 fun_test_ini_write_candidate_len(target, 0) == strlen(cand0);
	if (ok) {
		const char *base = strrchr(cand0, '\\');
		base = base ? base + 1 : cand0;
		char expected[128];
		snprintf(expected, sizeof(expected), ".funi-%llu-0.tmp",
				 (unsigned long long)GetCurrentProcessId());
		ok = strcmp(base, expected) == 0 &&
			 fun_test_ini_write_candidate_len(target, 10) ==
				 fun_test_ini_write_candidate_len(target, 0) + 1;
	}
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
		DeleteFileA(cand0);
	}
	fun_test_platform_report("test_ini_write_win_collision_retry", ok, passed,
							 failed);

	/* Exhaustion. */
	if (ok) {
		char paths[64][512];
		int all = 1;
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!plat_write_text(paths[attempt], "SENTINEL")) {
				all = 0;
				break;
			}
		}
		ok = all;
		if (ok) {
			(void)plat_write_text(target, "k = v1\n");
			Config cfg;
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v2");
			char buf[64];
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 plat_read_text(target, buf, sizeof(buf)) &&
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
				DeleteFileA(p);
		}
	} else {
		/* Still report the exhaustion scenario as a failure result. */
		ok = 0;
	}
	fun_test_platform_report("test_ini_write_win_collision_exhaustion", ok,
							 passed, failed);
	(void)fun_test_ini_write_remove_tree(dir);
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
	size_t dir_len = 259 - 13 - digits;
	int ok =
		fun_test_ini_write_make_near_limit_dir(base, dir_len, dir, sizeof(dir));
	if (ok) {
		snprintf(target, sizeof(target), "%s\\app.ini", dir);
		ok = strlen(target) < CONFIG_PATH_MAX &&
			 fun_test_ini_write_candidate_len(target, 0) == 259 &&
			 fun_test_ini_write_candidate_len(target, 10) == 260 &&
			 plat_write_text(target, "k = v1\n");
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
	/* Reaching the limit on attempt 10 rejects before creating it. */
	if (ok) {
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
				DeleteFileA(p);
		}
	}
	(void)fun_test_ini_write_remove_tree(base);
	fun_test_platform_report("test_ini_write_win_path_limit_per_attempt", ok,
							 passed, failed);
}

static void test_platform_non_regular(int *passed, int *failed, int *skipped)
{
	char dir[256];
	char path[512];
	plat_make_tmpdir(dir, sizeof(dir), "nonreg");

	snprintf(path, sizeof(path), "%s\\dir.ini", dir);
	int ok = fun_test_ini_write_make_dir(path);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		DWORD attrs = GetFileAttributesA(path);
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 attrs != INVALID_FILE_ATTRIBUTES &&
			 (attrs & FILE_ATTRIBUTE_DIRECTORY);
	}
	fun_test_platform_report("test_ini_write_win_refuses_directory", ok, passed,
							 failed);

	snprintf(path, sizeof(path), "%s\\missing.ini", dir);
	Config cfg;
	ok = plat_forge_config(&cfg, path);
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !plat_file_exists(path);
	}
	fun_test_platform_report("test_ini_write_win_missing_not_created", ok,
							 passed, failed);

	if (!fun_test_ini_write_can_symlink()) {
		fun_test_platform_skip(
			"test_ini_write_win_refuses_symlink (symlink privilege unavailable)",
			skipped);
	} else {
		snprintf(path, sizeof(path), "%s\\link.ini", dir);
		char victim[512];
		char buf[64];
		snprintf(victim, sizeof(victim), "%s\\victim.ini", dir);
		ok = plat_write_text(victim, "v = old\n") &&
			 fun_test_ini_write_make_symlink(victim, path);
		if (ok) {
			Config sym_cfg;
			ok = plat_forge_config(&sym_cfg, path);
			boolResult set = fun_config_set_ini(&sym_cfg, "k", "v");
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
				 plat_file_exists(path) &&
				 plat_read_text(victim, buf, sizeof(buf)) &&
				 strcmp(buf, "v = old\n") == 0;
		}
		fun_test_platform_report("test_ini_write_win_refuses_symlink", ok,
								 passed, failed);
	}

	if (!fun_test_ini_write_can_fifo()) {
		fun_test_platform_skip(
			"test_ini_write_win_refuses_fifo (FIFO unsupported on Windows)",
			skipped);
	} else {
		char fifo_path[512];
		snprintf(fifo_path, sizeof(fifo_path), "%s\\fifo.ini", dir);
		int fifo_ok = fun_test_ini_write_make_fifo(fifo_path);
		if (fifo_ok) {
			Config fifo_cfg;
			fifo_ok = plat_forge_config(&fifo_cfg, fifo_path);
			boolResult set = fun_config_set_ini(&fifo_cfg, "k", "v");
			fifo_ok = fifo_ok &&
					  set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED;
		}
		fun_test_platform_report("test_ini_write_win_refuses_fifo", fifo_ok,
								 passed, failed);
	}
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_hidden_dacl(int *passed, int *failed, int *skipped)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "hidden");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	if (ok)
		ok = fun_test_ini_write_make_hidden_dacl(target);
	if (!ok) {
		fun_test_platform_skip(
			"test_ini_write_win_hidden_dacl (fixture setup unavailable)",
			skipped);
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	char buf[64];
	ok = fun_test_ini_write_check_hidden_dacl(target);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ok = ok && fun_error_is_ok(set.error) &&
			 fun_test_ini_write_check_hidden_dacl(target) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0;
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_hidden_dacl_preserved", ok,
							 passed, failed);
}

typedef struct {
	int called;
	int dacl_equal;
	int target_old;
} DaclInspectHook;

static void dacl_on_before_replace(const FunIniTemp *temp,
								   const char *target_path, void *context)
{
	DaclInspectHook *hook = (DaclInspectHook *)context;
	hook->called++;
	hook->dacl_equal = fun_test_ini_write_dacl_equal(target_path, temp->path);
	char buf[64];
	hook->target_old = plat_read_text(target_path, buf, sizeof(buf)) &&
					   strcmp(buf, "k = v1\n") == 0;
}

static void test_platform_temp_dacl_matches_target(int *passed, int *failed,
												   int *skipped)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "tempdacl");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	if (ok)
		ok = fun_test_ini_write_make_hidden_dacl(target);
	if (!ok) {
		fun_test_platform_skip("test_ini_write_win_temp_dacl_matches_target "
							   "(fixture setup unavailable)",
							   skipped);
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	DaclInspectHook hook = { 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.on_before_replace = dacl_on_before_replace;
	Config cfg;
	ok = plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = fun_error_is_ok(set.error) && set.value && hook.called == 1 &&
			 hook.dacl_equal && hook.target_old &&
			 fun_test_ini_write_check_hidden_dacl(target) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_temp_dacl_matches_target", ok,
							 passed, failed);
}

static void test_platform_dangling_symlink_candidate(int *passed, int *failed,
													 int *skipped)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "dangling");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	if (!fun_test_ini_write_can_symlink()) {
		fun_test_platform_skip("test_ini_write_win_dangling_symlink_candidate "
							   "(symlink privilege unavailable)",
							   skipped);
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	char cand0[1024];
	char cand1[1024];
	char victim[1024];
	char dir_prefix[512];
	snprintf(dir_prefix, sizeof(dir_prefix), "%s\\", dir);
	snprintf(victim, sizeof(victim), "%svictim_not_created.ini", dir_prefix);
	int ok =
		plat_write_text(target, "k = v1\n") &&
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1)) &&
		fun_test_ini_write_make_symlink(victim, cand0);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_file_exists(cand0) &&
			 !plat_file_exists(victim) && !plat_file_exists(cand1);
	}
	fun_test_platform_report("test_ini_write_win_dangling_symlink_candidate",
							 ok, passed, failed);
	DeleteFileA(cand0);
	DeleteFileA(victim);

	/* With attempts 1..63 occupied, the dangling symlink at attempt 0 must
	 * count as a collision and fail cleanly without creating the victim. */
	if (ok) {
		(void)plat_write_text(target, "k = v1\n");
		snprintf(victim, sizeof(victim), "%svictim2_not_created.ini",
				 dir_prefix);
		ok = fun_test_ini_write_make_symlink(victim, cand0);
		char paths[64][1024];
		for (unsigned attempt = 1; ok && attempt < 64; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!plat_write_text(paths[attempt], "SENTINEL"))
				ok = 0;
		}
		if (ok) {
			Config cfg;
			ok = plat_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v2");
			char buf[64];
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 plat_read_text(target, buf, sizeof(buf)) &&
				 strcmp(buf, "k = v1\n") == 0 && plat_file_exists(cand0) &&
				 !plat_file_exists(victim);
			for (unsigned attempt = 1; ok && attempt < 64; attempt++) {
				if (!plat_read_text(paths[attempt], buf, sizeof(buf)) ||
					strcmp(buf, "SENTINEL") != 0)
					ok = 0;
			}
		}
		for (unsigned attempt = 1; attempt < 64; attempt++) {
			char p[1024];
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)))
				DeleteFileA(p);
		}
		fun_test_platform_report(
			"test_ini_write_win_dangling_symlink_exhaustion", ok, passed,
			failed);
		DeleteFileA(cand0);
		DeleteFileA(victim);
	}
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_failure_cleanup(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "fail");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);

	struct {
		const char *name;
		ErrorResult (*read_source)(FileHandle *, uint64_t, void *, size_t,
								   size_t *, void *);
		ErrorResult (*write_temp)(FunIniTemp *, const void *, size_t, void *);
		ErrorResult (*flush_temp)(FunIniTemp *, void *);
		ErrorResult (*replace_target)(FunIniTemp *, const char *, void *);
	} cases[4] = {
		{ "read", plat_fail_read, NULL, NULL, NULL },
		{ "write", NULL, plat_fail_write, NULL, NULL },
		{ "flush", NULL, NULL, plat_fail_flush, NULL },
		{ "replace", NULL, NULL, NULL, plat_fail_replace },
	};
	for (size_t i = 0; i < 4; i++) {
		(void)plat_write_text(target, "k = v1\n");
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		if (cases[i].read_source)
			ops.read_source = cases[i].read_source;
		if (cases[i].write_temp)
			ops.write_temp = cases[i].write_temp;
		if (cases[i].flush_temp)
			ops.flush_temp = cases[i].flush_temp;
		if (cases[i].replace_target)
			ops.replace_target = cases[i].replace_target;
		Config cfg;
		int ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v1\n") == 0 && plat_no_candidate_leftover(target);
		char name[128];
		snprintf(name, sizeof(name), "test_ini_write_win_failure_%s_cleanup",
				 cases[i].name);
		fun_test_platform_report(name, ok, passed, failed);
	}
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_platform_stale_temp(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "stale");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	char stale[1024];
	char dir_prefix[512];
	snprintf(dir_prefix, sizeof(dir_prefix), "%s\\", dir);
	snprintf(stale, sizeof(stale), "%s.funi-%llu-0.tmp", dir_prefix,
			 (unsigned long long)(GetCurrentProcessId() + 777));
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
	DeleteFileA(stale);
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_stale_temp", ok, passed,
							 failed);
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

static void test_platform_file_handle_identity(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	char subdir[512];
	plat_make_tmpdir(dir, sizeof(dir), "ident");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	snprintf(subdir, sizeof(subdir), "%s\\sub", dir);
	int ok = plat_write_text(target, "k = v1\n") &&
			 fun_test_ini_write_make_dir(subdir);
	FileHandle handle = { 0 };
	ok = ok && plat_open_source(target, &handle);
	FileHandleIdentity id = { 0 };
	FileHandle close_handle = { 0 };
	FileHandleIdentity close_id = { 0 };
	ErrorResult null_handle = file_handle_identity(NULL, &id);
	ErrorResult null_out = file_handle_identity(&handle, NULL);
	ErrorResult closed_err = file_handle_identity(&close_handle, &close_id);
	ErrorResult id_err = file_handle_identity(&handle, &id);
	ok = ok && null_handle.code == ERROR_CODE_NULL_POINTER &&
		 null_out.code == ERROR_CODE_NULL_POINTER &&
		 closed_err.code == ERROR_CODE_FILE_NOT_OPEN &&
		 fun_error_is_ok(id_err) && !id.has_posix_metadata && id.dev == 0 &&
		 id.ino == 0 && id.mode == 0 && id.uid == 0 && id.gid == 0;

	HANDLE probe =
		CreateFileA(target, GENERIC_READ,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	BY_HANDLE_FILE_INFORMATION info = { 0 };
	ok = ok && probe != INVALID_HANDLE_VALUE &&
		 GetFileInformationByHandle(probe, &info);
	if (probe != INVALID_HANDLE_VALUE)
		CloseHandle(probe);
	uint64_t expected_index = ((uint64_t)info.nFileIndexHigh << 32) |
							  (uint64_t)info.nFileIndexLow;
	ok = ok && id.volume_serial == (uint32_t)info.dwVolumeSerialNumber &&
		 id.file_index == expected_index;

	FunIniSourceInfo source_info = { 0 };
	ErrorResult info_err = fun_ini_platform_default_ops()->source_info(
		&handle, NULL, &source_info);
	ok = ok && fun_error_is_ok(info_err) && source_info.dev == id.dev &&
		 source_info.ino == id.ino &&
		 source_info.volume_serial == id.volume_serial &&
		 source_info.file_index == id.file_index &&
		 source_info.mode == id.mode && source_info.uid == id.uid &&
		 source_info.gid == id.gid &&
		 source_info.has_posix_metadata == id.has_posix_metadata;

	ok = ok && fun_test_ini_write_directory_identity_is_nonregular(subdir);
	if (handle.is_open)
		plat_close_source(&handle);
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_file_handle_identity", ok,
							 passed, failed);
}

typedef struct {
	int called;
	int old_content;
	int have_identity;
	FileHandleIdentity identity;
} WinReplaceIdentityHook;

static void win_replace_identity_on_before(const FunIniTemp *temp,
										   const char *target_path,
										   void *context)
{
	(void)temp;
	WinReplaceIdentityHook *hook = (WinReplaceIdentityHook *)context;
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
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	FileHandleIdentity original = { 0 };
	ok = ok && plat_identity_for_path(target, &original);
	WinReplaceIdentityHook hook = { 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.on_before_replace = win_replace_identity_on_before;
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);
	FileHandleIdentity after = { 0 };
	char buf[64];
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value && hook.called == 1 &&
			 hook.old_content && hook.have_identity &&
			 hook.identity.volume_serial == original.volume_serial &&
			 hook.identity.file_index == original.file_index &&
			 plat_identity_for_path(target, &after) &&
			 (after.volume_serial != original.volume_serial ||
			  after.file_index != original.file_index) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_replacement_identity", ok,
							 passed, failed);
}

static void test_platform_create_temp_no_separator(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "nosep");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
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
	fun_test_platform_report("test_ini_write_win_create_temp_no_separator", ok,
							 passed, failed);
}

typedef struct {
	const FunIniWriterOps *base;
	const char *attacker;
	const char *saved;
	int move_ok;
	int restore_ok;
	int temp_matches_source_in_create;
	int temp_matches_attacker_in_create;
	int inspect_called;
	int temp_matches_source_in_hook;
	int temp_matches_attacker_in_hook;
	int target_old_in_hook;
} DaclSwapCtx;

static void dacl_swap_on_before_replace(const FunIniTemp *temp,
										const char *target_path, void *context)
{
	DaclSwapCtx *ctx = (DaclSwapCtx *)context;
	ctx->inspect_called++;
	ctx->temp_matches_source_in_hook =
		fun_test_ini_write_dacl_equal(temp->path, target_path);
	ctx->temp_matches_attacker_in_hook =
		fun_test_ini_write_dacl_equal(temp->path, ctx->attacker);
	char buf[64];
	ctx->target_old_in_hook = plat_read_text(target_path, buf, sizeof(buf)) &&
							  strcmp(buf, "k = v1\n") == 0;
}

static ErrorResult dacl_swap_create_temp(FileHandle *source,
										 const char *target_path, void *context,
										 FunIniTemp *out)
{
	DaclSwapCtx *ctx = (DaclSwapCtx *)context;
	BOOL moved_source = MoveFileA(target_path, ctx->saved);
	BOOL moved_attacker = moved_source && MoveFileA(ctx->attacker, target_path);
	ctx->move_ok = moved_source && moved_attacker;
	if (!ctx->move_ok) {
		if (moved_source && !plat_file_exists(target_path))
			ctx->restore_ok = MoveFileA(ctx->saved, target_path) != 0;
		return ERROR_RESULT_FILE_IO_FAILED;
	}
	ErrorResult err = ctx->base->create_temp(source, target_path, NULL, out);
	if (fun_error_is_ok(err)) {
		ctx->temp_matches_source_in_create =
			fun_test_ini_write_dacl_equal(out->path, ctx->saved);
		ctx->temp_matches_attacker_in_create =
			fun_test_ini_write_dacl_equal(out->path, target_path);
	}
	ctx->restore_ok = MoveFileA(target_path, ctx->attacker) != 0 &&
					  MoveFileA(ctx->saved, target_path) != 0;
	if (!ctx->restore_ok)
		return ERROR_RESULT_FILE_IO_FAILED;
	return err;
}

static int dacl_swap_prepare(const char *dir, char *target, size_t target_size,
							 char *attacker, size_t attacker_size, char *saved,
							 size_t saved_size)
{
	snprintf(target, target_size, "%s\\app.ini", dir);
	snprintf(attacker, attacker_size, "%s\\attacker.ini", dir);
	snprintf(saved, saved_size, "%s\\saved.ini", dir);
	(void)DeleteFileA(saved);
	if (!plat_write_text(target, "k = v1\n") ||
		!fun_test_ini_write_make_hidden_dacl(target))
		return 0;
	if (!plat_write_text(attacker, "attacker\n") ||
		!fun_test_ini_write_make_alt_dacl(attacker))
		return 0;
	return 1;
}

static void test_platform_temp_dacl_from_source_handle(int *passed, int *failed)
{
	char dir[256];
	char target[1024];
	char attacker[1024];
	char saved[1024];
	plat_make_tmpdir(dir, sizeof(dir), "daclswap");
	int ok = dacl_swap_prepare(dir, target, sizeof(target), attacker,
							   sizeof(attacker), saved, sizeof(saved));
	DaclSwapCtx ctx = {
		.base = fun_ini_platform_default_ops(),
		.attacker = attacker,
		.saved = saved,
	};
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &ctx;
	ops.create_temp = dacl_swap_create_temp;
	ops.on_before_replace = dacl_swap_on_before_replace;
	Config cfg;
	ok = ok && plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = fun_error_is_ok(set.error) && set.value && ctx.move_ok &&
			 ctx.restore_ok && ctx.temp_matches_source_in_create &&
			 !ctx.temp_matches_attacker_in_create && ctx.inspect_called == 1 &&
			 ctx.temp_matches_source_in_hook &&
			 !ctx.temp_matches_attacker_in_hook && ctx.target_old_in_hook &&
			 fun_test_ini_write_check_hidden_dacl(target) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_file_exists(attacker) &&
			 plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_temp_dacl_from_source", ok,
							 passed, failed);

	/* Failure after create_temp still restores the paths and removes temp. */
	plat_make_tmpdir(dir, sizeof(dir), "daclswapfail");
	ok = dacl_swap_prepare(dir, target, sizeof(target), attacker,
						   sizeof(attacker), saved, sizeof(saved));
	DaclSwapCtx fail_ctx = {
		.base = fun_ini_platform_default_ops(),
		.attacker = attacker,
		.saved = saved,
	};
	ops = *fun_ini_platform_default_ops();
	ops.context = &fail_ctx;
	ops.create_temp = dacl_swap_create_temp;
	ops.write_temp = plat_fail_write;
	ok = ok && plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		char buf[64];
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 fail_ctx.move_ok && fail_ctx.restore_ok &&
			 fail_ctx.temp_matches_source_in_create &&
			 !fail_ctx.temp_matches_attacker_in_create &&
			 fun_test_ini_write_check_hidden_dacl(target) &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v1\n") == 0 && plat_file_exists(attacker) &&
			 plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report(
		"test_ini_write_win_temp_dacl_swap_failure_cleanup", ok, passed,
		failed);
}

static void test_platform_directory_candidate(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	char cand0[1024];
	char cand1[1024];
	plat_make_tmpdir(dir, sizeof(dir), "dircand");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok =
		plat_write_text(target, "k = v1\n") &&
		fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1)) &&
		fun_test_ini_write_make_dir(cand0);
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v2\n") == 0 && plat_file_exists(cand0) &&
			 !plat_file_exists(cand1);
	}
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_directory_candidate", ok,
							 passed, failed);
}

static void test_platform_non_deletable_temp_cleanup(int *passed, int *failed)
{
	char dir[256] = { 0 };
	char target[512] = { 0 };
	char cand0[1024] = { 0 };
	int ok = fun_test_ini_write_make_scratch_dir("nondelete", dir, sizeof(dir));
	if (ok) {
		snprintf(target, sizeof(target), "%s\\app.ini", dir);
		ok = fun_test_ini_write_candidate_path(target, 0, cand0,
											   sizeof(cand0)) &&
			 plat_write_text(target, "k = v1\n") &&
			 fun_test_ini_write_set_writable_no_delete_file(target) &&
			 fun_test_ini_write_set_create_no_delete_dir(dir);
	}
	if (ok) {
		Config cfg;
		ok = plat_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v1\n") == 0 && !plat_file_exists(cand0) &&
			 plat_no_candidate_leftover(target);
	}
	(void)fun_test_ini_write_set_dir_readonly(dir, 0);
	(void)fun_test_ini_write_make_alt_dacl(target);
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_non_deletable_temp_cleanup",
							 ok, passed, failed);
}

static void test_platform_replace_sharing_failure(int *passed, int *failed)
{
	char dir[256];
	char target[512];
	plat_make_tmpdir(dir, sizeof(dir), "sharefail");
	snprintf(target, sizeof(target), "%s\\app.ini", dir);
	int ok = plat_write_text(target, "k = v1\n");
	HANDLE held = CreateFileA(target, GENERIC_READ,
							  FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
							  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	Config cfg;
	ok = ok && held != INVALID_HANDLE_VALUE && plat_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		char buf[64];
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 plat_read_text(target, buf, sizeof(buf)) &&
			 strcmp(buf, "k = v1\n") == 0 && plat_no_candidate_leftover(target);
	}
	if (held != INVALID_HANDLE_VALUE)
		CloseHandle(held);
	(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_ini_write_win_replace_sharing_cleanup", ok,
							 passed, failed);
}

void fun_test_ini_write_platform_run(int *passed, int *failed, int *skipped)
{
	test_platform_naming_and_hook(passed, failed);
	test_platform_collision(passed, failed);
	test_platform_path_limit(passed, failed);
	test_platform_non_regular(passed, failed, skipped);
	test_platform_hidden_dacl(passed, failed, skipped);
	test_platform_failure_cleanup(passed, failed);
	test_platform_stale_temp(passed, failed);
	test_platform_temp_dacl_matches_target(passed, failed, skipped);
	test_platform_dangling_symlink_candidate(passed, failed, skipped);
	test_platform_file_handle_identity(passed, failed);
	test_platform_replacement_identity(passed, failed);
	test_platform_create_temp_no_separator(passed, failed);
	test_platform_temp_dacl_from_source_handle(passed, failed);
	test_platform_directory_candidate(passed, failed);
	test_platform_replace_sharing_failure(passed, failed);
	test_platform_non_deletable_temp_cleanup(passed, failed);
}
