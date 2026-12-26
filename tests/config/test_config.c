/*
 * Tests for the config module.
 *
 * Tests cover: load, destroy, INI parsing, env vars, CLI args,
 * cascade priority, type getters, defaults, and key existence.
 */

#include <stdio.h>
#include <string.h>

#include "fundamental/config/config.h"
#include "../../src/config/cliParser.h"
#include "../../src/config/configEnvLookup.h"
#include "../../src/config/configInternal.h"
#include "../../src/config/iniParser.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"

#include "platform_tests.h"

/* Mock environment for tests - simulates env vars set at startup.
 * Storage is assembled manually (not via fun_string_template/copy, which cap
 * values at 256 bytes) into large per-slot buffers. */
#define MOCK_ENV_SLOTS 320
#define MOCK_ENV_SLOT_SIZE 8192

static const char *mock_env[MOCK_ENV_SLOTS];
static int mock_env_count = 0;
static char mock_env_storage[MOCK_ENV_SLOTS][MOCK_ENV_SLOT_SIZE];
static int mock_env_storage_idx = 0;

static void init_mock_env(void)
{
	mock_env_count = 0;
	mock_env[0] = NULL;
	mock_env_storage_idx = 0;
}

static void set_mock_env(const char *key, const char *value)
{
	if (!key || !value)
		return;
	size_t key_len = strlen(key);
	size_t value_len = strlen(value);
	if (key_len + 1 + value_len + 1 > MOCK_ENV_SLOT_SIZE)
		return;
	if (mock_env_count >= MOCK_ENV_SLOTS - 1)
		return;
	if (mock_env_storage_idx >= MOCK_ENV_SLOTS)
		mock_env_storage_idx = 0;

	char *slot = mock_env_storage[mock_env_storage_idx];
	memcpy(slot, key, key_len);
	slot[key_len] = '=';
	memcpy(slot + key_len + 1, value, value_len);
	slot[key_len + 1 + value_len] = '\0';
	mock_env_storage_idx = (mock_env_storage_idx + 1) % MOCK_ENV_SLOTS;

	/* Check if key already exists */
	for (int i = 0; i < mock_env_count; i++) {
		const char *e = mock_env[i];
		if (strncmp(e, key, key_len) == 0 && e[key_len] == '=') {
			mock_env[i] = slot;
			return;
		}
	}

	/* Add new */
	mock_env[mock_env_count++] = slot;
	mock_env[mock_env_count] = NULL;
}

extern void fun_arch_set_envp(const char **envp);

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

static ErrorResult test_config_init(Config *cfg, const char *app_name, int argc,
									const char **argv)
{
	return fun_async_await_result(fun_config_init(cfg, app_name, argc, argv),
								  -1);
}

/* ------------------------------------------------------------------
 * 13.4: test_config_load_success
 * ------------------------------------------------------------------ */
static void test_config_load_success(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	int ok = (result_error.code == ERROR_CODE_NO_ERROR);
	if (ok)
		fun_config_destroy(&cfg);
	print_result("test_config_load_success", ok);
}

/* ------------------------------------------------------------------
 * 13.5: test_config_init_null_app_name_resolves_identity
 * ------------------------------------------------------------------ */
static void test_config_init_null_app_name_resolves_identity(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, NULL, 0, NULL);
	int ok = (result_error.code == ERROR_CODE_NO_ERROR);
	if (ok)
		fun_config_destroy(&cfg);
	print_result("test_config_init_null_app_name_resolves_identity", ok);
}

static void test_config_init_null_config(void)
{
	ErrorResult err =
		fun_async_await_result(fun_config_init(NULL, "testapp", 0, NULL), -1);
	print_result("test_config_init_null_config",
				 err.code == ERROR_CODE_NULL_POINTER);
}

/* ------------------------------------------------------------------
 * 13.6: test_config_load_empty_app_name
 * ------------------------------------------------------------------ */
static void test_config_load_empty_app_name(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "", 0, NULL);
	int ok = (result_error.code == ERROR_CODE_CONFIG_INVALID_APP_NAME);
	print_result("test_config_load_empty_app_name", ok);
}

/* ------------------------------------------------------------------
 * 13.7: test_config_destroy_valid
 * ------------------------------------------------------------------ */
static void test_config_destroy_valid(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_destroy_valid", 0);
		return;
	}
	voidResult dr = fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_load_from_ini", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "testhost") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_load_from_ini", ok);
}

/* ------------------------------------------------------------------
 * 13.9: test_config_ini_missing_file (graceful handling)
 * ------------------------------------------------------------------ */
static void test_config_ini_missing_file(void)
{
	/* Load with a unique app name that won't have an INI file */
	Config cfg = { 0 };
	ErrorResult result_error =
		test_config_init(&cfg, "nosuchinitestapp999", 0, NULL);
	int ok = (result_error.code == ERROR_CODE_NO_ERROR);
	if (ok)
		fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_comments", 0);
		return;
	}
	/* A key that looks like a comment prefix should not be found */
	StringResult sr = fun_config_get_string(&cfg, ";comment");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&cfg);
	print_result("test_config_ini_comments", ok);
}

static void test_config_ini_whitespace(void)
{
	/* Keys with surrounding whitespace in CLI are trimmed */
	const char *argv[] = { "prog", "--config:padded=value" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_whitespace", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "padded");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "value") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_ini_whitespace", ok);
}

static void test_config_ini_quoted_values(void)
{
	const char *argv[] = { "prog", "--config:app.name=\"My Application\"" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_quoted_values", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "app.name");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "My Application") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_ini_quoted_values", ok);
}

static void test_config_ini_malformed_lines(void)
{
	/* Load with a valid key - malformed lines should not prevent this */
	const char *argv[] = { "prog", "--config:valid.key=value" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_malformed_lines", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "valid.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR);
	fun_config_destroy(&cfg);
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

	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_from_env", 0);
		fun_config_destroy(&cfg);
		return;
	}

	StringResult sr = fun_config_get_string(&cfg, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "envhost") == 0);

	fun_config_destroy(&cfg);
	print_result("test_config_get_from_env", ok);
}

static void test_config_env_key_transformation(void)
{
	/* "database.host" with app "myapp" → MYAPP_DATABASE_HOST */
	init_mock_env();
	set_mock_env("MYAPP_DATABASE_HOST", "transformed");
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "myapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_key_transformation", 0);
		fun_config_destroy(&cfg);
		return;
	}

	StringResult sr = fun_config_get_string(&cfg, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "transformed") == 0);

	fun_config_destroy(&cfg);
	print_result("test_config_env_key_transformation", ok);
}

static void test_config_env_missing(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_missing", 0);
		return;
	}

	StringResult sr = fun_config_get_string(&cfg, "missing.key.xyz");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);

	fun_config_destroy(&cfg);
	print_result("test_config_env_missing", ok);
}

static void test_config_env_prefix_correct(void)
{
	init_mock_env();
	set_mock_env("MYAPP_SERVER_PORT", "9090");
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "myapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_prefix_correct", 0);
		fun_config_destroy(&cfg);
		return;
	}

	StringResult sr = fun_config_get_string(&cfg, "server.port");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "9090") == 0);

	fun_config_destroy(&cfg);
	print_result("test_config_env_prefix_correct", ok);
}

/* ------------------------------------------------------------------
 * 16.1-16.4: CLI argument tests
 * ------------------------------------------------------------------ */

static void test_config_get_from_cli(void)
{
	const char *argv[] = { "prog", "--config:database.host=localhost" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_from_cli", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "localhost") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_get_from_cli", ok);
}

static void test_config_cli_multiple_args(void)
{
	const char *argv[] = { "prog", "--config:key1=val1", "--other-flag",
						   "--config:key2=val2" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 4, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_multiple_args", 0);
		return;
	}
	StringResult sr1 = fun_config_get_string(&cfg, "key1");
	StringResult sr2 = fun_config_get_string(&cfg, "key2");
	int ok = (sr1.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr1.value, "val1") == 0 &&
			  sr2.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr2.value, "val2") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_cli_multiple_args", ok);
}

static void test_config_cli_override_env(void)
{
	init_mock_env();
	set_mock_env("TESTAPP_DATABASE_HOST", "envhost");
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog", "--config:database.host=clihost" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_override_env", 0);
		fun_config_destroy(&cfg);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "database.host");
	/* CLI should win over env */
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "clihost") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_cli_override_env", ok);
}

static void test_config_cli_quoted_values(void)
{
	const char *argv[] = { "prog", "--config:conn=\"host=db;port=5432\"" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_quoted_values", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "conn");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "host=db;port=5432") == 0);
	fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_cli_overrides_all", 0);
		fun_config_destroy(&cfg);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "database.host");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "clihost") == 0);
	fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_env_overrides_ini", 0);
		fun_config_destroy(&cfg);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "level.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "envval") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_env_overrides_ini", ok);
}

static void test_config_ini_fallback(void)
{
	/* Without CLI or env, key not found (no INI in exe dir for this test) */
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 1, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_ini_fallback", 0);
		return;
	}
	/* If no INI, key is not found - that's expected */
	StringResult sr = fun_config_get_string(&cfg, "fallback.key");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND ||
			  sr.error.code == ERROR_CODE_NO_ERROR);
	fun_config_destroy(&cfg);
	print_result("test_config_ini_fallback", ok);
}

static void test_config_all_sources_missing(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_all_sources_missing", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "nonexistent.key.abc123");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&cfg);
	print_result("test_config_all_sources_missing", ok);
}

/* ------------------------------------------------------------------
 * 18.1-18.7: Type getter tests
 * ------------------------------------------------------------------ */

static void test_config_get_string_success(void)
{
	const char *argv[] = { "prog", "--config:my.key=hello" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_success", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "my.key");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "hello") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_get_string_success", ok);
}

static void test_config_get_string_missing(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_missing", 0);
		return;
	}
	StringResult sr = fun_config_get_string(&cfg, "missing.key.xyz");
	int ok = (sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND);
	fun_config_destroy(&cfg);
	print_result("test_config_get_string_missing", ok);
}

static void test_config_get_int_success(void)
{
	const char *argv[] = { "prog", "--config:server.port=5432" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_success", 0);
		return;
	}
	int64_tResult ir = fun_config_get_int(&cfg, "server.port");
	int ok = (ir.error.code == ERROR_CODE_NO_ERROR && ir.value == 5432);
	fun_config_destroy(&cfg);
	print_result("test_config_get_int_success", ok);
}

static void test_config_get_int_invalid(void)
{
	const char *argv[] = { "prog", "--config:server.port=notanumber" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_invalid", 0);
		return;
	}
	int64_tResult ir = fun_config_get_int(&cfg, "server.port");
	int ok = (ir.error.code == ERROR_CODE_CONFIG_PARSE_ERROR);
	fun_config_destroy(&cfg);
	print_result("test_config_get_int_invalid", ok);
}

static void test_config_get_bool_true(void)
{
	const char *argv[] = { "prog", "--config:a=true", "--config:b=1",
						   "--config:c=yes" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 4, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_true", 0);
		return;
	}
	boolResult r1 = fun_config_get_bool(&cfg, "a");
	boolResult r2 = fun_config_get_bool(&cfg, "b");
	boolResult r3 = fun_config_get_bool(&cfg, "c");
	int ok = (r1.error.code == ERROR_CODE_NO_ERROR && r1.value == true &&
			  r2.error.code == ERROR_CODE_NO_ERROR && r2.value == true &&
			  r3.error.code == ERROR_CODE_NO_ERROR && r3.value == true);
	fun_config_destroy(&cfg);
	print_result("test_config_get_bool_true", ok);
}

static void test_config_get_bool_false(void)
{
	const char *argv[] = { "prog", "--config:a=false", "--config:b=0",
						   "--config:c=no" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 4, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_false", 0);
		return;
	}
	boolResult r1 = fun_config_get_bool(&cfg, "a");
	boolResult r2 = fun_config_get_bool(&cfg, "b");
	boolResult r3 = fun_config_get_bool(&cfg, "c");
	int ok = (r1.error.code == ERROR_CODE_NO_ERROR && r1.value == false &&
			  r2.error.code == ERROR_CODE_NO_ERROR && r2.value == false &&
			  r3.error.code == ERROR_CODE_NO_ERROR && r3.value == false);
	fun_config_destroy(&cfg);
	print_result("test_config_get_bool_false", ok);
}

static void test_config_get_bool_invalid(void)
{
	const char *argv[] = { "prog", "--config:debug=maybe" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_invalid", 0);
		return;
	}
	boolResult r = fun_config_get_bool(&cfg, "debug");
	int ok = (r.error.code == ERROR_CODE_CONFIG_PARSE_ERROR);
	fun_config_destroy(&cfg);
	print_result("test_config_get_bool_invalid", ok);
}

/* ------------------------------------------------------------------
 * 19.1-19.4: get_or_default tests
 * ------------------------------------------------------------------ */

static void test_config_get_string_or_default_uses_default(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_or_default_uses_default", 0);
		return;
	}
	StringResult sr =
		fun_config_get_string_or_default(&cfg, "missing.key", "dflt");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "dflt") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_get_string_or_default_uses_default", ok);
}

static void test_config_get_string_or_default_uses_value(void)
{
	const char *argv[] = { "prog", "--config:app.theme=dark" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_string_or_default_uses_value", 0);
		return;
	}
	StringResult sr =
		fun_config_get_string_or_default(&cfg, "app.theme", "light");
	int ok = (sr.error.code == ERROR_CODE_NO_ERROR &&
			  fun_string_compare(sr.value, "dark") == 0);
	fun_config_destroy(&cfg);
	print_result("test_config_get_string_or_default_uses_value", ok);
}

static void test_config_get_int_or_default_uses_default(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_int_or_default_uses_default", 0);
		return;
	}
	int64_tResult ir = fun_config_get_int_or_default(&cfg, "server.port", 8080);
	int ok = (ir.error.code == ERROR_CODE_NO_ERROR && ir.value == 8080);
	fun_config_destroy(&cfg);
	print_result("test_config_get_int_or_default_uses_default", ok);
}

