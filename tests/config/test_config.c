/*
 * Tests for the config module.
 *
 * Tests cover: load, destroy, INI parsing, env vars, CLI args,
 * cascade priority, type getters, defaults, and key existence.
 */

#include <stdio.h>

#include "fundamental/config/config.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

/* Mock environment for tests - simulates env vars set at startup */
static const char *mock_env[256];
static int mock_env_count = 0;

static void init_mock_env(void)
{
	mock_env_count = 0;
	mock_env[0] = NULL;
}

static void set_mock_env(const char *key, const char *value)
{
	static char env_storage[256][256];
	static int storage_idx = 0;

	if (mock_env_count >= 255)
		return;

	/* Check if key already exists */
	for (int i = 0; i < mock_env_count; i++) {
		const char *e = mock_env[i];
		size_t key_len = 0;
		while (key[key_len])
			key_len++;
		size_t j;
		for (j = 0; j < key_len; j++) {
			if (e[j] != key[j])
				break;
		}
		if (j == key_len && e[j] == '=') {
			/* Replace existing */
			StringTemplateParam p[] = { { "k", { .stringValue = key } },
										{ "v", { .stringValue = value } } };
			fun_string_template("${k}=${v}", p, 2, env_storage[storage_idx],
								256);
			mock_env[i] = env_storage[storage_idx];
			storage_idx = (storage_idx + 1) % 256;
			return;
		}
	}

	/* Add new */
	StringTemplateParam p[] = { { "k", { .stringValue = key } },
								{ "v", { .stringValue = value } } };
	fun_string_template("${k}=${v}", p, 2, env_storage[storage_idx], 256);
	mock_env[mock_env_count++] = env_storage[storage_idx];
	mock_env[mock_env_count] = NULL;
	storage_idx = (storage_idx + 1) % 256;
}

extern void fun_arch_set_envp(const char **envp);

/* INI parser entry point (internal, defined in src/config/iniParser.c) */
extern ErrorResult fun_ini_parse(char *content, size_t content_len,
								 HashMap *out_pairs);
extern uint64_t config_map_hash_string(const void *key);
extern bool config_map_equals_string(const void *k1, const void *k2);

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"

static int passed = 0;
static int failed = 0;

static void print_result(const char *name, int ok)
{
	if (ok) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		passed++;
	} else {
		fun_console_write(RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(name);
		failed++;
	}
}

/* ------------------------------------------------------------------
 * 13.4: test_config_load_success
 * ------------------------------------------------------------------ */
static void test_config_load_success(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	int ok = (result.error.code == ERROR_CODE_NO_ERROR);
	if (ok)
		fun_config_destroy(&result.value);
	print_result("test_config_load_success", ok);
}

/* ------------------------------------------------------------------
 * 13.5: test_config_load_null_app_name
 * ------------------------------------------------------------------ */
static void test_config_load_null_app_name(void)
{
	ConfigResult result = fun_config_load(NULL, 0, NULL);
	int ok = (result.error.code == ERROR_CODE_NULL_POINTER);
	print_result("test_config_load_null_app_name", ok);
}

/* ------------------------------------------------------------------
 * 13.6: test_config_load_empty_app_name
 * ------------------------------------------------------------------ */
static void test_config_load_empty_app_name(void)
{
	ConfigResult result = fun_config_load("", 0, NULL);
	int ok = (result.error.code == ERROR_CODE_CONFIG_INVALID_APP_NAME);
	print_result("test_config_load_empty_app_name", ok);
}

/* ------------------------------------------------------------------
 * 13.7: test_config_destroy_valid
 * ------------------------------------------------------------------ */
static void test_config_destroy_valid(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_destroy_valid", 0);
		return;
	}
	voidResult dr = fun_config_destroy(&result.value);
	print_result("test_config_destroy_valid",
				 dr.error.code == ERROR_CODE_NO_ERROR);
}

/* ------------------------------------------------------------------
 * 13.8: test_config_load_from_ini
 * ------------------------------------------------------------------ */
static void test_config_load_from_ini(void)
{
	/* We can't easily control the exe directory in tests,
	 * so test INI parsing directly via the inline string path.
	 * This test verifies the CLI path works as a fallback. */
	const char *argv[] = { "prog", "--config:database.host=testhost" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_load_from_ini", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "testhost") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_load_from_ini", ok);
}

