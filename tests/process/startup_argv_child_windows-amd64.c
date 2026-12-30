/*
 * Freestanding Windows startup argv helper.
 *
 * Defines a strong fun_startup_run() so the weak reference in
 * arch/startup/windows-amd64/windows.c resolves to this unit. It snapshots the
 * argc/argv passed to startup, then cli_main verifies the values it received
 * match that snapshot before printing a deterministic transcript:
 *
 *   argc=<argc>
 *   argv0=<argv[0]>
 *   arg=<argv[i]>      (one line per i >= 1)
 */

#include <stddef.h>

#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

#define SNAPSHOT_MAX_ARGS 64
#define SNAPSHOT_TEXT_CAPACITY 16384

static int g_run_argc = -1;
static int g_run_valid = 0;
static const char *g_run_argv[SNAPSHOT_MAX_ARGS];
static char g_run_text[SNAPSHOT_TEXT_CAPACITY];

void fun_startup_run(int argc, const char **argv)
{
	g_run_argc = argc;
	g_run_valid = argc >= 0 && argc < SNAPSHOT_MAX_ARGS &&
				  (argc == 0 || argv != NULL);
	size_t used = 0;

	for (int i = 0; i < argc && g_run_valid; i++) {
		if (argv[i] == NULL) {
			g_run_valid = 0;
			break;
		}
		StringLength length = fun_string_length(argv[i]);
		if (used + (size_t)length + 1 > sizeof(g_run_text)) {
			g_run_valid = 0;
			break;
		}
		if (fun_error_is_error(fun_string_copy(argv[i], g_run_text + used,
											   sizeof(g_run_text) - used)
								   .error)) {
			g_run_valid = 0;
			break;
		}
		g_run_argv[i] = g_run_text + used;
		used += (size_t)length + 1;
	}
	if (g_run_valid && (argv == NULL || argv[argc] != NULL))
		g_run_valid = 0;
}

static int snapshot_matches(int argc, const char **argv)
{
	if (!g_run_valid || g_run_argc != argc || argv == NULL)
		return 0;
	for (int i = 0; i < argc; i++) {
		if (argv[i] == NULL || g_run_argv[i] == NULL)
			return 0;
		if (fun_string_compare(argv[i], g_run_argv[i]) != 0)
			return 0;
	}
	return argv[argc] == NULL;
}

int cli_main(int argc, const char **argv)
{
	if (!snapshot_matches(argc, argv)) {
		fun_console_write_line("startup snapshot mismatch");
		fun_console_flush();
		return 1;
	}

	char count[16];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)argc, 10, count, sizeof(count)).error)) {
		fun_console_flush();
		return 1;
	}

	fun_console_write("argc=");
	fun_console_write_line(count);
	fun_console_write("argv0=");
	fun_console_write_line(argv[0]);
	for (int i = 1; i < argc; i++) {
		fun_console_write("arg=");
		fun_console_write_line(argv[i]);
	}
	fun_console_flush();
	return 0;
}