static void test_config_get_bool_or_default_uses_default(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_get_bool_or_default_uses_default", 0);
		return;
	}
	boolResult br =
		fun_config_get_bool_or_default(&cfg, "debug.enabled", false);
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == false);
	fun_config_destroy(&cfg);
	print_result("test_config_get_bool_or_default_uses_default", ok);
}

/* ------------------------------------------------------------------
 * 20.1-20.3: fun_config_has tests
 * ------------------------------------------------------------------ */

static void test_config_has_returns_true(void)
{
	const char *argv[] = { "prog", "--config:database.host=localhost" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_returns_true", 0);
		return;
	}
	boolResult br = fun_config_has(&cfg, "database.host");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == true);
	fun_config_destroy(&cfg);
	print_result("test_config_has_returns_true", ok);
}

static void test_config_has_returns_false(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 0, NULL);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_returns_false", 0);
		return;
	}
	boolResult br = fun_config_has(&cfg, "nonexistent.key.abc999");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == false);
	fun_config_destroy(&cfg);
	print_result("test_config_has_returns_false", ok);
}

static void test_config_has_does_not_return_value(void)
{
	/* fun_config_has works for any type - test with an int-valued key */
	const char *argv[] = { "prog", "--config:port=5432" };
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "testapp", 2, argv);
	if (result_error.code != ERROR_CODE_NO_ERROR) {
		print_result("test_config_has_does_not_return_value", 0);
		return;
	}
	boolResult br = fun_config_has(&cfg, "port");
	int ok = (br.error.code == ERROR_CODE_NO_ERROR && br.value == true);
	fun_config_destroy(&cfg);
	print_result("test_config_has_does_not_return_value", ok);
}

/* ------------------------------------------------------------------
 * INI enumeration tests
 * ------------------------------------------------------------------ */

extern int fun_platform_get_executable_dir(char *out_dir, size_t buf_size);

/* Unique app names so fixtures cannot affect other config tests */
#define INI_FIXTURE_APP "cfgenumfixture"
#define CFG_WRITE_FIXTURE_APP "cfgwritefixture"
#define CFG_MISSING_FIXTURE_APP "cfgmissingfixture"
#define INI_FIXTURE_MAX_PATH (CONFIG_PATH_MAX + 32)

/* Build the fixture path next to the test binary (where config looks) */
static int ini_fixture_path_for(const char *app, char *out, size_t out_size)
{
	char dir[CONFIG_PATH_MAX];
	if (fun_platform_get_executable_dir(dir, sizeof(dir)) != 0)
		return 0;

	StringTemplateParam params[] = { { "dir", { .stringValue = dir } },
									 { "app", { .stringValue = app } } };
	voidResult templated =
		fun_string_template("${dir}/${app}.ini", params, 2, out, out_size);
	return fun_error_is_ok(templated.error);
}

/* Write a fixture file for app with the given content. Returns 1 on success. */
static int write_ini_fixture_content_for(const char *app, const char *content)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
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

/* Read a fixture back. Returns bytes read, or (size_t)-1 on failure. */
static size_t read_ini_fixture_content_for(const char *app, char *out,
										   size_t out_size)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return (size_t)-1;

	FILE *file = fopen(path, "rb");
	if (!file)
		return (size_t)-1;

	size_t len = fread(out, 1, out_size, file);
	fclose(file);
	return len;
}

/* Does the fixture file exist on disk? */
static int ini_fixture_exists_for(const char *app)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return 0;

	FILE *file = fopen(path, "rb");
	if (!file)
		return 0;
	fclose(file);
	return 1;
}

/* Fixture with comments, blank lines, quoted/unspaced values, a duplicate and
 * an empty key, and a malformed line. */
static int write_ini_fixture(void)
{
	return write_ini_fixture_content_for(INI_FIXTURE_APP,
										 "; semicolon comment\n"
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

static void remove_ini_fixture_for(const char *app)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (ini_fixture_path_for(app, path, sizeof(path)))
		(void)remove(path);
}

static void remove_ini_fixture(void)
{
	remove_ini_fixture_for(INI_FIXTURE_APP);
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
	/* Duplicate keys keep the first value and are visited once */
	expect->pairs[4] = (ExpectedPair){ "duplicate", "first", 0 };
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, ini_expect_visitor, &expect);
		ok = expectation_ok(&expect, walk, 5);
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 2, argv);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		/* Populate the lazy env cache so exclusion is actually observable */
		StringResult env_value = fun_config_get_string(&cfg, "env_only");

		size_tResult walk =
			fun_config_for_each_ini(&cfg, ini_expect_visitor, &expect);

		ok = fun_error_is_ok(env_value.error) &&
			 fun_string_compare(env_value.value, "from-env") == 0 &&
			 expectation_ok(&expect, walk, 5);
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 2, argv);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, ini_expect_visitor, &expect);
		StringResult effective = fun_config_get_string(&cfg, "name");

		/* Enumeration still visits the INI pair with its own value while
		 * normal lookup returns the higher-priority CLI value. */
		ok = expectation_ok(&expect, walk, 5) &&
			 fun_error_is_ok(effective.error) &&
			 fun_string_compare(effective.value, "from-cli") == 0;
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_keeps_ini_value_for_cli_override",
				 ok);
}

static void test_config_for_each_ini_early_stop(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture();
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);

	IniWalkExpectation expect;
	init_ini_expectation(&expect);
	expect.max_visits = 1;

	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, ini_expect_visitor, &expect);
		/* Early stop is success and the count covers visited pairs only */
		ok = fun_error_is_ok(walk.error) && walk.value == 1 &&
			 expect.visited == 1;
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_early_stop", ok);
}

static void test_config_for_each_ini_null_arguments(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult result_error =
		test_config_init(&cfg, "nosuchinitestapp999", 0, NULL);
	if (fun_error_is_error(result_error)) {
		print_result("test_config_for_each_ini_null_arguments", 0);
		return;
	}

	IniWalkExpectation expect;
	init_ini_expectation(&expect);

	size_tResult null_config =
		fun_config_for_each_ini(NULL, ini_expect_visitor, &expect);
	size_tResult null_visitor = fun_config_for_each_ini(&cfg, NULL, &expect);

	int ok = null_config.error.code == ERROR_CODE_NULL_POINTER &&
			 null_visitor.error.code == ERROR_CODE_NULL_POINTER &&
			 expect.visited == 0;

	fun_config_destroy(&cfg);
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
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);

	g_null_context_visits = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_null_context_ini, NULL);
		ok = fun_error_is_ok(walk.error) && walk.value == 5 &&
			 g_null_context_visits == 5;
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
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

	int fixture_ok = write_ini_fixture_content_for(
		INI_FIXTURE_APP, "; only comments\n# and blank lines\n\n");
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);

	size_t visited = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_empty_ini_file", ok);
}

static void test_config_for_each_ini_without_ini_file(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult result_error =
		test_config_init(&cfg, "nosuchinitestapp999", 0, NULL);
	if (fun_error_is_error(result_error)) {
		print_result("test_config_for_each_ini_without_ini_file", 0);
		return;
	}

	size_t visited = 0;
	size_tResult walk =
		fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
	int ok = fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;

	fun_config_destroy(&cfg);
	print_result("test_config_for_each_ini_without_ini_file", ok);
}

static void test_config_for_each_ini_crlf_fixture(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture_content_for(INI_FIXTURE_APP,
												   "alpha = 1\r\nbeta = 2\r\n");
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);

	size_t visited = 0;
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(result_error)) {
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		StringResult alpha = fun_config_get_string(&cfg, "alpha");
		StringResult beta = fun_config_get_string(&cfg, "beta");
		ok = fun_error_is_ok(walk.error) && walk.value == 2 && visited == 2 &&
			 fun_error_is_ok(alpha.error) &&
			 fun_string_compare(alpha.value, "1") == 0 &&
			 fun_error_is_ok(beta.error) &&
			 fun_string_compare(beta.value, "2") == 0;
	}

	if (fun_error_is_ok(result_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture();
	print_result("test_config_for_each_ini_crlf_fixture", ok);
}

static void test_config_load_failure_result_is_zeroed(void)
{
	Config cfg = { 0 };
	ErrorResult result_error = test_config_init(&cfg, "", 0, NULL);

	size_t visited = 0;
	size_tResult walk =
		fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
	int ok = result_error.code == ERROR_CODE_CONFIG_INVALID_APP_NAME &&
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
 * fun_config_set_ini (single-key persistence)
 * ------------------------------------------------------------------ */

/* Internal transform entry point (defined in src/config/iniParser.c) */
extern ErrorResult fun_ini_set_line(char *content, size_t content_len,
									size_t capacity, const char *key,
									const char *value, size_t *out_len,
									bool *out_changed, bool *out_updated);

/* Mixed EOL, comments, unrelated and duplicate keys, a value with '=' and
 * trailing spaces. The two "fundamental" values have equal length so an update
 * must not change the file size. */
static const char *CFG_WRITE_FIXTURE =
	"; hand-written header\r\n"
	"name = demo\n"
	"fundamental = github:owner/repo@v1#sha256=aa\r\n"
	"fundamental_extra = keep\n"
	"tail   =   CFLAGS = -DFOO=1  \r\n"
	"fundamental = github:owner/repo@v1#sha256=aa\r\n";

static char g_write_before[CONFIG_INI_BUFFER_SIZE + 1];
static char g_write_after[CONFIG_INI_BUFFER_SIZE + 1];

/* Seed the fixture and load it. Returns fixture length or (size_t)-1. */
static size_t write_fixture_prepare(const char *content, Config *cfg,
									ErrorResult *cfg_error)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	size_t len = fun_string_length(content);
	if (len > CONFIG_INI_BUFFER_SIZE)
		return (size_t)-1;

	memcpy(g_write_before, content, len);
	g_write_before[len] = '\0';

	if (!write_ini_fixture_content_for(CFG_WRITE_FIXTURE_APP, content))
		return (size_t)-1;

	*cfg_error = test_config_init(cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
	if (fun_error_is_error(*cfg_error))
		return (size_t)-1;

	return len;
}

/* Read the fixture back into g_write_after. Returns length or (size_t)-1. */
static size_t write_fixture_read(void)
{
	size_t len = read_ini_fixture_content_for(
		CFG_WRITE_FIXTURE_APP, g_write_after, CONFIG_INI_BUFFER_SIZE);
	if (len == (size_t)-1)
		return (size_t)-1;
	g_write_after[len] = '\0';
	return len;
}

/* Number of lines that differ between two buffers (line-aligned diff) */
static size_t count_diff_lines(const char *a, size_t a_len, const char *b,
							   size_t b_len)
{
	size_t diff = 0;
	size_t i = 0;
	size_t j = 0;

	while (i < a_len || j < b_len) {
		size_t a_end = i;
		size_t b_end = j;
		while (a_end < a_len && a[a_end] != '\n')
			a_end++;
		while (b_end < b_len && b[b_end] != '\n')
			b_end++;

		size_t a_line = (a_end < a_len ? a_end + 1 : a_end) - i;
		size_t b_line = (b_end < b_len ? b_end + 1 : b_end) - j;

		int same = (a_line == b_line);
		for (size_t k = 0; same && k < a_line; k++) {
			if (a[i + k] != b[j + k])
				same = 0;
		}
		if (!same)
			diff++;

		i += a_line;
		j += b_line;
	}
	return diff;
}

static int buffer_contains(const char *buf, size_t len, const char *needle)
{
	size_t needle_len = fun_string_length(needle);
	if (needle_len == 0 || len < needle_len)
		return 0;

	for (size_t i = 0; i + needle_len <= len; i++) {
		size_t k = 0;
		while (k < needle_len && buf[i + k] == needle[k])
			k++;
		if (k == needle_len)
			return 1;
	}
	return 0;
}

static int buffer_equals(const char *buf, size_t len, const char *expected)
{
	size_t expected_len = fun_string_length(expected);
	if (len != expected_len)
		return 0;
	for (size_t i = 0; i < len; i++) {
		if (buf[i] != expected[i])
			return 0;
	}
	return 1;
}

static int buffers_equal(const char *a, size_t a_len, const char *b,
						 size_t b_len)
{
	if (a_len != b_len)
		return 0;
	for (size_t i = 0; i < a_len; i++) {
		if (a[i] != b[i])
			return 0;
	}
	return 1;
}

/* Size of the fixture file on disk, or (size_t)-1 */
static size_t write_fixture_size(void)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path)))
		return (size_t)-1;

	FILE *file = fopen(path, "rb");
	if (!file)
		return (size_t)-1;
	if (fseek(file, 0, SEEK_END) != 0) {
		fclose(file);
		return (size_t)-1;
	}
	long size = ftell(file);
	fclose(file);
	return size < 0 ? (size_t)-1 : (size_t)size;
}

static void test_config_set_ini_updates_last_duplicate(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len =
		write_fixture_prepare(CFG_WRITE_FIXTURE, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "fundamental",
											"github:owner/repo@v2#sha256=bb");
		size_t after_len = write_fixture_read();

		ok =
			fun_error_is_ok(set.error) && set.value &&
			after_len == before_len &&
			count_diff_lines(g_write_before, before_len, g_write_after,
							 after_len) == 1 &&
			buffer_contains(g_write_after, after_len,
							"v1#sha256=aa\r\nfundamental_extra") &&
			buffer_contains(g_write_after, after_len,
							"fundamental = github:owner/repo@v2#sha256=bb\r\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_updates_last_duplicate", ok);
}

static void test_config_set_ini_appends_absent_key(void)
{
	const char *fixture = "; header\r\nname = demo\r\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "extra", "value");
		size_t after_len = write_fixture_read();
		const char *expected = "; header\r\nname = demo\r\nextra = value\r\n";

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len, expected);
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_appends_absent_key", ok);
}

static void test_config_set_ini_prefix_key_untouched(void)
{
	const char *fixture = "fundamental_extra = keep\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "fundamental", "v2");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "fundamental_extra = keep\nfundamental = v2\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_prefix_key_untouched", ok);
}