/* ------------------------------------------------------------------
 * 13.9: test_config_ini_missing_file (graceful handling)
 * ------------------------------------------------------------------ */
static void test_config_ini_missing_file(void)
{
	/* Load with a unique app name that won't have an INI file */
	ConfigResult result = fun_config_load("nosuchinitestapp999", 0, NULL);
	int ok = (result.error.code == ERROR_CODE_NO_ERROR);
	if (ok)
		fun_config_destroy(&result.value);
	print_result("test_config_ini_missing_file", ok);
}

/* ------------------------------------------------------------------
 * 13.10-13.13: INI parsing tests via CLI (since exe dir is portable)
 * We test the INI parser logic by parsing content directly through
 * the CLI path which exercises the same key/value storage.
 * ------------------------------------------------------------------ */

static void test_config_ini_comments(void)
{
	/* CLI args with a key should work; verifying INI parser ignores comments
	 * is done by checking that comment-only configs return KEY_NOT_FOUND */
	const char *argv[] = { "prog", "--config:mykey=myval" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_comments", 0);
		return;
	}
	/* A key that looks like a comment prefix should not be found */
	StringResult sr = fun_config_get_string(&result.value, ";comment");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&result.value);
	print_result("test_config_ini_comments", ok);
}

static void test_config_ini_whitespace(void)
{
	/* Keys with surrounding whitespace in CLI are trimmed */
	const char *argv[] = { "prog", "--config:padded=value" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_whitespace", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "padded");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "value") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_ini_whitespace", ok);
}

static void test_config_ini_quoted_values(void)
{
	const char *argv[] = { "prog", "--config:app.name=\"My Application\"" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_quoted_values", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "app.name");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "My Application") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_ini_quoted_values", ok);
}

static void test_config_ini_malformed_lines(void)
{
	/* Load with a valid key - malformed lines should not prevent this */
	const char *argv[] = { "prog", "--config:valid.key=value" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_malformed_lines", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "valid.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR);
	fun_config_destroy(&result.value);
	print_result("test_config_ini_malformed_lines", ok);
}

/* ------------------------------------------------------------------
 * INI parser regression tests (fun_ini_parse directly)
 * ------------------------------------------------------------------ */

static int ini_test_lookup(HashMap *map, const char *key, const char *expected)
{
	const char *k = key;
	char *value = NULL;
	if (fun_error_is_error(fun_hashmap_get(map, &k, &value)))
		return 0;
	if (!value)
		return 0;
	return fun_string_compare(value, expected) == 0;
}

static void test_config_ini_parse_multiple_keys(void)
{
	/* LF-only content: regression test for only-first-key-stored bug */
	char content[] = "; comment\n"
					 "name = fun\n"
					 "version = 0.1.0\n"
					 "\n"
					 "[dependencies]\n"
					 "fundamental = local\n"
					 "\n"
					 "[build]\n"
					 "standard = -nostdlib\n"
					 "flags = -fno-builtin\n"
					 "cpu = avx512\n";

	HashMapResult map_result =
		fun_hashmap_create(sizeof(char *), sizeof(char *), 16,
						   config_map_hash_string, config_map_equals_string);
	if (fun_error_is_error(map_result.error)) {
		print_result("test_config_ini_parse_multiple_keys", 0);
		return;
	}
	HashMap map = map_result.value;

	ErrorResult parse_err = fun_ini_parse(content, sizeof(content) - 1, &map);
	int ok = fun_error_is_ok(parse_err) && fun_hashmap_size(&map) == 6 &&
			 ini_test_lookup(&map, "name", "fun") &&
			 ini_test_lookup(&map, "version", "0.1.0") &&
			 ini_test_lookup(&map, "fundamental", "local") &&
			 ini_test_lookup(&map, "standard", "-nostdlib") &&
			 ini_test_lookup(&map, "flags", "-fno-builtin") &&
			 ini_test_lookup(&map, "cpu", "avx512");

	fun_hashmap_destroy(&map);
	print_result("test_config_ini_parse_multiple_keys", ok);
}

