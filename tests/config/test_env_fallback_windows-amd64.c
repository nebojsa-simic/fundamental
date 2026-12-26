/*
 * Environment fallback check - Windows AMD64.
 *
 * Windows has no fixed-size environment block and no read helper: when no
 * startup environment vector was captured, fun_platform_env_lookup() uses
 * GetEnvironmentVariableA() to size the required buffer and copy the value.
 * There is no truncation deviation: empty, absent, too-small and long values
 * (up to the platform environment limits) follow the same unified sizing
 * contract on Windows and Linux.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stddef.h>
#include <string.h>

#include "fundamental/console/console.h"

#include "../../src/config/configPlatformEnv.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
extern void fun_arch_set_envp(const char **envp);

#define FALLBACK_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1"
#define FALLBACK_ABSENT_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1_ABSENT"
#define FALLBACK_VALUE_CHARS 1000u
#define FALLBACK_LONG_CHARS 2000u
#define FALLBACK_SAVED_CHARS 32768u

static char g_saved_value[FALLBACK_SAVED_CHARS];
static int g_had_saved_value = 0;

/* Put the process environment back the way it was. */
static void restore_environment(void)
{
	if (g_had_saved_value)
		SetEnvironmentVariableA(FALLBACK_NAME, g_saved_value);
	else
		SetEnvironmentVariableA(FALLBACK_NAME, NULL);
}

void fun_test_env_fallback_run(int argc, char **argv, int *passed, int *failed)
{
	char value[FALLBACK_VALUE_CHARS + 1];
	char long_value[FALLBACK_LONG_CHARS + 1];
	char out[FALLBACK_LONG_CHARS + 16];
	char exact[FALLBACK_LONG_CHARS + 1];
	char small[16];
	DWORD length;
	int ok;
	size_t out_len = 123;

	(void)argc;
	(void)argv;

	length = GetEnvironmentVariableA(FALLBACK_NAME, g_saved_value,
									 FALLBACK_SAVED_CHARS);
	g_had_saved_value = (length > 0 && length < FALLBACK_SAVED_CHARS);

	/* Invalid arguments are rejected before touching the environment. */
	out_len = 123;
	ok = fun_platform_env_lookup(NULL, out, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup("", out, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup(FALLBACK_NAME, NULL, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	out_len = 123;
	ok = ok &&
		 fun_platform_env_lookup(FALLBACK_NAME, out, 0, &out_len) ==
			 FUN_PLATFORM_ENV_ERROR &&
		 out_len == 0;
	ok = ok && fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out), NULL) ==
				   FUN_PLATFORM_ENV_ERROR;
	fun_test_platform_report("test_env_lookup_rejects_invalid_arguments", ok,
							 passed, failed);

	(void)memset(value, 'w', FALLBACK_VALUE_CHARS);
	value[FALLBACK_VALUE_CHARS] = '\0';

	/* The process environment is the real one on this platform. */
	if (!SetEnvironmentVariableA(FALLBACK_NAME, value)) {
		fun_console_write_line("      SetEnvironmentVariableA failed");
		fun_test_platform_report("test_env_fallback_no_envp_value", 0, passed,
								 failed);
		restore_environment();
		return;
	}
	fun_arch_set_envp(NULL);

	(void)memset(out, 0, sizeof(out));
	out_len = 0;
	ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_FOUND &&
		 out_len == FALLBACK_VALUE_CHARS && strcmp(out, value) == 0;
	fun_test_platform_report("test_env_fallback_no_envp_value", ok, passed,
							 failed);

	/* A 2000-byte value is returned complete. */
	(void)memset(long_value, 'L', FALLBACK_LONG_CHARS);
	long_value[FALLBACK_LONG_CHARS] = '\0';
	if (SetEnvironmentVariableA(FALLBACK_NAME, long_value)) {
		(void)memset(out, 0, sizeof(out));
		out_len = 0;
		ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out),
									 &out_len) == FUN_PLATFORM_ENV_FOUND &&
			 out_len == FALLBACK_LONG_CHARS && strcmp(out, long_value) == 0;
	} else {
		ok = 0;
	}
	fun_test_platform_report("test_env_fallback_long_value_2000", ok, passed,
							 failed);

	/* A too-small buffer reports the exact required size including NUL
	 * and does not overwrite the caller's canary bytes. */
	(void)memset(small, 0xA5, sizeof(small));
	out_len = 999;
	ok = fun_platform_env_lookup(FALLBACK_NAME, small, sizeof(small),
								 &out_len) == FUN_PLATFORM_ENV_TOO_SMALL &&
		 out_len == FALLBACK_LONG_CHARS + 1;
	for (size_t i = 0; ok && i < sizeof(small); i++)
		ok = ((unsigned char)small[i] == 0xA5);
	fun_test_platform_report("test_env_fallback_too_small_reports_size", ok,
							 passed, failed);

	/* A buffer of the reported size returns the full value. */
	(void)memset(exact, 0, sizeof(exact));
	out_len = 0;
	ok = fun_platform_env_lookup(FALLBACK_NAME, exact, sizeof(exact),
								 &out_len) == FUN_PLATFORM_ENV_FOUND &&
		 out_len == FALLBACK_LONG_CHARS && exact[FALLBACK_LONG_CHARS] == '\0' &&
		 strcmp(exact, long_value) == 0;
	fun_test_platform_report("test_env_fallback_exact_fit_succeeds", ok, passed,
							 failed);

	(void)memset(out, 0, sizeof(out));
	out_len = 999;
	ok = fun_platform_env_lookup(FALLBACK_ABSENT_NAME, out, sizeof(out),
								 &out_len) == FUN_PLATFORM_ENV_NOT_FOUND &&
		 out_len == 0;
	fun_test_platform_report("test_env_fallback_no_envp_absent", ok, passed,
							 failed);

	/* A variable that exists with an empty value is present, so it must be
	 * found and return "" rather than fall through to lower-priority
	 * sources. */
	if (SetEnvironmentVariableA(FALLBACK_NAME, "")) {
		(void)memset(out, 'x', sizeof(out));
		out_len = 999;
		ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out),
									 &out_len) == FUN_PLATFORM_ENV_FOUND &&
			 out_len == 0 && out[0] == '\0';
	} else {
		ok = 0;
	}
	fun_test_platform_report("test_env_fallback_empty_value", ok, passed,
							 failed);

	restore_environment();
}