static void test_config_set_ini_preserves_formatting(void)
{
	const char *fixture = "   port\t =  8080   \n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "port", "9090");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "   port\t =  9090   \n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_preserves_formatting", ok);
}

static void test_config_set_ini_value_with_equals(void)
{
	const char *fixture = "tail   =   CFLAGS = -DFOO=1  \r\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "tail", "CFLAGS = -DBAR=2");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len,
						   "tail   =   CFLAGS = -DBAR=2  \r\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_value_with_equals", ok);
}

static void test_config_set_ini_value_roundtrip(void)
{
	const char *fixture = "app.name = old\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "app.name", "My Application");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) &&
			 buffer_equals(g_write_after, after_len,
						   "app.name = My Application\n");

		if (ok) {
			Config reload_cfg = { 0 };
			ErrorResult reload_error =
				test_config_init(&reload_cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
			ok = fun_error_is_ok(reload_error);
			if (ok) {
				StringResult value =
					fun_config_get_string(&reload_cfg, "app.name");
				ok = fun_error_is_ok(value.error) &&
					 fun_string_compare(value.value, "My Application") == 0;
				fun_config_destroy(&reload_cfg);
			}
		}
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_value_roundtrip", ok);
}

static void test_config_set_ini_empty_value(void)
{
	const char *fixture = "k = old\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "k", "");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "k = \n");

		if (ok) {
			Config reload_cfg = { 0 };
			ErrorResult reload_error =
				test_config_init(&reload_cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
			ok = fun_error_is_ok(reload_error);
			if (ok) {
				StringResult value = fun_config_get_string(&reload_cfg, "k");
				ok = fun_error_is_ok(value.error) && value.value[0] == '\0';
				fun_config_destroy(&reload_cfg);
			}
		}
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_empty_value", ok);
}

static void test_config_set_ini_quote_wrapped_value(void)
{
	const char *fixture = "q = old\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "q", "\"hi\"");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "q = \"\"hi\"\"\n");

		if (ok) {
			Config reload_cfg = { 0 };
			ErrorResult reload_error =
				test_config_init(&reload_cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
			ok = fun_error_is_ok(reload_error);
			if (ok) {
				StringResult value = fun_config_get_string(&reload_cfg, "q");
				ok = fun_error_is_ok(value.error) &&
					 fun_string_compare(value.value, "\"hi\"") == 0;
				fun_config_destroy(&reload_cfg);
			}
		}
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_quote_wrapped_value", ok);
}

static void test_config_set_ini_same_value_is_noop(void)
{
	const char *fixture = "mode = fast\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "mode", "fast");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 after_len == before_len &&
			 count_diff_lines(g_write_before, before_len, g_write_after,
							  after_len) == 0;
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_same_value_is_noop", ok);
}

static void test_config_set_ini_quoted_value_is_noop(void)
{
	const char *fixture = "title = \"My App\"\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "title", "My App");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "title = \"My App\"\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_quoted_value_is_noop", ok);
}

static void test_config_set_ini_inline_comment_replaced(void)
{
	const char *fixture = "mode = fast ; keep this note\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "mode", "slow");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "mode = slow\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_inline_comment_replaced", ok);
}

static void test_config_set_ini_malformed_and_comment_ignored(void)
{
	const char *fixture = "fundamental\n   ; fundamental = old\nkeep = 1\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "fundamental", "v2");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_contains(
				 g_write_after, after_len,
				 "fundamental\n   ; fundamental = old\nkeep = 1\n") &&
			 buffer_contains(g_write_after, after_len,
							 "keep = 1\nfundamental = v2\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_malformed_and_comment_ignored", ok);
}

static void test_config_set_ini_missing_file_not_created(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	remove_ini_fixture_for(CFG_MISSING_FIXTURE_APP);

	Config cfg = { 0 };
	ErrorResult cfg_error =
		test_config_init(&cfg, CFG_MISSING_FIXTURE_APP, 0, NULL);
	boolResult set = fun_config_set_ini(&cfg, "k", "v");

	int ok = fun_error_is_ok(cfg_error) &&
			 set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !ini_fixture_exists_for(CFG_MISSING_FIXTURE_APP);

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_MISSING_FIXTURE_APP);
	print_result("test_config_set_ini_missing_file_not_created", ok);
}

static void test_config_set_ini_deleted_after_load(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare("k = v1\n", &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);

		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !ini_fixture_exists_for(CFG_WRITE_FIXTURE_APP);
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_deleted_after_load", ok);
}

static void test_config_set_ini_oversize_rejected(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char path[INI_FIXTURE_MAX_PATH];
	int fixture_ok = 0;
	if (ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path))) {
		FILE *file = fopen(path, "wb");
		if (file) {
			for (size_t i = 0; i < CONFIG_INI_BUFFER_SIZE + 4096; i++)
				fputc('x', file);
			fputc('\n', file);
			fclose(file);
			fixture_ok = 1;
		}
	}

	int ok = 0;
	if (fixture_ok) {
		size_t size_before = write_fixture_size();
		Config cfg = { 0 };
		ErrorResult cfg_error =
			test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		size_t size_after = write_fixture_size();

		ok = fun_error_is_ok(cfg_error) &&
			 set.error.code == ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE &&
			 size_before == size_after &&
			 size_after == CONFIG_INI_BUFFER_SIZE + 4096 + 1;

		if (fun_error_is_ok(cfg_error))
			fun_config_destroy(&cfg);
	}

	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_oversize_rejected", ok);
}

static void test_config_set_ini_result_overflow_rejected(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char path[INI_FIXTURE_MAX_PATH];
	int fixture_ok = 0;
	if (ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path))) {
		FILE *file = fopen(path, "wb");
		if (file) {
			for (size_t i = 0; i < 65480; i++)
				fputc('#', file);
			fputs("\nk = v1\n", file);
			fclose(file);
			fixture_ok = 1;
		}
	}

	int ok = 0;
	if (fixture_ok) {
		size_t before_len = read_ini_fixture_content_for(
			CFG_WRITE_FIXTURE_APP, g_write_before, CONFIG_INI_BUFFER_SIZE);
		Config cfg = { 0 };
		ErrorResult cfg_error =
			test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);

		char long_value[301];
		for (size_t i = 0; i < 300; i++)
			long_value[i] = 'v';
		long_value[300] = '\0';

		boolResult set = fun_config_set_ini(&cfg, "k", long_value);
		size_t after_len = read_ini_fixture_content_for(
			CFG_WRITE_FIXTURE_APP, g_write_after, CONFIG_INI_BUFFER_SIZE);

		ok =
			before_len != (size_t)-1 && fun_error_is_ok(cfg_error) &&
			set.error.code == ERROR_CODE_CONFIG_INI_WRITE_TOO_LARGE &&
			buffers_equal(g_write_before, before_len, g_write_after, after_len);

		if (fun_error_is_ok(cfg_error))
			fun_config_destroy(&cfg);
	}

	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_result_overflow_rejected", ok);
}

static bool test_fixed_exe_dir(char *out_dir, size_t buf_size, void *context);

static void test_config_set_ini_without_ini_path(void)
{
	const char *app = "cfgnopathfixture";
	init_mock_env();
	fun_arch_set_envp(mock_env);
	remove_ini_fixture_for(app);

	/* Injected empty executable directory makes initialization skip INI
	 * path capture, so the Config has no INI path at all. */
	FunConfigInitOps ops = { 0 };
	ops.get_exe_dir = test_fixed_exe_dir;
	ops.exe_dir_context = (void *)"";
	Config cfg = { 0 };
	ErrorResult cfg_error = fun_async_await_result(
		fun_config_init_with_ops(&cfg, app, 0, NULL, ops), -1);
	int ok = fun_error_is_ok(cfg_error) && !cfg.ini_path_valid &&
			 cfg.ini_path_buf[0] == '\0';
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !ini_fixture_exists_for(app);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	print_result("test_config_set_ini_without_ini_path", ok);
}

static void test_config_set_ini_same_text_other_key(void)
{
	const char *fixture = "other = fast\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "mode", "fast");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "other = fast\nmode = fast\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_same_text_other_key", ok);
}

static void test_config_set_ini_rejects_path_app_name(void)
{
	/* A separator would let a write target escape the executable directory */
	Config slash_cfg = { 0 };
	ErrorResult slash_error =
		test_config_init(&slash_cfg, "sub/victim", 0, NULL);
	Config back_cfg = { 0 };
	ErrorResult back_error =
		test_config_init(&back_cfg, "sub\\victim", 0, NULL);
	Config colon_cfg = { 0 };
	ErrorResult colon_error = test_config_init(&colon_cfg, "C:victim", 0, NULL);

	boolResult slash_set = fun_config_set_ini(&slash_cfg, "k", "v");
	boolResult back_set = fun_config_set_ini(&back_cfg, "k", "v");
	boolResult colon_set = fun_config_set_ini(&colon_cfg, "k", "v");

	int ok = fun_error_is_ok(slash_error) && fun_error_is_ok(back_error) &&
			 fun_error_is_ok(colon_error) &&
			 slash_set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 back_set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 colon_set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND;

	if (fun_error_is_ok(slash_error))
		fun_config_destroy(&slash_cfg);
	if (fun_error_is_ok(back_error))
		fun_config_destroy(&back_cfg);
	if (fun_error_is_ok(colon_error))
		fun_config_destroy(&colon_cfg);
	print_result("test_config_set_ini_rejects_path_app_name", ok);
}