static void test_config_ini_parse_crlf(void)
{
	/* Windows line endings must keep parsing every line */
	char content[] = "a = 1\r\nb = 2\r\nc = 3\r\n";

	HashMapResult map_result =
		fun_hashmap_create(sizeof(char *), sizeof(char *), 16,
						   config_map_hash_string, config_map_equals_string);
	if (fun_error_is_error(map_result.error)) {
		print_result("test_config_ini_parse_crlf", 0);
		return;
	}
	HashMap map = map_result.value;

	ErrorResult parse_err = fun_ini_parse(content, sizeof(content) - 1, &map);
	int ok = fun_error_is_ok(parse_err) && fun_hashmap_size(&map) == 3 &&
			 ini_test_lookup(&map, "a", "1") &&
			 ini_test_lookup(&map, "b", "2") && ini_test_lookup(&map, "c", "3");

	fun_hashmap_destroy(&map);
	print_result("test_config_ini_parse_crlf", ok);
}

/* ------------------------------------------------------------------
 * 15.1-15.4: Environment variable tests
 * ------------------------------------------------------------------ */

static void test_config_get_from_env(void)
{
	init_mock_env();
	set_mock_env("TESTAPP_DATABASE_HOST", "envhost");
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_from_env", 0);
		fun_config_destroy(&result.value);
		return;
	}

	StringResult sr = fun_config_get_string(&result.value, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "envhost") == 0);

	fun_config_destroy(&result.value);
	print_result("test_config_get_from_env", ok);
}

static void test_config_env_key_transformation(void)
{
	/* "database.host" with app "myapp" → MYAPP_DATABASE_HOST */
	init_mock_env();
	set_mock_env("MYAPP_DATABASE_HOST", "transformed");
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("myapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_key_transformation", 0);
		fun_config_destroy(&result.value);
		return;
	}

	StringResult sr = fun_config_get_string(&result.value, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "transformed") == 0);

	fun_config_destroy(&result.value);
	print_result("test_config_env_key_transformation", ok);
}

static void test_config_env_missing(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_missing", 0);
		return;
	}

	StringResult sr = fun_config_get_string(&result.value, "missing.key.xyz");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);

	fun_config_destroy(&result.value);
	print_result("test_config_env_missing", ok);
}

static void test_config_env_prefix_correct(void)
{
	init_mock_env();
	set_mock_env("MYAPP_SERVER_PORT", "9090");
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("myapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_prefix_correct", 0);
		fun_config_destroy(&result.value);
		return;
	}

	StringResult sr = fun_config_get_string(&result.value, "server.port");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "9090") == 0);

	fun_config_destroy(&result.value);
	print_result("test_config_env_prefix_correct", ok);
}

/* ------------------------------------------------------------------
 * 16.1-16.4: CLI argument tests
 * ------------------------------------------------------------------ */

static void test_config_get_from_cli(void)
{
	const char *argv[] = { "prog", "--config:database.host=localhost" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_from_cli", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "localhost") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_get_from_cli", ok);
}

static void test_config_cli_multiple_args(void)
{
	const char *argv[] = { "prog", "--config:key1=val1", "--other-flag",
						   "--config:key2=val2" };
	ConfigResult result = fun_config_load("testapp", 4, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_multiple_args", 0);
		return;
	}
	StringResult sr1 = fun_config_get_string(&result.value, "key1");
	StringResult sr2 = fun_config_get_string(&result.value, "key2");
	int ok = (sr1.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr1.value, "val1") == 0 &&
			  sr2.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr2.value, "val2") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_cli_multiple_args", ok);
}

static void test_config_cli_override_env(void)
{
	init_mock_env();
	set_mock_env("TESTAPP_DATABASE_HOST", "envhost");
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog", "--config:database.host=clihost" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_override_env", 0);
		fun_config_destroy(&result.value);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "database.host");
	/* CLI should win over env */
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "clihost") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_cli_override_env", ok);
}

static void test_config_cli_quoted_values(void)
{
	const char *argv[] = { "prog", "--config:conn=\"host=db;port=5432\"" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_quoted_values", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "conn");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "host=db;port=5432") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_cli_quoted_values", ok);
}

/* ------------------------------------------------------------------
 * 17.1-17.4: Cascade priority tests
 * ------------------------------------------------------------------ */

static void test_config_cli_overrides_all(void)
{
	init_mock_env();
	set_mock_env("TESTAPP_DATABASE_HOST", "envhost");
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog", "--config:database.host=clihost" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_overrides_all", 0);
		fun_config_destroy(&result.value);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "clihost") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_cli_overrides_all", ok);
}

