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

#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../../src/config/configPlatformEnv.h"

#include "platform_tests.h"

/* Internal to the config module; no public header exposes them. */
extern void fun_arch_set_envp(const char **envp);

#define FALLBACK_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1"
#define FALLBACK_ABSENT_NAME "FUN_ENV_FALLBACK_WIN_TEST_4C1_ABSENT"
#define FALLBACK_VALUE_CHARS 1000u
#define FALLBACK_LONG_CHARS 2000u
#define FALLBACK_SAVED_CHARS 32768u

static const unsigned char kZeroFill[FALLBACK_LONG_CHARS + 16] = { 0 };
static const unsigned char kA5Fill[16] = { 0xA5, 0xA5, 0xA5, 0xA5, 0xA5, 0xA5,
										   0xA5, 0xA5, 0xA5, 0xA5, 0xA5, 0xA5,
										   0xA5, 0xA5, 0xA5, 0xA5 };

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

void fun_test_env_fallback_run(int argc, const char **argv, int *passed,
							   int *failed)
{
	char out[FALLBACK_LONG_CHARS + 16];
	char exact[FALLBACK_LONG_CHARS + 1];
	char small[16];
	DWORD length;
	int ok;
	size_t out_len = 123;

	(void)argc;
	(void)argv;

	MemoryResult value_mem = fun_memory_allocate(FALLBACK_VALUE_CHARS + 1);
	if (fun_error_is_error(value_mem.error) || value_mem.value == NULL) {
		fun_test_platform_report("test_env_fallback_allocation", 0, passed,
								 failed);
		return;
	}
	MemoryResult long_mem = fun_memory_allocate(FALLBACK_LONG_CHARS + 1);
	if (fun_error_is_error(long_mem.error) || long_mem.value == NULL) {
		(void)fun_memory_free(&value_mem.value);
		fun_test_platform_report("test_env_fallback_allocation", 0, passed,
								 failed);
		return;
	}
	Memory value_memory = value_mem.value;
	Memory long_memory = long_mem.value;
	char *value = (char *)value_memory;
	char *long_value = (char *)long_memory;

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

	(void)fun_memory_fill(value, FALLBACK_VALUE_CHARS,
						  (uint64_t)'w' * 0x0101010101010101ULL);
	value[FALLBACK_VALUE_CHARS] = '\0';

	/* The process environment is the real one on this platform. */
	if (!SetEnvironmentVariableA(FALLBACK_NAME, value)) {
		fun_console_write_line("      SetEnvironmentVariableA failed");
		fun_test_platform_report("test_env_fallback_no_envp_value", 0, passed,
								 failed);
		restore_environment();
		(void)fun_memory_free(&value_memory);
		(void)fun_memory_free(&long_memory);
		return;
	}
	fun_arch_set_envp(NULL);

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
	out_len = 0;
	ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out), &out_len) ==
			 FUN_PLATFORM_ENV_FOUND &&
		 out_len == FALLBACK_VALUE_CHARS && fun_string_compare(out, value) == 0;
	fun_test_platform_report("test_env_fallback_no_envp_value", ok, passed,
							 failed);

	/* A 2000-byte value is returned complete. */
	(void)fun_memory_fill(long_value, FALLBACK_LONG_CHARS,
						  (uint64_t)'L' * 0x0101010101010101ULL);
	long_value[FALLBACK_LONG_CHARS] = '\0';
	if (SetEnvironmentVariableA(FALLBACK_NAME, long_value)) {
		fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
		out_len = 0;
		ok = fun_platform_env_lookup(FALLBACK_NAME, out, sizeof(out),
									 &out_len) == FUN_PLATFORM_ENV_FOUND &&
			 out_len == FALLBACK_LONG_CHARS &&
			 fun_string_compare(out, long_value) == 0;
	} else {
		ok = 0;
	}
	fun_test_platform_report("test_env_fallback_long_value_2000", ok, passed,
							 failed);

	/* A too-small buffer reports the exact required size including NUL
	 * and does not overwrite the caller's canary bytes. */
	fun_memory_copy((Memory)kA5Fill, (Memory)small, sizeof(small));
	out_len = 999;
	ok = fun_platform_env_lookup(FALLBACK_NAME, small, sizeof(small),
								 &out_len) == FUN_PLATFORM_ENV_TOO_SMALL &&
		 out_len == FALLBACK_LONG_CHARS + 1 &&
		 fun_memory_compare((Memory)small, (Memory)kA5Fill, sizeof(small))
				 .value == 0;
	fun_test_platform_report("test_env_fallback_too_small_reports_size", ok,
							 passed, failed);

	/* A buffer of the reported size returns the full value. */
	fun_memory_copy((Memory)kZeroFill, (Memory)exact, sizeof(exact));
	out_len = 0;
	ok = fun_platform_env_lookup(FALLBACK_NAME, exact, sizeof(exact),
								 &out_len) == FUN_PLATFORM_ENV_FOUND &&
		 out_len == FALLBACK_LONG_CHARS && exact[FALLBACK_LONG_CHARS] == '\0' &&
		 fun_string_compare(exact, long_value) == 0;
	fun_test_platform_report("test_env_fallback_exact_fit_succeeds", ok, passed,
							 failed);

	fun_memory_copy((Memory)kZeroFill, (Memory)out, sizeof(out));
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
		out[0] = 'x';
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
	(void)fun_memory_free(&value_memory);
	(void)fun_memory_free(&long_memory);
}