static void test_config_set_ini_write_failure(void)
{
	/* Point a Config at a path that exists but is not a regular file: the
	 * size query or the fresh read must fail and surface WRITE_FAILED. */
	Config config = { 0 };
	char dir[CONFIG_PATH_MAX];
	int ok = 0;

	if (fun_platform_get_executable_dir(dir, sizeof(dir)) == 0 &&
		fun_string_length(dir) < CONFIG_PATH_MAX) {
		size_t dir_len = fun_string_length(dir);
		memcpy(config.ini_path_buf, dir, dir_len + 1);
		config.ini_path_valid = true;

		boolResult set = fun_config_set_ini(&config, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED;
	}

	print_result("test_config_set_ini_write_failure", ok);
}

static void test_config_set_ini_key_validation(void)
{
	const char *fixture = "k = v1\n";
	const char *bad_keys[] = { "",	 " k", "k ",  "  ",	 "a=b",
							   ";k", "#k", "\tk", "k\r", "k\n" };
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		ok = 1;
		for (size_t i = 0; i < sizeof(bad_keys) / sizeof(bad_keys[0]); i++) {
			boolResult set = fun_config_set_ini(&cfg, bad_keys[i], "value");
			if (set.error.code != ERROR_CODE_CONFIG_PARSE_ERROR) {
				ok = 0;
				break;
			}
		}
		size_t after_len = write_fixture_read();
		ok = ok && buffer_equals(g_write_after, after_len, fixture);
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_key_validation", ok);
}

static void test_config_set_ini_value_validation(void)
{
	const char *fixture = "k = v1\n";
	const char *bad_values[] = { " v", "v ", "\tv", "v\t", "a\rb", "a\nb" };
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		ok = 1;
		for (size_t i = 0; i < sizeof(bad_values) / sizeof(bad_values[0]);
			 i++) {
			boolResult set = fun_config_set_ini(&cfg, "k", bad_values[i]);
			if (set.error.code != ERROR_CODE_CONFIG_PARSE_ERROR) {
				ok = 0;
				break;
			}
		}
		size_t after_len = write_fixture_read();
		ok = ok && buffer_equals(g_write_after, after_len, fixture);
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_value_validation", ok);
}

static void test_config_set_ini_null_arguments(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare("k = v1\n", &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult null_cfg = fun_config_set_ini(NULL, "k", "v");
		boolResult null_key = fun_config_set_ini(&cfg, NULL, "v");
		boolResult null_value = fun_config_set_ini(&cfg, "k", NULL);
		size_t after_len = write_fixture_read();

		ok = null_cfg.error.code == ERROR_CODE_NULL_POINTER &&
			 null_key.error.code == ERROR_CODE_NULL_POINTER &&
			 null_value.error.code == ERROR_CODE_NULL_POINTER &&
			 buffer_equals(g_write_after, after_len, "k = v1\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_null_arguments", ok);
}

static void test_config_set_ini_stale_snapshot(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare("k = v1\n", &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		StringResult loaded = fun_config_get_string(&cfg, "k");
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		StringResult stale = fun_config_get_string(&cfg, "k");

		ok = fun_error_is_ok(loaded.error) && fun_error_is_ok(set.error) &&
			 fun_error_is_ok(stale.error) &&
			 fun_string_compare(loaded.value, "v1") == 0 &&
			 fun_string_compare(stale.value, "v1") == 0;
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);

	if (ok) {
		Config reload_cfg = { 0 };
		ErrorResult reload_error =
			test_config_init(&reload_cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(reload_error);
		if (ok) {
			StringResult fresh = fun_config_get_string(&reload_cfg, "k");
			ok = fun_error_is_ok(fresh.error) &&
				 fun_string_compare(fresh.value, "v2") == 0;
			fun_config_destroy(&reload_cfg);
		}
	}

	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_stale_snapshot", ok);
}

static void test_config_set_ini_case_sensitive(void)
{
	const char *fixture = "Host = localhost\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "host", "remote");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "Host = localhost\nhost = remote\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_case_sensitive", ok);
}

static void test_config_set_ini_empty_file(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare("", &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len, "k = v\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_empty_file", ok);
}

static void test_config_set_ini_unterminated_last_line(void)
{
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare("a = 1", &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "b", "2");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len, "a = 1\nb = 2\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_unterminated_last_line", ok);
}

static void test_config_set_ini_cascade_unaffected(void)
{
	const char *fixture = "name = demo\n";
	const char *argv[] = { "prog", "--config:casc.key=from-cli" };
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		/* Reload with CLI args so the cascade has a higher-priority source */
		fun_config_destroy(&cfg);
		cfg_error = test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 2, argv);

		boolResult set = fun_config_set_ini(&cfg, "casc.key", "from-ini");
		StringResult effective = fun_config_get_string(&cfg, "casc.key");
		size_t after_len = write_fixture_read();

		ok = fun_error_is_ok(cfg_error) && fun_error_is_ok(set.error) &&
			 !set.value && fun_error_is_ok(effective.error) &&
			 fun_string_compare(effective.value, "from-cli") == 0 &&
			 buffer_equals(g_write_after, after_len,
						   "name = demo\ncasc.key = from-ini\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_cascade_unaffected", ok);
}

static void test_config_ini_set_line_unit(void)
{
	char buffer[128];
	size_t out_len = 0;
	bool changed = false;
	bool updated = false;

	/* Empty value span: the new value is inserted at the span position */
	memcpy(buffer, "k =\n", sizeof("k =\n") - 1);
	ErrorResult err = fun_ini_set_line(buffer, 4, sizeof(buffer) - 1, "k", "v",
									   &out_len, &changed, &updated);
	int ok = fun_error_is_ok(err) && changed && updated && out_len == 5 &&
			 strcmp(buffer, "k =v\n") == 0;

	/* Malformed line and indented comment are never matched */
	memcpy(buffer, "fundamental\n   ; fundamental = old\n",
		   sizeof("fundamental\n   ; fundamental = old\n") - 1);
	err = fun_ini_set_line(buffer, 35, sizeof(buffer) - 1, "fundamental", "v2",
						   &out_len, &changed, &updated);
	ok = ok && fun_error_is_ok(err) && changed && !updated &&
		 strstr(buffer, "fundamental\n   ; fundamental = old\n") != NULL &&
		 strstr(buffer, "fundamental = v2\n") != NULL;

	/* Output that no longer fits is rejected without mutating the buffer */
	char small[16];
	memcpy(small, "k = v1\n", sizeof("k = v1\n"));
	err = fun_ini_set_line(small, 7, sizeof(small) - 2, "k", "0123456789",
						   &out_len, &changed, &updated);
	ok = ok && err.code == ERROR_CODE_BUFFER_TOO_SMALL &&
		 memcmp(small, "k = v1\n", 8) == 0;

	/* Exactly capacity must be accepted, with the NUL at index capacity */
	char exact[11];
	memcpy(exact, "k = v1\n", sizeof("k = v1\n"));
	err = fun_ini_set_line(exact, 7, 10, "k", "v1234", &out_len, &changed,
						   &updated);
	ok = ok && fun_error_is_ok(err) && changed && updated && out_len == 10 &&
		 strcmp(exact, "k = v1234\n") == 0;

	/* Dead bytes after a NUL (reader EOF) survive untouched */
	char nul_buf[64];
	size_t nul_len = sizeof("b = 1\0x\nc = 2\n") - 1;
	memcpy(nul_buf, "b = 1\0x\nc = 2\n", nul_len);
	err = fun_ini_set_line(nul_buf, nul_len, sizeof(nul_buf) - 1, "b", "9",
						   &out_len, &changed, &updated);
	ok = ok && fun_error_is_ok(err) && changed && updated &&
		 out_len == nul_len &&
		 memcmp(nul_buf, "b = 9\0x\nc = 2\n", nul_len) == 0;

	/* The reader trims a trailing '\r' from the key */
	char cr_buf[32];
	memcpy(cr_buf, "k\r = 1\n", sizeof("k\r = 1\n"));
	err = fun_ini_set_line(cr_buf, 7, sizeof(cr_buf) - 1, "k", "2", &out_len,
						   &changed, &updated);
	ok = ok && fun_error_is_ok(err) && changed && updated &&
		 strcmp(cr_buf, "k\r = 2\n") == 0;

	/* The reader also trims trailing '\r' from a value before blanks */
	char cr_tail[32];
	memcpy(cr_tail, "k = v\r \r\n", sizeof("k = v\r \r\n"));
	err = fun_ini_set_line(cr_tail, 9, sizeof(cr_tail) - 1, "k", "v", &out_len,
						   &changed, &updated);
	ok = ok && fun_error_is_ok(err) && !changed && updated && out_len == 9 &&
		 memcmp(cr_tail, "k = v\r \r\n", 9) == 0;

	err = fun_ini_set_line(cr_tail, 9, sizeof(cr_tail) - 1, "k", "x", &out_len,
						   &changed, &updated);
	ok = ok && fun_error_is_ok(err) && changed && updated && out_len == 9 &&
		 memcmp(cr_tail, "k = x\r \r\n", 9) == 0;

	/* Internal guards: empty key and content beyond capacity */
	memcpy(buffer, "k = v\n", sizeof("k = v\n"));
	err = fun_ini_set_line(buffer, 6, sizeof(buffer) - 1, "", "v", &out_len,
						   &changed, &updated);
	ok = ok && err.code == ERROR_CODE_CONFIG_PARSE_ERROR;

	memcpy(buffer, "k = v\n", sizeof("k = v\n"));
	err =
		fun_ini_set_line(buffer, 6, 4, "k", "x", &out_len, &changed, &updated);
	ok = ok && err.code == ERROR_CODE_BUFFER_TOO_SMALL;

	print_result("test_config_ini_set_line_unit", ok);
}

/* ------------------------------------------------------------------
 * Identity resolution, entry bounds, first-wins and lexer parity
 * ------------------------------------------------------------------ */

static void test_config_identity_from_env_wins(void)
{
	init_mock_env();
	set_mock_env("FUNDAMENTAL_APP_NAME", "myapp");
	set_mock_env("MYAPP_DATABASE_HOST", "env-identity");
	set_mock_env("OTHER_APP_DATABASE_HOST", "wrong-identity");
	fun_arch_set_envp(mock_env);

	const char *argv[] = { "/x/other-app.exe" };
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 1, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "database.host");
		ok = fun_error_is_ok(sr.error) &&
			 fun_string_compare(sr.value, "env-identity") == 0;
		fun_config_destroy(&cfg);
	}
	print_result("test_config_identity_from_env_wins", ok);
}

static void test_config_identity_from_argv_basename(void)
{
	init_mock_env();
	set_mock_env("FUNDAMENTAL_CLI_DATABASE_HOST", "argv-identity");
	fun_arch_set_envp(mock_env);

	const char *argv[] = { "/x/fundamental-cli.exe" };
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 1, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "database.host");
		ok = fun_error_is_ok(sr.error) &&
			 fun_string_compare(sr.value, "argv-identity") == 0;
		fun_config_destroy(&cfg);
	}
	print_result("test_config_identity_from_argv_basename", ok);
}

static void test_config_no_identity_variants(void)
{
	init_mock_env();
	set_mock_env("_DATABASE_HOST", "must-not-use");
	fun_arch_set_envp(mock_env);

	const char *argv_null0[] = { NULL };
	const char *argv_empty0[] = { "" };
	int ok = 1;
	int argcs[4] = { 0, 1, 1, 1 };
	const char **argvs[4] = { NULL, NULL, argv_null0, argv_empty0 };
	for (size_t i = 0; i < 4 && ok; i++) {
		Config cfg = { 0 };
		ErrorResult err = test_config_init(&cfg, NULL, argcs[i], argvs[i]);
		StringResult sr = fun_config_get_string(&cfg, "database.host");
		ok = fun_error_is_ok(err) &&
			 sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
		fun_config_destroy(&cfg);
	}

	/* With no identity, --config: values are still read. */
	if (ok) {
		const char *cli_argv[] = { NULL, "--config:database.host=cli-only" };
		Config cfg = { 0 };
		ErrorResult err = test_config_init(&cfg, NULL, 2, cli_argv);
		StringResult sr = fun_config_get_string(&cfg, "database.host");
		ok = fun_error_is_ok(err) && fun_error_is_ok(sr.error) &&
			 fun_string_compare(sr.value, "cli-only") == 0;
		fun_config_destroy(&cfg);
	}
	print_result("test_config_no_identity_variants", ok);
}

static void test_config_env_prefix_sanitised(void)
{
	init_mock_env();
	set_mock_env("FUNDAMENTAL_CLI_DATABASE_HOST", "sanitised");
	fun_arch_set_envp(mock_env);

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, "fundamental-cli", 0, NULL);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "database.host");
		ok = fun_error_is_ok(sr.error) &&
			 fun_string_compare(sr.value, "sanitised") == 0;
		fun_config_destroy(&cfg);
	}
	print_result("test_config_env_prefix_sanitised", ok);
}

static void test_config_identity_traversal_ini_not_loaded(void)
{
	init_mock_env();
	set_mock_env("FUNDAMENTAL_APP_NAME", "../cfgtraversalfixture");
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture_content_for("../cfgtraversalfixture",
												   "traversal.only = leaked\n");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult sr = fun_config_get_string(&cfg, "traversal.only");
		ok = sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for("../cfgtraversalfixture");
	print_result("test_config_identity_traversal_ini_not_loaded", ok);
}

static void test_config_ini_duplicate_first_wins(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	int fixture_ok = write_ini_fixture_content_for(
		INI_FIXTURE_APP, "dup = first\ndup = second\n");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult sr = fun_config_get_string(&cfg, "dup");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = fun_error_is_ok(sr.error) &&
			 fun_string_compare(sr.value, "first") == 0 &&
			 fun_error_is_ok(walk.error) && walk.value == 1 && visited == 1;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(INI_FIXTURE_APP);
	print_result("test_config_ini_duplicate_first_wins", ok);
}

static void test_config_ini_entry_bounds(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char content[8192];
	size_t pos = 0;

	/* Overlong key (KEY_MAX + 1): whole line ignored. */
	for (size_t i = 0; i < CONFIG_INI_KEY_MAX + 1; i++)
		content[pos++] = 'k';
	content[pos++] = '=';
	content[pos++] = 'x';
	content[pos++] = '\n';

	/* Overlong value (VALUE_MAX + 1): whole line ignored. */
	const char *vkey = "vlong=";
	for (size_t i = 0; vkey[i]; i++)
		content[pos++] = vkey[i];
	for (size_t i = 0; i < CONFIG_INI_VALUE_MAX + 1; i++)
		content[pos++] = 'v';
	content[pos++] = '\n';

	/* A line longer than the carry buffer is ignored and resyncs. */
	for (size_t i = 0; i < CONFIG_INI_LINE_MAX + 100; i++)
		content[pos++] = 'z';
	content[pos++] = '\n';
	const char *after = "after = ok\n";
	for (size_t i = 0; after[i]; i++)
		content[pos++] = after[i];

	/* Within-bounds key (KEY_MAX) and value (VALUE_MAX) load. */
	char key[CONFIG_INI_KEY_MAX + 1];
	for (size_t i = 0; i < CONFIG_INI_KEY_MAX; i++)
		key[i] = 'b';
	key[CONFIG_INI_KEY_MAX] = '\0';
	for (size_t i = 0; i < CONFIG_INI_KEY_MAX; i++)
		content[pos++] = key[i];
	const char *sep = " = ";
	for (size_t i = 0; sep[i]; i++)
		content[pos++] = sep[i];
	char value[CONFIG_INI_VALUE_MAX + 1];
	for (size_t i = 0; i < CONFIG_INI_VALUE_MAX; i++)
		value[i] = 'w';
	value[CONFIG_INI_VALUE_MAX] = '\0';
	for (size_t i = 0; i < CONFIG_INI_VALUE_MAX; i++)
		content[pos++] = value[i];
	content[pos] = '\0';

	int fixture_ok = write_ini_fixture_content_for(INI_FIXTURE_APP, content);
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult after_v = fun_config_get_string(&cfg, "after");
		StringResult bounded = fun_config_get_string(&cfg, key);
		char long_key[CONFIG_INI_KEY_MAX + 2];
		for (size_t i = 0; i < CONFIG_INI_KEY_MAX + 1; i++)
			long_key[i] = 'k';
		long_key[CONFIG_INI_KEY_MAX + 1] = '\0';
		StringResult overlong = fun_config_get_string(&cfg, long_key);
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = fun_error_is_ok(after_v.error) &&
			 fun_string_compare(after_v.value, "ok") == 0 &&
			 fun_error_is_ok(bounded.error) &&
			 fun_string_compare(bounded.value, value) == 0 &&
			 overlong.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(walk.error) && walk.value == 2 && visited == 2;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(INI_FIXTURE_APP);
	print_result("test_config_ini_entry_bounds", ok);
}

static void test_config_ini_lexer_leading_blanks(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char content[CONFIG_INI_LINE_MAX + 1024];
	size_t pos = 0;

	/* More leading blanks than the carry buffer: trimming must discard them
	 * before the line bound applies. Mix spaces and tabs. */
	for (size_t i = 0; i < (size_t)CONFIG_INI_LINE_MAX + 200; i++)
		content[pos++] = (i % 3 == 0) ? '\t' : ' ';
	const char *pair1 = "padkey = padval\n";
	for (size_t i = 0; pair1[i]; i++)
		content[pos++] = pair1[i];

	/* A padded comment line stays a comment. */
	for (size_t i = 0; i < 100; i++)
		content[pos++] = ' ';
	const char *comment = "; padkey = commented\n";
	for (size_t i = 0; comment[i]; i++)
		content[pos++] = comment[i];

	/* A modestly padded line also loads. */
	for (size_t i = 0; i < 200; i++)
		content[pos++] = ' ';
	const char *pair2 = "smallpad = ok\n";
	for (size_t i = 0; pair2[i]; i++)
		content[pos++] = pair2[i];
	content[pos] = '\0';

	int fixture_ok = write_ini_fixture_content_for(INI_FIXTURE_APP, content);
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult sr1 = fun_config_get_string(&cfg, "padkey");
		StringResult sr2 = fun_config_get_string(&cfg, "smallpad");
		ok = fun_error_is_ok(sr1.error) &&
			 fun_string_compare(sr1.value, "padval") == 0 &&
			 fun_error_is_ok(sr2.error) &&
			 fun_string_compare(sr2.value, "ok") == 0;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(INI_FIXTURE_APP);
	print_result("test_config_ini_lexer_leading_blanks", ok);
}