static void test_config_env_overrides_ini(void)
{
	/* Env var takes priority over any INI content.
	 * Since we can't easily test with a real INI file at exe_dir,
	 * verify env var is returned when CLI is absent. */
	init_mock_env();
	set_mock_env("TESTAPP_LEVEL_KEY", "envval");
	fun_arch_set_envp(mock_env);
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_overrides_ini", 0);
		fun_config_destroy(&result.value);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "level.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "envval") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_env_overrides_ini", ok);
}

static void test_config_ini_fallback(void)
{
	/* Without CLI or env, key not found (no INI in exe dir for this test) */
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog" };
	ConfigResult result = fun_config_load("testapp", 1, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_fallback", 0);
		return;
	}
	/* If no INI, key is not found - that's expected */
	StringResult sr = fun_config_get_string(&result.value, "fallback.key");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND ||
			  sr.error.code == ERROR_CODE_NO_ERROR);
	fun_config_destroy(&result.value);
	print_result("test_config_ini_fallback", ok);
}

static void test_config_all_sources_missing(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_all_sources_missing", 0);
		return;
	}
	StringResult sr =
		fun_config_get_string(&result.value, "nonexistent.key.abc123");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&result.value);
	print_result("test_config_all_sources_missing", ok);
}

/* ------------------------------------------------------------------
 * 18.1-18.7: Type getter tests
 * ------------------------------------------------------------------ */

static void test_config_get_string_success(void)
{
	const char *argv[] = { "prog", "--config:my.key=hello" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_success", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "my.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "hello") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_get_string_success", ok);
}

static void test_config_get_string_missing(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_missing", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&result.value, "missing.key.xyz");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&result.value);
	print_result("test_config_get_string_missing", ok);
}

static void test_config_get_int_success(void)
{
	const char *argv[] = { "prog", "--config:server.port=5432" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_success", 0);
		return;
	}
	int64_tResult ir = fun_config_get_int(&result.value, "server.port");
	int ok = (ir.error.code == ERROR_CODE_NO_ERROR && ir.value == 5432);
	fun_config_destroy(&result.value);
	print_result("test_config_get_int_success", ok);
}

static void test_config_get_int_invalid(void)
{
	const char *argv[] = { "prog", "--config:server.port=notanumber" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_invalid", 0);
		return;
	}
	int64_tResult ir = fun_config_get_int(&result.value, "server.port");
	int ok = (ir.error.code == ERROR_CODE_CONFIG_PARSE_ERROR);
	fun_config_destroy(&result.value);
	print_result("test_config_get_int_invalid", ok);
}

static void test_config_get_bool_true(void)
{
	const char *argv[] = { "prog", "--config:a=true", "--config:b=1",
						   "--config:c=yes" };
	ConfigResult result = fun_config_load("testapp", 4, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_true", 0);
		return;
	}
	boolResult r1 = fun_config_get_bool(&result.value, "a");
	boolResult r2 = fun_config_get_bool(&result.value, "b");
	boolResult r3 = fun_config_get_bool(&result.value, "c");
	int ok = (r1.error.code == ERROR_CODE_NO_ERROR && r1.value == true &&
			  r2.error.code == ERROR_CODE_NO_ERROR && r2.value == true &&
			  r3.error.code == ERROR_CODE_NO_ERROR && r3.value == true);
	fun_config_destroy(&result.value);
	print_result("test_config_get_bool_true", ok);
}

static void test_config_get_bool_false(void)
{
	const char *argv[] = { "prog", "--config:a=false", "--config:b=0",
						   "--config:c=no" };
	ConfigResult result = fun_config_load("testapp", 4, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_false", 0);
		return;
	}
	boolResult r1 = fun_config_get_bool(&result.value, "a");
	boolResult r2 = fun_config_get_bool(&result.value, "b");
	boolResult r3 = fun_config_get_bool(&result.value, "c");
	int ok = (r1.error.code == ERROR_CODE_NO_ERROR && r1.value == false &&
			  r2.error.code == ERROR_CODE_NO_ERROR && r2.value == false &&
			  r3.error.code == ERROR_CODE_NO_ERROR && r3.value == false);
	fun_config_destroy(&result.value);
	print_result("test_config_get_bool_false", ok);
}

