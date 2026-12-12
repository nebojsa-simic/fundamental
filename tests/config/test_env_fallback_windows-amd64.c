/*
 * Environment fallback check - Windows AMD64.
 *
 * Windows has no fixed-size environment block and no read helper: when no
 * startup environment vector was captured, fun_platform_env_lookup() calls
 * GetEnvironmentVariableA() with the caller's buffer. The 64 KiB stack
 * overflow from issue #9 therefore cannot occur here, and there is no
 * equivalent trigger to reproduce. This unit still exercises the
 * no-envp branch end to end, including the value round-trip, so the
 * branch stays covered on this platform.
 *
 * The difference in behaviour when the caller's buffer is too small
 * (Windows reports "not found", Linux truncates and succeeds) is a
 * pre-existing deviation recorded in the config spec; it is not asserted
 * here on purpose.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stddef.h>
#include <string.h>

#include "fundamental/console/console.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
extern void fun_arch_set_envp(const char **envp);
int fun_platform_env_lookup(const char *env_var_name, char *out_buf,
							size_t buf_size);

#define FALLBACK_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1"
#define FALLBACK_ABSENT_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1_ABSENT"
#define FALLBACK_VALUE_CHARS 1000u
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
	char out[FALLBACK_VALUE_CHARS + 16];
	DWORD length;
	int ok;

	(void)argc;
	(void)argv;

	length = GetEnvironmentVariableA(FALLBACK_NAME, g_saved_value,
									 FALLBACK_SAVED_CHARS);
	g_had_saved_value = (length > 0 && length < FALLBACK_SAVED_CHARS);

	(void)memset(value, 'w', FALLBACK_VALUE_CHARS);
	value[FALLBACK_VALUE_CHARS] = '\0';

	/* The process environment is the real one on this platform. */
	if (!SetEnvironmentVariableA(FALLBACK_NAME, value)) {
		fun_console_write_line("      SetEnvironmentVariableA failed");
		fun_test_platform_report("test_env_fallback_no_envp_value", 0, passed,
								 failed);
		return;
	}
	fun_arch_set_envp(NULL);

	(void)memset(out, 0, sizeof(out));
	ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out)) == 0 &&
		 strcmp(out, value) == 0;
	fun_test_platform_report("test_env_fallback_no_envp_value", ok, passed,
							 failed);

	(void)memset(out, 0, sizeof(out));
	ok = fun_platform_env_lookup(FALLBACK_ABSENT_NAME, out, sizeof(out)) == -1;
	fun_test_platform_report("test_env_fallback_no_envp_absent", ok, passed,
							 failed);

	/* A variable that exists with an empty value is present, so it must be
	 * found and return "" rather than fall through to lower-priority
	 * sources. GetEnvironmentVariableA() returns 0 for both cases; only the
	 * not-found case carries ERROR_ENVVAR_NOT_FOUND. */
	if (SetEnvironmentVariableA(FALLBACK_NAME, "")) {
		(void)memset(out, 'x', sizeof(out));
		ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out)) == 0 &&
			 out[0] == '\0';
	} else {
		ok = 0;
	}
	fun_test_platform_report("test_env_fallback_empty_value", ok, passed,
							 failed);

	restore_environment();
}