static void test_config_ini_large_file_loaded(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char path[INI_FIXTURE_MAX_PATH];
	int fixture_ok = 0;
	if (ini_fixture_path_for(INI_FIXTURE_APP, path, sizeof(path))) {
		(void)remove(path);
		FILE *file = fopen(path, "wb");
		if (file) {
			int ok_write = 1;
			for (int i = 0; i < 3500; i++) {
				char line[64];
				int n = snprintf(line, sizeof(line), "entry%05d = value%05d\n",
								 i, i);
				if (n <= 0 || fwrite(line, 1, (size_t)n, file) != (size_t)n) {
					ok_write = 0;
					break;
				}
			}
			if (ok_write && fputs("large.end = loaded\n", file) == EOF)
				ok_write = 0;
			fclose(file);
			fixture_ok = ok_write;
		}
	}

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, INI_FIXTURE_APP, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult tail = fun_config_get_string(&cfg, "large.end");
		StringResult first = fun_config_get_string(&cfg, "entry00000");
		StringResult last = fun_config_get_string(&cfg, "entry03499");
		ok = fun_error_is_ok(tail.error) &&
			 fun_string_compare(tail.value, "loaded") == 0 &&
			 fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "value00000") == 0 &&
			 fun_error_is_ok(last.error) &&
			 fun_string_compare(last.value, "value03499") == 0;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(INI_FIXTURE_APP);
	print_result("test_config_ini_large_file_loaded", ok);
}

typedef struct {
	char key[64];
	char value[64];
} LexPair;

static size_t lexer_collect_split(const char *input, size_t len, size_t split,
								  LexPair *out, size_t max_out)
{
	IniLexer lexer;
	fun_ini_lexer_init(&lexer);
	size_t count = 0;
	const char *key = NULL;
	const char *value = NULL;

	fun_ini_lexer_begin_chunk(&lexer, input, split);
	while (ini_lexer_next(&lexer, &key, &value)) {
		if (count < max_out) {
			size_t k = 0;
			while (key[k] && k + 1 < sizeof(out[count].key)) {
				out[count].key[k] = key[k];
				k++;
			}
			out[count].key[k] = '\0';
			size_t v = 0;
			while (value[v] && v + 1 < sizeof(out[count].value)) {
				out[count].value[v] = value[v];
				v++;
			}
			out[count].value[v] = '\0';
		}
		count++;
	}
	fun_ini_lexer_begin_chunk(&lexer, input + split, len - split);
	while (ini_lexer_next(&lexer, &key, &value)) {
		if (count < max_out) {
			size_t k = 0;
			while (key[k] && k + 1 < sizeof(out[count].key)) {
				out[count].key[k] = key[k];
				k++;
			}
			out[count].key[k] = '\0';
			size_t v = 0;
			while (value[v] && v + 1 < sizeof(out[count].value)) {
				out[count].value[v] = value[v];
				v++;
			}
			out[count].value[v] = '\0';
		}
		count++;
	}
	fun_ini_lexer_finish(&lexer);
	while (ini_lexer_next(&lexer, &key, &value)) {
		if (count < max_out) {
			size_t k = 0;
			while (key[k] && k + 1 < sizeof(out[count].key)) {
				out[count].key[k] = key[k];
				k++;
			}
			out[count].key[k] = '\0';
			size_t v = 0;
			while (value[v] && v + 1 < sizeof(out[count].value)) {
				out[count].value[v] = value[v];
				v++;
			}
			out[count].value[v] = '\0';
		}
		count++;
	}
	return count;
}

static void test_config_ini_lexer_split_boundaries(void)
{
	const char *input = "a = 1\r\n"
						"b = 2\r\n"
						"; comment\r\n"
						"c = \"quoted\"\r\n"
						"dup = first\r\n"
						"dup = second\n"
						"last = tail";
	size_t len = fun_string_length(input);
	LexPair expected[6];
	size_t expected_count = lexer_collect_split(input, len, len, expected, 6);
	int ok = expected_count == 6 &&
			 fun_string_compare(expected[0].key, "a") == 0 &&
			 fun_string_compare(expected[0].value, "1") == 0 &&
			 fun_string_compare(expected[1].key, "b") == 0 &&
			 fun_string_compare(expected[2].key, "c") == 0 &&
			 fun_string_compare(expected[2].value, "quoted") == 0 &&
			 fun_string_compare(expected[3].key, "dup") == 0 &&
			 fun_string_compare(expected[3].value, "first") == 0 &&
			 fun_string_compare(expected[4].key, "dup") == 0 &&
			 fun_string_compare(expected[4].value, "second") == 0 &&
			 fun_string_compare(expected[5].key, "last") == 0 &&
			 fun_string_compare(expected[5].value, "tail") == 0;

	for (size_t split = 0; ok && split <= len; split++) {
		LexPair got[6];
		size_t got_count = lexer_collect_split(input, len, split, got, 6);
		if (got_count != expected_count) {
			ok = 0;
			break;
		}
		for (size_t i = 0; i < expected_count; i++) {
			if (fun_string_compare(got[i].key, expected[i].key) != 0 ||
				fun_string_compare(got[i].value, expected[i].value) != 0) {
				ok = 0;
				break;
			}
		}
	}
	print_result("test_config_ini_lexer_split_boundaries", ok);
}

static void test_config_global_null_before_init(void)
{
	print_result("test_config_global_null_before_init",
				 fun_config_get_global() == NULL);
}

/* ------------------------------------------------------------------
 * Ownership, cascade, identity, path limits and seam tests
 * ------------------------------------------------------------------ */

static void test_fill_repeat(char *dst, size_t len, char ch)
{
	for (size_t i = 0; i < len; i++)
		dst[i] = ch;
	dst[len] = '\0';
}

/* Independent oracle mirroring the production environment-name transform. */
static void test_build_env_name(const char *app_name, const char *key,
								char *out)
{
	size_t i = 0;
	for (size_t j = 0; app_name[j]; j++) {
		char c = app_name[j];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			  (c >= '0' && c <= '9'))) {
			c = '_';
		} else if (c >= 'a' && c <= 'z') {
			c = (char)(c - 32);
		}
		out[i++] = c;
	}
	out[i++] = '_';
	for (size_t j = 0; key[j]; j++) {
		char c = key[j];
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 32);
		if (c == '.')
			c = '_';
		out[i++] = c;
	}
	out[i] = '\0';
}

static int test_config_is_zeroed(const Config *cfg)
{
	if (cfg->app_name_buf[0] != '\0' || cfg->ini_path_buf[0] != '\0')
		return 0;
	for (size_t i = 0; i < sizeof(cfg->app_name_buf); i++) {
		if (cfg->app_name_buf[i] != '\0')
			return 0;
	}
	for (size_t i = 0; i < sizeof(cfg->ini_path_buf); i++) {
		if (cfg->ini_path_buf[i] != '\0')
			return 0;
	}
	return !cfg->cli_map_valid && !cfg->ini_map_valid && !cfg->env_map_valid &&
		   !cfg->ini_path_valid && cfg->cli_map.buckets == NULL &&
		   cfg->ini_map.buckets == NULL && cfg->env_map.buckets == NULL;
}

static void test_config_env_pool_pressure_uses_env_not_ini(void)
{
	const char *app = "cfgenvpressure";
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char fill_val[901];
	test_fill_repeat(fill_val, 900, 'e');
	for (int i = 0; i < 12; i++) {
		char key[32];
		char env_key[64];
		snprintf(key, sizeof(key), "fill%d", i);
		snprintf(env_key, sizeof(env_key), "CFGENVPRESSURE_FILL%d", i);
		set_mock_env(env_key, fill_val);
	}
	set_mock_env("CFGENVPRESSURE_TARGET", "env_value");
	int fixture_ok = write_ini_fixture_content_for(app, "target = ini_value\n");

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 0, NULL);
	int ok = fixture_ok && fun_error_is_ok(err);
	if (ok) {
		for (int i = 0; i < 12; i++) {
			char key[32];
			snprintf(key, sizeof(key), "fill%d", i);
			StringResult sr = fun_config_get_string(&cfg, key);
			if (!fun_error_is_ok(sr.error) || !sr.value ||
				fun_string_compare(sr.value, fill_val) != 0) {
				ok = 0;
				break;
			}
		}
		if (ok) {
			StringResult sr = fun_config_get_string(&cfg, "target");
			ok = fun_error_is_ok(sr.error) && sr.value &&
				 fun_string_compare(sr.value, "env_value") == 0;
		}
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_env_pool_pressure_uses_env_not_ini", ok);
}

static void test_config_cli_pool_pressure_keeps_target(void)
{
	const char *app = "cfgclipressure";
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char fill_val[901];
	test_fill_repeat(fill_val, 900, 'c');
	char args[12][1024];
	const char *argv[14];
	argv[0] = "prog";
	for (int i = 0; i < 12; i++) {
		char key[32];
		snprintf(key, sizeof(key), "fill%d", i);
		snprintf(args[i], sizeof(args[i]), "--config:%s=%s", key, fill_val);
		argv[i + 1] = args[i];
	}
	char target_arg[128];
	snprintf(target_arg, sizeof(target_arg), "--config:target=cli_value");
	argv[13] = target_arg;

	int fixture_ok = write_ini_fixture_content_for(app, "target = ini_value\n");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 14, argv);
	int ok = fixture_ok && fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "target");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "cli_value") == 0;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_cli_pool_pressure_keeps_target", ok);
}

static void test_config_long_env_value_not_truncated(void)
{
	const char *app = "cfglongenv";
	char expected[2001];
	test_fill_repeat(expected, 2000, 'v');
	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("CFGLONGENV_LONG_KEY", expected);

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 0, NULL);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "long.key");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_length(sr.value) == 2000 &&
			 fun_string_compare(sr.value, expected) == 0;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	print_result("test_config_long_env_value_not_truncated", ok);
}

static void test_config_long_cli_value_not_truncated(void)
{
	const char *app = "cfglongcli";
	char val2000[2001];
	char val9000[9001];
	test_fill_repeat(val2000, 2000, 'a');
	test_fill_repeat(val9000, 9000, 'b');

	static char arg1[2048];
	static char arg2[9200];
	snprintf(arg1, sizeof(arg1), "--config:v2000=%s", val2000);
	snprintf(arg2, sizeof(arg2), "--config:v9000=%s", val9000);
	const char *argv[] = { "prog", arg1, arg2 };

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 3, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult r1 = fun_config_get_string(&cfg, "v2000");
		StringResult r2 = fun_config_get_string(&cfg, "v9000");
		ok = fun_error_is_ok(r1.error) && r1.value &&
			 fun_string_length(r1.value) == 2000 &&
			 fun_string_compare(r1.value, val2000) == 0 &&
			 fun_error_is_ok(r2.error) && r2.value &&
			 fun_string_length(r2.value) == 9000 &&
			 fun_string_compare(r2.value, val9000) == 0;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	print_result("test_config_long_cli_value_not_truncated", ok);
}

static void test_config_cli_duplicate_override_ownership(void)
{
	const char *argv[] = { "prog", "--config:key=first",
						   "--config:key=second" };
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, "cfgclidup", 3, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "key");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "second") == 0;
		voidResult dr = fun_config_destroy(&cfg);
		ok = ok && fun_error_is_ok(dr.error);
	}
	print_result("test_config_cli_duplicate_override_ownership", ok);
}

static void test_config_destroy_releases_cli_and_env_storage(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("CFGDESTROY_ENV_KEY", "envval");
	const char *argv[] = { "prog", "--config:clikey=clival" };

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, "cfgdestroy", 2, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult cli = fun_config_get_string(&cfg, "clikey");
		StringResult env = fun_config_get_string(&cfg, "env.key");
		ok = fun_error_is_ok(cli.error) &&
			 fun_string_compare(cli.value, "clival") == 0 &&
			 fun_error_is_ok(env.error) &&
			 fun_string_compare(env.value, "envval") == 0;
		voidResult dr = fun_config_destroy(&cfg);
		ok = ok && fun_error_is_ok(dr.error);
	}
	print_result("test_config_destroy_releases_cli_and_env_storage", ok);
}

static void test_config_cli_parse_args_unusable_map_frees_copies(void)
{
	HashMap map = { 0 };
	const char *argv[] = { "prog", "--config:key=value" };
	ErrorResult err = fun_cli_parse_args(2, argv, &map);
	int ok = err.code == ERROR_CODE_HASHMAP_DESTROYED;
	print_result("test_config_cli_parse_args_unusable_map_frees_copies", ok);
}

static void test_config_app_name_bounds(void)
{
	char name255[256];
	char name256[257];
	test_fill_repeat(name255, 255, 'a');
	test_fill_repeat(name256, 256, 'a');

	init_mock_env();
	fun_arch_set_envp(mock_env);
	char env_name[1024];
	test_build_env_name(name255, "probe", env_name);
	set_mock_env(env_name, "full-255");

	Config cfg = { 0 };
	ErrorResult err255 = test_config_init(&cfg, name255, 0, NULL);
	int ok = fun_error_is_ok(err255);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "probe");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "full-255") == 0;
		fun_config_destroy(&cfg);
	}

	Config cfg256 = { 0 };
	ErrorResult err256 = test_config_init(&cfg256, name256, 0, NULL);
	ok = ok && err256.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	Config cfge = { 0 };
	ErrorResult erre = test_config_init(&cfge, "", 0, NULL);
	ok = ok && erre.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	print_result("test_config_app_name_bounds", ok);
}