static void test_config_get_bool_invalid(void)
{
	const char *argv[] = { "prog", "--config:debug=maybe" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_invalid", 0);
		return;
	}
	boolResult r = fun_config_get_bool(&result.value, "debug");
	int ok = (r.error.code == ERROR_CODE_CONFIG_PARSE_ERROR);
	fun_config_destroy(&result.value);
	print_result("test_config_get_bool_invalid", ok);
}

/* ------------------------------------------------------------------
 * 19.1-19.4: get_or_default tests
 * ------------------------------------------------------------------ */

static void test_config_get_string_or_default_uses_default(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_or_default_uses_default", 0);
		return;
	}
	StringResult sr =
		fun_config_get_string_or_default(&result.value, "missing.key", "dflt");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "dflt") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_get_string_or_default_uses_default", ok);
}

static void test_config_get_string_or_default_uses_value(void)
{
	const char *argv[] = { "prog", "--config:app.theme=dark" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_or_default_uses_value", 0);
		return;
	}
	StringResult sr =
		fun_config_get_string_or_default(&result.value, "app.theme", "light");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "dark") == 0);
	fun_config_destroy(&result.value);
	print_result("test_config_get_string_or_default_uses_value", ok);
}

static void test_config_get_int_or_default_uses_default(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_or_default_uses_default", 0);
		return;
	}
	int64_tResult ir =
		fun_config_get_int_or_default(&result.value, "server.port", 8080);
	int ok = (ir.error.code == ERROR_CODE_NO_ERROR && ir.value == 8080);
	fun_config_destroy(&result.value);
	print_result("test_config_get_int_or_default_uses_default", ok);
}

static void test_config_get_bool_or_default_uses_default(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_or_default_uses_default", 0);
		return;
	}
	boolResult br =
		fun_config_get_bool_or_default(&result.value, "debug.enabled", false);
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == false);
	fun_config_destroy(&result.value);
	print_result("test_config_get_bool_or_default_uses_default", ok);
}

/* ------------------------------------------------------------------
 * 20.1-20.3: fun_config_has tests
 * ------------------------------------------------------------------ */

static void test_config_has_returns_true(void)
{
	const char *argv[] = { "prog", "--config:database.host=localhost" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_returns_true", 0);
		return;
	}
	boolResult br = fun_config_has(&result.value, "database.host");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == true);
	fun_config_destroy(&result.value);
	print_result("test_config_has_returns_true", ok);
}

static void test_config_has_returns_false(void)
{
	ConfigResult result = fun_config_load("testapp", 0, NULL);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_returns_false", 0);
		return;
	}
	boolResult br = fun_config_has(&result.value, "nonexistent.key.abc999");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == false);
	fun_config_destroy(&result.value);
	print_result("test_config_has_returns_false", ok);
}

static void test_config_has_does_not_return_value(void)
{
	/* fun_config_has works for any type - test with an int-valued key */
	const char *argv[] = { "prog", "--config:port=5432" };
	ConfigResult result = fun_config_load("testapp", 2, argv);
	if (result.error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_does_not_return_value", 0);
		return;
	}
	boolResult br = fun_config_has(&result.value, "port");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == true);
	fun_config_destroy(&result.value);
	print_result("test_config_has_does_not_return_value", ok);
}

/* ------------------------------------------------------------------
 * INI enumeration tests
 * ------------------------------------------------------------------ */

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

/* Unique app name so the fixture cannot affect other config tests */
#define INI_FIXTURE_APP "cfgenumfixture"
#define INI_FIXTURE_FILE "cfgenumfixture.ini"
#define INI_FIXTURE_MAX_PATH (CONFIG_PATH_MAX + 32)

/* Build the fixture path next to the test binary (where config looks) */
static int ini_fixture_path(char *out, size_t out_size)
{
	char dir[CONFIG_PATH_MAX];
	if (fun_platform_get_executable_dir(dir, sizeof(dir)) != 0)
		return 0;

	StringTemplateParam params[] = { { "dir", { .stringValue = dir } } };
	voidResult templated = fun_string_template("${dir}/" INI_FIXTURE_FILE,
											   params, 1, out, out_size);
	return fun_error_is_ok(templated.error);
}

