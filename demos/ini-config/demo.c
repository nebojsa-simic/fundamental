/*
 * INI config end-to-end demo.
 *
 * Loads ini-config.ini from the executable directory through
 * fun_config_init() and verifies that every key=value line is retrievable.
 *
 * Regression demo for: "INI parser (fun_ini_parse) only stores the first
 * key=value line".
 */

#include "fundamental/config/config.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

typedef struct {
	const char *key;
	const char *expected;
} ExpectedKey;

static int check_key(Config *config, const char *key, const char *expected)
{
	StringResult value = fun_config_get_string(config, key);

	fun_console_write("  ");
	fun_console_write(key);
	fun_console_write(" = ");

	if (fun_error_is_error(value.error)) {
		fun_console_write_line("<MISSING>");
		return 0;
	}

	fun_console_write_line(value.value);

	if (fun_string_compare(value.value, expected) != 0) {
		fun_console_write("    expected: ");
		fun_console_write_line(expected);
		return 0;
	}

	return 1;
}

typedef struct {
	const ExpectedKey *expected;
	size_t expected_count;
	size_t visited;
	size_t matched;
	size_t stop_after; /* 0 = visit every pair */
	size_t format_failures;
} EnumState;

/* Format one line with fun_string_template() and print it. */
static bool print_template(String template, StringTemplateParam *params,
						   size_t param_count)
{
	char line[512];
	voidResult formatted =
		fun_string_template(template, params, param_count, line, sizeof(line));

	if (fun_error_is_error(formatted.error)) {
		fun_console_write_line("FAIL: string formatting");
		return false;
	}

	fun_console_write_line(line);
	return true;
}

/* Print each INI pair and check it against the expected table. Returning false
 * stops the walk early; that is still a successful walk. */
static bool enum_visitor(String key, String value, void *context)
{
	EnumState *state = (EnumState *)context;

	StringTemplateParam pair[] = { { "key", { .stringValue = key } },
								   { "value", { .stringValue = value } } };
	if (!print_template("  ${key} = ${value}", pair, 2))
		state->format_failures++;

	for (size_t i = 0; i < state->expected_count; i++) {
		if (fun_string_compare(key, state->expected[i].key) == 0 &&
			fun_string_compare(value, state->expected[i].expected) == 0) {
			state->matched++;
			break;
		}
	}

	state->visited++;
	return state->stop_after == 0 || state->visited < state->stop_after;
}

/* Count pairs without printing; used to demonstrate early stop. */
static bool stop_visitor(String key, String value, void *context)
{
	(void)key;
	(void)value;
	EnumState *state = (EnumState *)context;
	state->visited++;
	return state->visited < state->stop_after;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;

	const ExpectedKey expected[] = {
		{ "name", "fun" },
		{ "version", "0.1.0" },
		{ "description", "CLI tool for building fundamental library projects" },
		{ "fundamental", "local" },
		{ "standard", "-nostdlib" },
		{ "flags", "-fno-builtin -fno-exceptions" },
		{ "cpu", "avx512" },
	};
	const size_t expected_count = sizeof(expected) / sizeof(expected[0]);

	fun_console_write_line("=== INI config end-to-end demo ===");
	fun_console_write_line(
		"Loading ini-config.ini via fun_config_init(\"ini-config\")");
	fun_console_write_line("");

	Config config = { 0 };
	ErrorResult init_result = fun_async_await_result(
		fun_config_init(&config, "ini-config", 0, NULL), -1);
	if (fun_error_is_error(init_result)) {
		fun_console_write_line("FAIL: could not load config");
		return 1;
	}

	size_t ok_count = 0;
	for (size_t i = 0; i < expected_count; i++) {
		if (check_key(&config, expected[i].key, expected[i].expected))
			ok_count++;
	}

	boolResult has_cpu = fun_config_has(&config, "cpu");

	fun_console_write_line("");
	fun_console_write("fun_config_has(\"cpu\") = ");
	fun_console_write_line(has_cpu.value ? "true" : "false");

	/* Walk the INI source itself: every parsed key/value pair must show up,
	 * while CLI/env values and ignored lines stay absent. */
	fun_console_write_line("");
	fun_console_write_line(
		"Enumerating every key/value pair loaded from the INI:");

	EnumState walk = { expected, expected_count, 0, 0, 0, 0 };
	size_tResult enumerated =
		fun_config_for_each_ini(&config, enum_visitor, &walk);
	bool enum_ok = fun_error_is_ok(enumerated.error) &&
				   enumerated.value == expected_count &&
				   walk.matched == expected_count && walk.format_failures == 0;

	StringTemplateParam enum_params[] = {
		{ "count", { .intValue = (int64_t)enumerated.value } },
		{ "expected", { .intValue = (int64_t)expected_count } }
	};
	print_template("Enumerated #{count} pairs (expected #{expected})",
				   enum_params, 2);

	/* Early stop: returning false ends the walk successfully. */
	fun_console_write_line("");
	fun_console_write_line("Early stop after 2 pairs:");

	EnumState stop_walk = { expected, expected_count, 0, 0, 2, 0 };
	size_tResult stopped =
		fun_config_for_each_ini(&config, stop_visitor, &stop_walk);
	bool early_ok = fun_error_is_ok(stopped.error) && stopped.value == 2 &&
					stop_walk.visited == 2;

	StringTemplateParam stop_params[] = {
		{ "count", { .intValue = (int64_t)stopped.value } }
	};
	bool stop_printed =
		print_template(early_ok ? "Stopped after #{count} pairs (success)" :
								  "Stopped after #{count} pairs (FAILED)",
					   stop_params, 1);
	early_ok = early_ok && stop_printed;

	int ok =
		(ok_count == expected_count && has_cpu.value && enum_ok && early_ok);
	fun_console_write_line(ok ? "PASS: all INI keys retrieved" :
								"FAIL: INI keys missing");

	fun_config_destroy(&config);
	return ok ? 0 : 1;
}