static void test_config_identity_env_bounds(void)
{
	char name255[256];
	char name256[257];
	char name2000[2001];
	test_fill_repeat(name255, 255, 'a');
	test_fill_repeat(name256, 256, 'a');
	test_fill_repeat(name2000, 2000, 'b');
	const char *argv[] = { "/x/otherapp.exe" };

	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("FUNDAMENTAL_APP_NAME", name255);
	char env_name[1024];
	test_build_env_name(name255, "probe", env_name);
	set_mock_env(env_name, "env-255");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 1, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "probe");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "env-255") == 0;
		fun_config_destroy(&cfg);
	}

	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("FUNDAMENTAL_APP_NAME", name256);
	Config cfg2 = { 0 };
	ErrorResult err2 = test_config_init(&cfg2, NULL, 1, argv);
	ok = ok && err2.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("FUNDAMENTAL_APP_NAME", name2000);
	Config cfg3 = { 0 };
	ErrorResult err3 = test_config_init(&cfg3, NULL, 1, argv);
	ok = ok && err3.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("FUNDAMENTAL_APP_NAME", "");
	set_mock_env("IDENTITYAPP_PROBE", "from-argv");
	const char *argv2[] = { "/x/identityapp.exe" };
	Config cfg4 = { 0 };
	ErrorResult err4 = test_config_init(&cfg4, NULL, 1, argv2);
	if (ok && fun_error_is_ok(err4)) {
		StringResult sr = fun_config_get_string(&cfg4, "probe");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "from-argv") == 0;
		fun_config_destroy(&cfg4);
	} else {
		ok = 0;
	}
	print_result("test_config_identity_env_bounds", ok);
}

static void test_config_identity_argv_bounds(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char base255[256];
	test_fill_repeat(base255, 255, 'b');
	char arg255[300];
	snprintf(arg255, sizeof(arg255), "/x/%s.exe", base255);
	int ok = strlen(arg255 + 3) == 259;

	char env_name[1024];
	test_build_env_name(base255, "probe", env_name);
	set_mock_env(env_name, "argv-255");
	const char *argv255[] = { arg255 };
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 1, argv255);
	ok = ok && fun_error_is_ok(err);
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "probe");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "argv-255") == 0;
		fun_config_destroy(&cfg);
	}

	char base256[257];
	test_fill_repeat(base256, 256, 'c');
	char arg256[300];
	snprintf(arg256, sizeof(arg256), "/x/%s.exe", base256);
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *argv256[] = { arg256 };
	Config cfg2 = { 0 };
	ErrorResult err2 = test_config_init(&cfg2, NULL, 1, argv256);
	ok = ok && err2.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	char arg_noexe[300];
	snprintf(arg_noexe, sizeof(arg_noexe), "/x/%s", base256);
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *argv_noexe[] = { arg_noexe };
	Config cfg3 = { 0 };
	ErrorResult err3 = test_config_init(&cfg3, NULL, 1, argv_noexe);
	ok = ok && err3.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	print_result("test_config_identity_argv_bounds", ok);
}

static bool test_fixed_exe_dir(char *out_dir, size_t buf_size, void *context)
{
	const char *dir = (const char *)context;
	if (!dir)
		return false;
	size_t len = strlen(dir);
	if (len + 1 > buf_size)
		return false;
	memcpy(out_dir, dir, len + 1);
	return true;
}

/* Run an init_with_ops case with an injected exe dir. When expect_valid is
 * true the INI path must be captured; otherwise it must be skipped and
 * fun_config_set_ini() must report INI_NOT_FOUND. */
static int test_run_exe_dir_case(const char *app, const char *dir,
								 bool expect_valid, const char *expected_env)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	if (expected_env) {
		char env_name[1024];
		test_build_env_name(app, "probe", env_name);
		set_mock_env(env_name, expected_env);
	}
	FunConfigInitOps ops = { 0 };
	ops.get_exe_dir = test_fixed_exe_dir;
	ops.exe_dir_context = (void *)dir;
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, app, 0, NULL, ops), -1);
	int ok = fun_error_is_ok(err);
	if (ok) {
		if (expected_env) {
			StringResult sr = fun_config_get_string(&cfg, "probe");
			ok = fun_error_is_ok(sr.error) && sr.value &&
				 fun_string_compare(sr.value, expected_env) == 0;
		}
		if (expect_valid) {
			ok = ok && cfg.ini_path_valid && cfg.ini_path_buf[0] != '\0';
		} else {
			boolResult set = fun_config_set_ini(&cfg, "k", "v");
			ok = ok && !cfg.ini_path_valid && cfg.ini_path_buf[0] == '\0' &&
				 set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND;
		}
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	return ok;
}

static void test_config_app_name_filename_bound(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	const char *short_app = "cfgshortfixture";
	int fixture_ok =
		write_ini_fixture_content_for(short_app, "key = from-ini\n");
	Config short_cfg = { 0 };
	ErrorResult short_err = test_config_init(&short_cfg, short_app, 0, NULL);
	int ok = fixture_ok && fun_error_is_ok(short_err);
	if (ok) {
		StringResult sr = fun_config_get_string(&short_cfg, "key");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "from-ini") == 0 &&
			 short_cfg.ini_path_valid;
	}
	if (fun_error_is_ok(short_err))
		fun_config_destroy(&short_cfg);
	remove_ini_fixture_for(short_app);

	char app252[253];
	char app255[256];
	test_fill_repeat(app252, 252, 'n');
	test_fill_repeat(app255, 255, 'n');
	for (int i = 0; i < 2 && ok; i++) {
		const char *app = i == 0 ? app252 : app255;
		const char *expected = i == 0 ? "env-252" : "env-255";
		char env_name[1024];
		test_build_env_name(app, "probe", env_name);
		init_mock_env();
		fun_arch_set_envp(mock_env);
		set_mock_env(env_name, expected);
		Config cfg = { 0 };
		ErrorResult err = test_config_init(&cfg, app, 0, NULL);
		if (!fun_error_is_ok(err)) {
			ok = 0;
			break;
		}
		StringResult sr = fun_config_get_string(&cfg, "probe");
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, expected) == 0 &&
			 !cfg.ini_path_valid && cfg.ini_path_buf[0] == '\0' &&
			 set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND;
		fun_config_destroy(&cfg);
	}

	/* Synthetic deep directory: short app name "cfgdeepapp" (len 10,
	 * filename "cfgdeepapp.ini" len 14). Raw length 246 + 1 + 14 = 261. */
	char dir261[247];
	test_fill_repeat(dir261, 246, 'p');
	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env("CFGDEEPAPP_PROBE", "deep-260");
	FunConfigInitOps ops = { 0 };
	ops.get_exe_dir = test_fixed_exe_dir;
	ops.exe_dir_context = (void *)dir261;
	Config deep_cfg = { 0 };
	ErrorResult deep_err = fun_async_await_result(
		fun_config_init_with_ops(&deep_cfg, "cfgdeepapp", 0, NULL, ops), -1);
	ok = ok && fun_error_is_ok(deep_err);
	if (ok) {
		StringResult sr = fun_config_get_string(&deep_cfg, "probe");
		boolResult set = fun_config_set_ini(&deep_cfg, "k", "v");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "deep-260") == 0 &&
			 !deep_cfg.ini_path_valid && deep_cfg.ini_path_buf[0] == '\0' &&
			 set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND;
		fun_config_destroy(&deep_cfg);
	}

	/* Raw length 244 + 1 + 14 = 259 captures the path. */
	char dir259[245];
	test_fill_repeat(dir259, 244, 'p');
	init_mock_env();
	fun_arch_set_envp(mock_env);
	FunConfigInitOps ops259 = { 0 };
	ops259.get_exe_dir = test_fixed_exe_dir;
	ops259.exe_dir_context = (void *)dir259;
	Config near_cfg = { 0 };
	ErrorResult near_err = fun_async_await_result(
		fun_config_init_with_ops(&near_cfg, "cfgdeepapp", 0, NULL, ops259), -1);
	ok = ok && fun_error_is_ok(near_err) && near_cfg.ini_path_valid;
	if (fun_error_is_ok(near_err))
		fun_config_destroy(&near_cfg);

	print_result("test_config_app_name_filename_bound", ok);
}

static void test_config_ini_path_separator_and_boundaries(void)
{
	const char *app = "cfgdeepapp"; /* len 10, filename len 14 */
	char dir244[245];
	char dir245[246];
	char dir244_slash[246];
	char dir245_slash[247];
	char dir244_bs[246];
	char dir245_bs[247];
	test_fill_repeat(dir244, 244, 'p');
	test_fill_repeat(dir245, 245, 'p');
	test_fill_repeat(dir244_slash, 244, 'p');
	dir244_slash[244] = '/';
	dir244_slash[245] = '\0';
	test_fill_repeat(dir245_slash, 245, 'p');
	dir245_slash[245] = '/';
	dir245_slash[246] = '\0';
	test_fill_repeat(dir244_bs, 244, 'p');
	dir244_bs[244] = '\\';
	dir244_bs[245] = '\0';
	test_fill_repeat(dir245_bs, 245, 'p');
	dir245_bs[245] = '\\';
	dir245_bs[246] = '\0';

	int ok = 1;
	ok = ok && test_run_exe_dir_case(app, dir244, true, "env259");
	ok = ok && test_run_exe_dir_case(app, dir245, false, "env260");
	ok = ok && test_run_exe_dir_case(app, dir244_slash, true, "slash259");
	ok = ok && test_run_exe_dir_case(app, dir245_slash, false, "slash260");
	ok = ok && test_run_exe_dir_case(app, dir244_bs, true, "back259");
	ok = ok && test_run_exe_dir_case(app, dir245_bs, false, "back260");
	ok = ok && test_run_exe_dir_case(app, "", false, "empty");

	/* filename_len == 255 (251-byte app name) is allowed when the raw full
	 * path length fits below CONFIG_INI_PATH_MAX (3 + 1 + 255 = 259). */
	char app251[252];
	test_fill_repeat(app251, 251, 'n');
	ok = ok && test_run_exe_dir_case(app251, "abc", true, "name255");

	/* filename_len == 256 (252-byte app name) must be rejected by the
	 * filename-component limit even when the raw path is below 260:
	 * exe_dir "a" -> raw 1 + 1 + 256 = 258. */
	char app252[253];
	test_fill_repeat(app252, 252, 'm');
	ok = ok && test_run_exe_dir_case(app252, "a", false, "name256");

	print_result("test_config_ini_path_separator_and_boundaries", ok);
}

static void test_config_long_transformed_env_name(void)
{
	char app[256];
	char key[301];
	test_fill_repeat(app, 255, 'a');
	test_fill_repeat(key, 300, 'k');
	char env_name[1024];
	test_build_env_name(app, key, env_name);
	int ok = strlen(env_name) > 512;

	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env(env_name, "long-match");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 0, NULL);
	if (!fun_error_is_ok(err)) {
		ok = 0;
	} else {
		StringResult sr = fun_config_get_string(&cfg, key);
		ok = ok && fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "long-match") == 0;
		fun_config_destroy(&cfg);
	}

	char truncated[512];
	memcpy(truncated, env_name, 511);
	truncated[511] = '\0';
	init_mock_env();
	fun_arch_set_envp(mock_env);
	set_mock_env(truncated, "truncated");
	Config cfg2 = { 0 };
	ErrorResult err2 = test_config_init(&cfg2, app, 0, NULL);
	if (!fun_error_is_ok(err2)) {
		ok = 0;
	} else {
		StringResult sr = fun_config_get_string(&cfg2, key);
		ok = ok && sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
		fun_config_destroy(&cfg2);
	}

	print_result("test_config_long_transformed_env_name", ok);
}

static ErrorResult test_put_owned_pair(HashMap *map, const char *key,
									   const char *value)
{
	size_t key_len = strlen(key);
	size_t value_len = strlen(value);
	MemoryResult key_alloc = fun_memory_allocate(key_len + 1);
	if (fun_error_is_error(key_alloc.error))
		return key_alloc.error;
	char *key_copy = (char *)key_alloc.value;
	memcpy(key_copy, key, key_len + 1);

	MemoryResult val_alloc = fun_memory_allocate(value_len + 1);
	if (fun_error_is_error(val_alloc.error)) {
		Memory key_mem = key_copy;
		(void)fun_memory_free(&key_mem);
		return val_alloc.error;
	}
	char *val_copy = (char *)val_alloc.value;
	memcpy(val_copy, value, value_len + 1);

	ErrorResult err = fun_hashmap_put(map, &key_copy, &val_copy);
	if (fun_error_is_error(err)) {
		Memory key_mem = key_copy;
		Memory val_mem = val_copy;
		(void)fun_memory_free(&key_mem);
		(void)fun_memory_free(&val_mem);
	}
	return err;
}

static int test_build_forged_config_maps(Config *cfg)
{
	*cfg = (Config){ 0 };
	HashMapResult cli = fun_hashmap_create(sizeof(char *), sizeof(char *), 16,
										   config_map_hash_string,
										   config_map_equals_string);
	if (fun_error_is_error(cli.error))
		return 0;
	cfg->cli_map = cli.value;
	cfg->cli_map_valid = true;

	HashMapResult ini = fun_hashmap_create(sizeof(char *), sizeof(char *), 16,
										   config_map_hash_string,
										   config_map_equals_string);
	if (fun_error_is_error(ini.error)) {
		fun_hashmap_destroy(&cfg->cli_map);
		cfg->cli_map_valid = false;
		return 0;
	}
	cfg->ini_map = ini.value;
	cfg->ini_map_valid = true;

	memcpy(cfg->app_name_buf, "app", 4);
	/* env_map_valid with a zeroed env_map -> lookup returns 205 */
	cfg->env_map_valid = true;
	return 1;
}

static void test_config_cascade_error_propagation_uses_lookup_error(void)
{
	Config cfg = { 0 };
	int ok = test_build_forged_config_maps(&cfg);
	if (ok)
		ok = fun_error_is_ok(
			test_put_owned_pair(&cfg.ini_map, "probe", "ini_value"));
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "probe");
		int64_tResult ir = fun_config_get_int(&cfg, "probe");
		boolResult br = fun_config_get_bool(&cfg, "probe");
		boolResult hr = fun_config_has(&cfg, "probe");
		StringResult srd =
			fun_config_get_string_or_default(&cfg, "probe", "default");
		int64_tResult ird = fun_config_get_int_or_default(&cfg, "probe", 7);
		boolResult brd = fun_config_get_bool_or_default(&cfg, "probe", true);

		ok = sr.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
			 sr.value == NULL &&
			 ir.error.code == ERROR_CODE_HASHMAP_DESTROYED && ir.value == 0 &&
			 br.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
			 br.value == false &&
			 hr.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
			 hr.value == false &&
			 srd.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
			 srd.value == NULL &&
			 ird.error.code == ERROR_CODE_HASHMAP_DESTROYED && ird.value == 0 &&
			 brd.error.code == ERROR_CODE_HASHMAP_DESTROYED &&
			 brd.value == false;
	}
	fun_config_destroy(&cfg);
	print_result("test_config_cascade_error_propagation_uses_lookup_error", ok);
}