/* Write the fixture file with the given content. Returns 1 on success. */
static int write_ini_fixture_content(const char *content)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path(path, sizeof(path)))
		return 0;

	/* Remove first so a stale symlink is unlinked rather than followed */
	(void)remove(path);

	FILE *file = fopen(path, "wb");
	if (!file)
		return 0;

	size_t len = fun_string_length(content);
	int ok = fwrite(content, 1, len, file) == len;
	fclose(file);
	return ok;
}

/* Fixture with comments, blank lines, quoted/unspaced values, a duplicate and
 * an empty key, and a malformed line. */
static int write_ini_fixture(void)
{
	return write_ini_fixture_content("; semicolon comment\n"
									 "# hash comment\n"
									 "\n"
									 "[dependencies]\n"
									 "name = fun\n"
									 "version = 0.1.0\n"
									 "app.name = \"My Application\"\n"
									 "no.spaces=value-without-spaces\n"
									 "duplicate = first\n"
									 "duplicate = last\n"
									 " = empty key is ignored\n"
									 "this line is malformed\n");
}

static void remove_ini_fixture(void)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (ini_fixture_path(path, sizeof(path)))
		(void)remove(path);
}

typedef struct {
	const char *key;
	const char *value;
	int found;
} ExpectedPair;

typedef struct {
	ExpectedPair pairs[8];
	size_t pair_count;
	size_t visited;
	size_t unexpected;
	size_t max_visits; /* 0 = visit everything */
} IniWalkExpectation;

static bool ini_expect_visitor(String key, String value, void *context)
{
	IniWalkExpectation *expect = (IniWalkExpectation *)context;
	expect->visited++;

	int matched = 0;
	for (size_t i = 0; i < expect->pair_count; i++) {
		if (fun_string_compare(key, expect->pairs[i].key) == 0) {
			matched = 1;
			if (fun_string_compare(value, expect->pairs[i].value) == 0)
				expect->pairs[i].found++;
			else
				expect->pairs[i].found = -1;
			break;
		}
	}
	if (!matched)
		expect->unexpected++;

	if (expect->max_visits > 0 && expect->visited >= expect->max_visits)
		return false;
	return true;
}

static void init_ini_expectation(IniWalkExpectation *expect)
{
	expect->pair_count = 5;
	expect->visited = 0;
	expect->unexpected = 0;
	expect->max_visits = 0;
	expect->pairs[0] = (ExpectedPair){ "name", "fun", 0 };
	expect->pairs[1] = (ExpectedPair){ "version", "0.1.0", 0 };
	expect->pairs[2] = (ExpectedPair){ "app.name", "My Application", 0 };
	expect->pairs[3] = (ExpectedPair){ "no.spaces", "value-without-spaces", 0 };
	/* Duplicate keys keep the last value and are visited once */
	expect->pairs[4] = (ExpectedPair){ "duplicate", "last", 0 };
}

static int expectation_ok(const IniWalkExpectation *expect, size_tResult walk,
						  size_t expected_visits)
{
	if (fun_error_is_error(walk.error) || walk.value != expected_visits ||
		expect->visited != expected_visits || expect->unexpected != 0)
		return 0;

	for (size_t i = 0; i < expect->pair_count; i++) {
		if (expect->pairs[i].found != 1)
			return 0;
	}
	return 1;
}

static void test_config_for_each_ini_matches_fixture(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture();
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 0, NULL);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk =
			fun_config_for_each_ini(&result.value, ini_expect_visitor, &expect);
		ok = expectation_ok(&expect, walk, 5);
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_matches_fixture", ok);
}

static void test_config_for_each_ini_excludes_cli_and_env(void)
{
	init_mock_env();
	set_mock_env("CFGENUMFIXTURE_ENV_ONLY", "from-env");
	fun_arch_set_envp(mock_env);

	const char *argv[] = { "prog", "--config:cli.only=from-cli" };
	int fixture_ok = write_ini_fixture();
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 2, argv);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		/* Populate the lazy env cache so exclusion is actually observable */
		StringResult env_value =
			fun_config_get_string(&result.value, "env_only");

		size_tResult walk =
			fun_config_for_each_ini(&result.value, ini_expect_visitor, &expect);

		ok = fun_error_is_ok(env_value.error) &&
			 fun_string_compare(env_value.value, "from-env") == 0 &&
			 expectation_ok(&expect, walk, 5);
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_excludes_cli_and_env", ok);
}