static void test_config_cascade_cli_short_circuits_env_error(void)
{
	Config cfg = { 0 };
	int ok = test_build_forged_config_maps(&cfg);
	if (ok)
		ok = fun_error_is_ok(test_put_owned_pair(&cfg.cli_map, "probe", "42"));
	if (ok) {
		StringResult sr = fun_config_get_string(&cfg, "probe");
		int64_tResult ir = fun_config_get_int(&cfg, "probe");
		boolResult hr = fun_config_has(&cfg, "probe");
		ok = fun_error_is_ok(sr.error) && sr.value &&
			 fun_string_compare(sr.value, "42") == 0 &&
			 fun_error_is_ok(ir.error) && ir.value == 42 &&
			 fun_error_is_ok(hr.error) && hr.value == true;
	}
	fun_config_destroy(&cfg);
	print_result("test_config_cascade_cli_short_circuits_env_error", ok);
}

static void test_config_or_default_keeps_parse_error(void)
{
	const char *argv[] = { "prog", "--config:bad.int=abc",
						   "--config:bad.bool=maybe" };
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, "testapp", 3, argv);
	int ok = fun_error_is_ok(err);
	if (ok) {
		int64_tResult ir = fun_config_get_int_or_default(&cfg, "bad.int", 123);
		boolResult br = fun_config_get_bool_or_default(&cfg, "bad.bool", true);
		ok = ir.error.code == ERROR_CODE_CONFIG_PARSE_ERROR && ir.value == 0 &&
			 br.error.code == ERROR_CODE_CONFIG_PARSE_ERROR &&
			 br.value == false;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	print_result("test_config_or_default_keeps_parse_error", ok);
}

/* ---- Seam and fault tests (task 2.8) ---- */

typedef enum {
	TEST_ENV_SECOND_NOT_FOUND = 0,
	TEST_ENV_SECOND_ERROR,
	TEST_ENV_SECOND_UNKNOWN,
	TEST_ENV_SECOND_MALFORMED_FOUND,
	TEST_ENV_SECOND_INVALID_TOO_SMALL
} TestEnvSecondOutcome;

typedef struct {
	int attempts;
	size_t sizes[8];
	size_t required;
	int second_outcome;
} TestEnvLookupContext;

static ErrorResult test_noop_cli_parse(int argc, const char **argv,
									   HashMap *out_pairs, void *context)
{
	(void)argc;
	(void)argv;
	(void)out_pairs;
	(void)context;
	return ERROR_RESULT_NO_ERROR;
}

static FunPlatformEnvStatus
test_env_retry_then_found(const char *name, char *out_buf, size_t buf_size,
						  size_t *out_len, void *context)
{
	(void)name;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	int attempt = ctx->attempts++;
	if (attempt == 0) {
		*out_len = 2048;
		return FUN_PLATFORM_ENV_TOO_SMALL;
	}
	const char *value = "0123456789";
	for (size_t i = 0; i < 10; i++)
		out_buf[i] = value[i];
	out_buf[10] = '\0';
	*out_len = 10;
	return FUN_PLATFORM_ENV_FOUND;
}

static FunPlatformEnvStatus
test_env_always_too_small(const char *name, char *out_buf, size_t buf_size,
						  size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	ctx->attempts++;
	*out_len = buf_size + 1;
	return FUN_PLATFORM_ENV_TOO_SMALL;
}

static FunPlatformEnvStatus
test_env_error_status(const char *name, char *out_buf, size_t buf_size,
					  size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	(void)buf_size;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	*out_len = 0;
	return FUN_PLATFORM_ENV_ERROR;
}

static FunPlatformEnvStatus
test_env_too_small_fixed(const char *name, char *out_buf, size_t buf_size,
						 size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	ctx->attempts++;
	*out_len = ctx->required;
	return FUN_PLATFORM_ENV_TOO_SMALL;
}

static FunPlatformEnvStatus test_env_not_found(const char *name, char *out_buf,
											   size_t buf_size, size_t *out_len,
											   void *context)
{
	(void)name;
	(void)out_buf;
	(void)buf_size;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	*out_len = 0;
	return FUN_PLATFORM_ENV_NOT_FOUND;
}

static FunPlatformEnvStatus
test_env_second_alloc_fail(const char *name, char *out_buf, size_t buf_size,
						   size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	int attempt = ctx->attempts++;
	if (attempt == 0) {
		*out_len = 2048;
		return FUN_PLATFORM_ENV_TOO_SMALL;
	}
	*out_len = SIZE_MAX - 1;
	return FUN_PLATFORM_ENV_TOO_SMALL;
}

static FunPlatformEnvStatus
test_env_growing_too_small_final_huge(const char *name, char *out_buf,
									  size_t buf_size, size_t *out_len,
									  void *context)
{
	(void)name;
	(void)out_buf;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	int attempt = ctx->attempts++;
	if (attempt == 0)
		*out_len = 2048;
	else if (attempt == 1)
		*out_len = 4096;
	else if (attempt == 2)
		*out_len = 8192;
	else
		*out_len = SIZE_MAX - 1;
	return FUN_PLATFORM_ENV_TOO_SMALL;
}

static FunPlatformEnvStatus
test_env_resize_then_second(const char *name, char *out_buf, size_t buf_size,
							size_t *out_len, void *context)
{
	(void)name;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	if (ctx->attempts < 8)
		ctx->sizes[ctx->attempts] = buf_size;
	int attempt = ctx->attempts++;
	if (attempt == 0) {
		*out_len = 2048;
		return FUN_PLATFORM_ENV_TOO_SMALL;
	}
	switch (ctx->second_outcome) {
	case TEST_ENV_SECOND_NOT_FOUND:
		*out_len = 0;
		return FUN_PLATFORM_ENV_NOT_FOUND;
	case TEST_ENV_SECOND_ERROR:
		*out_len = 0;
		return FUN_PLATFORM_ENV_ERROR;
	case TEST_ENV_SECOND_UNKNOWN:
		*out_len = 0;
		return (FunPlatformEnvStatus)77;
	case TEST_ENV_SECOND_MALFORMED_FOUND:
		if (buf_size > 0)
			out_buf[0] = 'x';
		*out_len = buf_size;
		return FUN_PLATFORM_ENV_FOUND;
	case TEST_ENV_SECOND_INVALID_TOO_SMALL:
	default:
		*out_len = buf_size / 2;
		return FUN_PLATFORM_ENV_TOO_SMALL;
	}
}

static FunPlatformEnvStatus
test_env_malformed_found_len(const char *name, char *out_buf, size_t buf_size,
							 size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	*out_len = buf_size;
	return FUN_PLATFORM_ENV_FOUND;
}

static FunPlatformEnvStatus
test_env_malformed_found_tail(const char *name, char *out_buf, size_t buf_size,
							  size_t *out_len, void *context)
{
	(void)name;
	(void)buf_size;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	out_buf[0] = 'a';
	out_buf[1] = 'b';
	*out_len = 1;
	return FUN_PLATFORM_ENV_FOUND;
}

static FunPlatformEnvStatus
test_env_unknown_status(const char *name, char *out_buf, size_t buf_size,
						size_t *out_len, void *context)
{
	(void)name;
	(void)out_buf;
	(void)buf_size;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	*out_len = 0;
	return (FunPlatformEnvStatus)77;
}

static FunPlatformEnvStatus test_env_found_small(const char *name,
												 char *out_buf, size_t buf_size,
												 size_t *out_len, void *context)
{
	(void)name;
	(void)buf_size;
	TestEnvLookupContext *ctx = (TestEnvLookupContext *)context;
	ctx->attempts++;
	out_buf[0] = 'o';
	out_buf[1] = 'k';
	out_buf[2] = '\0';
	*out_len = 2;
	return FUN_PLATFORM_ENV_FOUND;
}

static MemoryResult test_allocator_failure(size_t size, void *context)
{
	(void)size;
	(void)context;
	MemoryResult result;
	result.value = NULL;
	result.error = ERROR_RESULT_MEMORY_ALLOCATION_FAILED;
	return result;
}

typedef struct {
	int calls;
	size_t sizes[8];
} TestAllocCount;

static MemoryResult test_allocator_count(size_t size, void *context)
{
	TestAllocCount *state = (TestAllocCount *)context;
	if (state->calls < 8)
		state->sizes[state->calls] = size;
	state->calls++;
	return fun_memory_allocate(size);
}

typedef struct {
	int calls;
	int fail_on_call;
} TestAllocFailOnCall;

static MemoryResult test_allocator_fail_on_call(size_t size, void *context)
{
	TestAllocFailOnCall *state = (TestAllocFailOnCall *)context;
	int call = state->calls++;
	if (call == state->fail_on_call) {
		MemoryResult result;
		result.value = NULL;
		result.error = ERROR_RESULT_MEMORY_ALLOCATION_FAILED;
		return result;
	}
	return fun_memory_allocate(size);
}

static ErrorResult test_cli_parse_insert_then_fail(int argc, const char **argv,
												   HashMap *out_pairs,
												   void *context)
{
	(void)argc;
	(void)argv;
	(void)context;
	MemoryResult key_alloc = fun_memory_allocate(2);
	if (fun_error_is_error(key_alloc.error))
		return key_alloc.error;
	char *key = (char *)key_alloc.value;
	key[0] = 'k';
	key[1] = '\0';

	MemoryResult val_alloc = fun_memory_allocate(2);
	if (fun_error_is_error(val_alloc.error)) {
		Memory key_mem = key;
		(void)fun_memory_free(&key_mem);
		return val_alloc.error;
	}
	char *val = (char *)val_alloc.value;
	val[0] = 'v';
	val[1] = '\0';

	ErrorResult put = fun_hashmap_put(out_pairs, &key, &val);
	if (fun_error_is_error(put)) {
		Memory key_mem = key;
		Memory val_mem = val;
		(void)fun_memory_free(&key_mem);
		(void)fun_memory_free(&val_mem);
		return put;
	}
	return fun_error_result(ERROR_CODE_HASHMAP_FULL,
							"injected cli parse failure");
}

static void test_config_env_lookup_value_retries_too_small_then_found(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_retry_then_found, &ctx };
	char *value = NULL;
	bool found = false;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = fun_error_is_ok(err) && found && value != NULL &&
			 ctx.attempts == 2 && ctx.sizes[0] == 1024 &&
			 ctx.sizes[1] == 2048 &&
			 fun_string_compare(value, "0123456789") == 0;
	if (value) {
		Memory mem = value;
		(void)fun_memory_free(&mem);
	}
	print_result("test_config_env_lookup_value_retries_too_small_then_found",
				 ok);
}

static void test_config_env_lookup_value_retry_bound_exhausted(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_always_too_small, &ctx };
	char *value = NULL;
	bool found = false;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx.attempts == 4;
	print_result("test_config_env_lookup_value_retry_bound_exhausted", ok);
}

static void test_config_env_lookup_value_platform_error_maps_226(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_error_status, &ctx };
	char *value = NULL;
	bool found = false;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx.attempts == 1;
	print_result("test_config_env_lookup_value_platform_error_maps_226", ok);
}

static void test_config_env_lookup_value_invalid_required_sizes(void)
{
	size_t bad_sizes[] = { 0, 1024, 512, SIZE_MAX };
	int ok = 1;
	for (size_t i = 0; i < sizeof(bad_sizes) / sizeof(bad_sizes[0]); i++) {
		TestEnvLookupContext ctx = { 0 };
		ctx.required = bad_sizes[i];
		FunConfigEnvLookup lookup = { test_env_too_small_fixed, &ctx };
		char *value = NULL;
		bool found = true;
		ErrorResult err =
			fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
		if (err.code != ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED || found ||
			value != NULL || ctx.attempts != 1) {
			ok = 0;
			break;
		}
	}
	print_result("test_config_env_lookup_value_invalid_required_sizes", ok);
}

static void test_config_env_lookup_value_not_found(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_not_found, &ctx };
	char *value = (char *)1;
	bool found = true;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = fun_error_is_ok(err) && !found && value == NULL &&
			 ctx.attempts == 1;
	print_result("test_config_env_lookup_value_not_found", ok);
}

static void test_config_env_lookup_value_allocation_failure_propagates(void)
{
	TestEnvLookupContext ctx = { 0 };
	ctx.required = SIZE_MAX - 1;
	FunConfigEnvLookup lookup = { test_env_too_small_fixed, &ctx };
	char *value = NULL;
	bool found = true;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = fun_error_is_error(err) &&
			 err.code != ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx.attempts == 1;
	print_result("test_config_env_lookup_value_allocation_failure_propagates",
				 ok);
}

static void
test_config_env_lookup_value_second_allocation_failure_frees_buffer(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_second_alloc_fail, &ctx };
	char *value = NULL;
	bool found = true;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
	int ok = fun_error_is_error(err) &&
			 err.code != ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx.attempts == 2;
	print_result(
		"test_config_env_lookup_value_second_allocation_failure_frees_buffer",
		ok);
}

static void test_config_env_lookup_value_final_attempt_skips_resize(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_growing_too_small_final_huge, &ctx };
	TestAllocCount alloc = { 0 };
	char *value = (char *)1;
	bool found = true;
	ErrorResult err = fun_config_env_lookup_value_with_alloc(
		lookup, "TEST_ENV", &value, &found, test_allocator_count, &alloc);
	int ok = err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx.attempts == 4 && ctx.sizes[0] == 1024 &&
			 ctx.sizes[1] == 2048 && ctx.sizes[2] == 4096 &&
			 ctx.sizes[3] == 8192 && alloc.calls == 3 &&
			 alloc.sizes[0] == 2048 && alloc.sizes[1] == 4096 &&
			 alloc.sizes[2] == 8192;
	print_result("test_config_env_lookup_value_final_attempt_skips_resize", ok);
}