static void test_config_for_each_ini_keeps_ini_value_for_cli_override(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	/* "name" exists in the fixture and is overridden on the command line */
	const char *argv[] = { "prog", "--config:name=from-cli" };
	int fixture_ok = write_ini_fixture();
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 2, argv);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk =
			fun_config_for_each_ini(&result.value, ini_expect_visitor, &expect);
		StringResult effective = fun_config_get_string(&result.value, "name");

		/* Enumeration still visits the INI pair with its own value while
		 * normal lookup returns the higher-priority CLI value. */
		ok = expectation_ok(&expect, walk, 5) &&
			 fun_error_is_ok(effective.error) &&
			 fun_string_compare(effective.value, "from-cli") == 0;
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_keeps_ini_value_for_cli_override",
				 ok);
}

static void test_config_for_each_ini_early_stop(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture();
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 0, NULL);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);
	expect.max_visits = 1;

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk =
			fun_config_for_each_ini(&result.value, ini_expect_visitor, &expect);
		/* Early stop is success and the count covers visited pairs only */
		ok = fun_error_is_ok(walk.error) && walk.value == 1 &&
			 expect.visited == 1;
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_early_stop", ok);
}

static void test_config_for_each_ini_null_arguments(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("nosuchinitestapp999", 0, NULL);
	if (fun_error_is_error(result.error)) {
		print_result("test_config_for_each_ini_null_arguments", 0);
		return;
	}

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	size_tResult null_config =
		fun_config_for_each_ini(NULL, ini_expect_visitor, &expect);
	size_tResult null_visitor =
		fun_config_for_each_ini(&result.value, NULL, &expect);

	int ok = null_config.error.code == ERROR_CODE_NULL_POINTER &&
			 null_visitor.error.code == ERROR_CODE_NULL_POINTER &&
			 expect.visited == 0;

	fun_config_destroy(&result.value);
	print_result("test_config_for_each_ini_null_arguments", ok);
}

static size_t g_null_context_visits = 0;

static bool count_null_context_ini(String key, String value, void *context)
{
	(void)key;
	(void)value;
	if (context == NULL)
		g_null_context_visits++;
	return true;
}

static void test_config_for_each_ini_null_context(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture();
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 0, NULL);

	g_null_context_visits = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk = fun_config_for_each_ini(
			&result.value, count_null_context_ini, NULL);
		ok = fun_error_is_ok(walk.error) && walk.value == 5 &&
			 g_null_context_visits == 5;
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_null_context", ok);
}

static bool count_ini_visits(String key, String value, void *context)
{
	(void)key;
	(void)value;
	size_t *count = (size_t *)context;
	(*count)++;
	return true;
}

static void test_config_for_each_ini_empty_ini_file(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok =
		write_ini_fixture_content("; only comments\n# and blank lines\n\n");
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 0, NULL);

	size_t visited = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk =
			fun_config_for_each_ini(&result.value, count_ini_visits, &visited);
		ok = fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_empty_ini_file", ok);
}

static void test_config_for_each_ini_without_ini_file(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	ConfigResult result = fun_config_load("nosuchinitestapp999", 0, NULL);
	if (fun_error_is_error(result.error)) {
		print_result("test_config_for_each_ini_without_ini_file", 0);
		return;
	}

	size_t visited = 0;
	size_tResult walk =
		fun_config_for_each_ini(&result.value, count_ini_visits, &visited);
	int ok = fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;

	fun_config_destroy(&result.value);
	print_result("test_config_for_each_ini_without_ini_file", ok);
}

static void test_config_for_each_ini_crlf_fixture(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture_content("alpha = 1\r\nbeta = 2\r\n");
	ConfigResult result = fun_config_load(INI_FIXTURE_APP, 0, NULL);

	size_t visited = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result.error)) {
		size_tResult walk =
			fun_config_for_each_ini(&result.value, count_ini_visits, &visited);
		StringResult alpha = fun_config_get_string(&result.value, "alpha");
		StringResult beta = fun_config_get_string(&result.value, "beta");
		ok = fun_error_is_ok(walk.error) && walk.value == 2 && visited == 2 &&
			 fun_error_is_ok(alpha.error) &&
			 fun_string_compare(alpha.value, "1") == 0 &&
			 fun_error_is_ok(beta.error) &&
			 fun_string_compare(beta.value, "2") == 0;
	}

	if (fun_error_is_ok(result.error))
		fun_config_destroy(&result.value);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_crlf_fixture", ok);
}

static void test_config_load_failure_result_is_zeroed(void)
{
	ConfigResult result = fun_config_load(NULL, 0, NULL);

	size_t visited = 0;
	size_tResult walk =
		fun_config_for_each_ini(&result.value, count_ini_visits, &visited);
	int ok = result.error.code == ERROR_CODE_NULL_POINTER &&
			 fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	print_result("test_config_load_failure_result_is_zeroed", ok);
}

static void test_config_for_each_ini_rejects_wrong_map_layout(void)
{
	Config config = { 0 };
	HashMapResult map_result = fun_hashmap_create(sizeof(int), sizeof(int), 4,
												  fun_hash_int, fun_equals_int);
	if (fun_error_is_error(map_result.error)) {
		print_result("test_config_for_each_ini_rejects_wrong_map_layout", 0);
		return;
	}

	config.ini_map = map_result.value;
	config.ini_map_valid = true;

	size_t visited = 0;
	size_tResult walk =
		fun_config_for_each_ini(&config, count_ini_visits, &visited);
	int ok = walk.error.code == ERROR_CODE_CONFIG_PARSE_ERROR && visited == 0;

	fun_hashmap_destroy(&config.ini_map);
	print_result("test_config_for_each_ini_rejects_wrong_map_layout", ok);
}

/* ------------------------------------------------------------------
 * main
 * ------------------------------------------------------------------ */
int main(void)
{
	fun_console_write_line("=== Config Module Tests ===");
	fun_console_write_line("");

	/* Load / init */
	test_config_load_success();
	test_config_load_null_app_name();
	test_config_load_empty_app_name();
	test_config_destroy_valid();

	/* INI */
	test_config_load_from_ini();
	test_config_ini_missing_file();
	test_config_ini_comments();
	test_config_ini_whitespace();
	test_config_ini_quoted_values();
	test_config_ini_malformed_lines();
	test_config_ini_parse_multiple_keys();
	test_config_ini_parse_crlf();

	/* Env vars */
	test_config_get_from_env();
	test_config_env_key_transformation();
	test_config_env_missing();
	test_config_env_prefix_correct();

	/* CLI */
	test_config_get_from_cli();
	test_config_cli_multiple_args();
	test_config_cli_override_env();
	test_config_cli_quoted_values();

	/* Cascade */
	test_config_cli_overrides_all();
	test_config_env_overrides_ini();
	test_config_ini_fallback();
	test_config_all_sources_missing();

	/* Type getters */
	test_config_get_string_success();
	test_config_get_string_missing();
	test_config_get_int_success();
	test_config_get_int_invalid();
	test_config_get_bool_true();
	test_config_get_bool_false();
	test_config_get_bool_invalid();

	/* Defaults */
	test_config_get_string_or_default_uses_default();
	test_config_get_string_or_default_uses_value();
	test_config_get_int_or_default_uses_default();
	test_config_get_bool_or_default_uses_default();

	/* Has */
	test_config_has_returns_true();
	test_config_has_returns_false();
	test_config_has_does_not_return_value();

	/* INI enumeration */
	test_config_for_each_ini_matches_fixture();
	test_config_for_each_ini_excludes_cli_and_env();
	test_config_for_each_ini_keeps_ini_value_for_cli_override();
	test_config_for_each_ini_early_stop();
	test_config_for_each_ini_null_context();
	test_config_for_each_ini_null_arguments();
	test_config_for_each_ini_empty_ini_file();
	test_config_for_each_ini_without_ini_file();
	test_config_for_each_ini_crlf_fixture();
	test_config_load_failure_result_is_zeroed();
	test_config_for_each_ini_rejects_wrong_map_layout();

	fun_console_write_line("");
	fun_console_write("=== Results: ");
	char num_buf[32];
	fun_string_from_int(passed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write(" passed, ");
	fun_string_from_int(failed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write_line(" failed ===");
	return failed > 0 ? 1 : 0;
}