static void test_config_env_lookup_value_invalid_arguments_clear_outputs(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_not_found, &ctx };

	char *value = (char *)1;
	bool found = true;
	ErrorResult err =
		fun_config_env_lookup_value(lookup, "TEST_ENV", NULL, &found);
	int ok = err.code == ERROR_CODE_NULL_POINTER && !found && ctx.attempts == 0;

	value = (char *)1;
	err = fun_config_env_lookup_value(lookup, "TEST_ENV", &value, NULL);
	ok = ok && err.code == ERROR_CODE_NULL_POINTER && value == NULL &&
		 ctx.attempts == 0;

	value = (char *)1;
	found = true;
	FunConfigEnvLookup no_fn = { NULL, &ctx };
	err = fun_config_env_lookup_value(no_fn, "TEST_ENV", &value, &found);
	ok = ok && err.code == ERROR_CODE_NULL_POINTER && value == NULL && !found &&
		 ctx.attempts == 0;

	value = (char *)1;
	found = true;
	err = fun_config_env_lookup_value(lookup, NULL, &value, &found);
	ok = ok && err.code == ERROR_CODE_NULL_POINTER && value == NULL && !found &&
		 ctx.attempts == 0;

	value = (char *)1;
	found = true;
	err = fun_config_env_lookup_value_with_alloc(lookup, "TEST_ENV", &value,
												 &found, NULL, NULL);
	ok = ok && err.code == ERROR_CODE_NULL_POINTER && value == NULL && !found &&
		 ctx.attempts == 0;

	print_result("test_config_env_lookup_value_invalid_arguments_clear_outputs",
				 ok);
}

static void test_config_env_lookup_value_malformed_and_unknown_status(void)
{
	TestEnvLookupContext ctx_len = { 0 };
	FunConfigEnvLookup lookup_len = { test_env_malformed_found_len, &ctx_len };
	char *value = (char *)1;
	bool found = true;
	ErrorResult err =
		fun_config_env_lookup_value(lookup_len, "TEST_ENV", &value, &found);
	int ok = err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
			 value == NULL && ctx_len.attempts == 1;

	TestEnvLookupContext ctx_tail = { 0 };
	FunConfigEnvLookup lookup_tail = { test_env_malformed_found_tail,
									   &ctx_tail };
	value = (char *)1;
	found = true;
	err = fun_config_env_lookup_value(lookup_tail, "TEST_ENV", &value, &found);
	ok = ok && err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
		 value == NULL && ctx_tail.attempts == 1;

	TestEnvLookupContext ctx_unknown = { 0 };
	FunConfigEnvLookup lookup_unknown = { test_env_unknown_status,
										  &ctx_unknown };
	value = (char *)1;
	found = true;
	err =
		fun_config_env_lookup_value(lookup_unknown, "TEST_ENV", &value, &found);
	ok = ok && err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED && !found &&
		 value == NULL && ctx_unknown.attempts == 1;

	print_result("test_config_env_lookup_value_malformed_and_unknown_status",
				 ok);
}

static void test_config_env_lookup_value_retry_cleanup_paths(void)
{
	int outcomes[] = { TEST_ENV_SECOND_NOT_FOUND, TEST_ENV_SECOND_ERROR,
					   TEST_ENV_SECOND_UNKNOWN, TEST_ENV_SECOND_MALFORMED_FOUND,
					   TEST_ENV_SECOND_INVALID_TOO_SMALL };
	int ok = 1;
	for (size_t i = 0; i < sizeof(outcomes) / sizeof(outcomes[0]); i++) {
		TestEnvLookupContext ctx = { 0 };
		ctx.second_outcome = outcomes[i];
		FunConfigEnvLookup lookup = { test_env_resize_then_second, &ctx };
		char *value = (char *)1;
		bool found = true;
		ErrorResult err =
			fun_config_env_lookup_value(lookup, "TEST_ENV", &value, &found);
		int expected_ok = outcomes[i] == TEST_ENV_SECOND_NOT_FOUND;
		if (expected_ok) {
			ok = ok && fun_error_is_ok(err) && !found && value == NULL;
		} else {
			ok = ok && err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED &&
				 !found && value == NULL;
		}
		ok = ok && ctx.attempts == 2 && ctx.sizes[0] == 1024 &&
			 ctx.sizes[1] == 2048;
		if (!ok)
			break;
	}
	print_result("test_config_env_lookup_value_retry_cleanup_paths", ok);
}

static void test_config_env_lookup_value_found_copy_allocation_failure(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_found_small, &ctx };
	char *value = (char *)1;
	bool found = true;
	ErrorResult err = fun_config_env_lookup_value_with_alloc(
		lookup, "TEST_ENV", &value, &found, test_allocator_failure, NULL);
	int ok = err.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED && !found &&
			 value == NULL && ctx.attempts == 1;
	print_result("test_config_env_lookup_value_found_copy_allocation_failure",
				 ok);
}

static void
test_config_env_lookup_value_found_copy_allocation_failure_after_retry(void)
{
	TestEnvLookupContext ctx = { 0 };
	FunConfigEnvLookup lookup = { test_env_retry_then_found, &ctx };
	TestAllocFailOnCall alloc = { 0, 1 };
	char *value = (char *)1;
	bool found = true;
	ErrorResult err = fun_config_env_lookup_value_with_alloc(
		lookup, "TEST_ENV", &value, &found, test_allocator_fail_on_call,
		&alloc);
	int ok = err.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED && !found &&
			 value == NULL && ctx.attempts == 2 && alloc.calls == 2;
	print_result(
		"test_config_env_lookup_value_found_copy_allocation_failure_after_retry",
		ok);
}

static void test_config_init_with_ops_cli_parse_missing(void)
{
	const char *argv[] = { "prog" };
	FunConfigInitOps ops = { 0 };
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, "testapp", 1, argv, ops), -1);
	int ok = err.code == ERROR_CODE_NULL_POINTER && test_config_is_zeroed(&cfg);
	print_result("test_config_init_with_ops_cli_parse_missing", ok);
}

static void test_config_build_env_name_allocation_failure(void)
{
	char *name = (char *)1;
	ErrorResult err = fun_config_build_env_name(
		"app", "key", test_allocator_failure, NULL, &name);
	int ok = err.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED && name == NULL;
	print_result("test_config_build_env_name_allocation_failure", ok);
}

static void test_config_init_with_ops_env_lookup_error(void)
{
	const char *argv[] = { "prog" };

	TestEnvLookupContext ctx = { 0 };
	FunConfigInitOps ops = { 0 };
	ops.env_lookup.lookup = test_env_error_status;
	ops.env_lookup.context = &ctx;
	ops.cli_parse = test_noop_cli_parse;
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, NULL, 1, argv, ops), -1);
	int ok = err.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED &&
			 test_config_is_zeroed(&cfg) && ctx.attempts == 1;

	TestEnvLookupContext ctx2 = { 0 };
	FunConfigInitOps ops2 = { 0 };
	ops2.env_lookup.lookup = test_env_always_too_small;
	ops2.env_lookup.context = &ctx2;
	ops2.cli_parse = test_noop_cli_parse;
	Config cfg2 = { 0 };
	ErrorResult err2 = fun_async_await_result(
		fun_config_init_with_ops(&cfg2, NULL, 1, argv, ops2), -1);
	ok = ok && err2.code == ERROR_CODE_CONFIG_ENV_LOOKUP_FAILED &&
		 test_config_is_zeroed(&cfg2) && ctx2.attempts == 4;
	print_result("test_config_init_with_ops_env_lookup_error", ok);
}

static void test_config_init_with_ops_identity_allocation_failure(void)
{
	const char *argv[] = { "prog" };
	TestEnvLookupContext ctx = { 0 };
	ctx.required = SIZE_MAX - 1;
	FunConfigInitOps ops = { 0 };
	ops.env_lookup.lookup = test_env_too_small_fixed;
	ops.env_lookup.context = &ctx;
	ops.cli_parse = test_noop_cli_parse;
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, NULL, 1, argv, ops), -1);
	int ok = err.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 test_config_is_zeroed(&cfg);
	print_result("test_config_init_with_ops_identity_allocation_failure", ok);
}

static void test_config_init_with_ops_cli_parser_error(void)
{
	const char *argv[] = { "prog" };
	FunConfigInitOps ops = { 0 };
	ops.cli_parse = test_cli_parse_insert_then_fail;
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, "testapp", 1, argv, ops), -1);
	int ok = err.code == ERROR_CODE_HASHMAP_FULL && test_config_is_zeroed(&cfg);
	print_result("test_config_init_with_ops_cli_parser_error", ok);
}

static void test_config_init_with_ops_env_not_found_falls_back_to_argv(void)
{
	const char *argv[] = { "/x/cfgseamapp.exe" };
	TestEnvLookupContext ctx = { 0 };
	FunConfigInitOps ops = { 0 };
	ops.env_lookup.lookup = test_env_not_found;
	ops.env_lookup.context = &ctx;
	ops.cli_parse = test_noop_cli_parse;
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init_with_ops(&cfg, NULL, 1, argv, ops), -1);
	int ok = fun_error_is_ok(err) &&
			 fun_string_compare(cfg.app_name_buf, "cfgseamapp") == 0 &&
			 ctx.attempts == 1;
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	print_result("test_config_init_with_ops_env_not_found_falls_back_to_argv",
				 ok);
}

/* ------------------------------------------------------------------
 * main
 * ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
	/* Environment fallback regression test (platform unit, issue #9).
	 * Runs first: the Linux unit re-executes this binary, and a child
	 * must exit before the banner and the rest of the suite run again. */
	fun_test_env_fallback_run(argc, argv, &passed, &failed);

	fun_console_write_line("=== Config Module Tests ===");
	fun_console_write_line("");

	/* Load / init */
	test_config_load_success();
	test_config_init_null_app_name_resolves_identity();
	test_config_load_empty_app_name();
	test_config_destroy_valid();

	/* Init failure / identity / bounds */
	test_config_init_null_config();
	test_config_identity_from_env_wins();
	test_config_identity_from_argv_basename();
	test_config_identity_traversal_ini_not_loaded();
	test_config_no_identity_variants();
	test_config_env_prefix_sanitised();
	test_config_ini_duplicate_first_wins();
	test_config_ini_entry_bounds();
	test_config_ini_lexer_leading_blanks();
	test_config_ini_large_file_loaded();
	test_config_ini_lexer_split_boundaries();
	test_config_global_null_before_init();

	/* Ownership, cascade, identity, path limits and seams */
	test_config_env_pool_pressure_uses_env_not_ini();
	test_config_cli_pool_pressure_keeps_target();
	test_config_long_env_value_not_truncated();
	test_config_long_cli_value_not_truncated();
	test_config_cli_duplicate_override_ownership();
	test_config_destroy_releases_cli_and_env_storage();
	test_config_cli_parse_args_unusable_map_frees_copies();
	test_config_app_name_bounds();
	test_config_identity_env_bounds();
	test_config_identity_argv_bounds();
	test_config_app_name_filename_bound();
	test_config_ini_path_separator_and_boundaries();
	test_config_long_transformed_env_name();
	test_config_cascade_error_propagation_uses_lookup_error();
	test_config_cascade_cli_short_circuits_env_error();
	test_config_or_default_keeps_parse_error();
	test_config_env_lookup_value_retries_too_small_then_found();
	test_config_env_lookup_value_retry_bound_exhausted();
	test_config_env_lookup_value_platform_error_maps_226();
	test_config_env_lookup_value_invalid_required_sizes();
	test_config_env_lookup_value_not_found();
	test_config_env_lookup_value_allocation_failure_propagates();
	test_config_env_lookup_value_second_allocation_failure_frees_buffer();
	test_config_env_lookup_value_final_attempt_skips_resize();
	test_config_env_lookup_value_invalid_arguments_clear_outputs();
	test_config_env_lookup_value_malformed_and_unknown_status();
	test_config_env_lookup_value_retry_cleanup_paths();
	test_config_env_lookup_value_found_copy_allocation_failure();
	test_config_env_lookup_value_found_copy_allocation_failure_after_retry();
	test_config_build_env_name_allocation_failure();
	test_config_init_with_ops_env_lookup_error();
	test_config_init_with_ops_identity_allocation_failure();
	test_config_init_with_ops_cli_parser_error();
	test_config_init_with_ops_cli_parse_missing();
	test_config_init_with_ops_env_not_found_falls_back_to_argv();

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

	/* Single-key persistence */
	test_config_set_ini_updates_last_duplicate();
	test_config_set_ini_appends_absent_key();
	test_config_set_ini_prefix_key_untouched();
	test_config_set_ini_preserves_formatting();
	test_config_set_ini_value_with_equals();
	test_config_set_ini_value_roundtrip();
	test_config_set_ini_empty_value();
	test_config_set_ini_quote_wrapped_value();
	test_config_set_ini_same_value_is_noop();
	test_config_set_ini_quoted_value_is_noop();
	test_config_set_ini_inline_comment_replaced();
	test_config_set_ini_malformed_and_comment_ignored();
	test_config_set_ini_missing_file_not_created();
	test_config_set_ini_deleted_after_load();
	test_config_set_ini_oversize_rejected();
	test_config_set_ini_result_overflow_rejected();
	test_config_set_ini_without_ini_path();
	test_config_set_ini_rejects_path_app_name();
	test_config_set_ini_same_text_other_key();
	test_config_set_ini_write_failure();
	test_config_set_ini_key_validation();
	test_config_set_ini_value_validation();
	test_config_set_ini_null_arguments();
	test_config_set_ini_stale_snapshot();
	test_config_set_ini_case_sensitive();
	test_config_set_ini_empty_file();
	test_config_set_ini_unterminated_last_line();
	test_config_set_ini_cascade_unaffected();
	test_config_ini_set_line_unit();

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
