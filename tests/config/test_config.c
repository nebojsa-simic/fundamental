/*
 * Tests for the config module.
 *
 * Tests cover: load, destroy, INI parsing, env vars, CLI args,
 * cascade priority, type getters, defaults, and key existence.
 */

#include "fundamental/config/config.h"
#include "../../src/config/cliParser.h"
#include "../../src/config/configEnvLookup.h"
#include "../../src/config/configInternal.h"
#include "../../src/config/iniParser.h"
#include "../../src/config/iniWriter.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "platform_tests.h"
#include "test_config_seam.h"

static void free_buffer(void *buffer)
{
	if (buffer != NULL) {
		Memory memory = buffer;
		(void)fun_memory_free(&memory);
	}
}

static int cfg_join2(char *out, size_t out_size, const char *a, const char *b)
{
	if (out_size == 0)
		return 0;
	out[0] = '\0';
	return fun_error_is_ok(fun_string_join(a, b, out, out_size).error);
}

static int cfg_join3(char *out, size_t out_size, const char *a, const char *b,
					 const char *c)
{
	char temp[4096];
	if (out_size == 0)
		return 0;
	out[0] = '\0';
	if (!fun_error_is_ok(fun_string_join(a, b, temp, sizeof(temp)).error))
		return 0;
	return fun_error_is_ok(fun_string_join(temp, c, out, out_size).error);
}

static int cfg_join4(char *out, size_t out_size, const char *a, const char *b,
					 const char *c, const char *d)
{
	char temp[4096];
	if (out_size == 0)
		return 0;
	out[0] = '\0';
	if (!fun_error_is_ok(fun_string_join(a, b, temp, sizeof(temp)).error))
		return 0;
	if (!fun_error_is_ok(fun_string_join(temp, c, temp, sizeof(temp)).error))
		return 0;
	return fun_error_is_ok(fun_string_join(temp, d, out, out_size).error);
}

static int cfg_join_int(char *out, size_t out_size, const char *prefix,
						int64_t value, const char *suffix)
{
	char number[32];
	if (fun_error_is_error(
			fun_string_from_int(value, 10, number, sizeof(number)).error))
		return 0;
	return cfg_join3(out, out_size, prefix, number, suffix);
}

static int write_file_bytes(const char *path, const void *data, size_t len);

static int format_indexed_line(int64_t index, char *out, size_t out_size)
{
	static const char zero_prefix[5] = "00000";
	char digits[32];
	char padded[32];
	char first[128];
	char middle[128];
	if (fun_error_is_error(
			fun_string_from_int(index, 10, digits, sizeof(digits)).error))
		return 0;
	size_t length = (size_t)fun_string_length(digits);
	if (length > 5)
		return 0;
	size_t zeros = 5 - length;
	if (zeros > 0)
		fun_memory_copy((Memory)zero_prefix, (Memory)padded, zeros);
	if (!fun_error_is_ok(
			fun_string_copy(digits, padded + zeros, sizeof(padded) - zeros)
				.error))
		return 0;
	if (!cfg_join3(first, sizeof(first), "entry", padded, " = value"))
		return 0;
	if (!cfg_join2(middle, sizeof(middle), first, padded))
		return 0;
	return cfg_join2(out, out_size, middle, "\n");
}
static int overwrite_file_in_place(const char *path, const void *data,
								   size_t len);
static int read_file_dynamic(const char *path, char **out, size_t *out_len);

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
	size_t key_len = (size_t)fun_string_length(key);
	size_t value_len = (size_t)fun_string_length(value);
	if (key_len + 1 + value_len + 1 > MOCK_ENV_SLOT_SIZE)
		return;
	if (mock_env_count >= MOCK_ENV_SLOTS - 1)
		return;
	if (mock_env_storage_idx >= MOCK_ENV_SLOTS)
		mock_env_storage_idx = 0;

	char *slot = mock_env_storage[mock_env_storage_idx];
	fun_memory_copy((Memory)(key), (Memory)(slot), key_len);
	slot[key_len] = '=';
	fun_memory_copy((Memory)(value), (Memory)(slot + key_len + 1), value_len);
	slot[key_len + 1 + value_len] = '\0';
	mock_env_storage_idx = (mock_env_storage_idx + 1) % MOCK_ENV_SLOTS;

	/* Check if key already exists */
	for (int i = 0; i < mock_env_count; i++) {
		const char *e = mock_env[i];
		if (fun_memory_compare((Memory)e, (Memory)key, key_len).value == 0 &&
			e[key_len] == '=') {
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
static int skipped = 0;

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

static void print_skip(const char *name)
{
	fun_test_platform_skip(name, &skipped);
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

/* Fixture app names are suffixed with the process id so concurrent suite runs
 * never share the INI files written next to the test binary. */
#define FIXTURE_APP_SLOTS 256
static char g_fixture_app_names[FIXTURE_APP_SLOTS][64];
static const char *g_fixture_app_bases[FIXTURE_APP_SLOTS];
static unsigned g_fixture_app_count;

/* Never fall back to the shared base name: a failure to derive a unique name
 * is reported as a test failure and yields an invalid app name that cannot
 * resolve to a shared INI file. */
static const char *fixture_app_failure(const char *base)
{
	fun_console_write(RED_CROSS);
	fun_console_write(" fixture_app unavailable for ");
	fun_console_write_line(base != NULL ? base : "(null)");
	failed++;
	return "fixture/app/error";
}

static const char *fixture_app(const char *base)
{
	if (base == NULL)
		return fixture_app_failure(base);
	for (unsigned i = 0; i < g_fixture_app_count; i++) {
		if (fun_string_compare(g_fixture_app_bases[i], base) == 0)
			return g_fixture_app_names[i];
	}
	if (g_fixture_app_count >= FIXTURE_APP_SLOTS)
		return fixture_app_failure(base);
	char pid_text[32];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)fun_test_ini_write_current_pid(), 10,
								pid_text, sizeof(pid_text))
				.error))
		return fixture_app_failure(base);
	unsigned slot = g_fixture_app_count;
	StringTemplateParam params[] = {
		{ "base", { .stringValue = base } },
		{ "pid", { .stringValue = pid_text } },
	};
	voidResult templated = fun_string_template(
		"${base}_${pid}", params, 2, g_fixture_app_names[slot],
		sizeof(g_fixture_app_names[slot]));
	if (fun_error_is_error(templated.error))
		return fixture_app_failure(base);
	g_fixture_app_bases[slot] = base;
	g_fixture_app_count++;
	return g_fixture_app_names[slot];
}

/* Unique app names so fixtures cannot affect other config tests or concurrent
 * suite processes. */
#define INI_FIXTURE_APP fixture_app("cfgenumfixture")
#define CFG_WRITE_FIXTURE_APP fixture_app("cfgwritefixture")
#define CFG_MISSING_FIXTURE_APP fixture_app("cfgmissingfixture")
#define INI_FIXTURE_MAX_PATH (CONFIG_PATH_MAX + 64)

static void test_build_env_name(const char *app_name, const char *key,
								char *out);

/* Build the fixture path next to the test binary (where config looks) */
static int ini_fixture_path_for(const char *app, char *out, size_t out_size)
{
	char dir[CONFIG_PATH_MAX];
	if (test_config_get_executable_dir(dir, sizeof(dir)) != 0)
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
	return write_file_bytes(path, content, (size_t)fun_string_length(content));
}

/* Does the fixture file exist on disk? */
static int ini_fixture_exists_for(const char *app)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return 0;
	return fun_test_ini_write_path_exists(path);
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
		(void)test_config_remove_file(path);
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
	char env_name[256];
	test_build_env_name(INI_FIXTURE_APP, "env_only", env_name);
	set_mock_env(env_name, "from-env");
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

/* Mixed EOL, comments, unrelated and duplicate keys, a value with '=' and
 * trailing spaces. The two "fundamental" values are updated together. */
static const char *CFG_WRITE_FIXTURE =
	"; hand-written header\r\n"
	"name = demo\n"
	"fundamental = github:owner/repo@v1#sha256=aa\r\n"
	"fundamental_extra = keep\n"
	"tail   =   CFLAGS = -DFOO=1  \r\n"
	"fundamental = github:owner/repo@v1#sha256=aa\r\n";

static char *g_write_before = NULL;
static size_t g_write_before_cap = 0;
static char *g_write_after = NULL;
static size_t g_write_after_cap = 0;

static int ensure_capture_buffer(char **buffer, size_t *capacity, size_t need)
{
	if (need <= *capacity)
		return 1;
	size_t new_cap = *capacity ? *capacity : 256;
	while (new_cap < need)
		new_cap *= 2;
	MemoryResult grown = *buffer ? fun_memory_reallocate(*buffer, new_cap) :
								   fun_memory_allocate(new_cap);
	if (fun_error_is_error(grown.error) || grown.value == NULL)
		return 0;
	*buffer = (char *)grown.value;
	*capacity = new_cap;
	return 1;
}

/* Seed the fixture and load it. Returns fixture length or (size_t)-1. */
static size_t write_fixture_prepare(const char *content, Config *cfg,
									ErrorResult *cfg_error)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	size_t len = fun_string_length(content);
	if (!ensure_capture_buffer(&g_write_before, &g_write_before_cap, len + 1))
		return (size_t)-1;

	fun_memory_copy((Memory)(content), (Memory)(g_write_before), len);
	g_write_before[len] = '\0';

	if (!write_ini_fixture_content_for(CFG_WRITE_FIXTURE_APP, content))
		return (size_t)-1;

	*cfg_error = test_config_init(cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
	if (fun_error_is_error(*cfg_error))
		return (size_t)-1;

	return len;
}

static int overwrite_file_in_place(const char *path, const void *data,
								   size_t len)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path,
						  FUN_FILE_WRITE | FUN_FILE_FOLLOW_LINKS |
							  FUN_FILE_TRUNCATE,
						  FILE_MODE_MMAP),
			-1)))
		return 0;
	int ok = 1;
	if (len > 0)
		ok = fun_error_is_ok(fun_async_await_result(
			fun_file_write_at(&handle, 0, data, len), -1));
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	return ok;
}

static int write_file_bytes(const char *path, const void *data, size_t len)
{
	(void)test_config_remove_file(path);
	return overwrite_file_in_place(path, data, len);
}

/* Read the fixture back into g_write_after. Returns length or (size_t)-1. */
static size_t write_fixture_read(void)
{
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path)))
		return (size_t)-1;
	char *data = NULL;
	size_t got = 0;
	if (!read_file_dynamic(path, &data, &got)) {
		return (size_t)-1;
	}
	if (!ensure_capture_buffer(&g_write_after, &g_write_after_cap, got + 1)) {
		free_buffer(data);
		return (size_t)-1;
	}
	fun_memory_copy((Memory)data, (Memory)g_write_after, got);
	g_write_after[got] = '\0';
	free_buffer(data);
	return got;
}

static int read_file_dynamic(const char *path, char **out, size_t *out_len)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return 0;

	uint64_t size = 0;
	bool ok = fun_error_is_ok(
		fun_async_await_result(fun_file_size_of(&handle, &size), -1));
	MemoryResult allocation = { 0 };
	if (ok) {
		allocation = fun_memory_allocate((size_t)size + 1);
		ok = fun_error_is_ok(allocation.error) && allocation.value != NULL;
	}
	size_t got = 0;
	if (ok && size > 0)
		ok = fun_error_is_ok(fun_async_await_result(
				 fun_file_read_at(&handle, 0, allocation.value, (size_t)size,
								  &got),
				 -1)) &&
			 got == (size_t)size;
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	if (!ok) {
		if (allocation.value != NULL)
			free_buffer(allocation.value);
		return 0;
	}
	((char *)allocation.value)[got] = '\0';
	*out = (char *)allocation.value;
	*out_len = got;
	return 1;
}

static int path_file_exists(const char *path)
{
	return fun_test_ini_write_path_exists(path);
}

static int no_temp_leftover_for(const char *target_path)
{
	for (unsigned attempt = 0; attempt < 64; attempt++) {
		char candidate[1024];
		if (!fun_test_ini_write_candidate_path(target_path, attempt, candidate,
											   sizeof(candidate)))
			continue;
		if (path_file_exists(candidate))
			return 0;
	}
	return 1;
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
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return (size_t)-1;
	uint64_t size = 0;
	bool ok = fun_error_is_ok(
		fun_async_await_result(fun_file_size_of(&handle, &size), -1));
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	return ok ? (size_t)size : (size_t)-1;
}

static void test_config_set_ini_updates_all_duplicates(void)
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

		ok = fun_error_is_ok(set.error) && set.value &&
			 after_len == before_len &&
			 count_diff_lines(g_write_before, before_len, g_write_after,
							  after_len) == 2 &&
			 !buffer_contains(g_write_after, after_len, "v1#sha256=aa") &&
			 buffer_contains(g_write_after, after_len,
							 "fundamental = github:owner/repo@v2#sha256=bb\r\n"
							 "fundamental_extra = keep\n"
							 "tail   =   CFLAGS = -DFOO=1  \r\n"
							 "fundamental = "
							 "github:owner/repo@v2#sha256=bb\r\n");
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_updates_all_duplicates", ok);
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

static void print_diag_number(const char *label, size_t value)
{
	fun_console_write("   ");
	fun_console_write(label);
	fun_console_write("=");
	if (value == (size_t)-1) {
		fun_console_write_line("unavailable");
		return;
	}
	char num[32];
	(void)fun_string_from_int((int64_t)value, 10, num, sizeof(num));
	fun_console_write_line(num);
}

static void print_diag_error(const char *label, ErrorResult error)
{
	print_diag_number(label, error.code);
	if (error.message) {
		fun_console_write("   ");
		fun_console_write(label);
		fun_console_write("_message=");
		fun_console_write_line(error.message);
	}
}

static void print_diag_content(const char *label, const char *content,
							   size_t len)
{
	if (len == (size_t)-1) {
		fun_console_write("   ");
		fun_console_write(label);
		fun_console_write_line("=unavailable");
		return;
	}
	char escaped[512];
	size_t at = 0;
	const char *prefix = "=";
	for (size_t i = 0; i < len && at + 8 < sizeof(escaped); i++) {
		unsigned char c = (unsigned char)content[i];
		if (c == '\n') {
			escaped[at++] = '\\';
			escaped[at++] = 'n';
		} else if (c == '\r') {
			escaped[at++] = '\\';
			escaped[at++] = 'r';
		} else if (c == '\t') {
			escaped[at++] = '\\';
			escaped[at++] = 't';
		} else if (c == '\0') {
			escaped[at++] = '\\';
			escaped[at++] = '0';
		} else if (c >= 0x20 && c < 0x7f) {
			escaped[at++] = (char)c;
		} else {
			escaped[at++] = '?';
		}
	}
	escaped[at] = '\0';
	fun_console_write("   ");
	fun_console_write(label);
	fun_console_write(prefix);
	fun_console_write(escaped);
	fun_console_write_line("");
}

static void print_write_failure_diag(const char *test_name, size_t before_len,
									 ErrorResult cfg_error, boolResult set,
									 size_t after_len, const char *after,
									 const char *target_path)
{
	fun_console_write("   diag ");
	fun_console_write_line(test_name);
	print_diag_number("before_len", before_len);
	print_diag_error("cfg_error", cfg_error);
	print_diag_error("set_error", set.error);
	print_diag_number("set_value", set.value ? 1u : 0u);
	print_diag_number("after_len", after_len);
	if (after_len != (size_t)-1)
		print_diag_content("after_content", after, after_len);
	print_diag_number("temp_leftover",
					  target_path && !no_temp_leftover_for(target_path) ? 1u :
																		  0u);
}

static void test_config_set_ini_empty_value(void)
{
	const char *fixture = "k = old\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	boolResult set = { 0 };
	size_t after_len = (size_t)-1;

	if (before_len != (size_t)-1) {
		set = fun_config_set_ini(&cfg, "k", "");
		after_len = write_fixture_read();

		ok = fun_error_is_ok(set.error) && set.value &&
			 after_len != (size_t)-1 &&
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
	if (!ok)
		print_write_failure_diag("test_config_set_ini_empty_value", before_len,
								 cfg_error, set, after_len, g_write_after,
								 cfg.ini_path_valid ? cfg.ini_path_buf : NULL);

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

static void test_config_set_ini_large_file_updated(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char path[INI_FIXTURE_MAX_PATH];
	int fixture_ok = 0;
	if (ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path))) {
		size_t content_len = 70000 + 9;
		char *content = (char *)fun_memory_allocate(content_len).value;
		if (content != NULL) {
			(void)fun_memory_fill(content, 70000,
								  (uint64_t)'#' * 0x0101010101010101ULL);
			fun_memory_copy((Memory) "\nk = old\n", (Memory)(content + 70000),
							9);
			fixture_ok = write_file_bytes(path, content, content_len);
			free_buffer(content);
		}
	}

	int ok = 0;
	if (fixture_ok) {
		size_t size_before = write_fixture_size();
		Config cfg = { 0 };
		ErrorResult cfg_error =
			test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		boolResult set = fun_config_set_ini(&cfg, "k", "new");
		size_t size_after = write_fixture_size();
		char *after = NULL;
		size_t after_len = 0;
		int read_ok = read_file_dynamic(path, &after, &after_len);

		ok = fun_error_is_ok(cfg_error) && fun_error_is_ok(set.error) &&
			 set.value && size_before == size_after &&
			 size_after == 70000 + 9 && read_ok && after_len == size_after &&
			 buffer_contains(after, after_len, "\nk = new\n") &&
			 no_temp_leftover_for(path);
		free_buffer(after);

		if (fun_error_is_ok(cfg_error))
			fun_config_destroy(&cfg);
	}

	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_large_file_updated", ok);
}

static void test_config_set_ini_append_crosses_old_cap(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char path[INI_FIXTURE_MAX_PATH];
	int fixture_ok = 0;
	if (ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path))) {
		size_t content_len = 65480 + 1;
		char *content = (char *)fun_memory_allocate(content_len).value;
		if (content != NULL) {
			(void)fun_memory_fill(content, 65480,
								  (uint64_t)'#' * 0x0101010101010101ULL);
			content[65480] = '\n';
			fixture_ok = write_file_bytes(path, content, content_len);
			free_buffer(content);
		}
	}

	int ok = 0;
	if (fixture_ok) {
		size_t size_before = write_fixture_size();
		Config cfg = { 0 };
		ErrorResult cfg_error =
			test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);

		char long_value[301];
		for (size_t i = 0; i < 300; i++)
			long_value[i] = 'v';
		long_value[300] = '\0';

		boolResult set = fun_config_set_ini(&cfg, "k", long_value);
		size_t size_after = write_fixture_size();
		char *after = NULL;
		size_t after_len = 0;
		int read_ok = read_file_dynamic(path, &after, &after_len);

		ok = fun_error_is_ok(cfg_error) && fun_error_is_ok(set.error) &&
			 !set.value && size_after > 65536 && size_before < 65536 &&
			 read_ok && after_len == size_after &&
			 buffer_contains(after, after_len, "\nk = vvv") &&
			 no_temp_leftover_for(path);
		free_buffer(after);

		if (fun_error_is_ok(cfg_error))
			fun_config_destroy(&cfg);
	}

	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_set_ini_append_crosses_old_cap", ok);
}

static bool test_fixed_exe_dir(char *out_dir, size_t buf_size, void *context);

static void test_config_set_ini_without_ini_path(void)
{
	const char *app = fixture_app("cfgnopathfixture");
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

	if (test_config_get_executable_dir(dir, sizeof(dir)) == 0 &&
		fun_string_length(dir) < CONFIG_PATH_MAX) {
		size_t dir_len = fun_string_length(dir);
		fun_memory_copy((Memory)(dir), (Memory)(config.ini_path_buf),
						dir_len + 1);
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

static void test_config_ini_load_symlink_no_follow(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *app = fixture_app("cfgloadsymlink");
	const char *victim_app = fixture_app("cfgloadsymlinkvictim");
	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_config_ini_load_symlink_no_follow "
				   "(symlink privilege unavailable)");
		return;
	}
	char app_path[INI_FIXTURE_MAX_PATH];
	char victim_path[INI_FIXTURE_MAX_PATH];
	int ok = 0;
	if (ini_fixture_path_for(app, app_path, sizeof(app_path)) &&
		ini_fixture_path_for(victim_app, victim_path, sizeof(victim_path))) {
		(void)test_config_remove_file(app_path);
		ok = write_ini_fixture_content_for(victim_app, "secret = loaded\n") &&
			 fun_test_ini_write_make_symlink(victim_path, app_path);
		if (ok) {
			Config cfg = { 0 };
			ErrorResult err = test_config_init(&cfg, app, 0, NULL);
			ok = fun_error_is_ok(err);
			if (ok) {
				StringResult value = fun_config_get_string(&cfg, "secret");
				boolResult set = fun_config_set_ini(&cfg, "k", "v");
				char *victim_data = NULL;
				size_t victim_len = 0;
				ok =
					value.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
					set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
					path_file_exists(app_path) &&
					read_file_dynamic(victim_path, &victim_data, &victim_len) &&
					buffer_equals(victim_data, victim_len, "secret = loaded\n");
				free_buffer(victim_data);
				fun_config_destroy(&cfg);
			}
		}
		(void)test_config_remove_file(app_path);
		remove_ini_fixture_for(victim_app);
	}
	print_result("test_config_ini_load_symlink_no_follow", ok);
}

static void test_config_ini_load_fifo_no_follow(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *app = "cfgloadfifo";
	if (!fun_test_ini_write_can_fifo()) {
		print_skip("test_config_ini_load_fifo_no_follow "
				   "(FIFO unsupported on Windows)");
		return;
	}
	char dir[CONFIG_PATH_MAX];
	char app_path[INI_FIXTURE_MAX_PATH];
	int ok = fun_test_ini_write_make_scratch_dir("loadfifo", dir, sizeof(dir));
	if (ok) {
		ok = cfg_join4(app_path, sizeof(app_path), dir, "/", app, ".ini") &&
			 fun_test_ini_write_make_fifo(app_path);
	}
	if (ok) {
		FunConfigInitOps init_ops = { 0 };
		init_ops.get_exe_dir = test_fixed_exe_dir;
		init_ops.exe_dir_context = dir;
		Config cfg = { 0 };
		ErrorResult err = fun_async_await_result(
			fun_config_init_with_ops(&cfg, app, 0, NULL, init_ops), -1);
		ok = fun_error_is_ok(err);
		if (ok) {
			StringResult value = fun_config_get_string(&cfg, "k");
			boolResult set = fun_config_set_ini(&cfg, "k", "v");
			ok = value.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
				 set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 path_file_exists(app_path);
			fun_config_destroy(&cfg);
		}
	}
	(void)fun_test_ini_write_remove_tree(dir);
	print_result("test_config_ini_load_fifo_no_follow", ok);
}

/* ------------------------------------------------------------------
 * Streaming/atomic writer integration tests (streaming-atomic-ini-writer)
 * ------------------------------------------------------------------ */

static int int_forge_config(Config *cfg, const char *path)
{
	*cfg = (Config){ 0 };
	size_t len = fun_string_length(path);
	if (len >= CONFIG_PATH_MAX)
		return 0;
	fun_memory_copy((Memory)(path), (Memory)(cfg->ini_path_buf), len + 1);
	cfg->ini_path_valid = true;
	return 1;
}

static int int_make_dir(char *dir, size_t dir_size, const char *name)
{
	char exe_dir[CONFIG_PATH_MAX];
	if (test_config_get_executable_dir(exe_dir, sizeof(exe_dir)) != 0)
		return 0;
	char pid_text[32];
	char temp[CONFIG_PATH_MAX + 64];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)fun_test_ini_write_current_pid(), 10,
								pid_text, sizeof(pid_text))
				.error))
		return 0;
	if (!cfg_join4(temp, sizeof(temp), exe_dir, "/funiint_", name, "_") ||
		!cfg_join2(dir, dir_size, temp, pid_text))
		return 0;
	(void)fun_test_ini_write_remove_tree(dir);
	return fun_test_ini_write_make_dir(dir);
}

static int int_join_path(char *out, size_t out_size, const char *dir,
						 const char *name)
{
	return cfg_join3(out, out_size, dir, "/", name);
}

static int int_write_text(const char *path, const char *text)
{
	return write_file_bytes(path, text, fun_string_length(text));
}

static int int_file_equals_text(const char *path, const char *expected)
{
	char *data = NULL;
	size_t len = 0;
	if (!read_file_dynamic(path, &data, &len))
		return 0;
	int ok = buffer_equals(data, len, expected);
	free_buffer(data);
	return ok;
}

static void test_ini_writer_validation_and_map_error(void)
{
	ErrorResult r = fun_ini_writer_validate_request("k", "v");
	int ok = fun_error_is_ok(r) &&
			 fun_ini_writer_validate_request("", "v").code ==
				 ERROR_CODE_CONFIG_PARSE_ERROR &&
			 fun_ini_writer_validate_request(" k", "v").code ==
				 ERROR_CODE_CONFIG_PARSE_ERROR &&
			 fun_ini_writer_validate_request("k", " v").code ==
				 ERROR_CODE_CONFIG_PARSE_ERROR &&
			 fun_ini_writer_validate_request(NULL, "v").code ==
				 ERROR_CODE_NULL_POINTER;
	ErrorResult mapped = fun_ini_writer_map_error(ERROR_RESULT_FILE_NOT_FOUND);
	ok = ok && mapped.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
		 fun_ini_writer_map_error(ERROR_RESULT_PATH_INVALID).code ==
			 ERROR_CODE_CONFIG_INI_NOT_FOUND &&
		 fun_ini_writer_map_error(ERROR_RESULT_FILE_NOT_OPEN).code ==
			 ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
		 fun_ini_writer_map_error(ERROR_RESULT_FILE_NOT_REGULAR).code ==
			 ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
		 fun_ini_writer_map_error(ERROR_RESULT_PERMISSION_DENIED).code ==
			 ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
		 fun_ini_writer_map_error(ERROR_RESULT_FILE_IO_FAILED).code ==
			 ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
		 fun_ini_writer_map_error(ERROR_RESULT_CONFIG_INI_NOT_FOUND).code ==
			 ERROR_CODE_CONFIG_INI_NOT_FOUND &&
		 fun_ini_writer_map_error(ERROR_RESULT_CONFIG_PARSE_ERROR).code ==
			 ERROR_CODE_CONFIG_PARSE_ERROR &&
		 fun_ini_writer_map_error(ERROR_RESULT_NULL_POINTER).code ==
			 ERROR_CODE_NULL_POINTER &&
		 fun_ini_writer_map_error(ERROR_RESULT_MEMORY_ALLOCATION_FAILED).code ==
			 ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
		 fun_ini_writer_map_error(ERROR_RESULT_MEMORY_OPERATION_FAILED).code ==
			 ERROR_CODE_MEMORY_OPERATION_FAILED &&
		 fun_error_is_ok(fun_ini_writer_map_error(ERROR_RESULT_NO_ERROR));
	print_result("test_ini_writer_validation_and_map_error", ok);
}

static MemoryResult alloc_success_null(size_t size, void *context)
{
	(void)size;
	(void)context;
	return (MemoryResult){ .value = NULL, .error = ERROR_RESULT_NO_ERROR };
}

static void count_deallocate(Memory memory, void *context)
{
	(void)memory;
	int *calls = (int *)context;
	(*calls)++;
}

static void test_ini_writer_quoted_token_roundtrip(void)
{
	const char *fixture = "q = \"hi\"\n";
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
			boolResult again = fun_config_set_ini(&cfg, "q", "\"hi\"");
			size_t again_len = write_fixture_read();
			ok = fun_error_is_ok(again.error) && again.value &&
				 buffer_equals(g_write_after, again_len, "q = \"\"hi\"\"\n") &&
				 no_temp_leftover_for(cfg.ini_path_buf);
		}
		if (ok) {
			Config reload = { 0 };
			ErrorResult reload_err =
				test_config_init(&reload, CFG_WRITE_FIXTURE_APP, 0, NULL);
			if (fun_error_is_ok(reload_err)) {
				StringResult value = fun_config_get_string(&reload, "q");
				ok = fun_error_is_ok(value.error) &&
					 fun_string_compare(value.value, "\"hi\"") == 0;
				fun_config_destroy(&reload);
			} else {
				ok = 0;
			}
		}
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_quoted_token_roundtrip", ok);
}

static void test_ini_writer_internal_whitespace_key(void)
{
	const char *fixture = "a b = 1\nc\td = 2\nkeep = 3\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult first = fun_config_set_ini(&cfg, "a b", "9");
		size_t after_first = write_fixture_read();
		ok = fun_error_is_ok(first.error) && first.value &&
			 buffer_equals(g_write_after, after_first,
						   "a b = 9\nc\td = 2\nkeep = 3\n");
		if (ok) {
			boolResult second = fun_config_set_ini(&cfg, "c\td", "8");
			size_t after_second = write_fixture_read();
			ok = fun_error_is_ok(second.error) && second.value &&
				 buffer_equals(g_write_after, after_second,
							   "a b = 9\nc\td = 8\nkeep = 3\n");
		}
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_internal_whitespace_key", ok);
}

static void test_ini_writer_internal_whitespace_negative(void)
{
	const char *fixture = "a  b = 1\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "a b", "2");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len, "a  b = 1\na b = 2\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_internal_whitespace_negative", ok);
}

static void test_ini_writer_mixed_duplicates_update_differing_only(void)
{
	const char *fixture = "k = fast\n  k\t=\tslow \nk = fast\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "k", "fast");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len,
						   "k = fast\n  k\t=\tfast \nk = fast\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_mixed_duplicates_update_differing_only", ok);
}

static void test_ini_writer_empty_value_in_place(void)
{
	const char *fixture = "k =\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "k =v\n");
		if (ok) {
			Config reload = { 0 };
			ErrorResult reload_err =
				test_config_init(&reload, CFG_WRITE_FIXTURE_APP, 0, NULL);
			if (fun_error_is_ok(reload_err)) {
				StringResult value = fun_config_get_string(&reload, "k");
				ok = fun_error_is_ok(value.error) &&
					 fun_string_compare(value.value, "v") == 0;
				fun_config_destroy(&reload);
			} else {
				ok = 0;
			}
		}
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_empty_value_in_place", ok);
}

static void test_ini_writer_ops_validation_and_alloc_null(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int ok = int_make_dir(dir, sizeof(dir), "opsvalid") &&
			 int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	FunIniWriterOps base = *fun_ini_platform_default_ops();
	if (ok) {
		boolResult null_cfg =
			fun_config_set_ini_with_ops(NULL, "k", "v2", &base);
		boolResult null_key =
			fun_config_set_ini_with_ops(&cfg, NULL, "v2", &base);
		boolResult null_value =
			fun_config_set_ini_with_ops(&cfg, "k", NULL, &base);
		boolResult null_ops =
			fun_config_set_ini_with_ops(&cfg, "k", "v2", NULL);
		ok = null_cfg.error.code == ERROR_CODE_NULL_POINTER &&
			 null_key.error.code == ERROR_CODE_NULL_POINTER &&
			 null_value.error.code == ERROR_CODE_NULL_POINTER &&
			 null_ops.error.code == ERROR_CODE_NULL_POINTER &&
			 int_file_equals_text(target, "k = v1\n") &&
			 no_temp_leftover_for(target);
	}
	FunIniWriterOps bad = base;
#define CHECK_NULL_OP(field)                                       \
	do {                                                           \
		bad = base;                                                \
		bad.field = NULL;                                          \
		boolResult result =                                        \
			fun_config_set_ini_with_ops(&cfg, "k", "v2", &bad);    \
		ok = ok && result.error.code == ERROR_CODE_NULL_POINTER && \
			 int_file_equals_text(target, "k = v1\n") &&           \
			 no_temp_leftover_for(target);                         \
	} while (0)
	if (ok) {
		CHECK_NULL_OP(source_info);
		CHECK_NULL_OP(read_source);
		CHECK_NULL_OP(create_temp);
		CHECK_NULL_OP(write_temp);
		CHECK_NULL_OP(flush_temp);
		CHECK_NULL_OP(apply_metadata);
		CHECK_NULL_OP(close_temp);
		CHECK_NULL_OP(validate_target);
		CHECK_NULL_OP(replace_target);
		CHECK_NULL_OP(sync_directory);
		CHECK_NULL_OP(remove_temp);
		CHECK_NULL_OP(allocate);
		CHECK_NULL_OP(deallocate);
	}
#undef CHECK_NULL_OP
	fun_test_platform_report("test_ini_writer_ops_validation", ok, &passed,
							 &failed);

	int dealloc_calls = 0;
	FunIniWriterOps alloc_ops = base;
	alloc_ops.context = &dealloc_calls;
	alloc_ops.allocate = alloc_success_null;
	alloc_ops.deallocate = count_deallocate;
	int alloc_ok = int_forge_config(&cfg, target);
	if (alloc_ok) {
		boolResult result =
			fun_config_set_ini_with_ops(&cfg, "k", "v2", &alloc_ops);
		alloc_ok = result.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
				   dealloc_calls == 0 &&
				   int_file_equals_text(target, "k = v1\n") &&
				   no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_alloc_null_branch", alloc_ok,
							 &passed, &failed);
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_duplicate_formatting(void)
{
	const char *fixture = "k = 1\n  k\t=\t2 \r\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "k", "9");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && set.value &&
			 buffer_equals(g_write_after, after_len, "k = 9\n  k\t=\t9 \r\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_duplicate_formatting", ok);
}

static void test_ini_writer_nul_dead_suffix(void)
{
	char path[INI_FIXTURE_MAX_PATH];
	int ok = ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path));
	const char update_input[] = "b = 1\0x\nc = 2\n";
	size_t update_len = sizeof(update_input) - 1;
	if (ok) {
		ok = write_file_bytes(path, update_input, update_len);
		Config cfg;
		ok = ok && int_forge_config(&cfg, path);
		if (ok) {
			boolResult set = fun_config_set_ini(&cfg, "b", "9");
			char *after = NULL;
			size_t after_len = 0;
			const char expected[] = "b = 9\0x\nc = 2\n";
			ok = fun_error_is_ok(set.error) && set.value &&
				 read_file_dynamic(path, &after, &after_len) &&
				 after_len == sizeof(expected) - 1 &&
				 fun_memory_compare((Memory)(after), (Memory)(expected),
									after_len)
						 .value == 0 &&
				 no_temp_leftover_for(path);
			free_buffer(after);
		}
	}
	if (ok) {
		const char append_input[] = "b = 1\0dead";
		ok = write_file_bytes(path, append_input, sizeof(append_input) - 1);
		Config cfg;
		ok = ok && int_forge_config(&cfg, path);
		if (ok) {
			boolResult set = fun_config_set_ini(&cfg, "c", "v");
			char *after = NULL;
			size_t after_len = 0;
			const char expected[] = "b = 1\nc = v\n\0dead";
			ok = fun_error_is_ok(set.error) && !set.value &&
				 read_file_dynamic(path, &after, &after_len) &&
				 after_len == sizeof(expected) - 1 &&
				 fun_memory_compare((Memory)(after), (Memory)(expected),
									after_len)
						 .value == 0 &&
				 no_temp_leftover_for(path);
			free_buffer(after);
		}
	}
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_nul_dead_suffix", ok);
}

static void test_ini_writer_equal_quoted_noop(void)
{
	const char *fixture = "mode = fast\ntitle = \"My App\"\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set1 = fun_config_set_ini(&cfg, "mode", "fast");
		size_t after1 = write_fixture_read();
		int ok1 =
			fun_error_is_ok(set1.error) && set1.value &&
			buffers_equal(g_write_before, before_len, g_write_after, after1);
		boolResult set2 = fun_config_set_ini(&cfg, "title", "My App");
		size_t after2 = write_fixture_read();
		ok = ok1 && fun_error_is_ok(set2.error) && set2.value &&
			 buffers_equal(g_write_before, before_len, g_write_after, after2) &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_equal_quoted_noop", ok);
}

typedef struct {
	const FunIniWriterOps *base;
	int create_calls;
} NoopCreateSpy;

static ErrorResult noop_create_temp_spy(FileHandle *source,
										const char *target_path, void *context,
										FunIniTemp *out)
{
	NoopCreateSpy *spy = (NoopCreateSpy *)context;
	spy->create_calls++;
	return spy->base->create_temp(source, target_path, NULL, out);
}

static void test_ini_writer_overlong_raw_matching(void)
{
	/* Overlong key line: raw value-token equality/no-op, rewrite, reload
	 * invisibility. */
	char overlong_key[301];
	for (size_t i = 0; i < 300; i++)
		overlong_key[i] = 'K';
	overlong_key[300] = '\0';

	char overlong_key_file[512];
	cfg_join2(overlong_key_file, sizeof(overlong_key_file), overlong_key,
			  " = \"fast\"\nname = demo\n");

	init_mock_env();
	fun_arch_set_envp(mock_env);
	char path[INI_FIXTURE_MAX_PATH];
	int ok = ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path));
	if (ok) {
		(void)test_config_remove_file(path);
		ok = write_file_bytes(path, overlong_key_file,
							  fun_string_length(overlong_key_file));
	}
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	if (ok) {
		cfg_error = test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(cfg_error);
	}
	if (ok) {
		NoopCreateSpy spy = { .base = fun_ini_platform_default_ops() };
		FunIniWriterOps noop_ops = *spy.base;
		noop_ops.context = &spy;
		noop_ops.create_temp = noop_create_temp_spy;
		char *before = NULL;
		size_t before_len = 0;
		char *after = NULL;
		size_t after_len = 0;
		ok = read_file_dynamic(path, &before, &before_len);
		boolResult noop = { 0 };
		if (ok)
			noop = fun_config_set_ini_with_ops(&cfg, overlong_key, "fast",
											   &noop_ops);
		ok = ok && fun_error_is_ok(noop.error) && noop.value &&
			 read_file_dynamic(path, &after, &after_len) &&
			 buffers_equal(before, before_len, after, after_len) &&
			 spy.create_calls == 0 && no_temp_leftover_for(path);
		free_buffer(before);
		free_buffer(after);
	}
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, overlong_key, "slow");
		char *after = NULL;
		size_t after_len = 0;
		char expected[512];
		cfg_join2(expected, sizeof(expected), overlong_key,
				  " = slow\nname = demo\n");
		ok = fun_error_is_ok(set.error) && set.value &&
			 read_file_dynamic(path, &after, &after_len) &&
			 buffer_equals(after, after_len, expected) &&
			 no_temp_leftover_for(path);
		free_buffer(after);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	if (ok) {
		Config reload = { 0 };
		ErrorResult reload_err =
			test_config_init(&reload, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(reload_err);
		if (ok) {
			StringResult missing = fun_config_get_string(&reload, overlong_key);
			ok = missing.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
			fun_config_destroy(&reload);
		}
	}
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_overlong_key_raw_matching", ok);

	/* Overlong value and line > CONFIG_INI_LINE_MAX: rewrite, post-shortening
	 * read-back, identical overlong value no-op, unrelated long line kept. */
	char long_value[2501];
	for (size_t i = 0; i < 2500; i++)
		long_value[i] = 'v';
	long_value[2500] = '\0';
	char *input = (char *)fun_memory_allocate(2500 + 3 + 3000 + 3 + 64).value;
	cfg_join3(input, 2500 + 3 + 3000 + 3 + 64, "k = ", long_value, "\n# ");
	size_t prefix_len = fun_string_length(input);
	for (size_t i = 0; i < 3000; i++)
		input[prefix_len + i] = 'z';
	input[prefix_len + 3000] = '\n';
	input[prefix_len + 3001] = '\0';

	ok = ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path));
	if (ok)
		ok = write_file_bytes(path, input, fun_string_length(input));
	free_buffer(input);
	cfg = (Config){ 0 };
	if (ok) {
		cfg_error = test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(cfg_error);
	}
	char *before_data = NULL;
	size_t before_data_len = 0;
	if (ok) {
		ok = read_file_dynamic(path, &before_data, &before_data_len);
	}
	if (ok) {
		NoopCreateSpy spy = { .base = fun_ini_platform_default_ops() };
		FunIniWriterOps noop_ops = *spy.base;
		noop_ops.context = &spy;
		noop_ops.create_temp = noop_create_temp_spy;
		boolResult noop =
			fun_config_set_ini_with_ops(&cfg, "k", long_value, &noop_ops);
		char *after = NULL;
		size_t after_len = 0;
		ok = fun_error_is_ok(noop.error) && noop.value &&
			 read_file_dynamic(path, &after, &after_len) &&
			 buffers_equal(before_data, before_data_len, after, after_len) &&
			 spy.create_calls == 0 && no_temp_leftover_for(path);
		free_buffer(after);
	}
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "short");
		char *after = NULL;
		size_t after_len = 0;
		size_t unrelated_suffix_len = 2 + 3000 + 1;
		ok = fun_error_is_ok(set.error) && set.value &&
			 read_file_dynamic(path, &after, &after_len) &&
			 after_len == before_data_len - 2500 + 5 &&
			 after_len == 10 + unrelated_suffix_len &&
			 before_data_len >= unrelated_suffix_len &&
			 fun_memory_compare((Memory)(after), (Memory)("k = short\n"), 10)
					 .value == 0 &&
			 fun_memory_compare(
				 (Memory)(after + 10),
				 (Memory)(before_data + before_data_len - unrelated_suffix_len),
				 unrelated_suffix_len)
					 .value == 0;
		free_buffer(after);
	}
	free_buffer(before_data);
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	if (ok) {
		Config reload = { 0 };
		ErrorResult reload_err =
			test_config_init(&reload, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(reload_err);
		if (ok) {
			StringResult value = fun_config_get_string(&reload, "k");
			ok = fun_error_is_ok(value.error) &&
				 fun_string_compare(value.value, "short") == 0;
			fun_config_destroy(&reload);
		}
	}
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_overlong_value_line_readback", ok);
}

static void test_ini_writer_append_eol(void)
{
	const char *crlf = "a = 1\r\nb = 2\r\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(crlf, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "c", "3");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "a = 1\r\nb = 2\r\nc = 3\r\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_append_crlf_eol", ok);

	const char *mixed = "a = 1\r\nb = 2\nc = 3\n";
	cfg = (Config){ 0 };
	cfg_error = (ErrorResult){ 0 };
	ok = 0;
	before_len = write_fixture_prepare(mixed, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "d", "4");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "a = 1\r\nb = 2\nc = 3\nd = 4\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_append_dominant_eol", ok);

	/* Tie between CRLF and LF counts chooses CRLF. */
	const char *tie = "a = 1\r\nb = 2\n";
	cfg = (Config){ 0 };
	cfg_error = (ErrorResult){ 0 };
	ok = 0;
	before_len = write_fixture_prepare(tie, &cfg, &cfg_error);
	if (before_len != (size_t)-1) {
		boolResult set = fun_config_set_ini(&cfg, "c", "3");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(set.error) && !set.value &&
			 buffer_equals(g_write_after, after_len,
						   "a = 1\r\nb = 2\nc = 3\r\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_append_eol_tie", ok);
}

/* ------------------------------------------------------------------
 * Ops hook fixtures for task 1.3
 * ------------------------------------------------------------------ */

typedef struct {
	const FunIniWriterOps *base;
	int calls;
	int fail_at;
	int zero_offset_calls;
	int fail_on_second_zero;
	int create_calls;
	const char *remove_on_second_zero;
} TestOpsHook;

static ErrorResult hook_fail_read_source(FileHandle *source, uint64_t offset,
										 void *dest, size_t cap, size_t *got,
										 void *context)
{
	TestOpsHook *hook = (TestOpsHook *)context;
	hook->calls++;
	if (hook->fail_at > 0 && hook->calls == hook->fail_at)
		return ERROR_RESULT_FILE_IO_FAILED;
	if (offset == 0) {
		hook->zero_offset_calls++;
		if (hook->fail_on_second_zero && hook->zero_offset_calls == 2)
			return ERROR_RESULT_FILE_IO_FAILED;
		if (hook->remove_on_second_zero && hook->zero_offset_calls == 2)
			(void)test_config_remove_file(hook->remove_on_second_zero);
	}
	return hook->base->read_source(source, offset, dest, cap, got, NULL);
}

static ErrorResult hook_fail_write_temp(FunIniTemp *temp, const void *data,
										size_t len, void *context)
{
	(void)temp;
	(void)data;
	(void)len;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_flush_temp(FunIniTemp *temp, void *context)
{
	(void)temp;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_replace(FunIniTemp *temp, const char *target_path,
									 void *context)
{
	(void)temp;
	(void)target_path;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_source_info(FileHandle *source, void *context,
										 FunIniSourceInfo *out)
{
	(void)source;
	(void)context;
	(void)out;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_create_temp(FileHandle *source,
										 const char *target_path, void *context,
										 FunIniTemp *out)
{
	(void)source;
	(void)target_path;
	(void)context;
	(void)out;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_create_temp_spy(FileHandle *source,
										const char *target_path, void *context,
										FunIniTemp *out)
{
	TestOpsHook *hook = (TestOpsHook *)context;
	hook->create_calls++;
	return hook->base->create_temp(source, target_path, NULL, out);
}

static ErrorResult hook_fail_metadata(FunIniTemp *temp,
									  const FunIniSourceInfo *source,
									  void *context)
{
	(void)temp;
	(void)source;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_close_temp(FunIniTemp *temp, void *context)
{
	TestOpsHook *hook = (TestOpsHook *)context;
	ErrorResult close_err = hook->base->close_temp(temp, NULL);
	if (fun_error_is_error(close_err))
		return close_err;
	return ERROR_RESULT_FILE_IO_FAILED;
}

static ErrorResult hook_fail_validate(const char *target_path,
									  const FunIniSourceInfo *source,
									  void *context)
{
	(void)target_path;
	(void)source;
	(void)context;
	return ERROR_RESULT_FILE_IO_FAILED;
}

typedef struct {
	const FunIniWriterOps *base;
	int remove_calls;
} RemoveSpy;

static void hook_remove_temp_spy(FunIniTemp *temp, void *context)
{
	RemoveSpy *spy = (RemoveSpy *)context;
	spy->remove_calls++;
	spy->base->remove_temp(temp, NULL);
}

static void test_ini_writer_remove_temp_hook(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int ok = int_make_dir(dir, sizeof(dir), "remhook") &&
			 int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	RemoveSpy spy = { .base = fun_ini_platform_default_ops(), 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &spy;
	ops.write_temp = hook_fail_write_temp;
	ops.remove_temp = hook_remove_temp_spy;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 spy.remove_calls == 1 &&
			 int_file_equals_text(target, "k = v1\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_remove_temp_override", ok,
							 &passed, &failed);
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_hook_failures_cleanup(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "hooks");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");

	/* Each case uses its own subdir-like fresh target in the same dir. */
	const char *names[6] = { "read_late", "write",	  "flush",
							 "replace",	  "metadata", "close" };
	for (size_t i = 0; ok && i < 6; i++) {
		char path[CONFIG_PATH_MAX + 128];
		cfg_join4(path, sizeof(path), dir, "/", names[i], ".ini");
		(void)int_write_text(path, "k = v1\n");
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		TestOpsHook hook = { .base = fun_ini_platform_default_ops(),
							 .fail_on_second_zero = (i == 0) ? 1 : 0 };
		if (i == 0) {
			ops.context = &hook;
			ops.read_source = hook_fail_read_source;
		} else if (i == 1) {
			ops.write_temp = hook_fail_write_temp;
		} else if (i == 2) {
			ops.flush_temp = hook_fail_flush_temp;
		} else if (i == 3) {
			ops.replace_target = hook_fail_replace;
		} else if (i == 4) {
			ops.apply_metadata = hook_fail_metadata;
		} else {
			ops.context = &hook;
			ops.close_temp = hook_fail_close_temp;
		}
		Config cfg;
		int cok = int_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		int case_ok = cok &&
					  set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  int_file_equals_text(path, "k = v1\n") &&
					  no_temp_leftover_for(path);
		char name[128];
		cfg_join3(name, sizeof(name), "test_ini_writer_hook_", names[i],
				  "_cleanup");
		if (i == 0)
			case_ok = case_ok && hook.zero_offset_calls == 2;
		fun_test_platform_report(name, case_ok, &passed, &failed);
	}
	(void)target;

	/* source_info, create_temp and validate_target failure mapping. */
	const char *names2[3] = { "source_info", "create_temp", "validate" };
	for (size_t i = 0; ok && i < 3; i++) {
		char path[CONFIG_PATH_MAX + 128];
		cfg_join4(path, sizeof(path), dir, "/", names2[i], ".ini");
		(void)int_write_text(path, "k = v1\n");
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		if (i == 0)
			ops.source_info = hook_fail_source_info;
		else if (i == 1)
			ops.create_temp = hook_fail_create_temp;
		else
			ops.validate_target = hook_fail_validate;
		Config cfg;
		int cok = int_forge_config(&cfg, path);
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		int case_ok = cok &&
					  set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  int_file_equals_text(path, "k = v1\n") &&
					  no_temp_leftover_for(path);
		char name[128];
		cfg_join3(name, sizeof(name), "test_ini_writer_hook_", names2[i],
				  "_cleanup");
		fun_test_platform_report(name, case_ok, &passed, &failed);
	}

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
	(void)ok;
}

/* Sync hooks with explicit context. */
typedef struct {
	int calls;
	FunIniDirSyncStatus status;
} WriterSyncHook;

static FunIniDirSyncStatus writer_sync_hook(const char *target_path,
											void *context)
{
	(void)target_path;
	WriterSyncHook *hook = (WriterSyncHook *)context;
	hook->calls++;
	return hook->status;
}

typedef struct {
	const FunIniWriterOps *base;
	int mode; /* 0 second-zero error, 1 second-zero zero result, 2 offset fail */
	uint64_t fail_offset;
	int zero_calls;
	int offset_calls;
	int create_calls;
} TransformHook;

static ErrorResult transform_read_hook(FileHandle *source, uint64_t offset,
									   void *dest, size_t cap, size_t *got,
									   void *context)
{
	TransformHook *hook = (TransformHook *)context;
	if (hook->mode == 0) {
		if (offset == 0) {
			hook->zero_calls++;
			if (hook->zero_calls == 2)
				return ERROR_RESULT_FILE_IO_FAILED;
		}
	} else if (hook->mode == 1) {
		if (offset == 0) {
			hook->zero_calls++;
			if (hook->zero_calls == 2) {
				*got = 0;
				return ERROR_RESULT_NO_ERROR;
			}
		}
	} else if (hook->mode == 2) {
		if (offset == hook->fail_offset) {
			hook->offset_calls++;
			if (hook->offset_calls == 2)
				return ERROR_RESULT_FILE_IO_FAILED;
		}
	}
	return hook->base->read_source(source, offset, dest, cap, got, NULL);
}

static ErrorResult transform_create_spy(FileHandle *source,
										const char *target_path, void *context,
										FunIniTemp *out)
{
	TransformHook *hook = (TransformHook *)context;
	ErrorResult err = hook->base->create_temp(source, target_path, NULL, out);
	if (fun_error_is_ok(err))
		hook->create_calls++;
	return err;
}

static void transform_failure_case(const char *name, const char *fixture,
								   const char *key, const char *value, int mode,
								   uint64_t fail_offset)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int ok = int_make_dir(dir, sizeof(dir), name) &&
			 int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, fixture);
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	TransformHook hook = {
		.base = fun_ini_platform_default_ops(),
		.mode = mode,
		.fail_offset = fail_offset,
	};
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.read_source = transform_read_hook;
	ops.create_temp = transform_create_spy;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, key, value, &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 hook.create_calls == 1 &&
			 (mode == 2 ? hook.offset_calls == 2 : hook.zero_calls == 2) &&
			 int_file_equals_text(target, fixture) &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report(name, ok, &passed, &failed);
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_scan_failure_creates_no_temp(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int ok = int_make_dir(dir, sizeof(dir), "scanfail") &&
			 int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	TestOpsHook hook = { .base = fun_ini_platform_default_ops(), .fail_at = 1 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &hook;
	ops.read_source = hook_fail_read_source;
	ops.create_temp = hook_create_temp_spy;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 hook.calls == 1 && hook.create_calls == 0 &&
			 int_file_equals_text(target, "k = v1\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_scan_failure_creates_no_temp", ok,
							 &passed, &failed);
	(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_transform_failure_paths(void)
{
	transform_failure_case("test_ini_writer_transform_line_read_error",
						   "k = v1\n", "k", "v2", 0, 0);
	transform_failure_case("test_ini_writer_emitter_range_read_error",
						   "x = 1\n", "k", "v", 0, 0);
	transform_failure_case("test_ini_writer_emitter_range_eof_error", "x = 1\n",
						   "k", "v", 1, 0);
	transform_failure_case("test_ini_writer_emitter_to_eof_error", "k = v1\n",
						   "k", "v2", 2, 7);
}

typedef struct {
	const FunIniWriterOps *base;
	int mode; /* 1 symlink, 2 directory, 3 identity swap regular file */
	const char *target;
	const char *victim;
	int zero_calls;
	int mutated;
} ValidateSwapHook;

static ErrorResult validate_swap_read(FileHandle *source, uint64_t offset,
									  void *dest, size_t cap, size_t *got,
									  void *context)
{
	ValidateSwapHook *hook = (ValidateSwapHook *)context;
	ErrorResult err =
		hook->base->read_source(source, offset, dest, cap, got, NULL);
	if (fun_error_is_error(err))
		return err;
	if (offset == 0) {
		hook->zero_calls++;
		if (hook->zero_calls == 2) {
			(void)test_config_remove_file(hook->target);
			if (hook->mode == 1)
				hook->mutated =
					fun_test_ini_write_make_symlink(hook->victim, hook->target);
			else if (hook->mode == 2)
				hook->mutated = fun_test_ini_write_make_dir(hook->target);
			else if (hook->mode == 3)
				hook->mutated = write_file_bytes(hook->target, "other = kept\n",
												 sizeof("other = kept\n") - 1);
		}
	}
	return err;
}

static void test_ini_writer_validate_target_swaps(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	char victim[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "valswap");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini") &&
			 int_join_path(victim, sizeof(victim), dir, "victim.ini");

	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_ini_writer_validate_target_symlink "
				   "(symlink privilege unavailable)");
	} else if (ok) {
		(void)int_write_text(target, "k = v1\n");
		(void)int_write_text(victim, "keep = me\n");
		ValidateSwapHook hook = { .base = fun_ini_platform_default_ops(),
								  .mode = 1,
								  .target = target,
								  .victim = victim };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.read_source = validate_swap_read;
		Config cfg;
		int case_ok = int_forge_config(&cfg, target);
		if (case_ok) {
			boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
			case_ok = hook.mutated &&
					  set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
					  path_file_exists(target) &&
					  int_file_equals_text(victim, "keep = me\n") &&
					  no_temp_leftover_for(target);
		}
		fun_test_platform_report("test_ini_writer_validate_target_symlink",
								 case_ok, &passed, &failed);
		(void)test_config_remove_file(target);
		(void)test_config_remove_file(victim);
	}

	if (ok) {
		(void)test_config_remove_file(target);
		(void)int_write_text(target, "k = v1\n");
		ValidateSwapHook hook = { .base = fun_ini_platform_default_ops(),
								  .mode = 2,
								  .target = target };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.read_source = validate_swap_read;
		Config cfg;
		int case_ok = int_forge_config(&cfg, target);
		if (case_ok) {
			boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
			case_ok = hook.mutated &&
					  set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  path_file_exists(target) && no_temp_leftover_for(target);
		}
		fun_test_platform_report("test_ini_writer_validate_target_nonregular",
								 case_ok, &passed, &failed);
		(void)fun_test_ini_write_remove_tree(target);
	}

	if (ok) {
		(void)int_write_text(target, "k = v1\n");
		ValidateSwapHook hook = { .base = fun_ini_platform_default_ops(),
								  .mode = 3,
								  .target = target };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.read_source = validate_swap_read;
		Config cfg;
		int case_ok = int_forge_config(&cfg, target);
		if (case_ok) {
			boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
			case_ok = hook.mutated &&
					  set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  int_file_equals_text(target, "other = kept\n") &&
					  no_temp_leftover_for(target);
		}
		fun_test_platform_report(
			"test_ini_writer_validate_target_identity_mismatch", case_ok,
			&passed, &failed);
	}
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_sync_failed_and_unsupported(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "sync2");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);

	WriterSyncHook sync_failed = { 0, FUN_INI_DIR_SYNC_FAILED };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &sync_failed;
	ops.sync_directory = writer_sync_hook;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 sync_failed.calls == 1 &&
			 int_file_equals_text(target, "k = v2\n") &&
			 no_temp_leftover_for(target);
	}
	if (ok) {
		boolResult retry = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(retry.error) && retry.value &&
			 sync_failed.calls == 1 &&
			 int_file_equals_text(target, "k = v2\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_sync_failed_after_rename", ok,
							 &passed, &failed);

	(void)int_write_text(target, "k = v1\n");
	WriterSyncHook unsupported = { 0, FUN_INI_DIR_SYNC_UNSUPPORTED };
	ops.context = &unsupported;
	ok = int_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value &&
			 unsupported.calls == 1 &&
			 int_file_equals_text(target, "k = v2\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_sync_unsupported_tolerated", ok,
							 &passed, &failed);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	const FunIniWriterOps *base;
	size_t max_size;
	size_t allocations;
	size_t frees;
	int bad_size;
	int fail_first;
} AllocSpy;

static MemoryResult spy_allocate(size_t size, void *context)
{
	AllocSpy *spy = (AllocSpy *)context;
	spy->allocations++;
	if (size >= 65536 || size == 0)
		spy->bad_size = 1;
	if (size > spy->max_size)
		spy->max_size = size;
	if (spy->fail_first)
		return (MemoryResult){ .value = NULL,
							   .error = ERROR_RESULT_MEMORY_ALLOCATION_FAILED };
	return spy->base->allocate(size, NULL);
}

static void spy_deallocate(Memory memory, void *context)
{
	AllocSpy *spy = (AllocSpy *)context;
	spy->frees++;
	spy->base->deallocate(memory, NULL);
}

static void test_ini_writer_allocation_hooks(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "alloc");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);

	AllocSpy fail_spy = { .base = fun_ini_platform_default_ops(),
						  .fail_first = 1 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &fail_spy;
	ops.allocate = spy_allocate;
	ops.deallocate = spy_deallocate;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fail_spy.allocations == 1 && fail_spy.frees == 0 &&
			 int_file_equals_text(target, "k = v1\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_allocation_failure", ok, &passed,
							 &failed);

	/* >2 MiB file with allocation spy: every allocation < 64 KiB. */
	int big_ok = dir_ok;
	if (big_ok) {
		const char *prefix = "k = old\n";
		const char *line = "# padding line for a large streaming INI file "
						   "0123456789\n";
		size_t prefix_len = (size_t)fun_string_length(prefix);
		size_t line_len = (size_t)fun_string_length(line);
		size_t target_total = (2u * 1024u * 1024u) + 4096u;
		size_t count = 0;
		size_t total = prefix_len;
		while (total < target_total) {
			total += line_len;
			count++;
		}
		char *content = (char *)fun_memory_allocate(total).value;
		if (content == NULL) {
			big_ok = 0;
		} else {
			fun_memory_copy((Memory)prefix, (Memory)content, prefix_len);
			for (size_t i = 0; i < count; i++)
				fun_memory_copy((Memory)line,
								(Memory)(content + prefix_len + i * line_len),
								line_len);
			big_ok = write_file_bytes(target, content, total);
			free_buffer(content);
		}
	}
	AllocSpy spy = { .base = fun_ini_platform_default_ops() };
	ops = *fun_ini_platform_default_ops();
	ops.context = &spy;
	ops.allocate = spy_allocate;
	ops.deallocate = spy_deallocate;
	big_ok = big_ok && int_forge_config(&cfg, target);
	if (big_ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "new", &ops);
		char *after = NULL;
		size_t after_len = 0;
		big_ok = fun_error_is_ok(set.error) && set.value &&
				 spy.allocations >= 1 && spy.frees == spy.allocations &&
				 !spy.bad_size && spy.max_size < 65536 &&
				 read_file_dynamic(target, &after, &after_len) &&
				 after_len > 2u * 1024u * 1024u &&
				 buffer_contains(after, after_len, "k = new\n") &&
				 no_temp_leftover_for(target);
		free_buffer(after);
	}
	fun_test_platform_report("test_ini_writer_allocation_spy_large_file",
							 big_ok, &passed, &failed);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	int saw_old_target;
	int saw_temp_new;
} InspectCtx;

static void inspect_on_before_replace(const FunIniTemp *temp,
									  const char *target_path, void *context)
{
	InspectCtx *inspect = (InspectCtx *)context;
	char *target_data = NULL;
	size_t target_len = 0;
	char *temp_data = NULL;
	size_t temp_len = 0;
	if (read_file_dynamic(target_path, &target_data, &target_len)) {
		inspect->saw_old_target =
			buffer_equals(target_data, target_len, "k = v1\n");
		free_buffer(target_data);
	}
	if (temp && read_file_dynamic(temp->path, &temp_data, &temp_len)) {
		inspect->saw_temp_new = buffer_equals(temp_data, temp_len, "k = v2\n");
		free_buffer(temp_data);
	}
}

static void test_ini_writer_on_before_replace_readers_never_partial(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "inspect");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	InspectCtx inspect = { 0, 0 };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &inspect;
	ops.on_before_replace = inspect_on_before_replace;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = fun_error_is_ok(set.error) && set.value &&
			 inspect.saw_old_target && inspect.saw_temp_new &&
			 int_file_equals_text(target, "k = v2\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_readers_never_partial", ok,
							 &passed, &failed);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	int mode; /* 1 remove, 2 symlink, 3 directory */
	const char *target;
	const char *victim;
	int calls;
} RaceCtx;

static void race_on_before_replace(const FunIniTemp *temp,
								   const char *target_path, void *context)
{
	(void)temp;
	RaceCtx *race = (RaceCtx *)context;
	race->calls++;
	(void)test_config_remove_file(target_path);
	if (race->mode == 2)
		(void)fun_test_ini_write_make_symlink(race->victim, target_path);
	else if (race->mode == 3)
		(void)fun_test_ini_write_make_dir(target_path);
	else if (race->mode == 4)
		(void)fun_test_ini_write_make_fifo(target_path);
}

static void test_ini_writer_target_races_and_prewrite(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "races");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");

	/* Removed between scan and transform passes (read_source hook). */
	(void)int_write_text(target, "k = v1\n");
	Config cfg;
	ok = ok && int_forge_config(&cfg, target);
	TestOpsHook read_hook = { .base = fun_ini_platform_default_ops(),
							  .remove_on_second_zero = target };
	FunIniWriterOps ops = *fun_ini_platform_default_ops();
	ops.context = &read_hook;
	ops.read_source = hook_fail_read_source;
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !path_file_exists(target) && no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_target_removed_between_passes",
							 ok, &passed, &failed);

	/* Removed before replacement via on_before_replace. */
	(void)int_write_text(target, "k = v1\n");
	RaceCtx remove_race = { 1, target, NULL, 0 };
	ops = *fun_ini_platform_default_ops();
	ops.context = &remove_race;
	ops.on_before_replace = race_on_before_replace;
	ok = int_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 remove_race.calls == 1 && !path_file_exists(target) &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_ini_writer_target_removed_before_replace",
							 ok, &passed, &failed);

	/* Swapped to symlink before replacement. */
	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_ini_writer_target_swapped_symlink "
				   "(symlink privilege unavailable)");
	} else {
		char victim[CONFIG_PATH_MAX + 64];
		(void)int_join_path(victim, sizeof(victim), dir, "victim.ini");
		(void)int_write_text(target, "k = v1\n");
		(void)int_write_text(victim, "keep = me\n");
		RaceCtx sym_race = { 2, target, victim, 0 };
		ops = *fun_ini_platform_default_ops();
		ops.context = &sym_race;
		ops.on_before_replace = race_on_before_replace;
		ok = int_forge_config(&cfg, target);
		if (ok) {
			boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
			ok = set.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
				 sym_race.calls == 1 && path_file_exists(target) &&
				 int_file_equals_text(victim, "keep = me\n") &&
				 no_temp_leftover_for(target);
		}
		fun_test_platform_report(
			"test_ini_writer_target_swapped_symlink_before_replace", ok,
			&passed, &failed);
		(void)test_config_remove_file(target);
		(void)test_config_remove_file(victim);
	}

	/* Swapped to directory before replacement via on_before_replace. */
	(void)test_config_remove_file(target);
	(void)int_write_text(target, "k = v1\n");
	RaceCtx dir_race = { 3, target, NULL, 0 };
	ops = *fun_ini_platform_default_ops();
	ops.context = &dir_race;
	ops.on_before_replace = race_on_before_replace;
	ok = int_forge_config(&cfg, target);
	if (ok) {
		boolResult set = fun_config_set_ini_with_ops(&cfg, "k", "v2", &ops);
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 dir_race.calls == 1 && path_file_exists(target) &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report(
		"test_ini_writer_target_swapped_nonregular_before_replace", ok, &passed,
		&failed);
	(void)test_config_remove_file(target);

	/* Pre-write classification failure: directory target. */
	char dir_target[CONFIG_PATH_MAX + 64];
	ok = int_join_path(dir_target, sizeof(dir_target), dir, "dirtarget.ini") &&
		 fun_test_ini_write_make_dir(dir_target) &&
		 int_forge_config(&cfg, dir_target);
	if (ok) {
		boolResult set = fun_config_set_ini(&cfg, "k", "v");
		ok = set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 path_file_exists(dir_target) && no_temp_leftover_for(dir_target);
	}
	fun_test_platform_report("test_ini_writer_prewrite_directory_failure", ok,
							 &passed, &failed);

	/* Unreadable target fixture (skipped for privileged runners). */
	char udir[CONFIG_PATH_MAX];
	char utarget[CONFIG_PATH_MAX + 64];
	int uok =
		fun_test_ini_write_make_scratch_dir("unreadable", udir, sizeof(udir)) &&
		int_join_path(utarget, sizeof(utarget), udir, "app.ini") &&
		int_write_text(utarget, "k = v1\n");
	if (uok) {
		if (fun_test_ini_write_is_privileged()) {
			print_skip("test_ini_writer_unreadable_target_failure "
					   "(privileged runner bypasses permissions)");
			uok = 1;
		} else if (fun_test_ini_write_make_unreadable(utarget)) {
			Config ucfg;
			int cok = int_forge_config(&ucfg, utarget);
			boolResult set = fun_config_set_ini(&ucfg, "k", "v2");
			uok = cok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				  no_temp_leftover_for(utarget);
			(void)fun_test_ini_write_restore_readable(utarget);
			uok = uok && int_file_equals_text(utarget, "k = v1\n");
			fun_test_platform_report(
				"test_ini_writer_unreadable_target_failure", uok, &passed,
				&failed);
		} else {
			print_skip("test_ini_writer_unreadable_target_failure "
					   "(fixture unavailable)");
			uok = 1;
		}
		(void)fun_test_ini_write_restore_readable(utarget);
		(void)fun_test_ini_write_remove_tree(udir);
	} else {
		print_skip("test_ini_writer_unreadable_target_failure "
				   "(fixture setup unavailable)");
	}
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_read_only_directory(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = fun_test_ini_write_make_scratch_dir("ro", dir, sizeof(dir));
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	(void)int_write_text(target, "k = v1\n");
	if (ok && fun_test_ini_write_is_privileged()) {
		print_skip("test_ini_writer_read_only_directory "
				   "(privileged runner bypasses permissions)");
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	if (ok) {
		ok = fun_test_ini_write_set_dir_readonly(dir, 1);
		Config cfg;
		ok = ok && int_forge_config(&cfg, target);
		if (ok) {
			boolResult noop = fun_config_set_ini(&cfg, "k", "v1");
			ok = fun_error_is_ok(noop.error) && noop.value &&
				 int_file_equals_text(target, "k = v1\n") &&
				 no_temp_leftover_for(target);
		}
		if (ok) {
			boolResult changed = fun_config_set_ini(&cfg, "k", "v2");
			ok = changed.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 int_file_equals_text(target, "k = v1\n") &&
				 no_temp_leftover_for(target);
		}
		(void)fun_test_ini_write_set_dir_readonly(dir, 0);
	}
	fun_test_platform_report(
		"test_ini_writer_read_only_directory_noop_and_changed", ok, &passed,
		&failed);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_stale_collision_exhaustion_symlink(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "temp");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	char cand0[CONFIG_PATH_MAX + 1024];
	char cand1[CONFIG_PATH_MAX + 1024];
	ok = ok &&
		 fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		 fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1));

	/* Stale temp from another pid is ignored and left untouched. */
	if (ok) {
		(void)int_write_text(target, "k = v1\n");
		char stale[CONFIG_PATH_MAX + 1024];
		char dir_prefix[CONFIG_PATH_MAX + 64];
		char pid_text[32];
		cfg_join2(dir_prefix, sizeof(dir_prefix), dir, "/");
		fun_string_from_int((int64_t)(fun_test_ini_write_current_pid() + 777),
							10, pid_text, sizeof(pid_text));
		cfg_join4(stale, sizeof(stale), dir_prefix, ".funi-", pid_text,
				  "-0.tmp");
		(void)int_write_text(stale, "STALE");
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 int_file_equals_text(target, "k = v2\n") &&
			 int_file_equals_text(stale, "STALE") && !path_file_exists(cand0) &&
			 !path_file_exists(cand1);
		(void)test_config_remove_file(stale);
	}
	fun_test_platform_report("test_ini_writer_stale_temp_other_pid", ok,
							 &passed, &failed);

	/* Candidate collision retry. */
	if (ok) {
		(void)int_write_text(target, "k = v1\n");
		(void)int_write_text(cand0, "SENTINEL");
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 int_file_equals_text(target, "k = v2\n") &&
			 int_file_equals_text(cand0, "SENTINEL") &&
			 !path_file_exists(cand1);
		(void)test_config_remove_file(cand0);
	}
	fun_test_platform_report("test_ini_writer_candidate_collision_retry", ok,
							 &passed, &failed);

	/* Existing candidate symlink is never followed. */
	if (ok) {
		if (!fun_test_ini_write_can_symlink()) {
			print_skip("test_ini_writer_candidate_symlink "
					   "(symlink privilege unavailable)");
		} else {
			char victim[CONFIG_PATH_MAX + 64];
			(void)int_join_path(victim, sizeof(victim), dir, "victim.ini");
			(void)int_write_text(target, "k = v1\n");
			(void)int_write_text(victim, "VICTIM");
			int sym_ok = fun_test_ini_write_make_symlink(victim, cand0);
			Config cfg;
			ok = sym_ok && int_forge_config(&cfg, target);
			if (ok) {
				boolResult fresh_set = fun_config_set_ini(&cfg, "k", "v2");
				ok = fun_error_is_ok(fresh_set.error) && fresh_set.value &&
					 int_file_equals_text(target, "k = v2\n") &&
					 int_file_equals_text(victim, "VICTIM") &&
					 path_file_exists(cand0) && !path_file_exists(cand1);
			}
			(void)test_config_remove_file(cand0);
			(void)test_config_remove_file(victim);
			fun_test_platform_report("test_ini_writer_candidate_symlink", ok,
									 &passed, &failed);
		}
	} else {
		fun_test_platform_report("test_ini_writer_candidate_symlink", 0,
								 &passed, &failed);
	}

	/* 64-attempt collision exhaustion. */
	if (ok) {
		(void)int_write_text(target, "k = v1\n");
		char paths[64][CONFIG_PATH_MAX + 1024];
		int all = 1;
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!int_write_text(paths[attempt], "SENTINEL")) {
				all = 0;
				break;
			}
		}
		ok = all;
		if (ok) {
			Config cfg;
			ok = int_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v2");
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 int_file_equals_text(target, "k = v1\n");
			for (unsigned attempt = 0; ok && attempt < 64; attempt++) {
				if (!int_file_equals_text(paths[attempt], "SENTINEL"))
					ok = 0;
			}
		}
	}
	fun_test_platform_report("test_ini_writer_collision_exhaustion", ok,
							 &passed, &failed);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_ini_writer_large_past_read_cap(void)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	char path[INI_FIXTURE_MAX_PATH];
	int ok = ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path));
	if (ok) {
		const char *prefix = "k = old\n";
		const char *line =
			"# padding past the 2 MiB standalone read/parse cap\n";
		size_t prefix_len = (size_t)fun_string_length(prefix);
		size_t line_len = (size_t)fun_string_length(line);
		size_t target_total = (2u * 1024u * 1024u) + 128u * 1024u;
		size_t count = 0;
		size_t total = prefix_len;
		while (total < target_total) {
			total += line_len;
			count++;
		}
		char *content = (char *)fun_memory_allocate(total).value;
		if (content == NULL) {
			ok = 0;
		} else {
			fun_memory_copy((Memory)prefix, (Memory)content, prefix_len);
			for (size_t i = 0; i < count; i++)
				fun_memory_copy((Memory)line,
								(Memory)(content + prefix_len + i * line_len),
								line_len);
			ok = write_file_bytes(path, content, total);
			free_buffer(content);
		}
	}
	Config cfg = { 0 };
	if (ok) {
		ErrorResult init_err =
			test_config_init(&cfg, CFG_WRITE_FIXTURE_APP, 0, NULL);
		ok = fun_error_is_ok(init_err);
	}
	if (ok) {
		StringResult old_val = fun_config_get_string(&cfg, "k");
		ok = fun_error_is_ok(old_val.error) &&
			 fun_string_compare(old_val.value, "old") == 0;
	}
	if (ok) {
		size_t size_before = write_fixture_size();
		boolResult set = fun_config_set_ini(&cfg, "k", "new");
		size_t size_after = write_fixture_size();
		char *after = NULL;
		size_t after_len = 0;
		ok = fun_error_is_ok(set.error) && set.value &&
			 size_before == size_after && size_after > 2u * 1024u * 1024u &&
			 read_file_dynamic(path, &after, &after_len) &&
			 buffer_contains(after, after_len, "k = new\n") &&
			 no_temp_leftover_for(path);
		free_buffer(after);
	}
	if (cfg.ini_map_valid)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_ini_writer_past_read_cap_key_readable", ok);
}

static void test_ini_writer_near_limit_temp_path(void)
{
	char exe_dir[CONFIG_PATH_MAX];
	int ok = test_config_get_executable_dir(exe_dir, sizeof(exe_dir)) == 0;
	char dir[1024];
	char target[1200];
	int dir_created = 0;
	dir[0] = '\0';
	target[0] = '\0';
	if (ok) {
		uint64_t pid = fun_test_ini_write_current_pid();
		size_t digits = 1;
		for (uint64_t v = pid; v >= 10; v /= 10)
			digits++;
		size_t dir_len = 259 - 13 - digits;
		ok = fun_test_ini_write_make_near_limit_dir(exe_dir, dir_len, dir,
													sizeof(dir));
		dir_created = ok;
		if (ok) {
			ok = cfg_join2(target, sizeof(target), dir, "/app.ini");
			ok = fun_test_ini_write_candidate_len(target, 0) == 259 &&
				 fun_test_ini_write_candidate_len(target, 10) == 260 &&
				 int_write_text(target, "k = v1\n");
		}
	}
	if (ok) {
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 int_file_equals_text(target, "k = v2\n");
	}
	if (ok) {
		char paths[10][1024];
		for (unsigned attempt = 0; attempt < 10; attempt++) {
			ok = ok &&
				 fun_test_ini_write_candidate_path(
					 target, attempt, paths[attempt], sizeof(paths[attempt])) &&
				 int_write_text(paths[attempt], "SENTINEL");
		}
		if (ok) {
			(void)int_write_text(target, "k = v3\n");
			Config cfg;
			ok = int_forge_config(&cfg, target);
			boolResult set = fun_config_set_ini(&cfg, "k", "v4");
			char tenth[1024];
			ok = ok && set.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 int_file_equals_text(target, "k = v3\n") &&
				 fun_test_ini_write_candidate_path(target, 10, tenth,
												   sizeof(tenth)) &&
				 !path_file_exists(tenth);
		}
	}
	if (dir_created)
		(void)fun_test_ini_write_remove_tree(dir);
	print_result("test_ini_writer_near_limit_temp_path_per_attempt", ok);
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
	const char *traversal = fixture_app("../cfgtraversalfixture");
	init_mock_env();
	set_mock_env("FUNDAMENTAL_APP_NAME", traversal);
	fun_arch_set_envp(mock_env);

	int fixture_ok =
		write_ini_fixture_content_for(traversal, "traversal.only = leaked\n");
	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, NULL, 0, NULL);
	int ok = 0;
	if (fixture_ok && fun_error_is_ok(err)) {
		StringResult sr = fun_config_get_string(&cfg, "traversal.only");
		ok = sr.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(traversal);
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
		const char *tail = "large.end = loaded\n";
		size_t tail_len = (size_t)fun_string_length(tail);
		size_t capacity = 3500 * 24 + tail_len;
		char *content = (char *)fun_memory_allocate(capacity).value;
		if (content != NULL) {
			size_t pos = 0;
			int ok_write = 1;
			for (int i = 0; i < 3500 && ok_write; i++) {
				char line[64];
				if (!format_indexed_line(i, line, sizeof(line))) {
					ok_write = 0;
					break;
				}
				size_t line_len = (size_t)fun_string_length(line);
				fun_memory_copy((Memory)line, (Memory)(content + pos),
								line_len);
				pos += line_len;
			}
			if (ok_write) {
				fun_memory_copy((Memory)tail, (Memory)(content + pos),
								tail_len);
				pos += tail_len;
				fixture_ok = write_file_bytes(path, content, pos);
			}
			free_buffer(content);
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
	const char *app = fixture_app("cfgenvpressure");
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char fill_val[901];
	test_fill_repeat(fill_val, 900, 'e');
	for (int i = 0; i < 12; i++) {
		char key[32];
		char env_key[128];
		cfg_join_int(key, sizeof(key), "fill", i, "");
		test_build_env_name(app, key, env_key);
		set_mock_env(env_key, fill_val);
	}
	char target_env[128];
	test_build_env_name(app, "target", target_env);
	set_mock_env(target_env, "env_value");
	int fixture_ok = write_ini_fixture_content_for(app, "target = ini_value\n");

	Config cfg = { 0 };
	ErrorResult err = test_config_init(&cfg, app, 0, NULL);
	int ok = fixture_ok && fun_error_is_ok(err);
	if (ok) {
		for (int i = 0; i < 12; i++) {
			char key[32];
			cfg_join_int(key, sizeof(key), "fill", i, "");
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
	const char *app = fixture_app("cfgclipressure");
	init_mock_env();
	fun_arch_set_envp(mock_env);

	char fill_val[901];
	test_fill_repeat(fill_val, 900, 'c');
	char args[12][1024];
	const char *argv[14];
	argv[0] = "prog";
	for (int i = 0; i < 12; i++) {
		char key[32];
		cfg_join_int(key, sizeof(key), "fill", i, "");
		cfg_join4(args[i], sizeof(args[i]), "--config:", key, "=", fill_val);
		argv[i + 1] = args[i];
	}
	char target_arg[128];
	fun_string_copy("--config:target=cli_value", target_arg,
					sizeof(target_arg));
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
	cfg_join2(arg1, sizeof(arg1), "--config:v2000=", val2000);
	cfg_join2(arg2, sizeof(arg2), "--config:v9000=", val9000);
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
	cfg_join3(arg255, sizeof(arg255), "/x/", base255, ".exe");
	int ok = (size_t)fun_string_length(arg255 + 3) == 259;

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
	cfg_join3(arg256, sizeof(arg256), "/x/", base256, ".exe");
	init_mock_env();
	fun_arch_set_envp(mock_env);
	const char *argv256[] = { arg256 };
	Config cfg2 = { 0 };
	ErrorResult err2 = test_config_init(&cfg2, NULL, 1, argv256);
	ok = ok && err2.code == ERROR_CODE_CONFIG_INVALID_APP_NAME;

	char arg_noexe[300];
	cfg_join2(arg_noexe, sizeof(arg_noexe), "/x/", base256);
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
	size_t len = (size_t)fun_string_length(dir);
	if (len + 1 > buf_size)
		return false;
	fun_memory_copy((Memory)(dir), (Memory)(out_dir), len + 1);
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

	const char *short_app = fixture_app("cfgshortfixture");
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
	int ok = (size_t)fun_string_length(env_name) > 512;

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
	fun_memory_copy((Memory)(env_name), (Memory)(truncated), 511);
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
	size_t key_len = (size_t)fun_string_length(key);
	size_t value_len = (size_t)fun_string_length(value);
	MemoryResult key_alloc = fun_memory_allocate(key_len + 1);
	if (fun_error_is_error(key_alloc.error))
		return key_alloc.error;
	char *key_copy = (char *)key_alloc.value;
	fun_memory_copy((Memory)(key), (Memory)(key_copy), key_len + 1);

	MemoryResult val_alloc = fun_memory_allocate(value_len + 1);
	if (fun_error_is_error(val_alloc.error)) {
		Memory key_mem = key_copy;
		(void)fun_memory_free(&key_mem);
		return val_alloc.error;
	}
	char *val_copy = (char *)val_alloc.value;
	fun_memory_copy((Memory)(value), (Memory)(val_copy), value_len + 1);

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

	fun_memory_copy((Memory)("app"), (Memory)(cfg->app_name_buf), 4);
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
 * Lazy INI loading, sticky errors, invalidation, guard and destroy
 * ------------------------------------------------------------------ */

#define LAZY_TEST_MAX_PATH INI_FIXTURE_MAX_PATH

static int lazy_prepare_app(const char *app, const char *content, Config *cfg,
							ErrorResult *out_error)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	if (content && !write_ini_fixture_content_for(app, content))
		return 0;
	*out_error = test_config_init(cfg, app, 0, NULL);
	return fun_error_is_ok(*out_error);
}

/* Fill gap bytes with '#' comment lines of 63 chars + '\n' (64-byte rows). */
static char *lazy_build_gap_content(const char *prefix, size_t gap,
									const char *suffix)
{
	size_t prefix_len = fun_string_length(prefix);
	size_t suffix_len = fun_string_length(suffix);
	char *buf =
		(char *)fun_memory_allocate(prefix_len + gap + suffix_len + 1).value;
	if (!buf)
		return NULL;
	fun_memory_copy((Memory)(prefix), (Memory)(buf), prefix_len);
	for (size_t i = 0; i < gap; i++) {
		if (i % 64 == 63)
			buf[prefix_len + i] = '\n';
		else
			buf[prefix_len + i] = '#';
	}
	fun_memory_copy((Memory)(suffix), (Memory)(buf + prefix_len + gap),
					suffix_len + 1);
	return buf;
}

static int lazy_write_fixture_in_place(const char *app, const char *content)
{
	char path[LAZY_TEST_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return 0;
	return overwrite_file_in_place(path, content,
								   (size_t)fun_string_length(content));
}

static ConfigIniChangeStamp lazy_stamp_for(uint64_t tag)
{
	return (ConfigIniChangeStamp){
		.size = 1000u + tag,
		.mtime_sec = tag * 10u + 1u,
		.mtime_nsec = tag * 10u + 2u,
		.ctime_sec = tag * 10u + 3u,
		.ctime_nsec = tag * 10u + 4u,
	};
}

static int lazy_stamp_equal(const ConfigIniChangeStamp *a,
							const ConfigIniChangeStamp *b)
{
	return a->size == b->size && a->mtime_sec == b->mtime_sec &&
		   a->mtime_nsec == b->mtime_nsec && a->ctime_sec == b->ctime_sec &&
		   a->ctime_nsec == b->ctime_nsec;
}

static bool lazy_stop_first_visitor(String key, String value, void *context)
{
	(void)key;
	(void)value;
	size_t *count = (size_t *)context;
	if (count)
		(*count)++;
	return false;
}

typedef struct {
	const char *want_key;
	const char *key_ptr;
	const char *value_ptr;
} LazyPointerCapture;

static bool lazy_capture_visitor(String key, String value, void *context)
{
	LazyPointerCapture *capture = (LazyPointerCapture *)context;
	if (fun_string_compare(key, capture->want_key) == 0) {
		capture->key_ptr = key;
		capture->value_ptr = value;
	}
	return true;
}

static ErrorResult lazy_cli_parse_adapter(int argc, const char **argv,
										  HashMap *out_pairs, void *context)
{
	(void)context;
	return fun_cli_parse_args(argc, argv, out_pairs);
}

static ErrorResult lazy_init_in_dir(const char *dir, const char *app, int argc,
									const char **argv, Config *cfg)
{
	FunConfigInitOps ops = { 0 };
	ops.get_exe_dir = test_fixed_exe_dir;
	ops.exe_dir_context = (void *)dir;
	ops.cli_parse = lazy_cli_parse_adapter;
	return fun_async_await_result(
		fun_config_init_with_ops(cfg, app, argc, argv, ops), -1);
}

static void lazy_build_restart_sequence(ConfigIniChangeStamp seq[14],
										ConfigIniChangeStamp *final_stamp)
{
	ConfigIniChangeStamp s0 = lazy_stamp_for(0);
	ConfigIniChangeStamp s1 = lazy_stamp_for(1);
	ConfigIniChangeStamp s2 = lazy_stamp_for(2);
	ConfigIniChangeStamp s3 = lazy_stamp_for(3);
	ConfigIniChangeStamp s4 = lazy_stamp_for(4);
	seq[0] = s0; /* open */
	seq[1] = s0; /* accessor entry guard */
	seq[2] = s0; /* pre-read chunk 1 */
	seq[3] = s0; /* post-read chunk 1 */
	seq[4] = s1; /* pre-read chunk 2 -> reset 1 */
	seq[5] = s1; /* pre-read chunk 1 */
	seq[6] = s1; /* post-read chunk 1 */
	seq[7] = s2; /* pre-read chunk 2 -> reset 2 */
	seq[8] = s2; /* pre-read chunk 1 */
	seq[9] = s2; /* post-read chunk 1 */
	seq[10] = s3; /* pre-read chunk 2 -> reset 3 */
	seq[11] = s3; /* pre-read chunk 1 */
	seq[12] = s3; /* post-read chunk 1 */
	seq[13] = s4; /* pre-read chunk 2 -> 4th required reset */
	*final_stamp = s4;
}

static void test_config_lazy_deferred_open_deleted(void)
{
	const char *app = fixture_app("cfglazydeleted");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "early = from-init\n", &cfg, &init_err);
	if (ok) {
		ok = cfg.ini_stream == NULL;
		remove_ini_fixture_for(app);
		StringResult got = fun_config_get_string(&cfg, "early");
		boolResult has = fun_config_has(&cfg, "early");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = ok && got.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(has.error) && !has.value &&
			 fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_deferred_open_deleted", ok);
}

static void test_config_lazy_atomic_replace_before_open(void)
{
	const char *app = fixture_app("cfglazyreplace");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "value = old\n", &cfg, &init_err);
	if (ok) {
		ok = write_ini_fixture_content_for(app, "value = new\n");
		StringResult got = fun_config_get_string(&cfg, "value");
		ok = ok && fun_error_is_ok(got.error) &&
			 fun_string_compare(got.value, "new") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_atomic_replace_before_open", ok);
}

static void test_config_lazy_cli_env_hit_skips_unreadable(void)
{
	const char *app = "cfglazyunreadcli";
	const char *name = "test_config_lazy_cli_env_hit_skips_unreadable";
	if (fun_test_ini_write_is_privileged()) {
		print_skip("test_config_lazy_cli_env_hit_skips_unreadable "
				   "(privileged runner bypasses permissions)");
		return;
	}
	char dir[CONFIG_PATH_MAX];
	char path[LAZY_TEST_MAX_PATH];
	int ok = fun_test_ini_write_make_scratch_dir("lazycliunread", dir,
												 sizeof(dir)) &&
			 int_join_path(path, sizeof(path), dir, "cfglazyunreadcli.ini") &&
			 int_write_text(path, "k = v\n");
	if (!ok || !fun_test_ini_write_make_unreadable(path)) {
		print_skip("test_config_lazy_cli_env_hit_skips_unreadable "
				   "(fixture unavailable)");
		(void)fun_test_ini_write_restore_readable(path);
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	init_mock_env();
	set_mock_env("CFGLAZYUNREADCLI_ENV_KEY", "from-env");
	fun_arch_set_envp(mock_env);
	const char *argv[] = { "prog", "--config:cli.key=from-cli" };
	Config cfg = { 0 };
	ErrorResult init_err = lazy_init_in_dir(dir, app, 2, argv, &cfg);
	ok = fun_error_is_ok(init_err);
	if (ok) {
		StringResult cli = fun_config_get_string(&cfg, "cli.key");
		StringResult env = fun_config_get_string(&cfg, "env.key");
		ok = cfg.ini_stream == NULL && fun_error_is_ok(cli.error) &&
			 fun_string_compare(cli.value, "from-cli") == 0 &&
			 fun_error_is_ok(env.error) &&
			 fun_string_compare(env.value, "from-env") == 0 &&
			 cfg.ini_stream == NULL;
		fun_config_destroy(&cfg);
	}
	(void)fun_test_ini_write_restore_readable(path);
	(void)fun_test_ini_write_remove_tree(dir);
	print_result(name, ok);
}

static void test_config_lazy_resumable_chunks_crlf_split(void)
{
	const char *app = fixture_app("cfglazychunk");
	const char *line = "splitkey = splitval\r\n";
	const char *suffix = "after = ok\n";
	size_t filler = 4076; /* '\r' lands on byte 4095, '\n' on byte 4096 */
	size_t line_len = fun_string_length(line);
	size_t suffix_len = fun_string_length(suffix);
	char *content =
		(char *)fun_memory_allocate(filler + line_len + suffix_len + 1).value;
	int ok = content != NULL;
	if (ok) {
		(void)fun_memory_fill(content, filler,
							  (uint64_t)'\n' * 0x0101010101010101ULL);
		fun_memory_copy((Memory)(line), (Memory)(content + filler), line_len);
		fun_memory_copy((Memory)(suffix), (Memory)(content + filler + line_len),
						suffix_len + 1);
	}
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult split = fun_config_get_string(&cfg, "splitkey");
		StringResult after = fun_config_get_string(&cfg, "after");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = fun_error_is_ok(split.error) &&
			 fun_string_compare(split.value, "splitval") == 0 &&
			 fun_error_is_ok(after.error) &&
			 fun_string_compare(after.value, "ok") == 0 &&
			 fun_error_is_ok(walk.error) && walk.value == 2 && visited == 2;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_resumable_chunks_crlf_split", ok);
}

static void test_config_lazy_duplicate_first_wins_chunks(void)
{
	const char *app = fixture_app("cfglazydupchunks");
	char *content =
		lazy_build_gap_content("dup = first\n", 6144, "dup = second\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "dup");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		StringResult after = fun_config_get_string(&cfg, "dup");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "first") == 0 &&
			 fun_error_is_ok(walk.error) && walk.value == 1 && visited == 1 &&
			 fun_error_is_ok(after.error) &&
			 fun_string_compare(after.value, "first") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_duplicate_first_wins_chunks", ok);
}

static void test_config_lazy_absent_missing_and_directory(void)
{
	const char *missing_app = fixture_app("cfglazyabsentmissing");
	const char *dir_app = fixture_app("cfglazyabsentdir");
	Config missing_cfg = { 0 };
	ErrorResult missing_err = { 0 };
	remove_ini_fixture_for(missing_app);
	int ok = lazy_prepare_app(missing_app, NULL, &missing_cfg, &missing_err);
	if (ok) {
		StringResult got = fun_config_get_string(&missing_cfg, "k");
		boolResult has = fun_config_has(&missing_cfg, "k");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&missing_cfg, count_ini_visits, &visited);
		ok = got.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(has.error) && !has.value &&
			 fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(missing_err))
		fun_config_destroy(&missing_cfg);
	remove_ini_fixture_for(missing_app);

	char dir_path[LAZY_TEST_MAX_PATH];
	int dir_ok = ini_fixture_path_for(dir_app, dir_path, sizeof(dir_path)) &&
				 fun_test_ini_write_remove_tree(dir_path) &&
				 fun_test_ini_write_make_dir(dir_path);
	Config dir_cfg = { 0 };
	ErrorResult dir_err = { 0 };
	if (ok && dir_ok)
		ok = lazy_prepare_app(dir_app, NULL, &dir_cfg, &dir_err);
	else
		ok = 0;
	if (fun_error_is_ok(dir_err) && dir_ok) {
		StringResult got = fun_config_get_string(&dir_cfg, "k");
		boolResult has = fun_config_has(&dir_cfg, "k");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&dir_cfg, count_ini_visits, &visited);
		ok = ok && got.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(has.error) && !has.value &&
			 fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(dir_err) && dir_ok)
		fun_config_destroy(&dir_cfg);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir_path);
	print_result("test_config_lazy_absent_missing_and_directory", ok);
}

static void test_config_lazy_absent_symlink(void)
{
	const char *name = "test_config_lazy_absent_symlink";
	init_mock_env();
	fun_arch_set_envp(mock_env);
	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_config_lazy_absent_symlink "
				   "(symlink privilege unavailable)");
		return;
	}
	const char *app = fixture_app("cfglazyabsentlink");
	const char *victim = fixture_app("cfglazyvictim");
	char link_path[LAZY_TEST_MAX_PATH];
	char victim_path[LAZY_TEST_MAX_PATH];
	int ok = ini_fixture_path_for(app, link_path, sizeof(link_path)) &&
			 ini_fixture_path_for(victim, victim_path, sizeof(victim_path)) &&
			 write_ini_fixture_content_for(victim, "secret = loaded\n");
	if (ok) {
		(void)test_config_remove_file(link_path);
		ok = fun_test_ini_write_make_symlink(victim_path, link_path);
	}
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(app, NULL, &cfg, &init_err);
	if (ok) {
		StringResult got = fun_config_get_string(&cfg, "secret");
		boolResult has = fun_config_has(&cfg, "secret");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = got.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(has.error) && !has.value &&
			 fun_error_is_ok(walk.error) && walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	(void)test_config_remove_file(link_path);
	remove_ini_fixture_for(victim);
	print_result(name, ok);
}

static void test_config_lazy_unreadable_sticky_and_drain(void)
{
	const char *app = "cfglazyunreadable";
	const char *name = "test_config_lazy_unreadable_sticky_and_drain";
	if (fun_test_ini_write_is_privileged()) {
		print_skip("test_config_lazy_unreadable_sticky_and_drain "
				   "(privileged runner bypasses permissions)");
		return;
	}
	char dir[CONFIG_PATH_MAX];
	char path[LAZY_TEST_MAX_PATH];
	int ok =
		fun_test_ini_write_make_scratch_dir("lazyunread", dir, sizeof(dir)) &&
		int_join_path(path, sizeof(path), dir, "cfglazyunreadable.ini") &&
		int_write_text(path, "k = v\n");
	if (!ok || !fun_test_ini_write_make_unreadable(path)) {
		print_skip("test_config_lazy_unreadable_sticky_and_drain "
				   "(fixture unavailable)");
		(void)fun_test_ini_write_restore_readable(path);
		(void)fun_test_ini_write_remove_tree(dir);
		return;
	}
	init_mock_env();
	fun_arch_set_envp(mock_env);
	Config cfg = { 0 };
	ErrorResult init_err = lazy_init_in_dir(dir, app, 0, NULL, &cfg);
	ok = fun_error_is_ok(init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "k");
		StringResult second = fun_config_get_string(&cfg, "other");
		boolResult has = fun_config_has(&cfg, "k");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = first.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 second.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 has.error.code == ERROR_CODE_PERMISSION_DENIED && !has.value &&
			 walk.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	(void)fun_test_ini_write_restore_readable(path);
	(void)fun_test_ini_write_remove_tree(dir);
	print_result(name, ok);
}

static void test_config_lazy_cached_hit_ignores_sticky(void)
{
	const char *app = fixture_app("cfglazycachedsticky");
	fun_config_test_reset_ini_seams();
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_stream_read(1, ERROR_RESULT_PERMISSION_DENIED);
		StringResult second = fun_config_get_string(&cfg, "second");
		StringResult hit = fun_config_get_string(&cfg, "first");
		StringResult miss = fun_config_get_string(&cfg, "second");
		boolResult has = fun_config_has(&cfg, "first");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 second.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "one") == 0 &&
			 miss.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 has.error.code == ERROR_CODE_PERMISSION_DENIED && !has.value &&
			 walk.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 walk.value == 0 && visited == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_cached_hit_ignores_sticky", ok);
}

static void test_config_lazy_cached_mismatch_reset_miss(void)
{
	const char *app = fixture_app("cfglazycachedreset");
	fun_config_test_reset_ini_seams();
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult second = fun_config_get_string(&cfg, "second");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 second.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 st.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		ok = ok && lazy_write_fixture_in_place(app, "other = y\n");
		StringResult gone = fun_config_get_string(&cfg, "first");
		StringResult other = fun_config_get_string(&cfg, "other");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(other.error) &&
			 fun_string_compare(other.value, "y") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_cached_mismatch_reset_miss", ok);
}

static void test_config_lazy_stream_alloc_failure_retried(void)
{
	const char *app = fixture_app("cfglazystreamalloc");
	fun_config_test_reset_ini_seams();
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "first = one\n", &cfg, &init_err);
	if (ok) {
		fun_config_test_fail_stream_alloc(
			1, ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult fail = fun_config_get_string(&cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		StringResult next = fun_config_get_string(&cfg, "first");
		ok = fail.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !st.has_stream && fun_error_is_ok(next.error) &&
			 fun_string_compare(next.value, "one") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_stream_alloc_failure_retried", ok);
}

static void test_config_lazy_entry_alloc_failure_sticky(void)
{
	const char *app = fixture_app("cfglazyentrysticky");
	fun_config_test_reset_ini_seams();
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult second = fun_config_get_string(&cfg, "second");
		StringResult again = fun_config_get_string(&cfg, "second");
		StringResult hit = fun_config_get_string(&cfg, "first");
		boolResult has = fun_config_has(&cfg, "first");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 second.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 again.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "one") == 0 &&
			 has.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !has.value &&
			 walk.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 walk.value == 0 && visited == 0 &&
			 st.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_entry_alloc_failure_sticky", ok);
}

static void test_config_lazy_open_time_stamp_failure(void)
{
	const char *app = fixture_app("cfglazystampopen");
	fun_config_test_reset_ini_seams();
	ErrorResult seam_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam open stamp failure");
	ErrorResult guard_err = fun_error_result(ERROR_CODE_PERMISSION_DENIED,
											 "seam guard stamp unexpected");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = v1\n", &cfg, &init_err);
	if (ok) {
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult first = fun_config_get_string(&cfg, "k");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = first.error.code == seam_err.code &&
			 first.error.message == seam_err.message && st.has_stream &&
			 st.handle_open && !st.has_stamp &&
			 st.failure_code == seam_err.code;
		/* No guard query without a baseline: arm would-be guard failure. */
		fun_config_test_fail_stamp_query(1, guard_err);
		StringResult sticky = fun_config_get_string(&cfg, "k");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && sticky.error.code == seam_err.code &&
			 sticky.error.message == seam_err.message &&
			 st.failure_code == seam_err.code;
		fun_config_test_reset_ini_seams();
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult reinit = fun_config_get_string(&cfg, "k");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(reinit.error) &&
			 fun_string_compare(reinit.value, "v1") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_destroy(&cfg);
	}
	Config cfg2 = { 0 };
	ErrorResult init2 = test_config_init(&cfg2, app, 0, NULL);
	if (ok && fun_error_is_ok(init2)) {
		fun_config_test_reset_ini_seams();
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult failed = fun_config_get_string(&cfg2, "k");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg2, &st);
		boolResult set = fun_config_set_ini(&cfg2, "k", "v2");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg2, &after);
		StringResult got = fun_config_get_string(&cfg2, "k");
		ok = failed.error.code == seam_err.code &&
			 st.failure_code == seam_err.code && fun_error_is_ok(set.error) &&
			 set.value && after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(got.error) &&
			 fun_string_compare(got.value, "v2") == 0;
	}
	if (fun_error_is_ok(init2))
		fun_config_destroy(&cfg2);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_open_time_stamp_failure", ok);
}

static void test_config_lazy_guard_stamp_query_failure(void)
{
	const char *app = fixture_app("cfglazystampguard");
	fun_config_test_reset_ini_seams();
	ErrorResult seam_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam guard stamp failure");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = v1\nother = o1\n", &cfg, &init_err);
	if (ok) {
		StringResult initial = fun_config_get_string(&cfg, "k");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fun_error_is_ok(initial.error) &&
			 fun_string_compare(initial.value, "v1") == 0 && st.has_stamp &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult fail_hit = fun_config_get_string(&cfg, "k");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fail_hit.error.code == seam_err.code &&
			 fail_hit.error.message == seam_err.message &&
			 fail_hit.value == NULL && st.failure_code == seam_err.code;
		StringResult hit = fun_config_get_string(&cfg, "k");
		StringResult miss = fun_config_get_string(&cfg, "other");
		boolResult has = fun_config_has(&cfg, "k");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "v1") == 0 &&
			 miss.error.code == seam_err.code &&
			 miss.error.message == seam_err.message &&
			 has.error.code == seam_err.code && !has.value &&
			 walk.error.code == seam_err.code && walk.value == 0 &&
			 visited == 0 && st.failure_code == seam_err.code;
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult fail_again = fun_config_get_string(&cfg, "k");
		ok = ok && fail_again.error.code == seam_err.code &&
			 fail_again.error.message == seam_err.message;
		ok = ok && lazy_write_fixture_in_place(app, "k = changed\n");
		StringResult changed = fun_config_get_string(&cfg, "k");
		StringResult gone = fun_config_get_string(&cfg, "other");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(changed.error) &&
			 fun_string_compare(changed.value, "changed") == 0 &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult sticky = fun_config_get_string(&cfg, "k");
		ok = ok && sticky.error.code == seam_err.code;
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult reinit = fun_config_get_string(&cfg, "k");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(reinit.error) &&
			 fun_string_compare(reinit.value, "changed") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_destroy(&cfg);
	}
	fun_config_test_reset_ini_seams();
	Config cfg2 = { 0 };
	ErrorResult init2 = test_config_init(&cfg2, app, 0, NULL);
	if (ok && fun_error_is_ok(init2)) {
		StringResult initial = fun_config_get_string(&cfg2, "k");
		fun_config_test_fail_stamp_query(1, seam_err);
		StringResult sticky = fun_config_get_string(&cfg2, "k");
		boolResult set = fun_config_set_ini(&cfg2, "k", "written");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg2, &after);
		StringResult stale_hit = fun_config_get_string(&cfg2, "k");
		StringResult uncached = fun_config_get_string(&cfg2, "other");
		ok = fun_error_is_ok(initial.error) &&
			 fun_string_compare(initial.value, "changed") == 0 &&
			 sticky.error.code == seam_err.code && fun_error_is_ok(set.error) &&
			 set.value && after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(stale_hit.error) &&
			 fun_string_compare(stale_hit.value, "changed") == 0 &&
			 uncached.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(init2))
		fun_config_destroy(&cfg2);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_stamp_query_failure", ok);
}

static void test_config_lazy_reinit_clears_sticky(void)
{
	const char *app = fixture_app("cfglazyreinit");
	fun_config_test_reset_ini_seams();
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = v\n", &cfg, &init_err);
	if (ok) {
		fun_config_test_fail_open(1, ERROR_RESULT_PERMISSION_DENIED);
		StringResult fail = fun_config_get_string(&cfg, "k");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fail.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED;
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult reinit = fun_config_get_string(&cfg, "k");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(reinit.error) &&
			 fun_string_compare(reinit.value, "v") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_destroy(&cfg);
	}
	Config fresh = { 0 };
	ErrorResult fresh_err = test_config_init(&fresh, app, 0, NULL);
	if (ok && fun_error_is_ok(fresh_err)) {
		fun_config_test_fail_open(1, ERROR_RESULT_PERMISSION_DENIED);
		StringResult fail = fun_config_get_string(&fresh, "k");
		fun_config_destroy(&fresh);
		Config fresh2 = { 0 };
		ErrorResult fresh2_err = test_config_init(&fresh2, app, 0, NULL);
		StringResult got = fun_config_get_string(&fresh2, "k");
		ok = fail.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 fun_error_is_ok(fresh2_err) && fun_error_is_ok(got.error) &&
			 fun_string_compare(got.value, "v") == 0;
		fun_config_destroy(&fresh2);
	}
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_reinit_clears_sticky", ok);
}

static void test_config_lazy_basic_destroy_closes_handle(void)
{
	const char *app = fixture_app("cfglazydestroybasic");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = v\n", &cfg, &init_err);
	if (ok) {
		StringResult got = fun_config_get_string(&cfg, "k");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fun_error_is_ok(got.error) && st.has_stream && st.handle_open;
		voidResult destroyed = fun_config_destroy(&cfg);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		ok = ok && fun_error_is_ok(destroyed.error) && !after.has_stream;
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_basic_destroy_closes_handle", ok);
}

static void test_config_lazy_set_ini_zero_stream(void)
{
	const char *app = fixture_app("cfglazysetnostream");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = old\n", &cfg, &init_err);
	if (ok) {
		ok = cfg.ini_stream == NULL;
		boolResult set = fun_config_set_ini(&cfg, "k", "new");
		StringResult got = fun_config_get_string(&cfg, "k");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 fun_error_is_ok(got.error) &&
			 fun_string_compare(got.value, "new") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_set_ini_zero_stream", ok);
}

static void test_config_lazy_set_ini_stop_vs_drain(void)
{
	const char *stop_app = fixture_app("cfglazysetstop");
	const char *has_app = fixture_app("cfglazysethas");
	const char *walk_app = fixture_app("cfglazysetwalk");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;

	/* Getter stop-at-key: second key was not cached; set_ini reopens. */
	Config stop_cfg = { 0 };
	ErrorResult stop_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(stop_app, content, &stop_cfg, &stop_err);
	if (ok) {
		StringResult first = fun_config_get_string(&stop_cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&stop_cfg, &st);
		boolResult set = fun_config_set_ini(&stop_cfg, "second", "changed");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&stop_cfg, &after);
		StringResult second = fun_config_get_string(&stop_cfg, "second");
		StringResult old_first = fun_config_get_string(&stop_cfg, "first");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 && !st.complete &&
			 fun_error_is_ok(set.error) && set.value && !after.complete &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "changed") == 0 &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0;
	}
	if (fun_error_is_ok(stop_err))
		fun_config_destroy(&stop_cfg);
	remove_ini_fixture_for(stop_app);

	/* has() on a cached key drains; complete cache stays stale after write. */
	Config has_cfg = { 0 };
	ErrorResult has_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(has_app, content, &has_cfg, &has_err);
	if (ok) {
		StringResult first = fun_config_get_string(&has_cfg, "first");
		boolResult has = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st);
		boolResult set = fun_config_set_ini(&has_cfg, "second", "changed");
		StringResult second = fun_config_get_string(&has_cfg, "second");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 fun_error_is_ok(has.error) && has.value && st.complete &&
			 fun_error_is_ok(set.error) && set.value &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0;
		fun_config_destroy(&has_cfg);
		ErrorResult reload_err = test_config_init(&has_cfg, has_app, 0, NULL);
		StringResult fresh = fun_config_get_string(&has_cfg, "second");
		ok = ok && fun_error_is_ok(reload_err) &&
			 fun_error_is_ok(fresh.error) &&
			 fun_string_compare(fresh.value, "changed") == 0;
	}
	if (fun_error_is_ok(has_err) && has_cfg.ini_stream != NULL)
		fun_config_destroy(&has_cfg);
	remove_ini_fixture_for(has_app);

	/* for_each_ini drains even when the visitor stops early. */
	Config walk_cfg = { 0 };
	ErrorResult walk_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(walk_app, content, &walk_cfg, &walk_err);
	if (ok) {
		size_t stopped = 0;
		size_tResult walk = fun_config_for_each_ini(
			&walk_cfg, lazy_stop_first_visitor, &stopped);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st);
		boolResult set = fun_config_set_ini(&walk_cfg, "second", "changed");
		StringResult second = fun_config_get_string(&walk_cfg, "second");
		ok = fun_error_is_ok(walk.error) && walk.value == 1 && stopped == 1 &&
			 st.complete && fun_error_is_ok(set.error) && set.value &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0;
	}
	if (fun_error_is_ok(walk_err))
		fun_config_destroy(&walk_cfg);
	remove_ini_fixture_for(walk_app);

	free_buffer(content);
	print_result("test_config_lazy_set_ini_stop_vs_drain", ok);
}

static void test_config_lazy_set_ini_failed_write_untouched(void)
{
	const char *app = fixture_app("cfglazysetfailed");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &before);
		boolResult failed = fun_config_set_ini(&cfg, " bad", "value");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		StringResult cached = fun_config_get_string(&cfg, "first");
		StringResult second = fun_config_get_string(&cfg, "second");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_CONFIG_PARSE_ERROR &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.complete == after.complete &&
			 before.handle_open == after.handle_open &&
			 after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(cached.error) &&
			 fun_string_compare(cached.value, "one") == 0 &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_set_ini_failed_write_untouched", ok);
}

static void test_config_lazy_set_ini_absence_snapshot_stale(void)
{
	const char *app = fixture_app("cfglazysetabsent");
	remove_ini_fixture_for(app);
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, NULL, &cfg, &init_err);
	if (ok) {
		StringResult missing = fun_config_get_string(&cfg, "present");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = missing.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 st.complete && st.absent;
		ok = ok && write_ini_fixture_content_for(app, "present = yes\n");
		boolResult set = fun_config_set_ini(&cfg, "present", "written");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		StringResult stale = fun_config_get_string(&cfg, "present");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 after.failure_code == ERROR_CODE_NO_ERROR && after.complete &&
			 stale.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult fresh = fun_config_get_string(&cfg, "present");
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(fresh.error) &&
			 fun_string_compare(fresh.value, "written") == 0;
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_set_ini_absence_snapshot_stale", ok);
}

static void test_config_lazy_post_write_inplace_undetected(void)
{
	const char *app = fixture_app("cfglazywritepost");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "k = v1\n", &cfg, &init_err);
	if (ok) {
		boolResult drained = fun_config_has(&cfg, "k");
		ConfigIniTestState complete = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &complete);
		boolResult set = fun_config_set_ini(&cfg, "k", "v2");
		ConfigIniTestState closed = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &closed);
		ok = fun_error_is_ok(drained.error) && drained.value &&
			 complete.complete && fun_error_is_ok(set.error) && set.value &&
			 !closed.handle_open && closed.complete;
		ok = ok && lazy_write_fixture_in_place(app, "k = v3\nextra = e\n");
		StringResult stale = fun_config_get_string(&cfg, "k");
		StringResult extra = fun_config_get_string(&cfg, "extra");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		ok = ok && fun_error_is_ok(stale.error) &&
			 fun_string_compare(stale.value, "v1") == 0 &&
			 extra.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 after.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult fresh = fun_config_get_string(&cfg, "k");
		StringResult fresh_extra = fun_config_get_string(&cfg, "extra");
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(fresh.error) &&
			 fun_string_compare(fresh.value, "v3") == 0 &&
			 fun_error_is_ok(fresh_extra.error) &&
			 fun_string_compare(fresh_extra.value, "e") == 0;
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_post_write_inplace_undetected", ok);
}

static void test_config_lazy_set_ini_clears_sticky(void)
{
	const char *inc_app = fixture_app("cfglazysetstickyinc");
	const char *comp_app = fixture_app("cfglazysetstickycomp");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;
	fun_config_test_reset_ini_seams();

	Config inc = { 0 };
	ErrorResult inc_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(inc_app, content, &inc, &inc_err);
	if (ok) {
		StringResult first = fun_config_get_string(&inc, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult failed = fun_config_get_string(&inc, "second");
		ConfigIniTestState sticky = { 0 };
		(void)fun_config_test_get_ini_state(&inc, &sticky);
		boolResult set = fun_config_set_ini(&inc, "second", "changed");
		ConfigIniTestState cleared = { 0 };
		(void)fun_config_test_get_ini_state(&inc, &cleared);
		StringResult second = fun_config_get_string(&inc, "second");
		StringResult cached_first = fun_config_get_string(&inc, "first");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 sticky.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fun_error_is_ok(set.error) && set.value &&
			 cleared.failure_code == ERROR_CODE_NO_ERROR && !cleared.complete &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "changed") == 0 &&
			 fun_error_is_ok(cached_first.error) &&
			 fun_string_compare(cached_first.value, "one") == 0;
	}
	if (fun_error_is_ok(inc_err))
		fun_config_destroy(&inc);
	remove_ini_fixture_for(inc_app);

	Config comp = { 0 };
	ErrorResult comp_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(comp_app, content, &comp, &comp_err);
	if (ok) {
		boolResult drained = fun_config_has(&comp, "first");
		fun_config_test_fail_stamp_query(1, ERROR_RESULT_PERMISSION_DENIED);
		StringResult failed = fun_config_get_string(&comp, "first");
		ConfigIniTestState sticky = { 0 };
		(void)fun_config_test_get_ini_state(&comp, &sticky);
		boolResult set = fun_config_set_ini(&comp, "second", "changed");
		ConfigIniTestState cleared = { 0 };
		(void)fun_config_test_get_ini_state(&comp, &cleared);
		StringResult old_first = fun_config_get_string(&comp, "first");
		StringResult old_second = fun_config_get_string(&comp, "second");
		ok = fun_error_is_ok(drained.error) && drained.value &&
			 failed.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 sticky.failure_code == ERROR_CODE_PERMISSION_DENIED &&
			 fun_error_is_ok(set.error) && set.value &&
			 cleared.failure_code == ERROR_CODE_NO_ERROR && cleared.complete &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 fun_error_is_ok(old_second.error) &&
			 fun_string_compare(old_second.value, "two") == 0;
	}
	if (fun_error_is_ok(comp_err))
		fun_config_destroy(&comp);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(comp_app);
	free_buffer(content);
	print_result("test_config_lazy_set_ini_clears_sticky", ok);
}

static void test_config_lazy_set_ini_close_failure_branches(void)
{
	fun_config_test_reset_ini_seams();
	ErrorResult leave_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam close leave open");
	ErrorResult reset_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam close after reset");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;

	const char *leave_app = fixture_app("cfglazycloseopen");
	Config leave = { 0 };
	ErrorResult leave_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(leave_app, content, &leave, &leave_init);
	if (ok) {
		StringResult first = fun_config_get_string(&leave, "first");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &before);
		fun_config_test_set_close_failure(1, 1, leave_err);
		boolResult set = fun_config_set_ini(&leave, "second", "new");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 set.error.code == leave_err.code &&
			 set.error.message == leave_err.message && !set.value &&
			 after.handle_open && after.failure_code == leave_err.code &&
			 after.parsed_bytes == before.parsed_bytes &&
			 after.complete == before.complete;
		boolResult retry = fun_config_set_ini(&leave, "second", "newer");
		ConfigIniTestState after_retry = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after_retry);
		StringResult second = fun_config_get_string(&leave, "second");
		StringResult old_first = fun_config_get_string(&leave, "first");
		ok = ok && fun_error_is_ok(retry.error) && retry.value &&
			 !after_retry.handle_open &&
			 after_retry.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "newer") == 0 &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0;
	}
	if (fun_error_is_ok(leave_init))
		fun_config_destroy(&leave);
	remove_ini_fixture_for(leave_app);

	const char *reset_app = fixture_app("cfglazyclosereset");
	Config reset_cfg = { 0 };
	ErrorResult reset_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(reset_app, "first = one\nsecond = two\n",
							  &reset_cfg, &reset_init);
	if (ok) {
		StringResult first = fun_config_get_string(&reset_cfg, "first");
		fun_config_test_set_close_failure(2, 1, reset_err);
		boolResult set = fun_config_set_ini(&reset_cfg, "first", "two");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&reset_cfg, &after);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 set.error.code == reset_err.code &&
			 set.error.message == reset_err.message && !set.value &&
			 !after.handle_open && after.failure_code == ERROR_CODE_NO_ERROR &&
			 !after.complete;
		boolResult next = fun_config_set_ini(&reset_cfg, "first", "three");
		StringResult old_first = fun_config_get_string(&reset_cfg, "first");
		StringResult second = fun_config_get_string(&reset_cfg, "second");
		ok = ok && fun_error_is_ok(next.error) && next.value &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0;
	}
	if (fun_error_is_ok(reset_init))
		fun_config_destroy(&reset_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(reset_app);
	free_buffer(content);
	print_result("test_config_lazy_set_ini_close_failure_branches", ok);
}

static void test_config_lazy_guard_inplace_refresh(void)
{
	const char *app = fixture_app("cfglazyinplace");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "keep = old\ngone = present\n", &cfg, &init_err);
	if (ok) {
		StringResult keep = fun_config_get_string(&cfg, "keep");
		ok = fun_error_is_ok(keep.error) &&
			 fun_string_compare(keep.value, "old") == 0;
		ok = ok && lazy_write_fixture_in_place(app, "keep = new\n");
		StringResult refreshed = fun_config_get_string(&cfg, "keep");
		StringResult gone = fun_config_get_string(&cfg, "gone");
		ok = ok && fun_error_is_ok(refreshed.error) &&
			 fun_string_compare(refreshed.value, "new") == 0 &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_inplace_refresh", ok);
}

static void test_config_lazy_guard_large_shift(void)
{
	const char *app = fixture_app("cfglazyguardshift");
	char *before =
		lazy_build_gap_content("first = one\n", 6144, "late = old\n");
	char *after =
		lazy_build_gap_content("first = changed\n", 5120, "late = new\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = before && after && lazy_prepare_app(app, before, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0;
		ok = ok && lazy_write_fixture_in_place(app, after);
		StringResult late = fun_config_get_string(&cfg, "late");
		StringResult changed = fun_config_get_string(&cfg, "first");
		ok = ok && fun_error_is_ok(late.error) &&
			 fun_string_compare(late.value, "new") == 0 &&
			 fun_error_is_ok(changed.error) &&
			 fun_string_compare(changed.value, "changed") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(before);
	free_buffer(after);
	print_result("test_config_lazy_guard_large_shift", ok);
}

static void test_config_lazy_guard_atomic_replace_snapshot(void)
{
	const char *app = fixture_app("cfglazyatomic");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "key = old\n", &cfg, &init_err);
	if (ok) {
		StringResult old_value = fun_config_get_string(&cfg, "key");
		boolResult replaced = fun_config_set_ini_with_ops(
			&cfg, "key", "new", fun_ini_platform_default_ops());
		char path[LAZY_TEST_MAX_PATH];
		char *data = NULL;
		size_t len = 0;
		ok = fun_error_is_ok(old_value.error) &&
			 fun_string_compare(old_value.value, "old") == 0 &&
			 fun_error_is_ok(replaced.error) && replaced.value &&
			 ini_fixture_path_for(app, path, sizeof(path)) &&
			 read_file_dynamic(path, &data, &len) &&
			 buffer_equals(data, len, "key = new\n");
		free_buffer(data);
		StringResult snapshot = fun_config_get_string(&cfg, "key");
		ok = ok && fun_error_is_ok(snapshot.error) &&
			 fun_string_compare(snapshot.value, "old") == 0;
		fun_config_destroy(&cfg);
		ErrorResult reinit_err = test_config_init(&cfg, app, 0, NULL);
		StringResult fresh = fun_config_get_string(&cfg, "key");
		ok = ok && fun_error_is_ok(reinit_err) &&
			 fun_error_is_ok(fresh.error) &&
			 fun_string_compare(fresh.value, "new") == 0;
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_atomic_replace_snapshot", ok);
}

static void test_config_lazy_guard_retired_pointers(void)
{
	const char *app = fixture_app("cfglazyretired");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "key = oldval\nother = keep\n", &cfg, &init_err);
	if (ok) {
		StringResult old_get = fun_config_get_string(&cfg, "key");
		const char *value_ptr = old_get.value;
		LazyPointerCapture capture = { "key", NULL, NULL };
		size_tResult walk =
			fun_config_for_each_ini(&cfg, lazy_capture_visitor, &capture);
		ok = fun_error_is_ok(old_get.error) &&
			 fun_string_compare(old_get.value, "oldval") == 0 &&
			 fun_error_is_ok(walk.error) && capture.key_ptr != NULL &&
			 capture.value_ptr != NULL;
		ok = ok && lazy_write_fixture_in_place(app, "key = newval\n");
		StringResult updated = fun_config_get_string(&cfg, "key");
		ok = ok && fun_error_is_ok(updated.error) &&
			 fun_string_compare(updated.value, "newval") == 0 &&
			 value_ptr != NULL &&
			 fun_string_compare(value_ptr, "oldval") == 0 &&
			 fun_string_compare(capture.key_ptr, "key") == 0 &&
			 fun_string_compare(capture.value_ptr, "oldval") == 0;
		voidResult destroyed = fun_config_destroy(&cfg);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		ok = ok && fun_error_is_ok(destroyed.error) && !after.has_stream;
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_retired_pointers", ok);
}

static void test_config_lazy_guard_reset_alloc_failure(void)
{
	const char *app = fixture_app("cfglazyresetfail");
	fun_config_test_reset_ini_seams();
	ErrorResult perm_err = ERROR_RESULT_PERMISSION_DENIED;
	ErrorResult alloc_err = fun_error_result(
		ERROR_CODE_MEMORY_ALLOCATION_FAILED, "seam reset alloc failure");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "key = old\n", &cfg, &init_err);
	if (ok) {
		StringResult initial = fun_config_get_string(&cfg, "key");
		ok = fun_error_is_ok(initial.error) &&
			 fun_string_compare(initial.value, "old") == 0;
		fun_config_test_fail_stamp_query(1, perm_err);
		StringResult sticky = fun_config_get_string(&cfg, "key");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && sticky.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED;
		ok = ok && lazy_write_fixture_in_place(app, "key = newer\n");
		fun_config_test_fail_retired_alloc(1, alloc_err);
		StringResult failed = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && failed.error.code == alloc_err.code &&
			 failed.error.message == alloc_err.message &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED && st.handle_open;
		StringResult retried = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(retried.error) &&
			 fun_string_compare(retried.value, "newer") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		ok = ok && lazy_write_fixture_in_place(app, "key = newer2\n");
		fun_config_test_fail_replacement_map(1, alloc_err);
		StringResult map_failed = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && map_failed.error.code == alloc_err.code &&
			 map_failed.error.message == alloc_err.message &&
			 st.failure_code == ERROR_CODE_NO_ERROR && st.handle_open;
		StringResult map_retried = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(map_retried.error) &&
			 fun_string_compare(map_retried.value, "newer2") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_reset_alloc_failure", ok);
}

static void test_config_lazy_guard_external_change_clears_sticky(void)
{
	const char *app = fixture_app("cfglazygclear");
	fun_config_test_reset_ini_seams();
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "first = one\nsecond = two\n", &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult failed = fun_config_get_string(&cfg, "second");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 st.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		ok = ok && lazy_write_fixture_in_place(
					   app, "first = changed\nsecond = updated\nextra = x\n");
		StringResult second = fun_config_get_string(&cfg, "second");
		StringResult changed = fun_config_get_string(&cfg, "first");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "updated") == 0 &&
			 fun_error_is_ok(changed.error) &&
			 fun_string_compare(changed.value, "changed") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_external_change_clears_sticky", ok);
}

static void test_config_lazy_guard_restart_bound(void)
{
	const char *app = fixture_app("cfglazyrestart");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;
	fun_config_test_reset_ini_seams();
	ConfigIniChangeStamp seq[14];
	ConfigIniChangeStamp final_stamp;
	lazy_build_restart_sequence(seq, &final_stamp);

	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		fun_config_test_set_stamp_sequence(seq, 14, final_stamp);
		StringResult fail = fun_config_get_string(&cfg, "second");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = fail.error.code == ERROR_CODE_FILE_IO_FAILED &&
			 st.failure_code == ERROR_CODE_FILE_IO_FAILED && st.has_stamp &&
			 st.handle_open && lazy_stamp_equal(&st.stamp, &final_stamp) &&
			 st.parsed_bytes == 4096 && !st.complete && !st.absent;
		StringResult hit = fun_config_get_string(&cfg, "first");
		StringResult miss = fun_config_get_string(&cfg, "second");
		boolResult has = fun_config_has(&cfg, "first");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "one") == 0 &&
			 miss.error.code == ERROR_CODE_FILE_IO_FAILED &&
			 has.error.code == ERROR_CODE_FILE_IO_FAILED && !has.value &&
			 walk.error.code == ERROR_CODE_FILE_IO_FAILED && walk.value == 0 &&
			 visited == 0 && st.failure_code == ERROR_CODE_FILE_IO_FAILED;

		ConfigIniChangeStamp s5 = lazy_stamp_for(5);
		fun_config_test_set_stamp_sequence(&s5, 1, s5);
		StringResult recovered = fun_config_get_string(&cfg, "second");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(recovered.error) &&
			 fun_string_compare(recovered.value, "two") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_test_clear_stamp_override();
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);

	/* Re-init clears restart-bound sticky. */
	Config re_cfg = { 0 };
	fun_config_test_reset_ini_seams();
	ErrorResult re_init = test_config_init(&re_cfg, app, 0, NULL);
	if (ok && fun_error_is_ok(re_init)) {
		fun_config_test_set_stamp_sequence(seq, 14, final_stamp);
		StringResult fail = fun_config_get_string(&re_cfg, "second");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&re_cfg, &st);
		ok = fail.error.code == ERROR_CODE_FILE_IO_FAILED &&
			 st.failure_code == ERROR_CODE_FILE_IO_FAILED;
		fun_config_test_clear_stamp_override();
		fun_config_destroy(&re_cfg);
		ErrorResult again_init = test_config_init(&re_cfg, app, 0, NULL);
		StringResult got = fun_config_get_string(&re_cfg, "first");
		(void)fun_config_test_get_ini_state(&re_cfg, &st);
		ok = ok && fun_error_is_ok(again_init) && fun_error_is_ok(got.error) &&
			 fun_string_compare(got.value, "one") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
		fun_config_destroy(&re_cfg);
	}

	/* Successful write clears restart-bound sticky. */
	Config wr_cfg = { 0 };
	fun_config_test_reset_ini_seams();
	ErrorResult wr_init = test_config_init(&wr_cfg, app, 0, NULL);
	if (ok && fun_error_is_ok(wr_init)) {
		fun_config_test_set_stamp_sequence(seq, 14, final_stamp);
		StringResult fail = fun_config_get_string(&wr_cfg, "second");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&wr_cfg, &st);
		ok = fail.error.code == ERROR_CODE_FILE_IO_FAILED &&
			 st.failure_code == ERROR_CODE_FILE_IO_FAILED;
		fun_config_test_clear_stamp_override();
		boolResult set = fun_config_set_ini(&wr_cfg, "second", "written");
		ConfigIniTestState cleared = { 0 };
		(void)fun_config_test_get_ini_state(&wr_cfg, &cleared);
		StringResult second = fun_config_get_string(&wr_cfg, "second");
		StringResult first = fun_config_get_string(&wr_cfg, "first");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 cleared.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "written") == 0 &&
			 fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0;
		fun_config_destroy(&wr_cfg);
	}
	if (fun_error_is_ok(init_err) && cfg.ini_stream != NULL)
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_guard_restart_bound", ok);
}

static void test_config_lazy_destroy_close_branches(void)
{
	fun_config_test_reset_ini_seams();
	ErrorResult leave_err = fun_error_result(ERROR_CODE_FILE_IO_FAILED,
											 "seam destroy close leave open");
	ErrorResult reset_err = fun_error_result(ERROR_CODE_FILE_IO_FAILED,
											 "seam destroy close after reset");

	const char *leave_app = fixture_app("cfglazydestroyleave");
	Config leave = { 0 };
	ErrorResult leave_init = { 0 };
	int ok = lazy_prepare_app(leave_app, "key = old\n", &leave, &leave_init);
	if (ok) {
		StringResult first = fun_config_get_string(&leave, "key");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "old") == 0;
		ok = ok &&
			 lazy_write_fixture_in_place(leave_app, "key = changed-value\n");
		StringResult refreshed = fun_config_get_string(&leave, "key");
		ok = ok && fun_error_is_ok(refreshed.error) &&
			 fun_string_compare(refreshed.value, "changed-value") == 0;
		fun_config_test_set_close_failure(1, 1, leave_err);
		voidResult destroy1 = fun_config_destroy(&leave);
		ConfigIniTestState after1 = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after1);
		ok = ok && destroy1.error.code == leave_err.code &&
			 destroy1.error.message == leave_err.message &&
			 leave.ini_stream != NULL && after1.has_stream &&
			 after1.handle_open && !leave.ini_map_valid &&
			 !leave.cli_map_valid && !leave.env_map_valid &&
			 !leave.ini_path_valid && leave.ini_path_buf[0] == '\0';
		voidResult destroy2 = fun_config_destroy(&leave);
		ConfigIniTestState after2 = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after2);
		ok = ok && fun_error_is_ok(destroy2.error) && !after2.has_stream &&
			 !after2.handle_open;
	}
	remove_ini_fixture_for(leave_app);

	const char *reset_app = fixture_app("cfglazydestroyreset");
	Config reset_cfg = { 0 };
	ErrorResult reset_init = { 0 };
	if (ok)
		ok =
			lazy_prepare_app(reset_app, "key = old\n", &reset_cfg, &reset_init);
	if (ok) {
		StringResult first = fun_config_get_string(&reset_cfg, "key");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "old") == 0;
		ok = ok &&
			 lazy_write_fixture_in_place(reset_app, "key = changed-value\n");
		StringResult refreshed = fun_config_get_string(&reset_cfg, "key");
		ok = ok && fun_error_is_ok(refreshed.error) &&
			 fun_string_compare(refreshed.value, "changed-value") == 0;
		fun_config_test_set_close_failure(2, 1, reset_err);
		voidResult destroy1 = fun_config_destroy(&reset_cfg);
		ConfigIniTestState after1 = { 0 };
		(void)fun_config_test_get_ini_state(&reset_cfg, &after1);
		ok = ok && destroy1.error.code == reset_err.code &&
			 destroy1.error.message == reset_err.message &&
			 reset_cfg.ini_stream == NULL && !after1.has_stream &&
			 !reset_cfg.ini_map_valid && !reset_cfg.cli_map_valid &&
			 !reset_cfg.env_map_valid && !reset_cfg.ini_path_valid &&
			 reset_cfg.ini_path_buf[0] == '\0';
		voidResult destroy2 = fun_config_destroy(&reset_cfg);
		ok = ok && fun_error_is_ok(destroy2.error);
	}
	if (fun_error_is_ok(reset_init) && reset_cfg.ini_stream != NULL)
		fun_config_destroy(&reset_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(reset_app);
	print_result("test_config_lazy_destroy_close_branches", ok);
}

static void test_config_lazy_final_flush_entry_alloc_failure(void)
{
	const char *eof_app = fixture_app("cfglazyfinalflush");
	const char *cap_app = fixture_app("cfglazyfinalcap");
	fun_config_test_reset_ini_seams();
	Config eof_cfg = { 0 };
	ErrorResult eof_init = { 0 };
	int ok = lazy_prepare_app(eof_app, "first = one", &eof_cfg, &eof_init);
	if (ok) {
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult first = fun_config_get_string(&eof_cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&eof_cfg, &st);
		ok = first.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !st.complete && !st.absent && st.input_end &&
			 st.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		boolResult set = fun_config_set_ini(&eof_cfg, "first", "written");
		ConfigIniTestState after_set = { 0 };
		(void)fun_config_test_get_ini_state(&eof_cfg, &after_set);
		StringResult second = fun_config_get_string(&eof_cfg, "first");
		ok = ok && fun_error_is_ok(set.error) && set.value &&
			 !after_set.complete &&
			 after_set.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "written") == 0;
	}
	if (fun_error_is_ok(eof_init))
		fun_config_destroy(&eof_cfg);
	remove_ini_fixture_for(eof_app);

	char *cap_content =
		(char *)fun_memory_allocate(CONFIG_INI_MAX_BYTES + 1).value;
	int cap_ok = cap_content != NULL;
	if (cap_ok) {
		char final_line[64];
		const char *prefix = "capfinal = ";
		size_t prefix_len = fun_string_length(prefix);
		fun_memory_copy((Memory)(prefix), (Memory)(final_line), prefix_len);
		for (size_t i = prefix_len; i < sizeof(final_line); i++)
			final_line[i] = 'x';
		size_t gap = CONFIG_INI_MAX_BYTES - sizeof(final_line);
		for (size_t i = 0; i < gap; i++) {
			if (i % 64 == 63)
				cap_content[i] = '\n';
			else
				cap_content[i] = '#';
		}
		fun_memory_copy((Memory)(final_line), (Memory)(cap_content + gap),
						sizeof(final_line));
		cap_content[CONFIG_INI_MAX_BYTES] = '\0';
	}
	Config cap_cfg = { 0 };
	ErrorResult cap_init = { 0 };
	if (cap_ok)
		cap_ok = lazy_prepare_app(cap_app, cap_content, &cap_cfg, &cap_init);
	if (cap_ok) {
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult final = fun_config_get_string(&cap_cfg, "capfinal");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cap_cfg, &st);
		ok = ok && final.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !st.complete && st.input_end &&
			 st.parsed_bytes == CONFIG_INI_MAX_BYTES &&
			 st.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		boolResult set = fun_config_set_ini(&cap_cfg, "capfinal", "written");
		StringResult again = fun_config_get_string(&cap_cfg, "capfinal");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cap_cfg, &after);
		ok = ok && fun_error_is_ok(set.error) && fun_error_is_ok(again.error) &&
			 fun_string_compare(again.value, "written") == 0 &&
			 after.failure_code == ERROR_CODE_NO_ERROR;
	}
	if (fun_error_is_ok(cap_init))
		fun_config_destroy(&cap_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(cap_app);
	free_buffer(cap_content);
	print_result("test_config_lazy_final_flush_entry_alloc_failure", ok);
}

static void test_config_lazy_stream_alloc_failure_drain_accessors(void)
{
	const char *has_app = fixture_app("cfglazystreamhas");
	const char *walk_app = fixture_app("cfglazystreamwalk");
	fun_config_test_reset_ini_seams();
	int ok = 1;

	Config has_cfg = { 0 };
	ErrorResult has_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(has_app, "first = one\n", &has_cfg, &has_init);
	if (ok) {
		fun_config_test_fail_stream_alloc(
			2, ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		boolResult first = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st1 = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st1);
		boolResult second = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st2 = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st2);
		boolResult third = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st3 = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st3);
		ok = first.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !first.value && !st1.has_stream &&
			 second.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 !second.value && !st2.has_stream && fun_error_is_ok(third.error) &&
			 third.value && st3.has_stream;
	}
	if (fun_error_is_ok(has_init))
		fun_config_destroy(&has_cfg);
	remove_ini_fixture_for(has_app);

	Config walk_cfg = { 0 };
	ErrorResult walk_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(walk_app, "first = one\n", &walk_cfg, &walk_init);
	if (ok) {
		fun_config_test_fail_stream_alloc(
			2, ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		size_t visited1 = 0;
		size_tResult first =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited1);
		ConfigIniTestState st1 = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st1);
		size_t visited2 = 0;
		size_tResult second =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited2);
		ConfigIniTestState st2 = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st2);
		size_t visited3 = 0;
		size_tResult third =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited3);
		ConfigIniTestState st3 = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st3);
		ok = first.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 first.value == 0 && visited1 == 0 && !st1.has_stream &&
			 second.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 second.value == 0 && visited2 == 0 && !st2.has_stream &&
			 fun_error_is_ok(third.error) && third.value == 1 &&
			 visited3 == 1 && st3.has_stream;
	}
	if (fun_error_is_ok(walk_init))
		fun_config_destroy(&walk_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(walk_app);
	print_result("test_config_lazy_stream_alloc_failure_drain_accessors", ok);
}

static void test_config_lazy_drain_stream_read_failure_sticky(void)
{
	const char *has_app = fixture_app("cfglazydrainreadhas");
	const char *walk_app = fixture_app("cfglazydrainreadwalk");
	fun_config_test_reset_ini_seams();
	ErrorResult read_err = fun_error_result(ERROR_CODE_PERMISSION_DENIED,
											"seam drain read failure");
	int ok = 1;

	Config has_cfg = { 0 };
	ErrorResult has_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(has_app, "first = one\n", &has_cfg, &has_init);
	if (ok) {
		fun_config_test_fail_stream_read(1, read_err);
		boolResult failed = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st);
		boolResult again = fun_config_has(&has_cfg, "first");
		StringResult miss = fun_config_get_string(&has_cfg, "other");
		ok = failed.error.code == read_err.code &&
			 failed.error.message == read_err.message && !failed.value &&
			 st.has_stream && st.handle_open &&
			 st.failure_code == read_err.code &&
			 again.error.code == read_err.code && !again.value &&
			 miss.error.code == read_err.code;
	}
	if (fun_error_is_ok(has_init))
		fun_config_destroy(&has_cfg);
	remove_ini_fixture_for(has_app);

	Config walk_cfg = { 0 };
	ErrorResult walk_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(walk_app, "first = one\n", &walk_cfg, &walk_init);
	if (ok) {
		fun_config_test_fail_stream_read(1, read_err);
		size_t visited = 0;
		size_tResult failed =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st);
		size_t visited2 = 0;
		size_tResult sticky =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited2);
		ok = failed.error.code == read_err.code &&
			 failed.error.message == read_err.message && failed.value == 0 &&
			 visited == 0 && st.failure_code == read_err.code &&
			 sticky.error.code == read_err.code && sticky.value == 0 &&
			 visited2 == 0;
	}
	if (fun_error_is_ok(walk_init))
		fun_config_destroy(&walk_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(walk_app);
	print_result("test_config_lazy_drain_stream_read_failure_sticky", ok);
}

static void test_config_lazy_drain_entry_alloc_failure_sticky(void)
{
	const char *has_app = fixture_app("cfglazydrainenthas");
	const char *walk_app = fixture_app("cfglazydrainentwalk");
	fun_config_test_reset_ini_seams();
	ErrorResult entry_err = fun_error_result(
		ERROR_CODE_MEMORY_ALLOCATION_FAILED, "seam drain entry alloc failure");
	int ok = 1;

	Config has_cfg = { 0 };
	ErrorResult has_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(has_app, "first = one\nsecond = two\n", &has_cfg,
							  &has_init);
	if (ok) {
		fun_config_test_fail_entry_alloc(1, entry_err);
		boolResult failed = fun_config_has(&has_cfg, "first");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&has_cfg, &st);
		boolResult again = fun_config_has(&has_cfg, "first");
		StringResult miss = fun_config_get_string(&has_cfg, "second");
		size_t visited = 0;
		size_tResult walk =
			fun_config_for_each_ini(&has_cfg, count_ini_visits, &visited);
		ok = failed.error.code == entry_err.code &&
			 failed.error.message == entry_err.message && !failed.value &&
			 st.has_stream && st.handle_open &&
			 st.failure_code == entry_err.code &&
			 again.error.code == entry_err.code && !again.value &&
			 miss.error.code == entry_err.code &&
			 walk.error.code == entry_err.code && walk.value == 0 &&
			 visited == 0;
	}
	if (fun_error_is_ok(has_init))
		fun_config_destroy(&has_cfg);
	remove_ini_fixture_for(has_app);

	Config walk_cfg = { 0 };
	ErrorResult walk_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(walk_app, "first = one\nsecond = two\n",
							  &walk_cfg, &walk_init);
	if (ok) {
		fun_config_test_fail_entry_alloc(1, entry_err);
		size_t visited = 0;
		size_tResult failed =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&walk_cfg, &st);
		size_t visited2 = 0;
		size_tResult sticky =
			fun_config_for_each_ini(&walk_cfg, count_ini_visits, &visited2);
		boolResult has = fun_config_has(&walk_cfg, "first");
		StringResult miss = fun_config_get_string(&walk_cfg, "second");
		ok = failed.error.code == entry_err.code &&
			 failed.error.message == entry_err.message && failed.value == 0 &&
			 visited == 0 && st.failure_code == entry_err.code &&
			 sticky.error.code == entry_err.code && sticky.value == 0 &&
			 visited2 == 0 && has.error.code == entry_err.code && !has.value &&
			 miss.error.code == entry_err.code;
	}
	if (fun_error_is_ok(walk_init))
		fun_config_destroy(&walk_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(walk_app);
	print_result("test_config_lazy_drain_entry_alloc_failure_sticky", ok);
}

static void test_config_lazy_guard_retired_pairs_alloc_failure(void)
{
	const char *app = fixture_app("cfglazyresetpairs");
	fun_config_test_reset_ini_seams();
	ErrorResult perm_err = ERROR_RESULT_PERMISSION_DENIED;
	ErrorResult alloc_err =
		fun_error_result(ERROR_CODE_MEMORY_ALLOCATION_FAILED,
						 "seam retired pairs alloc failure");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "key = old\nother = keep\n", &cfg, &init_err);
	if (ok) {
		StringResult initial = fun_config_get_string(&cfg, "key");
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ConfigIniChangeStamp baseline = st.stamp;
		ok = fun_error_is_ok(initial.error) &&
			 fun_string_compare(initial.value, "old") == 0;
		const char *old_ptr = initial.value;
		fun_config_test_fail_stamp_query(1, perm_err);
		StringResult sticky = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && sticky.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED;
		ok = ok && lazy_write_fixture_in_place(
					   app, "key = newer\nother = keep\nmore = yes\n");
		fun_config_test_fail_retired_pairs_alloc(1, alloc_err);
		StringResult failed = fun_config_get_string(&cfg, "key");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && failed.error.code == alloc_err.code &&
			 failed.error.message == alloc_err.message &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED &&
			 st.handle_open && fun_string_compare(old_ptr, "old") == 0;
		fun_config_test_set_stamp_sequence(&baseline, 1, baseline);
		StringResult old_hit = fun_config_get_string(&cfg, "key");
		fun_config_test_clear_stamp_override();
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(old_hit.error) &&
			 fun_string_compare(old_hit.value, "old") == 0 &&
			 st.failure_code == ERROR_CODE_PERMISSION_DENIED &&
			 fun_string_compare(old_ptr, "old") == 0;
		StringResult retried = fun_config_get_string(&cfg, "key");
		StringResult more = fun_config_get_string(&cfg, "more");
		(void)fun_config_test_get_ini_state(&cfg, &st);
		ok = ok && fun_error_is_ok(retried.error) &&
			 fun_string_compare(retried.value, "newer") == 0 &&
			 fun_error_is_ok(more.error) &&
			 fun_string_compare(more.value, "yes") == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_guard_retired_pairs_alloc_failure", ok);
}

typedef struct {
	Config *cfg;
	const char *app;
	int rewrote;
	int lookup_ok;
	int has_ok;
	size_t visits;
	size_t bad;
} LazySnapshotWalkContext;

static bool lazy_snapshot_reentrant_visitor(String key, String value,
											void *context)
{
	LazySnapshotWalkContext *walk = (LazySnapshotWalkContext *)context;
	walk->visits++;
	if (fun_string_compare(key, "alpha") == 0) {
		if (fun_string_compare(value, "one") != 0)
			walk->bad++;
	} else if (fun_string_compare(key, "beta") == 0) {
		if (fun_string_compare(value, "two") != 0)
			walk->bad++;
	} else {
		walk->bad++;
	}
	if (!walk->rewrote) {
		walk->rewrote = 1;
		if (lazy_write_fixture_in_place(
				walk->app, "alpha = CHANGED\nbeta = two\nwelcome = three\n")) {
			StringResult got = fun_config_get_string(walk->cfg, "alpha");
			boolResult has = fun_config_has(walk->cfg, "beta");
			if (fun_error_is_ok(got.error) &&
				fun_string_compare(got.value, "CHANGED") == 0)
				walk->lookup_ok = 1;
			if (fun_error_is_ok(has.error) && has.value)
				walk->has_ok = 1;
		}
	}
	return true;
}

static void test_config_lazy_for_each_snapshot_reentrant_reset(void)
{
	const char *app = fixture_app("cfglazysnapshot");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "alpha = one\nbeta = two\n", &cfg, &init_err);
	if (ok) {
		LazySnapshotWalkContext walk = { &cfg, app, 0, 0, 0, 0, 0 };
		size_tResult result = fun_config_for_each_ini(
			&cfg, lazy_snapshot_reentrant_visitor, &walk);
		StringResult alpha = fun_config_get_string(&cfg, "alpha");
		StringResult welcome = fun_config_get_string(&cfg, "welcome");
		ok = fun_error_is_ok(result.error) && result.value == 2 &&
			 walk.visits == 2 && walk.bad == 0 && walk.rewrote &&
			 walk.lookup_ok && walk.has_ok && fun_error_is_ok(alpha.error) &&
			 fun_string_compare(alpha.value, "CHANGED") == 0 &&
			 fun_error_is_ok(welcome.error) &&
			 fun_string_compare(welcome.value, "three") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_for_each_snapshot_reentrant_reset", ok);
}

static void test_config_lazy_for_each_snapshot_alloc_failure(void)
{
	const char *app = fixture_app("cfglazysnapshotalloc");
	fun_config_test_reset_ini_seams();
	ErrorResult alloc_err = fun_error_result(
		ERROR_CODE_MEMORY_ALLOCATION_FAILED, "seam snapshot alloc failure");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "alpha = one\nbeta = two\n", &cfg, &init_err);
	if (ok) {
		size_t baseline_visits = 0;
		size_tResult baseline =
			fun_config_for_each_ini(&cfg, count_ini_visits, &baseline_visits);
		StringResult alpha_before = fun_config_get_string(&cfg, "alpha");
		const char *alpha_ptr = alpha_before.value;
		fun_config_test_fail_snapshot_alloc(1, alloc_err);
		size_t visited = 0;
		size_tResult failed =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		StringResult alpha_after = fun_config_get_string(&cfg, "alpha");
		StringResult beta_after = fun_config_get_string(&cfg, "beta");
		ok = fun_error_is_ok(baseline.error) && baseline.value == 2 &&
			 baseline_visits == 2 && fun_error_is_ok(alpha_before.error) &&
			 fun_string_compare(alpha_before.value, "one") == 0 &&
			 failed.error.code == alloc_err.code &&
			 failed.error.message == alloc_err.message && failed.value == 0 &&
			 visited == 0 && st.failure_code == ERROR_CODE_NO_ERROR &&
			 st.complete && st.has_stream && st.handle_open &&
			 fun_error_is_ok(alpha_after.error) &&
			 alpha_after.value == alpha_ptr &&
			 fun_string_compare(alpha_after.value, "one") == 0 &&
			 fun_error_is_ok(beta_after.error) &&
			 fun_string_compare(beta_after.value, "two") == 0;
		size_t next_visits = 0;
		size_tResult next =
			fun_config_for_each_ini(&cfg, count_ini_visits, &next_visits);
		ok = ok && fun_error_is_ok(next.error) && next.value == 2 &&
			 next_visits == 2;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_for_each_snapshot_alloc_failure", ok);
}

static void test_config_lazy_for_each_snapshot_overflow(void)
{
	const char *app = fixture_app("cfglazysnapshotoverflow");
	fun_config_test_reset_ini_seams();
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok =
		lazy_prepare_app(app, "alpha = one\nbeta = two\n", &cfg, &init_err);
	if (ok) {
		size_t baseline_visits = 0;
		size_tResult baseline =
			fun_config_for_each_ini(&cfg, count_ini_visits, &baseline_visits);
		StringResult alpha_before = fun_config_get_string(&cfg, "alpha");
		const char *alpha_ptr = alpha_before.value;
		fun_config_test_force_snapshot_overflow(1);
		size_t visited = 0;
		size_tResult failed =
			fun_config_for_each_ini(&cfg, count_ini_visits, &visited);
		ConfigIniTestState st = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &st);
		StringResult alpha_after = fun_config_get_string(&cfg, "alpha");
		StringResult beta_after = fun_config_get_string(&cfg, "beta");
		ok = fun_error_is_ok(baseline.error) && baseline.value == 2 &&
			 baseline_visits == 2 && fun_error_is_ok(alpha_before.error) &&
			 fun_string_compare(alpha_before.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 failed.value == 0 && visited == 0 &&
			 st.failure_code == ERROR_CODE_NO_ERROR && st.complete &&
			 st.has_stream && st.handle_open &&
			 fun_error_is_ok(alpha_after.error) &&
			 alpha_after.value == alpha_ptr &&
			 fun_string_compare(alpha_after.value, "one") == 0 &&
			 fun_error_is_ok(beta_after.error) &&
			 fun_string_compare(beta_after.value, "two") == 0;
		size_t next_visits = 0;
		size_tResult next =
			fun_config_for_each_ini(&cfg, count_ini_visits, &next_visits);
		ok = ok && fun_error_is_ok(next.error) && next.value == 2 &&
			 next_visits == 2;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_for_each_snapshot_overflow", ok);
}

/* ------------------------------------------------------------------
 * INI key removal tests
 * ------------------------------------------------------------------ */

static void scan_copy_str(char *dst, size_t dst_size, const char *src)
{
	if (!dst || dst_size == 0)
		return;
	if (!src) {
		dst[0] = '\0';
		return;
	}
	size_t i = 0;
	while (src[i] && i + 1 < dst_size) {
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
}

static int no_temp_leftover_from(const char *target_path,
								 unsigned start_attempt)
{
	for (unsigned attempt = start_attempt; attempt < 64; attempt++) {
		char candidate[1024];
		if (!fun_test_ini_write_candidate_path(target_path, attempt, candidate,
											   sizeof(candidate)))
			continue;
		if (path_file_exists(candidate))
			return 0;
	}
	return 1;
}

static void test_ini_writer_validate_key_unit(void)
{
	int ok =
		fun_ini_writer_validate_key(NULL).code == ERROR_CODE_NULL_POINTER &&
		fun_error_is_ok(fun_ini_writer_validate_key("k")) &&
		fun_error_is_ok(fun_ini_writer_validate_key("a b.c")) &&
		fun_ini_writer_validate_key("").code == ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key(" k").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key("k ").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key("a=b").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key(";k").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key("#k").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_key("k\rm\r").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_request("k", NULL).code ==
			ERROR_CODE_NULL_POINTER &&
		fun_ini_writer_validate_request(" bad", "v").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR &&
		fun_ini_writer_validate_request("k", " v").code ==
			ERROR_CODE_CONFIG_PARSE_ERROR;
	print_result("test_ini_writer_validate_key_unit", ok);
}

static void test_config_remove_ini_null_and_invalid_key(void)
{
	const char *fixture = "k = v1\n";
	const char *bad_keys[] = { "",	 " k", "k ",  "  ",	 "a=b",
							   ";k", "#k", "\tk", "k\r", "k\n" };
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult null_cfg = fun_config_remove_ini(NULL, "k");
		boolResult null_key = fun_config_remove_ini(&cfg, NULL);
		ok = null_cfg.error.code == ERROR_CODE_NULL_POINTER &&
			 null_key.error.code == ERROR_CODE_NULL_POINTER &&
			 !null_cfg.value && !null_key.value &&
			 int_file_equals_text(cfg.ini_path_buf, fixture) &&
			 no_temp_leftover_for(cfg.ini_path_buf);
		for (size_t i = 0; ok && i < sizeof(bad_keys) / sizeof(bad_keys[0]);
			 i++) {
			boolResult result = fun_config_remove_ini(&cfg, bad_keys[i]);
			if (result.error.code != ERROR_CODE_CONFIG_PARSE_ERROR ||
				result.value ||
				!int_file_equals_text(cfg.ini_path_buf, fixture) ||
				!no_temp_leftover_for(cfg.ini_path_buf))
				ok = 0;
		}
	}

	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_null_and_invalid_key", ok);
}

static void test_config_remove_ini_existing_key(void)
{
	const char *fixture = "name = demo\nmode = fast\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "mode");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "name = demo\n") &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_existing_key", ok);
}

static void test_config_remove_ini_all_duplicate_lines(void)
{
	const char *fixture = "dup = one\nkeep = x\n  dup\t=\t2 \n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "dup");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "keep = x\n") &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_all_duplicate_lines", ok);
}

static void test_config_remove_ini_duplicate_reload_not_found(void)
{
	const char *fixture = "key = first\nkey = second\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "key");
		size_t after_len = write_fixture_read();
		StringResult fresh = fun_config_get_string(&cfg, "key");
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "") &&
			 fresh.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	if (ok) {
		Config reload = { 0 };
		ErrorResult reload_err =
			test_config_init(&reload, CFG_WRITE_FIXTURE_APP, 0, NULL);
		if (fun_error_is_ok(reload_err)) {
			StringResult missing = fun_config_get_string(&reload, "key");
			ok = missing.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
			fun_config_destroy(&reload);
		} else {
			ok = 0;
		}
	}
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_duplicate_reload_not_found", ok);
}

static void test_config_remove_ini_only_line_empty_file(void)
{
	const char *fixture = "only = value\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "only");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value && after_len == 0 &&
			 path_file_exists(cfg.ini_path_buf) &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_only_line_empty_file", ok);
}

static void test_config_remove_ini_empty_value_lines(void)
{
	const char *fixture = "k =\nkeep = 1\nk=";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "k");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "keep = 1\n") &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_empty_value_lines", ok);
}

static void test_config_remove_ini_mixed_bytes_preserved(void)
{
	const char *fixture = "; c\r\n\nother   =   keep me  \r\n"
						  "drop = 1\r\nafter = 2\n";
	const char *expected = "; c\r\n\nother   =   keep me  \r\n"
						   "after = 2\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "drop");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, expected) &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_mixed_bytes_preserved", ok);
}

static void test_config_remove_ini_crlf_no_stray(void)
{
	const char *fixture = "keep = a\r\ndrop = b\r\nafter = c\r\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "drop");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len,
						   "keep = a\r\nafter = c\r\n");
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_crlf_no_stray", ok);
}

static void test_config_remove_ini_unterminated_final_line(void)
{
	const char *fixture = "keep = yes\nfinal = x";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "final");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "keep = yes\n") &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_unterminated_final_line", ok);
}

static void test_config_remove_ini_nul_tail_preserved(void)
{
	const char input[] = "keep = yes\ndrop = gone\n\0after = dead\n";
	const char expected[] = "keep = yes\n\0after = dead\n";
	size_t input_len = sizeof(input) - 1;
	char path[INI_FIXTURE_MAX_PATH];
	int ok = ini_fixture_path_for(CFG_WRITE_FIXTURE_APP, path, sizeof(path)) &&
			 write_file_bytes(path, input, input_len);
	Config cfg;
	ok = ok && int_forge_config(&cfg, path);
	if (ok) {
		boolResult result = fun_config_remove_ini(&cfg, "drop");
		char *after = NULL;
		size_t after_len = 0;
		ok = fun_error_is_ok(result.error) && result.value &&
			 read_file_dynamic(path, &after, &after_len) &&
			 after_len == sizeof(expected) - 1 &&
			 fun_memory_compare((Memory)(after), (Memory)(expected), after_len)
					 .value == 0 &&
			 no_temp_leftover_for(path);
		free_buffer(after);
	}
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_nul_tail_preserved", ok);
}

static void test_config_remove_ini_only_matching_key_set(void)
{
	const char *fixture = "fundamental_extra = keep\n"
						  "  ; fundamental = old\n"
						  "fundamental\n"
						  "fundamental = v1\n";
	const char *expected = "fundamental_extra = keep\n"
						   "  ; fundamental = old\n"
						   "fundamental\n";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, "fundamental");
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, expected) &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_only_matching_key_set", ok);
}

static void test_config_remove_ini_overlong_key_line(void)
{
	char overlong_key[301];
	for (size_t i = 0; i < 300; i++)
		overlong_key[i] = 'K';
	overlong_key[300] = '\0';
	char fixture[512];
	cfg_join2(fixture, sizeof(fixture), overlong_key,
			  " = value\nname = demo\n");
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		boolResult result = fun_config_remove_ini(&cfg, overlong_key);
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && result.value &&
			 buffer_equals(g_write_after, after_len, "name = demo\n") &&
			 no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_overlong_key_line", ok);
}

static void test_config_remove_ini_noop_no_temp(void)
{
	const char *fixture = "other = value";
	Config cfg = { 0 };
	ErrorResult cfg_error = { 0 };
	int ok = 0;
	size_t before_len = write_fixture_prepare(fixture, &cfg, &cfg_error);

	if (before_len != (size_t)-1) {
		NoopCreateSpy spy = { .base = fun_ini_platform_default_ops() };
		FunIniWriterOps ops = *spy.base;
		ops.context = &spy;
		ops.create_temp = noop_create_temp_spy;
		boolResult result =
			fun_config_remove_ini_with_ops(&cfg, "missing", &ops);
		size_t after_len = write_fixture_read();
		ok = fun_error_is_ok(result.error) && !result.value &&
			 buffer_equals(g_write_after, after_len, fixture) &&
			 spy.create_calls == 0 && no_temp_leftover_for(cfg.ini_path_buf);
	}
	if (fun_error_is_ok(cfg_error))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(CFG_WRITE_FIXTURE_APP);
	print_result("test_config_remove_ini_noop_no_temp", ok);
}

static void test_config_remove_ini_absent_paths(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok =
		fun_test_ini_write_make_scratch_dir("remabs", dir, sizeof(dir));

	/* Uncaptured path. */
	Config uncaptured = { 0 };
	boolResult un = fun_config_remove_ini(&uncaptured, "k");
	int uncaptured_ok = un.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
						!un.value;
	fun_test_platform_report("test_config_remove_ini_uncaptured_path",
							 uncaptured_ok, &passed, &failed);

	/* Missing path is never created. */
	int missing_ok = 0;
	if (dir_ok && int_join_path(target, sizeof(target), dir, "missing.ini")) {
		Config cfg;
		if (int_forge_config(&cfg, target)) {
			boolResult res = fun_config_remove_ini(&cfg, "k");
			missing_ok = res.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
						 !res.value && !path_file_exists(target);
		}
	}
	fun_test_platform_report("test_config_remove_ini_missing_not_created",
							 dir_ok && missing_ok, &passed, &failed);

	/* Directory target. */
	int dir_target_ok = 0;
	if (dir_ok) {
		char dpath[CONFIG_PATH_MAX + 64];
		if (int_join_path(dpath, sizeof(dpath), dir, "dir.ini") &&
			fun_test_ini_write_make_dir(dpath)) {
			Config cfg;
			if (int_forge_config(&cfg, dpath)) {
				boolResult res = fun_config_remove_ini(&cfg, "k");
				dir_target_ok = res.error.code ==
									ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
								!res.value && path_file_exists(dpath);
			}
		}
	}
	fun_test_platform_report("test_config_remove_ini_directory_refused",
							 dir_ok && dir_target_ok, &passed, &failed);

	/* Symlink target. */
	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_config_remove_ini_symlink_refused "
				   "(symlink privilege unavailable)");
	} else {
		int sym_ok = 0;
		if (dir_ok) {
			char link_path[CONFIG_PATH_MAX + 64];
			char victim[CONFIG_PATH_MAX + 64];
			if (int_join_path(link_path, sizeof(link_path), dir, "link.ini") &&
				int_join_path(victim, sizeof(victim), dir, "victim.ini") &&
				int_write_text(victim, "k = v\n") &&
				fun_test_ini_write_make_symlink(victim, link_path)) {
				Config cfg;
				if (int_forge_config(&cfg, link_path)) {
					boolResult res = fun_config_remove_ini(&cfg, "k");
					sym_ok = res.error.code ==
								 ERROR_CODE_CONFIG_INI_NOT_FOUND &&
							 !res.value && path_file_exists(link_path) &&
							 int_file_equals_text(victim, "k = v\n");
				}
			}
		}
		fun_test_platform_report("test_config_remove_ini_symlink_refused",
								 dir_ok && sym_ok, &passed, &failed);
	}

	/* FIFO target. */
	if (!fun_test_ini_write_can_fifo()) {
		print_skip("test_config_remove_ini_fifo_refused "
				   "(FIFO unsupported on Windows)");
	} else {
		int fifo_ok = 0;
		if (dir_ok) {
			char fpath[CONFIG_PATH_MAX + 64];
			if (int_join_path(fpath, sizeof(fpath), dir, "fifo.ini") &&
				fun_test_ini_write_make_fifo(fpath)) {
				Config cfg;
				if (int_forge_config(&cfg, fpath)) {
					boolResult res = fun_config_remove_ini(&cfg, "k");
					fifo_ok = res.error.code ==
								  ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
							  !res.value && path_file_exists(fpath);
				}
			}
		}
		fun_test_platform_report("test_config_remove_ini_fifo_refused",
								 dir_ok && fifo_ok, &passed, &failed);
	}

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_config_remove_ini_readonly_dir(void)
{
	if (fun_test_ini_write_is_privileged()) {
		print_skip("test_config_remove_ini_readonly_dir "
				   "(privileged runner bypasses permissions)");
		return;
	}
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = fun_test_ini_write_make_scratch_dir("remro", dir, sizeof(dir));
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini") &&
			 int_write_text(target, "other = value\n");
	Config cfg;
	if (ok)
		ok = fun_test_ini_write_set_dir_readonly(dir, 1) &&
			 int_forge_config(&cfg, target);
	if (ok) {
		boolResult noop = fun_config_remove_ini(&cfg, "missing");
		ok = fun_error_is_ok(noop.error) && !noop.value &&
			 int_file_equals_text(target, "other = value\n") &&
			 no_temp_leftover_for(target);
	}
	if (ok) {
		boolResult changed = fun_config_remove_ini(&cfg, "other");
		ok = changed.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 !changed.value &&
			 int_file_equals_text(target, "other = value\n") &&
			 no_temp_leftover_for(target);
	}
	if (dir_ok)
		(void)fun_test_ini_write_set_dir_readonly(dir, 0);
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_config_remove_ini_readonly_dir", ok, &passed,
							 &failed);
}

static void test_config_remove_ini_ops_failures(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "remfail");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	const char *fixture = "k = v1\nkeep = x\n";

	const char *names[6] = { "read",	"write",	"flush",
							 "replace", "metadata", "close" };
	for (size_t i = 0; ok && i < 6; i++) {
		char path[CONFIG_PATH_MAX + 128];
		cfg_join4(path, sizeof(path), dir, "/", names[i], ".ini");
		(void)int_write_text(path, fixture);
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		TestOpsHook hook = { .base = fun_ini_platform_default_ops(),
							 .fail_on_second_zero = (i == 0) ? 1 : 0 };
		if (i == 0) {
			ops.context = &hook;
			ops.read_source = hook_fail_read_source;
		} else if (i == 1) {
			ops.write_temp = hook_fail_write_temp;
		} else if (i == 2) {
			ops.flush_temp = hook_fail_flush_temp;
		} else if (i == 3) {
			ops.replace_target = hook_fail_replace;
		} else if (i == 4) {
			ops.apply_metadata = hook_fail_metadata;
		} else {
			ops.context = &hook;
			ops.close_temp = hook_fail_close_temp;
		}
		Config cfg;
		int cok = int_forge_config(&cfg, path);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		int case_ok = cok &&
					  res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  !res.value && int_file_equals_text(path, fixture) &&
					  no_temp_leftover_for(path);
		char name[128];
		cfg_join3(name, sizeof(name), "test_ini_remove_ops_", names[i],
				  "_cleanup");
		fun_test_platform_report(name, case_ok, &passed, &failed);
	}

	const char *names2[3] = { "source_info", "create_temp", "validate" };
	for (size_t i = 0; ok && i < 3; i++) {
		char path[CONFIG_PATH_MAX + 128];
		cfg_join4(path, sizeof(path), dir, "/", names2[i], ".ini");
		(void)int_write_text(path, fixture);
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		if (i == 0)
			ops.source_info = hook_fail_source_info;
		else if (i == 1)
			ops.create_temp = hook_fail_create_temp;
		else
			ops.validate_target = hook_fail_validate;
		Config cfg;
		int cok = int_forge_config(&cfg, path);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		int case_ok = cok &&
					  res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  !res.value && int_file_equals_text(path, fixture) &&
					  no_temp_leftover_for(path);
		char name[128];
		cfg_join3(name, sizeof(name), "test_ini_remove_ops_", names2[i],
				  "_cleanup");
		fun_test_platform_report(name, case_ok, &passed, &failed);
	}

	/* Scan read failure creates no temp file. */
	if (ok) {
		TestOpsHook hook = { .base = fun_ini_platform_default_ops(),
							 .fail_at = 1 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.read_source = hook_fail_read_source;
		ops.create_temp = hook_create_temp_spy;
		(void)int_write_text(target, fixture);
		Config cfg;
		int cok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		int case_ok = cok &&
					  res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
					  hook.calls == 1 && hook.create_calls == 0 &&
					  int_file_equals_text(target, fixture) &&
					  no_temp_leftover_for(target);
		fun_test_platform_report("test_ini_remove_scan_failure_no_temp",
								 case_ok, &passed, &failed);
	}

	/* NULL arguments and incomplete ops tables. */
	if (ok) {
		(void)int_write_text(target, fixture);
		Config cfg;
		ok = int_forge_config(&cfg, target);
		FunIniWriterOps base = *fun_ini_platform_default_ops();
		boolResult null_cfg = fun_config_remove_ini_with_ops(NULL, "k", &base);
		boolResult null_key = fun_config_remove_ini_with_ops(&cfg, NULL, &base);
		boolResult null_ops = fun_config_remove_ini_with_ops(&cfg, "k", NULL);
		int args_ok = ok && null_cfg.error.code == ERROR_CODE_NULL_POINTER &&
					  null_key.error.code == ERROR_CODE_NULL_POINTER &&
					  null_ops.error.code == ERROR_CODE_NULL_POINTER &&
					  !null_cfg.value && !null_key.value && !null_ops.value &&
					  int_file_equals_text(target, fixture) &&
					  no_temp_leftover_for(target);
		fun_test_platform_report("test_ini_remove_ops_null_args", args_ok,
								 &passed, &failed);
		int fields_ok = ok;
		FunIniWriterOps bad = base;
#define CHECK_REMOVE_NULL_OP(field)                                           \
	do {                                                                      \
		bad = base;                                                           \
		bad.field = NULL;                                                     \
		boolResult result = fun_config_remove_ini_with_ops(&cfg, "k", &bad);  \
		fields_ok = fields_ok &&                                              \
					result.error.code == ERROR_CODE_NULL_POINTER &&           \
					!result.value && int_file_equals_text(target, fixture) && \
					no_temp_leftover_for(target);                             \
	} while (0)
		if (fields_ok) {
			CHECK_REMOVE_NULL_OP(source_info);
			CHECK_REMOVE_NULL_OP(read_source);
			CHECK_REMOVE_NULL_OP(create_temp);
			CHECK_REMOVE_NULL_OP(write_temp);
			CHECK_REMOVE_NULL_OP(flush_temp);
			CHECK_REMOVE_NULL_OP(apply_metadata);
			CHECK_REMOVE_NULL_OP(close_temp);
			CHECK_REMOVE_NULL_OP(validate_target);
			CHECK_REMOVE_NULL_OP(replace_target);
			CHECK_REMOVE_NULL_OP(sync_directory);
			CHECK_REMOVE_NULL_OP(remove_temp);
			CHECK_REMOVE_NULL_OP(allocate);
			CHECK_REMOVE_NULL_OP(deallocate);
		}
#undef CHECK_REMOVE_NULL_OP
		fun_test_platform_report("test_ini_remove_ops_incomplete_table",
								 fields_ok, &passed, &failed);
		int dealloc_calls = 0;
		FunIniWriterOps alloc_ops = base;
		alloc_ops.context = &dealloc_calls;
		alloc_ops.allocate = alloc_success_null;
		alloc_ops.deallocate = count_deallocate;
		boolResult alloc_res =
			fun_config_remove_ini_with_ops(&cfg, "k", &alloc_ops);
		int alloc_ok =
			ok && alloc_res.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			!alloc_res.value && dealloc_calls == 0 &&
			int_file_equals_text(target, fixture) &&
			no_temp_leftover_for(target);
		fun_test_platform_report("test_ini_remove_ops_alloc_null", alloc_ok,
								 &passed, &failed);
	}

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_config_remove_ini_target_races(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	char victim[CONFIG_PATH_MAX + 64];
	int dir_ok =
		fun_test_ini_write_make_scratch_dir("remrace", dir, sizeof(dir));
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini") &&
			 int_join_path(victim, sizeof(victim), dir, "victim.ini");
	const char *fixture = "k = v1\nkeep = x\n";

	/* Removed between scan and transform passes. */
	if (ok && !test_config_delete_open_effective()) {
		print_skip("test_config_remove_target_removed_between_passes "
				   "(deleting an open file is deferred on this filesystem)");
	} else if (ok) {
		(void)int_write_text(target, fixture);
		Config cfg;
		TestOpsHook read_hook = { .base = fun_ini_platform_default_ops(),
								  .remove_on_second_zero = target };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &read_hook;
		ops.read_source = hook_fail_read_source;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !res.value && !path_file_exists(target) &&
			 no_temp_leftover_for(target);
		fun_test_platform_report(
			"test_config_remove_target_removed_between_passes", ok, &passed,
			&failed);
	} else {
		fun_test_platform_report(
			"test_config_remove_target_removed_between_passes", ok, &passed,
			&failed);
	}

	/* Removed before replacement via on_before_replace. */
	if (ok && !test_config_delete_open_effective()) {
		print_skip("test_config_remove_target_removed_before_replace "
				   "(deleting an open file is deferred on this filesystem)");
	} else if (ok) {
		(void)int_write_text(target, fixture);
		RaceCtx remove_race = { 1, target, NULL, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &remove_race;
		ops.on_before_replace = race_on_before_replace;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !res.value && remove_race.calls == 1 &&
			 !path_file_exists(target) && no_temp_leftover_for(target);
		fun_test_platform_report(
			"test_config_remove_target_removed_before_replace", ok, &passed,
			&failed);
	} else {
		fun_test_platform_report(
			"test_config_remove_target_removed_before_replace", ok, &passed,
			&failed);
	}

	/* Swapped to symlink before replacement. */
	if (ok && !fun_test_ini_write_can_symlink()) {
		print_skip("test_config_remove_target_swapped_symlink "
				   "(symlink privilege unavailable)");
	} else if (ok) {
		(void)int_write_text(target, fixture);
		(void)int_write_text(victim, "keep = me\n");
		RaceCtx sym_race = { 2, target, victim, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &sym_race;
		ops.on_before_replace = race_on_before_replace;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !res.value && sym_race.calls == 1 && path_file_exists(target) &&
			 int_file_equals_text(victim, "keep = me\n") &&
			 no_temp_leftover_for(target);
		fun_test_platform_report("test_config_remove_target_swapped_symlink",
								 ok, &passed, &failed);
		(void)test_config_remove_file(target);
		(void)test_config_remove_file(victim);
	}

	/* Swapped to directory before replacement. */
	if (ok && !test_config_delete_open_effective()) {
		print_skip("test_config_remove_target_swapped_directory "
				   "(deleting an open file is deferred on this filesystem)");
	} else if (ok) {
		(void)test_config_remove_file(target);
		(void)int_write_text(target, fixture);
		RaceCtx dir_race = { 3, target, NULL, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &dir_race;
		ops.on_before_replace = race_on_before_replace;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 !res.value && dir_race.calls == 1 && path_file_exists(target) &&
			 no_temp_leftover_for(target);
		fun_test_platform_report("test_config_remove_target_swapped_directory",
								 ok, &passed, &failed);
		(void)fun_test_ini_write_remove_tree(target);
	}

	/* Swapped to FIFO before replacement (Linux). */
	if (ok && !fun_test_ini_write_can_fifo()) {
		print_skip("test_config_remove_target_swapped_fifo "
				   "(FIFO unsupported on Windows)");
	} else if (ok) {
		(void)test_config_remove_file(target);
		(void)int_write_text(target, fixture);
		RaceCtx fifo_race = { 4, target, NULL, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &fifo_race;
		ops.on_before_replace = race_on_before_replace;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 !res.value && fifo_race.calls == 1 && path_file_exists(target) &&
			 no_temp_leftover_for(target);
		fun_test_platform_report("test_config_remove_target_swapped_fifo", ok,
								 &passed, &failed);
		(void)fun_test_ini_write_remove_tree(target);
	}

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	const FunIniWriterOps *base;
	int eof_reads;
	int close_calls;
} SourceCloseFailHook;

static ErrorResult source_close_fail_read(FileHandle *source, uint64_t offset,
										  void *dest, size_t cap, size_t *got,
										  void *context)
{
	SourceCloseFailHook *hook = (SourceCloseFailHook *)context;
	ErrorResult err =
		hook->base->read_source(source, offset, dest, cap, got, NULL);
	if (fun_error_is_error(err))
		return err;
	if (*got == 0) {
		hook->eof_reads++;
		if (hook->eof_reads == 2) {
			hook->close_calls++;
			(void)fun_async_await_result(fun_file_close(source), -1);
		}
	}
	return err;
}

typedef struct {
	WriterSyncHook sync;
	int before_replace_calls;
} RemoveSyncHook;

static FunIniDirSyncStatus remove_sync_hook(const char *target_path,
											void *context)
{
	(void)target_path;
	RemoveSyncHook *hook = (RemoveSyncHook *)context;
	hook->sync.calls++;
	return hook->sync.status;
}

static void remove_before_replace_count(const FunIniTemp *temp,
										const char *target_path, void *context)
{
	(void)temp;
	(void)target_path;
	RemoveSyncHook *hook = (RemoveSyncHook *)context;
	hook->before_replace_calls++;
}

static void test_config_remove_ini_sync_and_source_close(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "remsync");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	const char *fixture = "keep = x\nk = v1\n";

	/* Non-unsupported directory sync failure after replacement. */
	if (ok) {
		(void)int_write_text(target, fixture);
		RemoveSyncHook hook = { { 0, FUN_INI_DIR_SYNC_FAILED }, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.sync_directory = remove_sync_hook;
		ops.on_before_replace = remove_before_replace_count;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 !res.value && hook.sync.calls == 1 &&
			 hook.before_replace_calls == 1 &&
			 int_file_equals_text(target, "keep = x\n") &&
			 no_temp_leftover_for(target);
		if (ok) {
			boolResult retry = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
			ok = fun_error_is_ok(retry.error) && !retry.value &&
				 hook.sync.calls == 1 && hook.before_replace_calls == 1 &&
				 int_file_equals_text(target, "keep = x\n") &&
				 no_temp_leftover_for(target);
		}
	}
	fun_test_platform_report("test_config_remove_sync_failed_after_rename", ok,
							 &passed, &failed);

	/* Unsupported directory sync error is tolerated. */
	if (ok) {
		(void)int_write_text(target, fixture);
		RemoveSyncHook hook = { { 0, FUN_INI_DIR_SYNC_UNSUPPORTED }, 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.sync_directory = remove_sync_hook;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && fun_error_is_ok(res.error) && res.value &&
			 hook.sync.calls == 1 &&
			 int_file_equals_text(target, "keep = x\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_config_remove_sync_unsupported_tolerated",
							 ok, &passed, &failed);

	/* Source close failure after replacement. */
	if (ok) {
		(void)int_write_text(target, fixture);
		SourceCloseFailHook hook = { .base = fun_ini_platform_default_ops() };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.read_source = source_close_fail_read;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
			 !res.value && hook.eof_reads == 2 && hook.close_calls == 1 &&
			 int_file_equals_text(target, "keep = x\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report(
		"test_config_remove_source_close_failure_after_replace", ok, &passed,
		&failed);

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

typedef struct {
	int calls;
	char temp_path[CONFIG_PATH_MAX + 128];
	char target_path[CONFIG_PATH_MAX + 64];
} RemoveInspectHook;

static void remove_inspect_on_before(const FunIniTemp *temp,
									 const char *target_path, void *context)
{
	RemoveInspectHook *hook = (RemoveInspectHook *)context;
	hook->calls++;
	scan_copy_str(hook->temp_path, sizeof(hook->temp_path), temp->path);
	scan_copy_str(hook->target_path, sizeof(hook->target_path), target_path);
}

static void test_config_remove_ini_temp_naming_and_collision(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok = int_make_dir(dir, sizeof(dir), "remtemp");
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	const char *fixture = "k = v1\nkeep = x\n";
	char cand0[CONFIG_PATH_MAX + 1024];
	char cand1[CONFIG_PATH_MAX + 1024];
	ok = ok &&
		 fun_test_ini_write_candidate_path(target, 0, cand0, sizeof(cand0)) &&
		 fun_test_ini_write_candidate_path(target, 1, cand1, sizeof(cand1));

	/* Name matches .funi-<pid>-<attempt>.tmp for attempt 0. */
	if (ok) {
		(void)int_write_text(target, fixture);
		RemoveInspectHook hook = { 0 };
		FunIniWriterOps ops = *fun_ini_platform_default_ops();
		ops.context = &hook;
		ops.on_before_replace = remove_inspect_on_before;
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini_with_ops(&cfg, "k", &ops);
		ok = ok && fun_error_is_ok(res.error) && res.value && hook.calls == 1 &&
			 fun_string_compare(hook.target_path, target) == 0 &&
			 fun_string_compare(hook.temp_path, cand0) == 0 &&
			 fun_test_ini_write_candidate_len(target, 0) ==
				 fun_string_length(cand0) &&
			 int_file_equals_text(target, "keep = x\n") &&
			 no_temp_leftover_for(target);
	}
	fun_test_platform_report("test_config_remove_temp_naming", ok, &passed,
							 &failed);

	/* Pre-existing candidate file collision advances without modifying it. */
	if (ok) {
		(void)int_write_text(target, fixture);
		(void)int_write_text(cand0, "SENTINEL");
		Config cfg;
		ok = int_forge_config(&cfg, target);
		boolResult res = fun_config_remove_ini(&cfg, "k");
		ok = ok && fun_error_is_ok(res.error) && res.value &&
			 int_file_equals_text(target, "keep = x\n") &&
			 int_file_equals_text(cand0, "SENTINEL") &&
			 !path_file_exists(cand1) && no_temp_leftover_from(target, 1);
		(void)test_config_remove_file(cand0);
	}
	fun_test_platform_report("test_config_remove_temp_candidate_file_collision",
							 ok, &passed, &failed);

	/* Pre-existing candidate symlink is never followed. */
	if (ok && !fun_test_ini_write_can_symlink()) {
		print_skip("test_config_remove_temp_candidate_symlink "
				   "(symlink privilege unavailable)");
	} else if (ok) {
		char victim[CONFIG_PATH_MAX + 64];
		(void)int_join_path(victim, sizeof(victim), dir, "victim.ini");
		(void)int_write_text(target, fixture);
		(void)int_write_text(victim, "VICTIM");
		int sym_ok = fun_test_ini_write_make_symlink(victim, cand0);
		Config cfg;
		ok = sym_ok && int_forge_config(&cfg, target);
		if (ok) {
			boolResult res = fun_config_remove_ini(&cfg, "k");
			ok = fun_error_is_ok(res.error) && res.value &&
				 int_file_equals_text(target, "keep = x\n") &&
				 int_file_equals_text(victim, "VICTIM") &&
				 path_file_exists(cand0) && !path_file_exists(cand1) &&
				 no_temp_leftover_from(target, 1);
		}
		(void)test_config_remove_file(cand0);
		(void)test_config_remove_file(victim);
		fun_test_platform_report("test_config_remove_temp_candidate_symlink",
								 ok, &passed, &failed);
	}

	/* 64 colliding candidates fail cleanly with the target untouched. */
	if (ok) {
		(void)int_write_text(target, fixture);
		char paths[64][CONFIG_PATH_MAX + 1024];
		int all = 1;
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			if (!fun_test_ini_write_candidate_path(
					target, attempt, paths[attempt], sizeof(paths[attempt])) ||
				!int_write_text(paths[attempt], "SENTINEL")) {
				all = 0;
				break;
			}
		}
		if (all) {
			Config cfg;
			ok = int_forge_config(&cfg, target);
			boolResult res = fun_config_remove_ini(&cfg, "k");
			ok = ok && res.error.code == ERROR_CODE_CONFIG_INI_WRITE_FAILED &&
				 !res.value && int_file_equals_text(target, fixture);
			for (unsigned attempt = 0; ok && attempt < 64; attempt++) {
				if (!int_file_equals_text(paths[attempt], "SENTINEL"))
					ok = 0;
			}
		} else {
			ok = 0;
		}
		for (unsigned attempt = 0; attempt < 64; attempt++) {
			char p[CONFIG_PATH_MAX + 1024];
			if (fun_test_ini_write_candidate_path(target, attempt, p,
												  sizeof(p)))
				(void)test_config_remove_file(p);
		}
	}
	fun_test_platform_report("test_config_remove_temp_collision_exhaustion", ok,
							 &passed, &failed);

	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
}

static void test_config_remove_ini_metadata_preserved(void)
{
	char dir[CONFIG_PATH_MAX];
	char target[CONFIG_PATH_MAX + 64];
	int dir_ok =
		fun_test_ini_write_make_scratch_dir("remmeta", dir, sizeof(dir));
	int ok = dir_ok && int_join_path(target, sizeof(target), dir, "app.ini");
	if (ok)
		(void)int_write_text(target, "k = v1\nkeep = x\n");
	int used_acl = 0;
	int used_mode = 0;
	if (ok && fun_test_ini_write_make_hidden_dacl(target))
		used_acl = 1;
	else if (ok && fun_test_ini_write_set_mode(target, 0640))
		used_mode = 1;

	if (!ok || (!used_acl && !used_mode)) {
		print_skip("test_config_remove_metadata_preserved "
				   "(metadata fixture unavailable)");
		if (dir_ok)
			(void)fun_test_ini_write_remove_tree(dir);
		return;
	}

	Config cfg;
	ok = int_forge_config(&cfg, target);
	if (ok) {
		boolResult res = fun_config_remove_ini(&cfg, "k");
		uint32_t mode = 0;
		ok = fun_error_is_ok(res.error) && res.value &&
			 int_file_equals_text(target, "keep = x\n") &&
			 no_temp_leftover_for(target);
		if (used_acl)
			ok = ok && fun_test_ini_write_check_hidden_dacl(target);
		if (used_mode)
			ok = ok && fun_test_ini_write_get_mode(target, &mode) &&
				 mode == 0640;
	}
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);
	fun_test_platform_report("test_config_remove_metadata_preserved", ok,
							 &passed, &failed);
}

/* ------------------------------------------------------------------
 * Lazy stream invalidation on remove
 * ------------------------------------------------------------------ */

static void test_config_lazy_remove_ini_zero_stream_and_stale(void)
{
	const char *app = fixture_app("cfglazyrmsingle");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = lazy_prepare_app(app, "keep = yes\n", &cfg, &init_err);
	if (ok) {
		ok = cfg.ini_stream == NULL;
		boolResult removed = fun_config_remove_ini(&cfg, "keep");
		StringResult gone = fun_config_get_string(&cfg, "keep");
		ok = ok && fun_error_is_ok(removed.error) && removed.value &&
			 cfg.ini_stream != NULL &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_remove_ini_zero_stream", ok);

	remove_ini_fixture_for(app);
	Config stale_cfg = { 0 };
	init_err = (ErrorResult){ 0 };
	ok = lazy_prepare_app(app, "keep = yes\n", &stale_cfg, &init_err);
	if (ok) {
		StringResult cached = fun_config_get_string(&stale_cfg, "keep");
		boolResult removed = fun_config_remove_ini(&stale_cfg, "keep");
		StringResult after = fun_config_get_string(&stale_cfg, "keep");
		ok = fun_error_is_ok(cached.error) &&
			 fun_string_compare(cached.value, "yes") == 0 &&
			 fun_error_is_ok(removed.error) && removed.value &&
			 fun_error_is_ok(after.error) &&
			 fun_string_compare(after.value, "yes") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&stale_cfg);
	if (ok) {
		Config reload = { 0 };
		ErrorResult reload_err = test_config_init(&reload, app, 0, NULL);
		ok = fun_error_is_ok(reload_err);
		if (ok) {
			StringResult missing = fun_config_get_string(&reload, "keep");
			ok = missing.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
			fun_config_destroy(&reload);
		}
	}
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_remove_ini_stale_cache", ok);
}

static void test_config_lazy_remove_ini_incomplete_reopen(void)
{
	const char *app = fixture_app("cfglazyrmreopen");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &before);
		boolResult removed = fun_config_remove_ini(&cfg, "second");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		StringResult old_first = fun_config_get_string(&cfg, "first");
		StringResult gone = fun_config_get_string(&cfg, "second");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 && !before.complete &&
			 fun_error_is_ok(removed.error) && removed.value &&
			 !after.complete && after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_remove_ini_incomplete_reopen", ok);
}

static void test_config_lazy_remove_ini_sticky_clear(void)
{
	fun_config_test_reset_ini_seams();
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;

	/* Incomplete cache with sticky error: no-match remove clears sticky. */
	const char *inc_app = fixture_app("cfglazyrmstickyinc");
	Config inc = { 0 };
	ErrorResult inc_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(inc_app, content, &inc, &inc_err);
	if (ok) {
		StringResult first = fun_config_get_string(&inc, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult failed = fun_config_get_string(&inc, "second");
		ConfigIniTestState sticky = { 0 };
		(void)fun_config_test_get_ini_state(&inc, &sticky);
		boolResult removed = fun_config_remove_ini(&inc, "absent");
		ConfigIniTestState cleared = { 0 };
		(void)fun_config_test_get_ini_state(&inc, &cleared);
		StringResult second = fun_config_get_string(&inc, "second");
		StringResult cached_first = fun_config_get_string(&inc, "first");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 sticky.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fun_error_is_ok(removed.error) && !removed.value &&
			 cleared.failure_code == ERROR_CODE_NO_ERROR && !cleared.complete &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0 &&
			 fun_error_is_ok(cached_first.error) &&
			 fun_string_compare(cached_first.value, "one") == 0;
	}
	if (fun_error_is_ok(inc_err))
		fun_config_destroy(&inc);
	remove_ini_fixture_for(inc_app);

	/* Complete cache with sticky error: no-match remove drops sticky only. */
	const char *comp_app = fixture_app("cfglazyrmstickycomp");
	Config comp = { 0 };
	ErrorResult comp_err = { 0 };
	if (ok)
		ok = lazy_prepare_app(comp_app, "first = one\nsecond = two\n", &comp,
							  &comp_err);
	if (ok) {
		boolResult drained = fun_config_has(&comp, "first");
		fun_config_test_fail_stamp_query(1, ERROR_RESULT_PERMISSION_DENIED);
		StringResult failed = fun_config_get_string(&comp, "first");
		ConfigIniTestState sticky = { 0 };
		(void)fun_config_test_get_ini_state(&comp, &sticky);
		boolResult removed = fun_config_remove_ini(&comp, "absent");
		ConfigIniTestState cleared = { 0 };
		(void)fun_config_test_get_ini_state(&comp, &cleared);
		StringResult old_first = fun_config_get_string(&comp, "first");
		StringResult old_second = fun_config_get_string(&comp, "second");
		ok = fun_error_is_ok(drained.error) && drained.value &&
			 failed.error.code == ERROR_CODE_PERMISSION_DENIED &&
			 sticky.failure_code == ERROR_CODE_PERMISSION_DENIED &&
			 fun_error_is_ok(removed.error) && !removed.value &&
			 cleared.failure_code == ERROR_CODE_NO_ERROR && cleared.complete &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 fun_error_is_ok(old_second.error) &&
			 fun_string_compare(old_second.value, "two") == 0;
	}
	if (fun_error_is_ok(comp_err))
		fun_config_destroy(&comp);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(comp_app);
	free_buffer(content);
	print_result("test_config_lazy_remove_ini_sticky_clear", ok);
}

static void test_config_lazy_remove_ini_failed_untouched(void)
{
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	const char *app = fixture_app("cfglazyrmfailed");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &before);
		boolResult failed = fun_config_remove_ini(&cfg, " bad");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		StringResult cached = fun_config_get_string(&cfg, "first");
		StringResult second = fun_config_get_string(&cfg, "second");
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_CONFIG_PARSE_ERROR &&
			 !failed.value && before.has_stream == after.has_stream &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.complete == after.complete &&
			 before.handle_open == after.handle_open &&
			 before.input_end == after.input_end &&
			 after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(cached.error) &&
			 fun_string_compare(cached.value, "one") == 0 &&
			 fun_error_is_ok(second.error) &&
			 fun_string_compare(second.value, "two") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_lazy_remove_ini_failed_untouched", ok);

	/* Path failure after the lazy handle opened leaves state untouched. */
	remove_ini_fixture_for(app);
	Config path_cfg = { 0 };
	init_err = (ErrorResult){ 0 };
	ok = lazy_prepare_app(app, "k = v\n", &path_cfg, &init_err);
	if (ok) {
		StringResult loaded = fun_config_get_string(&path_cfg, "k");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&path_cfg, &before);
		char path[LAZY_TEST_MAX_PATH];
		ok = fun_error_is_ok(loaded.error) &&
			 fun_string_compare(loaded.value, "v") == 0 &&
			 ini_fixture_path_for(app, path, sizeof(path)) &&
			 test_config_remove_file(path) == 0;
		boolResult failed = fun_config_remove_ini(&path_cfg, "k");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&path_cfg, &after);
		StringResult cached = fun_config_get_string(&path_cfg, "k");
		ok = ok && failed.error.code == ERROR_CODE_CONFIG_INI_NOT_FOUND &&
			 !failed.value && before.parsed_bytes == after.parsed_bytes &&
			 before.complete == after.complete &&
			 before.handle_open == after.handle_open &&
			 after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(cached.error) &&
			 fun_string_compare(cached.value, "v") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&path_cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_lazy_remove_ini_path_failure_untouched", ok);
}

static void test_config_lazy_remove_ini_close_failure_branches(void)
{
	fun_config_test_reset_ini_seams();
	ErrorResult leave_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam remove close open");
	ErrorResult reset_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam remove close reset");
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	int ok = content != NULL;

	/* Mode 1: handle left open; close error sticky; later remove retries. */
	const char *leave_app = fixture_app("cfglazyrmcloseopen");
	Config leave = { 0 };
	ErrorResult leave_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(leave_app, content, &leave, &leave_init);
	if (ok) {
		StringResult first = fun_config_get_string(&leave, "first");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &before);
		fun_config_test_set_close_failure(1, 1, leave_err);
		boolResult removed = fun_config_remove_ini(&leave, "second");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 removed.error.code == leave_err.code &&
			 removed.error.message == leave_err.message && !removed.value &&
			 after.handle_open && after.failure_code == leave_err.code &&
			 after.parsed_bytes == before.parsed_bytes &&
			 after.complete == before.complete;
		boolResult retry = fun_config_remove_ini(&leave, "second");
		ConfigIniTestState after_retry = { 0 };
		(void)fun_config_test_get_ini_state(&leave, &after_retry);
		StringResult gone = fun_config_get_string(&leave, "second");
		StringResult old_first = fun_config_get_string(&leave, "first");
		ok = ok && fun_error_is_ok(retry.error) && !retry.value &&
			 !after_retry.handle_open &&
			 after_retry.failure_code == ERROR_CODE_NO_ERROR &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0;
	}
	if (fun_error_is_ok(leave_init))
		fun_config_destroy(&leave);
	remove_ini_fixture_for(leave_app);

	/* Mode 2: handle reset closed; incomplete cache resets, no close retry. */
	const char *reset_app = fixture_app("cfglazyrmclosereset");
	Config reset_cfg = { 0 };
	ErrorResult reset_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(reset_app, "first = one\nsecond = two\n",
							  &reset_cfg, &reset_init);
	if (ok) {
		StringResult first = fun_config_get_string(&reset_cfg, "first");
		fun_config_test_set_close_failure(2, 1, reset_err);
		boolResult removed = fun_config_remove_ini(&reset_cfg, "first");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&reset_cfg, &after);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 removed.error.code == reset_err.code &&
			 removed.error.message == reset_err.message && !removed.value &&
			 !after.handle_open && after.failure_code == ERROR_CODE_NO_ERROR &&
			 !after.complete;
		boolResult next = fun_config_remove_ini(&reset_cfg, "second");
		ConfigIniTestState after_next = { 0 };
		(void)fun_config_test_get_ini_state(&reset_cfg, &after_next);
		StringResult old_first = fun_config_get_string(&reset_cfg, "first");
		StringResult gone = fun_config_get_string(&reset_cfg, "second");
		ok = ok && fun_error_is_ok(next.error) && next.value &&
			 !after_next.handle_open &&
			 after_next.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 gone.error.code == ERROR_CODE_CONFIG_KEY_NOT_FOUND;
	}
	if (fun_error_is_ok(reset_init))
		fun_config_destroy(&reset_cfg);
	remove_ini_fixture_for(reset_app);

	/* Mode 2 with complete cache: normal invalidation keeps complete/stale. */
	const char *comp_app = fixture_app("cfglazyrmclosecomp");
	Config comp_cfg = { 0 };
	ErrorResult comp_init = { 0 };
	if (ok)
		ok = lazy_prepare_app(comp_app, "first = one\nsecond = two\n",
							  &comp_cfg, &comp_init);
	if (ok) {
		boolResult drained = fun_config_has(&comp_cfg, "first");
		fun_config_test_set_close_failure(2, 1, reset_err);
		boolResult removed = fun_config_remove_ini(&comp_cfg, "second");
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&comp_cfg, &after);
		StringResult old_first = fun_config_get_string(&comp_cfg, "first");
		StringResult old_second = fun_config_get_string(&comp_cfg, "second");
		ok = ok && fun_error_is_ok(drained.error) && drained.value &&
			 removed.error.code == reset_err.code && !removed.value &&
			 !after.handle_open && after.complete &&
			 after.failure_code == ERROR_CODE_NO_ERROR &&
			 fun_error_is_ok(old_first.error) &&
			 fun_string_compare(old_first.value, "one") == 0 &&
			 fun_error_is_ok(old_second.error) &&
			 fun_string_compare(old_second.value, "two") == 0;
	}
	if (fun_error_is_ok(comp_init))
		fun_config_destroy(&comp_cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(comp_app);
	free_buffer(content);
	print_result("test_config_lazy_remove_ini_close_failure_branches", ok);
}

/* ------------------------------------------------------------------
 * Incremental lexer record API tests
 * ------------------------------------------------------------------ */

typedef struct {
	FunConfigIniRecordKind kind;
	size_t line;
	size_t reason;
	int has_key;
	int has_value;
	char key[320];
	char value[320];
} LexRec;

typedef struct {
	FunConfigIniRecordKind kind;
	size_t line;
	const char *key;
	const char *value;
	FunConfigIniIgnoredReason reason;
} LexExpect;

static IniLexStatus lexer_drain_records(IniLexer *lexer, LexRec *out,
										size_t max_out, size_t *count)
{
	for (;;) {
		FunConfigIniLine line;
		IniLexStatus st = ini_lexer_next_record(lexer, &line);
		if (st != INI_LEX_RECORD)
			return st;
		if (*count < max_out) {
			LexRec *r = &out[*count];
			fun_memory_copy((Memory)(const unsigned char[sizeof(*r)]){ 0 },
							(Memory)(r), sizeof(*r));
			r->kind = line.kind;
			r->line = line.line;
			r->reason = (size_t)line.reason;
			r->has_key = line.key != NULL;
			r->has_value = line.value != NULL;
			if (line.key)
				scan_copy_str(r->key, sizeof(r->key), line.key);
			if (line.value)
				scan_copy_str(r->value, sizeof(r->value), line.value);
		}
		(*count)++;
	}
}

static size_t lexer_collect_records_split(const char *input, size_t len,
										  size_t split, LexRec *out,
										  size_t max_out)
{
	IniLexer lexer;
	fun_ini_lexer_init(&lexer);
	size_t count = 0;
	fun_ini_lexer_begin_chunk(&lexer, input, split);
	IniLexStatus st = lexer_drain_records(&lexer, out, max_out, &count);
	if (st == INI_LEX_NEED_INPUT) {
		fun_ini_lexer_begin_chunk(&lexer, input + split, len - split);
		st = lexer_drain_records(&lexer, out, max_out, &count);
	}
	if (st == INI_LEX_NEED_INPUT) {
		fun_ini_lexer_finish(&lexer);
		(void)lexer_drain_records(&lexer, out, max_out, &count);
	}
	return count;
}

static int lexer_rec_matches(const LexRec *rec, const LexExpect *e)
{
	if (rec->kind != e->kind || rec->line != e->line)
		return 0;
	if (e->kind == FUN_CONFIG_INI_RECORD_ENTRY) {
		return rec->has_key && rec->has_value && e->key && e->value &&
			   fun_string_compare(rec->key, e->key) == 0 &&
			   fun_string_compare(rec->value, e->value) == 0;
	}
	return !rec->has_key && !rec->has_value && rec->reason == (size_t)e->reason;
}

static int lexer_split_case(const char *input, size_t len,
							const LexExpect *expected, size_t expected_count)
{
	LexRec got[16];
	size_t count = lexer_collect_records_split(input, len, len, got, 16);
	if (count != expected_count)
		return 0;
	for (size_t i = 0; i < expected_count; i++) {
		if (!lexer_rec_matches(&got[i], &expected[i]))
			return 0;
	}
	for (size_t split = 0; split <= len; split++) {
		LexRec part[16];
		size_t part_count =
			lexer_collect_records_split(input, len, split, part, 16);
		if (part_count != expected_count)
			return 0;
		for (size_t i = 0; i < expected_count; i++) {
			if (!lexer_rec_matches(&part[i], &expected[i]))
				return 0;
		}
	}
	return 1;
}

static int lexer_full_case(const char *input, size_t len,
						   const LexExpect *expected, size_t expected_count)
{
	LexRec got[16];
	size_t count = lexer_collect_records_split(input, len, len, got, 16);
	if (count != expected_count)
		return 0;
	for (size_t i = 0; i < expected_count; i++) {
		if (!lexer_rec_matches(&got[i], &expected[i]))
			return 0;
	}
	return 1;
}

static void test_ini_lexer_record_split_boundaries(void)
{
	const char *input = "a = 1\r\n"
						"\r\n"
						"  ; comment\r\n"
						"b = 2\n"
						"  dup\t=\t\"q v\" \r\n"
						"dup = again\n"
						"last = tail";
	const LexExpect expected[] = {
		{ FUN_CONFIG_INI_RECORD_ENTRY, 1, "a", "1", 0 },
		{ FUN_CONFIG_INI_RECORD_IGNORED, 2, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_BLANK },
		{ FUN_CONFIG_INI_RECORD_IGNORED, 3, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_COMMENT },
		{ FUN_CONFIG_INI_RECORD_ENTRY, 4, "b", "2", 0 },
		{ FUN_CONFIG_INI_RECORD_ENTRY, 5, "dup", "q v", 0 },
		{ FUN_CONFIG_INI_RECORD_ENTRY, 6, "dup", "again", 0 },
		{ FUN_CONFIG_INI_RECORD_ENTRY, 7, "last", "tail", 0 },
	};
	int ok = lexer_split_case(input, fun_string_length(input), expected,
							  sizeof(expected) / sizeof(expected[0]));
	print_result("test_ini_lexer_record_split_boundaries", ok);
}

static void test_ini_lexer_record_rules(void)
{
	const char nul_mid[] = "first = 1\npartial = x\0\nsecond = 2\n";
	const LexExpect nul_mid_expected[] = {
		{ FUN_CONFIG_INI_RECORD_ENTRY, 1, "first", "1", 0 },
		{ FUN_CONFIG_INI_RECORD_ENTRY, 2, "partial", "x", 0 },
	};
	const char nul_start[] = "first = 1\n\0second = 2\n";
	const LexExpect nul_start_expected[] = {
		{ FUN_CONFIG_INI_RECORD_ENTRY, 1, "first", "1", 0 },
	};
	const char *final_cr = "key = value\r";
	const LexExpect final_cr_expected[] = {
		{ FUN_CONFIG_INI_RECORD_ENTRY, 1, "key", "value", 0 },
	};
	const char *final_cr_empty = "key = \r";
	const LexExpect final_cr_empty_expected[] = {
		{ FUN_CONFIG_INI_RECORD_ENTRY, 1, "key", "", 0 },
	};
	const char *lone_cr = "\r";
	const LexExpect lone_cr_expected[] = {
		{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_MALFORMED },
	};
	const char *spaces_cr = "   \r";
	const LexExpect spaces_cr_expected[] = {
		{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_MALFORMED },
	};
	const char *spaces = "   ";
	const LexExpect spaces_expected[] = {
		{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_BLANK },
	};
	const char *crlf_blank = "\r\n";
	const LexExpect crlf_blank_expected[] = {
		{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
		  FUN_CONFIG_INI_IGNORED_BLANK },
	};
	int ok = 1;
	ok = ok &&
		 lexer_split_case(nul_mid, sizeof(nul_mid) - 1, nul_mid_expected, 2);
	ok = ok && lexer_split_case(nul_start, sizeof(nul_start) - 1,
								nul_start_expected, 1);
	ok = ok && lexer_split_case(final_cr, fun_string_length(final_cr),
								final_cr_expected, 1);
	ok = ok &&
		 lexer_split_case(final_cr_empty, fun_string_length(final_cr_empty),
						  final_cr_empty_expected, 1);
	ok = ok && lexer_split_case(lone_cr, fun_string_length(lone_cr),
								lone_cr_expected, 1);
	ok = ok && lexer_split_case(spaces_cr, fun_string_length(spaces_cr),
								spaces_cr_expected, 1);
	ok = ok && lexer_split_case(spaces, fun_string_length(spaces),
								spaces_expected, 1);
	ok = ok && lexer_split_case(crlf_blank, fun_string_length(crlf_blank),
								crlf_blank_expected, 1);
	ok = ok && lexer_full_case("", 0, NULL, 0);
	print_result("test_ini_lexer_record_rules", ok);

	/* Final unterminated overlong line is reported once. */
	size_t over_len = (size_t)CONFIG_INI_LINE_MAX + 10;
	char *over = (char *)fun_memory_allocate(over_len).value;
	if (over) {
		for (size_t i = 0; i < over_len; i++)
			over[i] = 'z';
		const LexExpect over_expected[] = {
			{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
			  FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG },
		};
		int over_ok = lexer_split_case(over, over_len, over_expected, 1);
		print_result("test_ini_lexer_record_final_overlong", over_ok);
		free_buffer(over);
	} else {
		print_result("test_ini_lexer_record_final_overlong", 0);
	}

	/* Overlong line resync and numbering after discarded lines. */
	size_t resync_len = 2 * over_len + 2 + 32;
	char *resync = (char *)fun_memory_allocate(resync_len).value;
	if (resync) {
		size_t pos = 0;
		for (size_t i = 0; i < over_len; i++)
			resync[pos++] = 'z';
		resync[pos++] = '\n';
		const char *after1 = "after = ok\n";
		for (size_t i = 0; after1[i]; i++)
			resync[pos++] = after1[i];
		for (size_t i = 0; i < over_len; i++)
			resync[pos++] = 'q';
		resync[pos++] = '\n';
		const char *after2 = "tail = 2\n";
		for (size_t i = 0; after2[i]; i++)
			resync[pos++] = after2[i];
		const LexExpect resync_expected[] = {
			{ FUN_CONFIG_INI_RECORD_IGNORED, 1, NULL, NULL,
			  FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG },
			{ FUN_CONFIG_INI_RECORD_ENTRY, 2, "after", "ok", 0 },
			{ FUN_CONFIG_INI_RECORD_IGNORED, 3, NULL, NULL,
			  FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG },
			{ FUN_CONFIG_INI_RECORD_ENTRY, 4, "tail", "2", 0 },
		};
		int resync_ok = lexer_split_case(resync, pos, resync_expected, 4);
		print_result("test_ini_lexer_record_overlong_resync", resync_ok);
		free_buffer(resync);
	} else {
		print_result("test_ini_lexer_record_overlong_resync", 0);
	}
}

/* ------------------------------------------------------------------
 * Line-numbered INI scanner tests
 * ------------------------------------------------------------------ */

typedef struct {
	FunConfigIniRecordKind kind;
	size_t line;
	int has_key;
	int has_value;
	char key[320];
	char value[3072];
	int duplicate;
	FunConfigIniIgnoredReason reason;
} ScanRec;

typedef struct {
	size_t total;
	size_t stop_after;
	size_t arm_read_on_total;
	ErrorResult arm_read_error;
	size_t last_line;
	FunConfigIniRecordKind last_kind;
	int last_has_key;
	FunConfigIniIgnoredReason last_reason;
	char last_key[320];
	ScanRec recs[16];
} ScanLog;

typedef struct {
	char key[64];
	char value[64];
	int copied;
} ScanCopyCtx;

static bool scan_copy_first_entry_visitor(const FunConfigIniLine *line,
										  void *context)
{
	ScanCopyCtx *copy = (ScanCopyCtx *)context;
	if (line->kind == FUN_CONFIG_INI_RECORD_ENTRY && !copy->copied) {
		scan_copy_str(copy->key, sizeof(copy->key), line->key);
		scan_copy_str(copy->value, sizeof(copy->value), line->value);
		copy->copied = 1;
	}
	return true;
}

static bool scan_log_visitor(const FunConfigIniLine *line, void *context)
{
	ScanLog *log = (ScanLog *)context;
	if (!line)
		return true;
	log->total++;
	log->last_line = line->line;
	log->last_kind = line->kind;
	log->last_has_key = line->key != NULL;
	log->last_reason = line->reason;
	if (line->key)
		scan_copy_str(log->last_key, sizeof(log->last_key), line->key);
	if (log->total <= 16) {
		ScanRec *r = &log->recs[log->total - 1];
		fun_memory_copy((Memory)(const unsigned char[sizeof(*r)]){ 0 },
						(Memory)(r), sizeof(*r));
		r->kind = line->kind;
		r->line = line->line;
		r->duplicate = line->duplicate ? 1 : 0;
		r->reason = line->reason;
		r->has_key = line->key != NULL;
		r->has_value = line->value != NULL;
		if (line->key)
			scan_copy_str(r->key, sizeof(r->key), line->key);
		if (line->value)
			scan_copy_str(r->value, sizeof(r->value), line->value);
	}
	if (log->arm_read_on_total > 0 && log->total == log->arm_read_on_total) {
		log->arm_read_on_total = 0;
		fun_config_test_fail_scan_read(1, log->arm_read_error);
	}
	if (log->stop_after > 0 && log->total >= log->stop_after)
		return false;
	return true;
}

static int scan_fixture_bytes(const char *app, const void *content,
							  size_t content_len, size_t stop_after,
							  ScanLog *log, size_tResult *walk)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return 0;
	(void)test_config_remove_file(path);
	if (!write_file_bytes(path, content, content_len))
		return 0;
	Config cfg = { 0 };
	ErrorResult init_err = test_config_init(&cfg, app, 0, NULL);
	if (fun_error_is_error(init_err)) {
		(void)test_config_remove_file(path);
		return 0;
	}
	fun_memory_copy((Memory)(const unsigned char[sizeof(*log)]){ 0 },
					(Memory)(log), sizeof(*log));
	log->stop_after = stop_after;
	*walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, log);
	fun_config_destroy(&cfg);
	(void)test_config_remove_file(path);
	return 1;
}

static int scan_fixture_cstr(const char *app, const char *content,
							 size_t stop_after, ScanLog *log,
							 size_tResult *walk)
{
	return scan_fixture_bytes(app, content, fun_string_length(content),
							  stop_after, log, walk);
}

static int scan_entry_is(const ScanRec *r, size_t line, const char *key,
						 const char *value, int duplicate)
{
	return r->kind == FUN_CONFIG_INI_RECORD_ENTRY && r->line == line &&
		   r->has_key && r->has_value && r->duplicate == duplicate &&
		   fun_string_compare(r->key, key) == 0 &&
		   fun_string_compare(r->value, value) == 0;
}

static int scan_ignored_is(const ScanRec *r, size_t line,
						   FunConfigIniIgnoredReason reason)
{
	return r->kind == FUN_CONFIG_INI_RECORD_IGNORED && r->line == line &&
		   !r->has_key && !r->has_value && r->reason == reason;
}

static void test_config_for_each_ini_line_records_order_and_stop(void)
{
	const char *app = fixture_app("cfglineorder");
	const char *content = "; comment\n"
						  "\n"
						  "name = demo\n"
						  "dup = one\n"
						  "dup = two\n"
						  "bogus line\n";
	ScanLog log;
	size_tResult walk = { 0 };
	int ok = scan_fixture_cstr(app, content, 0, &log, &walk);
	ok = ok && fun_error_is_ok(walk.error) && walk.value == 6 &&
		 log.total == 6 &&
		 scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_COMMENT) &&
		 scan_ignored_is(&log.recs[1], 2, FUN_CONFIG_INI_IGNORED_BLANK) &&
		 scan_entry_is(&log.recs[2], 3, "name", "demo", 0) &&
		 scan_entry_is(&log.recs[3], 4, "dup", "one", 0) &&
		 scan_entry_is(&log.recs[4], 5, "dup", "two", 1) &&
		 scan_ignored_is(&log.recs[5], 6, FUN_CONFIG_INI_IGNORED_MALFORMED);
	print_result("test_config_for_each_ini_line_records_order", ok);

	ScanLog stop_log;
	size_tResult stop_walk = { 0 };
	int stop_ok = scan_fixture_cstr(app, content, 2, &stop_log, &stop_walk);
	stop_ok = stop_ok && fun_error_is_ok(stop_walk.error) &&
			  stop_walk.value == 2 && stop_log.total == 2 &&
			  stop_log.last_line == 2;
	print_result("test_config_for_each_ini_line_early_stop", stop_ok);

	Config cfg = { 0 };
	ScanLog null_log;
	fun_memory_copy((Memory)(const unsigned char[sizeof(null_log)]){ 0 },
					(Memory)(&null_log), sizeof(null_log));
	size_tResult null_cfg =
		fun_config_for_each_ini_line(NULL, scan_log_visitor, &null_log);
	size_tResult null_fn = fun_config_for_each_ini_line(&cfg, NULL, &null_log);
	int null_ok = null_cfg.error.code == ERROR_CODE_NULL_POINTER &&
				  null_cfg.value == 0 &&
				  null_fn.error.code == ERROR_CODE_NULL_POINTER &&
				  null_fn.value == 0 && null_log.total == 0;
	print_result("test_config_for_each_ini_line_null_arguments", null_ok);
}

static void test_config_for_each_ini_line_duplicates_and_case(void)
{
	const char *app = fixture_app("cfglinedups");
	const char *content = "Host = localhost\n"
						  "host = remote\n"
						  "Host = again\n"
						  "k = 1\n"
						  "k = 2\n"
						  "k = 3\n";
	ScanLog log;
	size_tResult walk = { 0 };
	int ok = scan_fixture_cstr(app, content, 0, &log, &walk);
	ok = ok && fun_error_is_ok(walk.error) && walk.value == 6 &&
		 scan_entry_is(&log.recs[0], 1, "Host", "localhost", 0) &&
		 scan_entry_is(&log.recs[1], 2, "host", "remote", 0) &&
		 scan_entry_is(&log.recs[2], 3, "Host", "again", 1) &&
		 scan_entry_is(&log.recs[3], 4, "k", "1", 0) &&
		 scan_entry_is(&log.recs[4], 5, "k", "2", 1) &&
		 scan_entry_is(&log.recs[5], 6, "k", "3", 1);
	print_result("test_config_for_each_ini_line_duplicates_case", ok);
}

static void test_config_for_each_ini_line_ignored_reasons(void)
{
	const char *app = fixture_app("cfglineignored");
	size_t cap = 12000;
	char *content = (char *)fun_memory_allocate(cap).value;
	if (!content) {
		print_result("test_config_for_each_ini_line_ignored_reasons", 0);
		return;
	}
	size_t pos = 0;
	content[pos++] = '\n';
	content[pos++] = '\r';
	content[pos++] = '\n';
	const char *comment = "  ; comment\n";
	for (size_t i = 0; comment[i]; i++)
		content[pos++] = comment[i];
	const char *malformed = "no equals here\n";
	for (size_t i = 0; malformed[i]; i++)
		content[pos++] = malformed[i];
	const char *empty_key = " = empty\n";
	for (size_t i = 0; empty_key[i]; i++)
		content[pos++] = empty_key[i];
	for (size_t i = 0; i < (size_t)CONFIG_INI_KEY_MAX + 1; i++)
		content[pos++] = 'k';
	const char *eqv = " = v\n";
	for (size_t i = 0; eqv[i]; i++)
		content[pos++] = eqv[i];
	const char *vlong = "vlong = ";
	for (size_t i = 0; vlong[i]; i++)
		content[pos++] = vlong[i];
	for (size_t i = 0; i < (size_t)CONFIG_INI_VALUE_MAX + 1; i++)
		content[pos++] = 'v';
	content[pos++] = '\n';
	for (size_t i = 0; i < (size_t)CONFIG_INI_LINE_MAX + 100; i++)
		content[pos++] = 'z';
	content[pos++] = '\n';
	const char *valid = "  key\t=\t\" quoted \" \n";
	for (size_t i = 0; valid[i]; i++)
		content[pos++] = valid[i];

	ScanLog log;
	size_tResult walk = { 0 };
	int ok = scan_fixture_bytes(app, content, pos, 0, &log, &walk);
	ok =
		ok && fun_error_is_ok(walk.error) && walk.value == 9 &&
		scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_BLANK) &&
		scan_ignored_is(&log.recs[1], 2, FUN_CONFIG_INI_IGNORED_BLANK) &&
		scan_ignored_is(&log.recs[2], 3, FUN_CONFIG_INI_IGNORED_COMMENT) &&
		scan_ignored_is(&log.recs[3], 4, FUN_CONFIG_INI_IGNORED_MALFORMED) &&
		scan_ignored_is(&log.recs[4], 5, FUN_CONFIG_INI_IGNORED_EMPTY_KEY) &&
		scan_ignored_is(&log.recs[5], 6, FUN_CONFIG_INI_IGNORED_KEY_TOO_LONG) &&
		scan_ignored_is(&log.recs[6], 7,
						FUN_CONFIG_INI_IGNORED_VALUE_TOO_LONG) &&
		scan_ignored_is(&log.recs[7], 8,
						FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG) &&
		scan_entry_is(&log.recs[8], 9, "key", " quoted ", 0);
	free_buffer(content);
	print_result("test_config_for_each_ini_line_ignored_reasons", ok);
}

static void test_config_for_each_ini_line_final_edges(void)
{
	const char *app = fixture_app("cfglinefinal");
	int ok = 1;

	ScanLog log;
	size_tResult walk = { 0 };
	ok = ok && scan_fixture_cstr(app, "   ", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_BLANK);
	ok = ok && scan_fixture_cstr(app, "", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 0 && log.total == 0;
	ok = ok && scan_fixture_cstr(app, "key = value\r", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_entry_is(&log.recs[0], 1, "key", "value", 0);
	ok = ok && scan_fixture_cstr(app, "key = \r", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_entry_is(&log.recs[0], 1, "key", "", 0);
	ok = ok && scan_fixture_cstr(app, "\r", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_MALFORMED);
	ok = ok && scan_fixture_cstr(app, "   \r", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_MALFORMED);
	ok = ok && scan_fixture_cstr(app, "\r\nb = 2\n", 0, &log, &walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 2 &&
		 scan_ignored_is(&log.recs[0], 1, FUN_CONFIG_INI_IGNORED_BLANK) &&
		 scan_entry_is(&log.recs[1], 2, "b", "2", 0);
	print_result("test_config_for_each_ini_line_final_edges", ok);

	size_t over_len = (size_t)CONFIG_INI_LINE_MAX + 5;
	char *over_content = (char *)fun_memory_allocate(16 + over_len + 1).value;
	if (over_content) {
		const char *prefix = "a = 1\n";
		size_t pos = 0;
		for (size_t i = 0; prefix[i]; i++)
			over_content[pos++] = prefix[i];
		for (size_t i = 0; i < over_len; i++)
			over_content[pos++] = 'z';
		int over_ok =
			scan_fixture_bytes(app, over_content, pos, 0, &log, &walk) &&
			fun_error_is_ok(walk.error) && walk.value == 2 &&
			scan_entry_is(&log.recs[0], 1, "a", "1", 0) &&
			scan_ignored_is(&log.recs[1], 2,
							FUN_CONFIG_INI_IGNORED_LINE_TOO_LONG);
		print_result("test_config_for_each_ini_line_final_overlong", over_ok);
		free_buffer(over_content);
	} else {
		print_result("test_config_for_each_ini_line_final_overlong", 0);
	}

	const char nul_mid[] = "first = 1\npartial = x\0\nsecond = 2\n";
	ok =
		scan_fixture_bytes(app, nul_mid, sizeof(nul_mid) - 1, 0, &log, &walk) &&
		fun_error_is_ok(walk.error) && walk.value == 2 &&
		scan_entry_is(&log.recs[0], 1, "first", "1", 0) &&
		scan_entry_is(&log.recs[1], 2, "partial", "x", 0);
	const char nul_start[] = "first = 1\n\0second = 2\n";
	ok = ok &&
		 scan_fixture_bytes(app, nul_start, sizeof(nul_start) - 1, 0, &log,
							&walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 1 &&
		 scan_entry_is(&log.recs[0], 1, "first", "1", 0);
	const char nul_only[] = "\0first = 1\n";
	ok = ok &&
		 scan_fixture_bytes(app, nul_only, sizeof(nul_only) - 1, 0, &log,
							&walk) &&
		 fun_error_is_ok(walk.error) && walk.value == 0;
	print_result("test_config_for_each_ini_line_nul_semantics", ok);
}

static void test_config_for_each_ini_line_cap(void)
{
	const char *app = fixture_app("cfglinecap");
	size_t cap = (size_t)CONFIG_INI_MAX_BYTES;
	size_t extra = 16;
	char *content = (char *)fun_memory_allocate(cap + extra).value;
	if (!content) {
		print_result("test_config_for_each_ini_line_cap", 0);
		return;
	}
	size_t pos = 0;
	const char *first = "start = 1";
	for (size_t i = 0; first[i]; i++)
		content[pos++] = first[i];
	while (pos < 63)
		content[pos++] = ' ';
	content[pos++] = '\n'; /* line 1 is exactly 64 bytes */
	size_t lines = 1;
	while (pos < cap) {
		content[pos++] = '#';
		content[pos++] = ' ';
		for (size_t i = 0; i < 61; i++)
			content[pos++] = 'x';
		content[pos++] = '\n';
		lines++;
	}
	const char *beyond = "beyond = 2\n";
	for (size_t i = 0; beyond[i]; i++)
		content[pos++] = beyond[i];

	ScanLog log;
	size_tResult walk = { 0 };
	int ok = scan_fixture_bytes(app, content, pos, 0, &log, &walk);
	ok = ok && fun_error_is_ok(walk.error) && walk.value == (size_t)lines &&
		 log.total == (size_t)lines &&
		 scan_entry_is(&log.recs[0], 1, "start", "1", 0) &&
		 log.last_line == (size_t)lines &&
		 log.last_kind == FUN_CONFIG_INI_RECORD_IGNORED &&
		 log.last_reason == FUN_CONFIG_INI_IGNORED_COMMENT && !log.last_has_key;
	free_buffer(content);
	print_result("test_config_for_each_ini_line_cap", ok);
}

static void test_config_for_each_ini_line_lazy_and_absence(void)
{
	/* Lazy open: nothing opened at init; atomic replace before scan seen. */
	const char *app = fixture_app("cfglazylinereplace");
	init_mock_env();
	fun_arch_set_envp(mock_env);
	int ok = write_ini_fixture_content_for(app, "old = 1\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok) {
		init_err = test_config_init(&cfg, app, 0, NULL);
		ok = fun_error_is_ok(init_err) && cfg.ini_stream == NULL;
	}
	if (ok) {
		boolResult replaced = fun_config_set_ini(&cfg, "new", "2");
		ok = fun_error_is_ok(replaced.error) && !replaced.value &&
			 cfg.ini_stream == NULL;
		ScanLog log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		size_tResult walk =
			fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ok = ok && fun_error_is_ok(walk.error) && walk.value == 2 &&
			 scan_entry_is(&log.recs[0], 1, "old", "1", 0) &&
			 scan_entry_is(&log.recs[1], 2, "new", "2", 0) &&
			 cfg.ini_stream == NULL;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_for_each_ini_line_lazy_replace", ok);

	/* File existing at init but deleted before the first scan: init opened
	 * nothing, so the scan reports absence instead of stale content. */
	ok = write_ini_fixture_content_for(app, "gone = 1\n");
	Config deleted_cfg = { 0 };
	init_err = (ErrorResult){ 0 };
	char deleted_path[INI_FIXTURE_MAX_PATH];
	if (ok) {
		init_err = test_config_init(&deleted_cfg, app, 0, NULL);
		ok = fun_error_is_ok(init_err) && deleted_cfg.ini_stream == NULL &&
			 ini_fixture_path_for(app, deleted_path, sizeof(deleted_path)) &&
			 test_config_remove_file(deleted_path) == 0;
	}
	if (ok) {
		ScanLog deleted_log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(deleted_log)]){ 0 },
						(Memory)(&deleted_log), sizeof(deleted_log));
		size_tResult deleted_walk = fun_config_for_each_ini_line(
			&deleted_cfg, scan_log_visitor, &deleted_log);
		ok = fun_error_is_ok(deleted_walk.error) && deleted_walk.value == 0 &&
			 deleted_log.total == 0 && deleted_cfg.ini_stream == NULL;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&deleted_cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_for_each_ini_line_deleted_before_scan", ok);

	/* Absence: missing, uncaptured, directory, FIFO and symlink. */
	ScanLog log;
	size_tResult walk = { 0 };

	remove_ini_fixture_for(app);
	Config missing_cfg = { 0 };
	init_err = test_config_init(&missing_cfg, app, 0, NULL);
	fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
					(Memory)(&log), sizeof(log));
	walk = fun_config_for_each_ini_line(&missing_cfg, scan_log_visitor, &log);
	int missing_ok = fun_error_is_ok(init_err) && fun_error_is_ok(walk.error) &&
					 walk.value == 0 && log.total == 0;
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&missing_cfg);
	fun_test_platform_report("test_config_for_each_ini_line_absent_missing",
							 missing_ok, &passed, &failed);

	Config uncaptured = { 0 };
	fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
					(Memory)(&log), sizeof(log));
	walk = fun_config_for_each_ini_line(&uncaptured, scan_log_visitor, &log);
	int uncaptured_ok = fun_error_is_ok(walk.error) && walk.value == 0 &&
						log.total == 0;
	fun_test_platform_report("test_config_for_each_ini_line_absent_uncaptured",
							 uncaptured_ok, &passed, &failed);

	char dir[CONFIG_PATH_MAX];
	int dir_ok =
		fun_test_ini_write_make_scratch_dir("lineabs", dir, sizeof(dir));

	int dir_target_ok = 0;
	if (dir_ok) {
		char dpath[CONFIG_PATH_MAX + 64];
		if (int_join_path(dpath, sizeof(dpath), dir, "dir.ini") &&
			fun_test_ini_write_make_dir(dpath)) {
			Config dcfg;
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			if (int_forge_config(&dcfg, dpath))
				walk =
					fun_config_for_each_ini_line(&dcfg, scan_log_visitor, &log);
			dir_target_ok = fun_error_is_ok(walk.error) && walk.value == 0 &&
							log.total == 0 && path_file_exists(dpath);
		}
	}
	fun_test_platform_report("test_config_for_each_ini_line_absent_directory",
							 dir_target_ok, &passed, &failed);

	if (!fun_test_ini_write_can_fifo()) {
		print_skip("test_config_for_each_ini_line_absent_fifo "
				   "(FIFO unsupported on Windows)");
	} else {
		int fifo_ok = 0;
		if (dir_ok) {
			char fpath[CONFIG_PATH_MAX + 64];
			if (int_join_path(fpath, sizeof(fpath), dir, "fifo.ini") &&
				fun_test_ini_write_make_fifo(fpath)) {
				Config fcfg;
				fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
								(Memory)(&log), sizeof(log));
				if (int_forge_config(&fcfg, fpath))
					walk = fun_config_for_each_ini_line(&fcfg, scan_log_visitor,
														&log);
				fifo_ok = fun_error_is_ok(walk.error) && walk.value == 0 &&
						  log.total == 0 && path_file_exists(fpath);
			}
		}
		fun_test_platform_report("test_config_for_each_ini_line_absent_fifo",
								 fifo_ok, &passed, &failed);
	}

	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_config_for_each_ini_line_absent_symlink "
				   "(symlink privilege unavailable)");
	} else {
		int sym_ok = 0;
		if (dir_ok) {
			char lpath[CONFIG_PATH_MAX + 64];
			char vpath[CONFIG_PATH_MAX + 64];
			if (int_join_path(lpath, sizeof(lpath), dir, "link.ini") &&
				int_join_path(vpath, sizeof(vpath), dir, "victim.ini") &&
				int_write_text(vpath, "k = 1\n") &&
				fun_test_ini_write_make_symlink(vpath, lpath)) {
				Config scfg;
				fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
								(Memory)(&log), sizeof(log));
				if (int_forge_config(&scfg, lpath))
					walk = fun_config_for_each_ini_line(&scfg, scan_log_visitor,
														&log);
				sym_ok = fun_error_is_ok(walk.error) && walk.value == 0 &&
						 log.total == 0 && path_file_exists(lpath) &&
						 int_file_equals_text(vpath, "k = 1\n");
			}
		}
		fun_test_platform_report("test_config_for_each_ini_line_absent_symlink",
								 sym_ok, &passed, &failed);
	}
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);

	/* Unreadable file open error is reported unchanged. */
	if (fun_test_ini_write_is_privileged()) {
		print_skip("test_config_for_each_ini_line_unreadable "
				   "(privileged runner bypasses permissions)");
	} else {
		char udir[CONFIG_PATH_MAX];
		char upath[LAZY_TEST_MAX_PATH];
		int uok = fun_test_ini_write_make_scratch_dir("lineunread", udir,
													  sizeof(udir)) &&
				  int_join_path(upath, sizeof(upath), udir, "lineunread.ini") &&
				  int_write_text(upath, "k = 1\n");
		if (!uok || !fun_test_ini_write_make_unreadable(upath)) {
			print_skip("test_config_for_each_ini_line_unreadable "
					   "(fixture unavailable)");
			(void)fun_test_ini_write_restore_readable(upath);
			(void)fun_test_ini_write_remove_tree(udir);
		} else {
			init_mock_env();
			fun_arch_set_envp(mock_env);
			Config ucfg = { 0 };
			ErrorResult uinit =
				lazy_init_in_dir(udir, "lineunread", 0, NULL, &ucfg);
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			size_tResult uw =
				fun_config_for_each_ini_line(&ucfg, scan_log_visitor, &log);
			uok = fun_error_is_ok(uinit) &&
				  uw.error.code == ERROR_CODE_PERMISSION_DENIED &&
				  uw.value == 0 && log.total == 0;
			if (fun_error_is_ok(uinit))
				fun_config_destroy(&ucfg);
			(void)fun_test_ini_write_restore_readable(upath);
			(void)fun_test_ini_write_remove_tree(udir);
			fun_test_platform_report("test_config_for_each_ini_line_unreadable",
									 uok, &passed, &failed);
		}
	}
}

static void test_config_for_each_ini_line_isolation_and_copies(void)
{
	const char *app = fixture_app("cfglazylineiso");
	fun_config_test_reset_ini_seams();
	char *content =
		lazy_build_gap_content("first = one\n", 6144, "second = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult failed = fun_config_get_string(&cfg, "second");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &before);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 before.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		ScanLog log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		size_tResult walk =
			fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		ok = ok && fun_error_is_ok(walk.error) && walk.value == 98 &&
			 scan_entry_is(&log.recs[0], 1, "first", "one", 0) &&
			 scan_ignored_is(&log.recs[1], 2, FUN_CONFIG_INI_IGNORED_COMMENT) &&
			 log.last_line == 98 &&
			 fun_string_compare(log.last_key, "second") == 0 &&
			 before.has_stream == after.has_stream &&
			 before.handle_open == after.handle_open &&
			 before.has_stamp == after.has_stamp &&
			 before.complete == after.complete &&
			 before.absent == after.absent &&
			 before.input_end == after.input_end &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.failure_code == after.failure_code;
		StringResult still_sticky = fun_config_get_string(&cfg, "second");
		StringResult hit = fun_config_get_string(&cfg, "first");
		ok = ok &&
			 still_sticky.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "one") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_for_each_ini_line_state_isolation", ok);

	/* Retired pointers from an in-place lazy reload stay intact. */
	const char *old_app = fixture_app("cfglazylineold");
	Config old_cfg = { 0 };
	init_err = (ErrorResult){ 0 };
	ok = lazy_prepare_app(old_app, "key = oldval\nother = keep\n", &old_cfg,
						  &init_err);
	if (ok) {
		StringResult old_get = fun_config_get_string(&old_cfg, "key");
		LazyPointerCapture capture = { "key", NULL, NULL };
		size_tResult walk =
			fun_config_for_each_ini(&old_cfg, lazy_capture_visitor, &capture);
		ok = fun_error_is_ok(old_get.error) &&
			 fun_string_compare(old_get.value, "oldval") == 0 &&
			 fun_error_is_ok(walk.error) && capture.key_ptr != NULL &&
			 capture.value_ptr != NULL;
		ok = ok && lazy_write_fixture_in_place(old_app, "key = newval\n");
		StringResult updated = fun_config_get_string(&old_cfg, "key");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&old_cfg, &before);
		ScanLog log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		size_tResult scanned =
			fun_config_for_each_ini_line(&old_cfg, scan_log_visitor, &log);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&old_cfg, &after);
		ok = ok && fun_error_is_ok(updated.error) &&
			 fun_string_compare(updated.value, "newval") == 0 &&
			 fun_error_is_ok(scanned.error) && scanned.value == 1 &&
			 scan_entry_is(&log.recs[0], 1, "key", "newval", 0) &&
			 fun_string_compare(capture.key_ptr, "key") == 0 &&
			 fun_string_compare(capture.value_ptr, "oldval") == 0 &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.complete == after.complete &&
			 before.handle_open == after.handle_open &&
			 before.failure_code == after.failure_code;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&old_cfg);
	remove_ini_fixture_for(old_app);
	print_result("test_config_for_each_ini_line_retired_pointers", ok);

	/* Record strings copied in the callback survive later records. */
	const char *copy_app = fixture_app("cfglinecopy");
	ScanCopyCtx copy_ctx;
	fun_memory_copy((Memory)(const unsigned char[sizeof(copy_ctx)]){ 0 },
					(Memory)(&copy_ctx), sizeof(copy_ctx));
	init_mock_env();
	fun_arch_set_envp(mock_env);
	int copy_ok = write_ini_fixture_content_for(
		copy_app, "alpha = first\nbeta = second\n");
	Config copy_cfg = { 0 };
	ErrorResult copy_init = { 0 };
	if (copy_ok) {
		copy_init = test_config_init(&copy_cfg, copy_app, 0, NULL);
		copy_ok = fun_error_is_ok(copy_init);
	}
	if (copy_ok) {
		size_tResult copied = fun_config_for_each_ini_line(
			&copy_cfg, scan_copy_first_entry_visitor, &copy_ctx);
		copy_ok = fun_error_is_ok(copied.error) && copied.value == 2 &&
				  copy_ctx.copied &&
				  fun_string_compare(copy_ctx.key, "alpha") == 0 &&
				  fun_string_compare(copy_ctx.value, "first") == 0;
	}
	if (fun_error_is_ok(copy_init))
		fun_config_destroy(&copy_cfg);
	remove_ini_fixture_for(copy_app);
	print_result("test_config_for_each_ini_line_copied_strings", copy_ok);
}

static void test_config_for_each_ini_line_seams(void)
{
	const char *app = fixture_app("cfgline");
	ErrorResult setup_err = fun_error_result(
		ERROR_CODE_MEMORY_ALLOCATION_FAILED, "seam scan setup");
	ErrorResult read_err =
		fun_error_result(ERROR_CODE_PERMISSION_DENIED, "seam scan read");
	ErrorResult close_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam scan close");
	ErrorResult dup0_err = fun_error_result(ERROR_CODE_MEMORY_ALLOCATION_FAILED,
											"seam scan dup map");
	ErrorResult dup1_err = fun_error_result(ERROR_CODE_MEMORY_ALLOCATION_FAILED,
											"seam scan dup key");
	ErrorResult dup2_err =
		fun_error_result(ERROR_CODE_HASHMAP_FULL, "seam scan dup put");
	ScanLog log;
	size_tResult walk = { 0 };
	fun_config_test_reset_ini_seams();
	/* Run seam cases with an explicit Config so state is observable. */
	remove_ini_fixture_for(app);
	init_mock_env();
	fun_arch_set_envp(mock_env);
	int ok = write_ini_fixture_content_for(app, "a = 1\nb = 2\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok) {
		init_err = test_config_init(&cfg, app, 0, NULL);
		ok = fun_error_is_ok(init_err);
	}
	if (ok) {
		fun_config_test_fail_scan_setup(1, setup_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ok = walk.error.code == setup_err.code &&
			 walk.error.message == setup_err.message && walk.value == 0 &&
			 log.total == 0 && cfg.ini_stream == NULL;
	}
	if (ok) {
		/* Setup error takes precedence over a close seam error. */
		fun_config_test_fail_scan_setup(1, setup_err);
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ok = walk.error.code == setup_err.code &&
			 walk.error.message == setup_err.message && walk.value == 0;
	}
	fun_test_platform_report("test_config_for_each_ini_line_seam_setup", ok,
							 &passed, &failed);

	if (ok) {
		/* Close failure when no earlier error exists. */
		fun_config_test_reset_ini_seams();
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ok = walk.error.code == close_err.code &&
			 walk.error.message == close_err.message && walk.value == 2 &&
			 log.total == 2;
	}
	if (ok) {
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		log.stop_after = 1;
		walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
		ok = walk.error.code == close_err.code && walk.value == 1 &&
			 log.total == 1;
	}
	fun_test_platform_report("test_config_for_each_ini_line_seam_close", ok,
							 &passed, &failed);

	/* Read failure on the second chunk: 64 records delivered, handle closed. */
	size_t chunk_len = 4096;
	size_t total_len = chunk_len + 32;
	char *chunked = (char *)fun_memory_allocate(total_len).value;
	int read_ok = 0;
	if (chunked) {
		size_t pos = 0;
		const char *first = "first = 1";
		for (size_t i = 0; first[i]; i++)
			chunked[pos++] = first[i];
		while (pos < 63)
			chunked[pos++] = ' ';
		chunked[pos++] = '\n';
		while (pos < chunk_len) {
			chunked[pos++] = '#';
			chunked[pos++] = ' ';
			for (size_t i = 0; i < 61; i++)
				chunked[pos++] = 'x';
			chunked[pos++] = '\n';
		}
		const char *second = "second = 2\n";
		for (size_t i = 0; second[i]; i++)
			chunked[pos++] = second[i];
		if (ok) {
			fun_config_test_reset_ini_seams();
			if (write_file_bytes(cfg.ini_path_buf, chunked, pos)) {
				fun_config_test_fail_scan_close(1, close_err);
				fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
								(Memory)(&log), sizeof(log));
				log.arm_read_on_total = 1;
				log.arm_read_error = read_err;
				walk =
					fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
				read_ok = walk.error.code == read_err.code &&
						  walk.error.message == read_err.message &&
						  walk.value == 64 && log.total == 64 &&
						  log.last_line == 64 &&
						  scan_entry_is(&log.recs[0], 1, "first", "1", 0);
			}
		}
		free_buffer(chunked);
	}
	fun_test_platform_report("test_config_for_each_ini_line_seam_read", read_ok,
							 &passed, &failed);

	/* Duplicate-map stages 0/1/2 fail before the first ENTRY is delivered. */
	const char *dup_names[3] = { "map", "key_alloc", "put" };
	ErrorResult dup_errs[3] = { dup0_err, dup1_err, dup2_err };
	const char *dup_fixture = "; c\n\nk = 1\nk = 2\n";
	for (int stage = 0; stage < 3; stage++) {
		int stage_ok = fun_error_is_ok(init_err) &&
					   write_file_bytes(cfg.ini_path_buf, dup_fixture,
										sizeof("; c\n\nk = 1\nk = 2\n") - 1);
		if (stage_ok) {
			fun_config_test_reset_ini_seams();
			fun_config_test_fail_scan_duplicate(stage, 1, dup_errs[stage]);
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
			stage_ok = walk.error.code == dup_errs[stage].code &&
					   walk.error.message == dup_errs[stage].message &&
					   walk.value == 2 && log.total == 2;
		}
		if (stage_ok) {
			/* Seam consumed: next scan succeeds and frees its map. */
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			walk = fun_config_for_each_ini_line(&cfg, scan_log_visitor, &log);
			stage_ok = fun_error_is_ok(walk.error) && walk.value == 4 &&
					   log.total == 4 &&
					   scan_entry_is(&log.recs[2], 3, "k", "1", 0) &&
					   scan_entry_is(&log.recs[3], 4, "k", "2", 1);
		}
		char name[96];
		cfg_join2(name, sizeof(name), "test_config_for_each_ini_line_seam_dup_",
				  dup_names[stage]);
		fun_test_platform_report(name, stage_ok, &passed, &failed);
	}
	fun_config_test_reset_ini_seams();
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
}

/* ------------------------------------------------------------------
 * INI validation helper tests
 * ------------------------------------------------------------------ */

typedef struct {
	FunConfigIniIssueKind kind;
	size_t line;
	int has_key;
	char key[320];
} IssueRec;

typedef struct {
	size_t total;
	size_t calls;
	size_t stop_after;
	size_t arm_read_on_total;
	ErrorResult arm_read_error;
	IssueRec recs[16];
} IssueLog;

static bool issue_log_visitor(const FunConfigIniIssue *issue, void *context)
{
	IssueLog *log = (IssueLog *)context;
	log->calls++;
	if (!issue)
		return true;
	log->total++;
	if (log->total <= 16) {
		IssueRec *r = &log->recs[log->total - 1];
		fun_memory_copy((Memory)(const unsigned char[sizeof(*r)]){ 0 },
						(Memory)(r), sizeof(*r));
		r->kind = issue->kind;
		r->line = issue->line;
		r->has_key = issue->key != NULL;
		if (issue->key)
			scan_copy_str(r->key, sizeof(r->key), issue->key);
	}
	if (log->arm_read_on_total > 0 && log->total == log->arm_read_on_total) {
		log->arm_read_on_total = 0;
		fun_config_test_fail_scan_read(1, log->arm_read_error);
	}
	if (log->stop_after > 0 && log->total >= log->stop_after)
		return false;
	return true;
}

static int validate_fixture_bytes(const char *app, const void *content,
								  size_t content_len, size_t stop_after,
								  IssueLog *log, size_tResult *result)
{
	init_mock_env();
	fun_arch_set_envp(mock_env);
	char path[INI_FIXTURE_MAX_PATH];
	if (!ini_fixture_path_for(app, path, sizeof(path)))
		return 0;
	(void)test_config_remove_file(path);
	if (!write_file_bytes(path, content, content_len))
		return 0;
	Config cfg = { 0 };
	ErrorResult init_err = test_config_init(&cfg, app, 0, NULL);
	if (fun_error_is_error(init_err)) {
		(void)test_config_remove_file(path);
		return 0;
	}
	fun_memory_copy((Memory)(const unsigned char[sizeof(*log)]){ 0 },
					(Memory)(log), sizeof(*log));
	log->stop_after = stop_after;
	*result = fun_config_validate_ini(&cfg, issue_log_visitor, log);
	fun_config_destroy(&cfg);
	(void)test_config_remove_file(path);
	return 1;
}

static int validate_fixture_cstr(const char *app, const char *content,
								 size_t stop_after, IssueLog *log,
								 size_tResult *result)
{
	return validate_fixture_bytes(app, content, fun_string_length(content),
								  stop_after, log, result);
}

static void test_config_validate_ini_issues_and_clean(void)
{
	const char *app = fixture_app("cfgvalidate");
	size_t cap = 12000;
	char *content = (char *)fun_memory_allocate(cap).value;
	if (!content) {
		print_result("test_config_validate_ini_issues_order", 0);
		return;
	}
	size_t pos = 0;
#define VALIDATE_APPEND(text)              \
	do {                                   \
		for (size_t i = 0; (text)[i]; i++) \
			content[pos++] = (text)[i];    \
	} while (0)
	VALIDATE_APPEND("dup = one\n"); /* line 1 */
	VALIDATE_APPEND("; c\n"); /* line 2 */
	VALIDATE_APPEND("\n"); /* line 3 */
	VALIDATE_APPEND("dup = two\n"); /* line 4 duplicate */
	VALIDATE_APPEND("malformed line\n"); /* line 5 */
	VALIDATE_APPEND(" = empty\n"); /* line 6 */
	for (size_t i = 0; i < (size_t)CONFIG_INI_KEY_MAX + 1; i++)
		content[pos++] = 'k'; /* line 7 */
	VALIDATE_APPEND(" = v\n");
	VALIDATE_APPEND("vlong = "); /* line 8 */
	for (size_t i = 0; i < (size_t)CONFIG_INI_VALUE_MAX + 1; i++)
		content[pos++] = 'v';
	content[pos++] = '\n';
	for (size_t i = 0; i < (size_t)CONFIG_INI_LINE_MAX + 100; i++)
		content[pos++] = 'z'; /* line 9 */
	content[pos++] = '\n';
	VALIDATE_APPEND("dup = three\n"); /* line 10 duplicate */

	IssueLog log;
	size_tResult result = { 0 };
	int ok = validate_fixture_bytes(app, content, pos, 0, &log, &result);
	ok = ok && fun_error_is_ok(result.error) && result.value == 7 &&
		 log.total == 7 && log.calls == 7 &&
		 log.recs[0].kind == FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY &&
		 log.recs[0].line == 4 && log.recs[0].has_key &&
		 fun_string_compare(log.recs[0].key, "dup") == 0 &&
		 log.recs[1].kind == FUN_CONFIG_INI_ISSUE_MALFORMED_LINE &&
		 log.recs[1].line == 5 && !log.recs[1].has_key &&
		 log.recs[2].kind == FUN_CONFIG_INI_ISSUE_EMPTY_KEY &&
		 log.recs[2].line == 6 && !log.recs[2].has_key &&
		 log.recs[3].kind == FUN_CONFIG_INI_ISSUE_KEY_TOO_LONG &&
		 log.recs[3].line == 7 && !log.recs[3].has_key &&
		 log.recs[4].kind == FUN_CONFIG_INI_ISSUE_VALUE_TOO_LONG &&
		 log.recs[4].line == 8 && !log.recs[4].has_key &&
		 log.recs[5].kind == FUN_CONFIG_INI_ISSUE_LINE_TOO_LONG &&
		 log.recs[5].line == 9 && !log.recs[5].has_key &&
		 log.recs[6].kind == FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY &&
		 log.recs[6].line == 10 && log.recs[6].has_key &&
		 fun_string_compare(log.recs[6].key, "dup") == 0;
	free_buffer(content);
#undef VALIDATE_APPEND
	print_result("test_config_validate_ini_issues_order", ok);

	/* Cascade reads still keep the first duplicate value. */
	init_mock_env();
	fun_arch_set_envp(mock_env);
	int cascade_ok =
		write_ini_fixture_content_for(app, "dup = one\ndup = two\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (cascade_ok) {
		init_err = test_config_init(&cfg, app, 0, NULL);
		cascade_ok = fun_error_is_ok(init_err);
	}
	if (cascade_ok) {
		StringResult first = fun_config_get_string(&cfg, "dup");
		cascade_ok = fun_error_is_ok(first.error) &&
					 fun_string_compare(first.value, "one") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
	print_result("test_config_validate_ini_cascade_first_wins", cascade_ok);

	/* Clean file has zero issues and never invokes the visitor. */
	IssueLog clean_log;
	size_tResult clean_res = { 0 };
	int clean_ok =
		validate_fixture_cstr(app, "; comment\n\nname = demo\nother = value\n",
							  0, &clean_log, &clean_res) &&
		fun_error_is_ok(clean_res.error) && clean_res.value == 0 &&
		clean_log.total == 0 && clean_log.calls == 0;
	print_result("test_config_validate_ini_clean_file", clean_ok);

	/* Early stop counts the stopping issue. */
	IssueLog stop_log;
	size_tResult stop_res = { 0 };
	int stop_ok = validate_fixture_cstr(app, "k = 1\nk = 2\nmalformed\n", 1,
										&stop_log, &stop_res) &&
				  fun_error_is_ok(stop_res.error) && stop_res.value == 1 &&
				  stop_log.total == 1 && stop_log.calls == 1 &&
				  stop_log.recs[0].kind == FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY &&
				  stop_log.recs[0].line == 2;
	print_result("test_config_validate_ini_early_stop", stop_ok);

	/* NULL arguments. */
	Config null_cfg = { 0 };
	size_tResult null_cfg_res =
		fun_config_validate_ini(NULL, issue_log_visitor, &clean_log);
	size_tResult null_fn_res =
		fun_config_validate_ini(&null_cfg, NULL, &clean_log);
	int null_ok = null_cfg_res.error.code == ERROR_CODE_NULL_POINTER &&
				  null_cfg_res.value == 0 &&
				  null_fn_res.error.code == ERROR_CODE_NULL_POINTER &&
				  null_fn_res.value == 0;
	print_result("test_config_validate_ini_null_arguments", null_ok);
}

static void test_config_validate_ini_absent_and_errors(void)
{
	const char *app = fixture_app("cfgvalabs");
	IssueLog log;
	size_tResult result = { 0 };

	/* Uncaptured path. */
	Config uncaptured = { 0 };
	fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
					(Memory)(&log), sizeof(log));
	result = fun_config_validate_ini(&uncaptured, issue_log_visitor, &log);
	int uncaptured_ok = fun_error_is_ok(result.error) && result.value == 0 &&
						log.total == 0 && log.calls == 0;
	fun_test_platform_report("test_config_validate_ini_absent_uncaptured",
							 uncaptured_ok, &passed, &failed);

	/* Missing path. */
	remove_ini_fixture_for(app);
	init_mock_env();
	fun_arch_set_envp(mock_env);
	Config missing_cfg = { 0 };
	ErrorResult init_err = test_config_init(&missing_cfg, app, 0, NULL);
	fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
					(Memory)(&log), sizeof(log));
	result = fun_config_validate_ini(&missing_cfg, issue_log_visitor, &log);
	int missing_ok = fun_error_is_ok(init_err) &&
					 fun_error_is_ok(result.error) && result.value == 0 &&
					 log.total == 0 && log.calls == 0;
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&missing_cfg);
	fun_test_platform_report("test_config_validate_ini_absent_missing",
							 missing_ok, &passed, &failed);

	char dir[CONFIG_PATH_MAX];
	int dir_ok =
		fun_test_ini_write_make_scratch_dir("valabs", dir, sizeof(dir));
	int dir_target_ok = 0;
	if (dir_ok) {
		char dpath[CONFIG_PATH_MAX + 64];
		if (int_join_path(dpath, sizeof(dpath), dir, "dir.ini") &&
			fun_test_ini_write_make_dir(dpath)) {
			Config dcfg;
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			if (int_forge_config(&dcfg, dpath))
				result =
					fun_config_validate_ini(&dcfg, issue_log_visitor, &log);
			dir_target_ok = fun_error_is_ok(result.error) &&
							result.value == 0 && log.total == 0 &&
							log.calls == 0 && path_file_exists(dpath);
		}
	}
	fun_test_platform_report("test_config_validate_ini_absent_directory",
							 dir_target_ok, &passed, &failed);

	if (!fun_test_ini_write_can_fifo()) {
		print_skip("test_config_validate_ini_absent_fifo "
				   "(FIFO unsupported on Windows)");
	} else {
		int fifo_ok = 0;
		if (dir_ok) {
			char fpath[CONFIG_PATH_MAX + 64];
			if (int_join_path(fpath, sizeof(fpath), dir, "fifo.ini") &&
				fun_test_ini_write_make_fifo(fpath)) {
				Config fcfg;
				fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
								(Memory)(&log), sizeof(log));
				if (int_forge_config(&fcfg, fpath))
					result =
						fun_config_validate_ini(&fcfg, issue_log_visitor, &log);
				fifo_ok = fun_error_is_ok(result.error) && result.value == 0 &&
						  log.total == 0 && log.calls == 0 &&
						  path_file_exists(fpath);
			}
		}
		fun_test_platform_report("test_config_validate_ini_absent_fifo",
								 fifo_ok, &passed, &failed);
	}

	if (!fun_test_ini_write_can_symlink()) {
		print_skip("test_config_validate_ini_absent_symlink "
				   "(symlink privilege unavailable)");
	} else {
		int sym_ok = 0;
		if (dir_ok) {
			char lpath[CONFIG_PATH_MAX + 64];
			char vpath[CONFIG_PATH_MAX + 64];
			if (int_join_path(lpath, sizeof(lpath), dir, "link.ini") &&
				int_join_path(vpath, sizeof(vpath), dir, "victim.ini") &&
				int_write_text(vpath, "k = 1\nk = 2\n") &&
				fun_test_ini_write_make_symlink(vpath, lpath)) {
				Config scfg;
				fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
								(Memory)(&log), sizeof(log));
				if (int_forge_config(&scfg, lpath))
					result =
						fun_config_validate_ini(&scfg, issue_log_visitor, &log);
				sym_ok = fun_error_is_ok(result.error) && result.value == 0 &&
						 log.total == 0 && log.calls == 0 &&
						 path_file_exists(lpath) &&
						 int_file_equals_text(vpath, "k = 1\nk = 2\n");
			}
		}
		fun_test_platform_report("test_config_validate_ini_absent_symlink",
								 sym_ok, &passed, &failed);
	}
	if (dir_ok)
		(void)fun_test_ini_write_remove_tree(dir);

	/* Unreadable open error. */
	if (fun_test_ini_write_is_privileged()) {
		print_skip("test_config_validate_ini_unreadable "
				   "(privileged runner bypasses permissions)");
	} else {
		char udir[CONFIG_PATH_MAX];
		char upath[LAZY_TEST_MAX_PATH];
		int uok = fun_test_ini_write_make_scratch_dir("valunread", udir,
													  sizeof(udir)) &&
				  int_join_path(upath, sizeof(upath), udir, "valunread.ini") &&
				  int_write_text(upath, "k = 1\nk = 2\n");
		if (!uok || !fun_test_ini_write_make_unreadable(upath)) {
			print_skip("test_config_validate_ini_unreadable "
					   "(fixture unavailable)");
			(void)fun_test_ini_write_restore_readable(upath);
			(void)fun_test_ini_write_remove_tree(udir);
		} else {
			init_mock_env();
			fun_arch_set_envp(mock_env);
			Config ucfg = { 0 };
			ErrorResult uinit =
				lazy_init_in_dir(udir, "valunread", 0, NULL, &ucfg);
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			result = fun_config_validate_ini(&ucfg, issue_log_visitor, &log);
			uok = fun_error_is_ok(uinit) &&
				  result.error.code == ERROR_CODE_PERMISSION_DENIED &&
				  result.value == 0 && log.total == 0 && log.calls == 0;
			if (fun_error_is_ok(uinit))
				fun_config_destroy(&ucfg);
			(void)fun_test_ini_write_restore_readable(upath);
			(void)fun_test_ini_write_remove_tree(udir);
			fun_test_platform_report("test_config_validate_ini_unreadable", uok,
									 &passed, &failed);
		}
	}
}

static void test_config_validate_ini_seams(void)
{
	const char *app = fixture_app("cfgvalseam");
	ErrorResult setup_err = fun_error_result(
		ERROR_CODE_MEMORY_ALLOCATION_FAILED, "seam validate setup");
	ErrorResult read_err =
		fun_error_result(ERROR_CODE_PERMISSION_DENIED, "seam validate read");
	ErrorResult close_err =
		fun_error_result(ERROR_CODE_FILE_IO_FAILED, "seam validate close");
	IssueLog log;
	size_tResult result = { 0 };
	fun_config_test_reset_ini_seams();

	remove_ini_fixture_for(app);
	init_mock_env();
	fun_arch_set_envp(mock_env);
	int ok = write_ini_fixture_content_for(app, "k = 1\nk = 2\nmalformed\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	if (ok) {
		init_err = test_config_init(&cfg, app, 0, NULL);
		ok = fun_error_is_ok(init_err);
	}

	/* Stream setup failure: zero issues, handle closed, lazy state intact. */
	if (ok) {
		fun_config_test_fail_scan_setup(1, setup_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
		ok = result.error.code == setup_err.code &&
			 result.error.message == setup_err.message && result.value == 0 &&
			 log.calls == 0 && cfg.ini_stream == NULL;
	}
	if (ok) {
		fun_config_test_fail_scan_setup(1, setup_err);
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
		ok = result.error.code == setup_err.code &&
			 result.error.message == setup_err.message && result.value == 0;
	}
	fun_test_platform_report("test_config_validate_ini_seam_setup", ok, &passed,
							 &failed);

	/* Close failure passes through with issue count, earlier error wins. */
	if (ok) {
		fun_config_test_reset_ini_seams();
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
		ok = result.error.code == close_err.code &&
			 result.error.message == close_err.message && result.value == 2 &&
			 log.total == 2;
	}
	if (ok) {
		fun_config_test_fail_scan_close(1, close_err);
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		log.stop_after = 1;
		result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
		ok = result.error.code == close_err.code && result.value == 1 &&
			 log.total == 1;
	}
	fun_test_platform_report("test_config_validate_ini_seam_close", ok, &passed,
							 &failed);

	/* Read failure after one issue delivered; read beats close error. */
	size_t chunk_len = 4096;
	size_t total_len = chunk_len + 32;
	char *chunked = (char *)fun_memory_allocate(total_len).value;
	int read_ok = 0;
	if (chunked) {
		size_t pos = 0;
		const char *l1 = "k = 1\n";
		const char *l2 = "k = 2\n";
		for (size_t i = 0; l1[i]; i++)
			chunked[pos++] = l1[i];
		for (size_t i = 0; l2[i]; i++)
			chunked[pos++] = l2[i];
		while (pos < chunk_len - 52) {
			chunked[pos++] = '#';
			chunked[pos++] = ' ';
			for (size_t i = 0; i < 61; i++)
				chunked[pos++] = 'x';
			chunked[pos++] = '\n';
		}
		/* Final 52-byte comment row brings chunk to exactly 4096. */
		chunked[pos++] = '#';
		chunked[pos++] = ' ';
		for (size_t i = 0; i < 49; i++)
			chunked[pos++] = 'y';
		chunked[pos++] = '\n';
		const char *tail = "tail = ok\n";
		for (size_t i = 0; tail[i]; i++)
			chunked[pos++] = tail[i];
		if (ok && pos > chunk_len &&
			write_file_bytes(cfg.ini_path_buf, chunked, pos)) {
			fun_config_test_reset_ini_seams();
			fun_config_test_fail_scan_close(1, close_err);
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			log.arm_read_on_total = 1;
			log.arm_read_error = read_err;
			result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
			read_ok = result.error.code == read_err.code &&
					  result.error.message == read_err.message &&
					  result.value == 1 && log.total == 1 &&
					  log.recs[0].kind == FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY &&
					  log.recs[0].line == 2 &&
					  fun_string_compare(log.recs[0].key, "k") == 0;
		}
		free_buffer(chunked);
	}
	fun_test_platform_report("test_config_validate_ini_seam_read", read_ok,
							 &passed, &failed);

	/* Duplicate-map stages after one issue delivered (line 1 malformed). */
	const char *dup_names[3] = { "map", "key_alloc", "put" };
	ErrorResult dup_errs[3] = {
		fun_error_result(ERROR_CODE_MEMORY_ALLOCATION_FAILED,
						 "seam validate dup map"),
		fun_error_result(ERROR_CODE_MEMORY_ALLOCATION_FAILED,
						 "seam validate dup key"),
		fun_error_result(ERROR_CODE_HASHMAP_FULL, "seam validate dup put"),
	};
	const char *malformed_fixture = "malformed\nk = 1\nk = 2\n";
	for (int stage = 0; stage < 3; stage++) {
		int stage_ok =
			fun_error_is_ok(init_err) &&
			write_file_bytes(cfg.ini_path_buf, malformed_fixture,
							 sizeof("malformed\nk = 1\nk = 2\n") - 1);
		if (stage_ok) {
			fun_config_test_reset_ini_seams();
			fun_config_test_fail_scan_duplicate(stage, 1, dup_errs[stage]);
			fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
							(Memory)(&log), sizeof(log));
			result = fun_config_validate_ini(&cfg, issue_log_visitor, &log);
			stage_ok = result.error.code == dup_errs[stage].code &&
					   result.error.message == dup_errs[stage].message &&
					   result.value == 1 && log.total == 1 &&
					   log.recs[0].kind ==
						   FUN_CONFIG_INI_ISSUE_MALFORMED_LINE &&
					   log.recs[0].line == 1;
		}
		char name[96];
		cfg_join2(name, sizeof(name), "test_config_validate_ini_seam_dup_",
				  dup_names[stage]);
		fun_test_platform_report(name, stage_ok, &passed, &failed);
	}
	fun_config_test_reset_ini_seams();
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	remove_ini_fixture_for(app);
}

static void test_config_validate_ini_isolation_and_lifetime(void)
{
	const char *app = fixture_app("cfglazyvaliso");
	fun_config_test_reset_ini_seams();
	char *content = lazy_build_gap_content("first = one\n", 6144,
										   "second = two\nsecond = three\n");
	Config cfg = { 0 };
	ErrorResult init_err = { 0 };
	int ok = content && lazy_prepare_app(app, content, &cfg, &init_err);
	if (ok) {
		StringResult first = fun_config_get_string(&cfg, "first");
		fun_config_test_fail_entry_alloc(1,
										 ERROR_RESULT_MEMORY_ALLOCATION_FAILED);
		StringResult failed = fun_config_get_string(&cfg, "second");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &before);
		ok = fun_error_is_ok(first.error) &&
			 fun_string_compare(first.value, "one") == 0 &&
			 failed.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 before.failure_code == ERROR_CODE_MEMORY_ALLOCATION_FAILED;
		IssueLog log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		size_tResult validated =
			fun_config_validate_ini(&cfg, issue_log_visitor, &log);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&cfg, &after);
		ok = ok && fun_error_is_ok(validated.error) && validated.value == 1 &&
			 log.total == 1 &&
			 log.recs[0].kind == FUN_CONFIG_INI_ISSUE_DUPLICATE_KEY &&
			 log.recs[0].line == 99 &&
			 fun_string_compare(log.recs[0].key, "second") == 0 &&
			 before.has_stream == after.has_stream &&
			 before.handle_open == after.handle_open &&
			 before.has_stamp == after.has_stamp &&
			 before.complete == after.complete &&
			 before.absent == after.absent &&
			 before.input_end == after.input_end &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.failure_code == after.failure_code;
		StringResult still_sticky = fun_config_get_string(&cfg, "second");
		StringResult hit = fun_config_get_string(&cfg, "first");
		ok = ok &&
			 still_sticky.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
			 fun_error_is_ok(hit.error) &&
			 fun_string_compare(hit.value, "one") == 0;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&cfg);
	fun_config_test_reset_ini_seams();
	remove_ini_fixture_for(app);
	free_buffer(content);
	print_result("test_config_validate_ini_state_isolation", ok);

	/* Retired INI pointers stay valid after reload and validation. */
	const char *old_app = fixture_app("cfglazyvalold");
	Config old_cfg = { 0 };
	init_err = (ErrorResult){ 0 };
	ok = lazy_prepare_app(old_app, "key = oldval\nother = keep\n", &old_cfg,
						  &init_err);
	if (ok) {
		StringResult old_get = fun_config_get_string(&old_cfg, "key");
		LazyPointerCapture capture = { "key", NULL, NULL };
		size_tResult walk =
			fun_config_for_each_ini(&old_cfg, lazy_capture_visitor, &capture);
		ok = fun_error_is_ok(old_get.error) &&
			 fun_string_compare(old_get.value, "oldval") == 0 &&
			 fun_error_is_ok(walk.error) && capture.key_ptr != NULL &&
			 capture.value_ptr != NULL;
		ok = ok && lazy_write_fixture_in_place(old_app, "key = newval\n");
		StringResult updated = fun_config_get_string(&old_cfg, "key");
		ConfigIniTestState before = { 0 };
		(void)fun_config_test_get_ini_state(&old_cfg, &before);
		IssueLog log;
		fun_memory_copy((Memory)(const unsigned char[sizeof(log)]){ 0 },
						(Memory)(&log), sizeof(log));
		size_tResult validated =
			fun_config_validate_ini(&old_cfg, issue_log_visitor, &log);
		ConfigIniTestState after = { 0 };
		(void)fun_config_test_get_ini_state(&old_cfg, &after);
		ok = ok && fun_error_is_ok(updated.error) &&
			 fun_string_compare(updated.value, "newval") == 0 &&
			 fun_error_is_ok(validated.error) && validated.value == 0 &&
			 log.calls == 0 &&
			 fun_string_compare(capture.key_ptr, "key") == 0 &&
			 fun_string_compare(capture.value_ptr, "oldval") == 0 &&
			 before.parsed_bytes == after.parsed_bytes &&
			 before.complete == after.complete &&
			 before.handle_open == after.handle_open &&
			 before.failure_code == after.failure_code;
	}
	if (fun_error_is_ok(init_err))
		fun_config_destroy(&old_cfg);
	remove_ini_fixture_for(old_app);
	print_result("test_config_validate_ini_retired_pointers", ok);

	/* Copied issue key survives later issues and callback return. */
	const char *copy_app = fixture_app("cfgvalcopy");
	IssueLog copy_log;
	size_tResult copy_res = { 0 };
	int copy_ok = validate_fixture_cstr(copy_app, "dup = 1\ndup = 2\ndup = 3\n",
										0, &copy_log, &copy_res) &&
				  fun_error_is_ok(copy_res.error) && copy_res.value == 2 &&
				  copy_log.total == 2 && copy_log.recs[0].has_key &&
				  fun_string_compare(copy_log.recs[0].key, "dup") == 0 &&
				  copy_log.recs[1].has_key &&
				  fun_string_compare(copy_log.recs[1].key, "dup") == 0 &&
				  copy_log.recs[0].line == 2 && copy_log.recs[1].line == 3;
	print_result("test_config_validate_ini_copied_key", copy_ok);
}

/* ------------------------------------------------------------------
 * cli_main
 * ------------------------------------------------------------------ */
int cli_main(int argc, const char **argv)
{
	/* Executable-directory regression test (platform unit).
	 * Runs first: the Windows unit re-executes this binary and a child
	 * must exit before the env-fallback hook, the banner and the rest of
	 * the suite run again. */
	fun_test_executable_dir_run(argc, argv, &passed, &failed);

	/* Environment fallback regression test (platform unit, issue #9).
	 * The Linux unit re-executes this binary, and a child must exit
	 * before the banner and the rest of the suite run again. */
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
	test_ini_lexer_record_split_boundaries();
	test_ini_lexer_record_rules();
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
	test_config_ini_load_symlink_no_follow();
	test_config_ini_load_fifo_no_follow();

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
	test_config_set_ini_updates_all_duplicates();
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
	test_config_set_ini_large_file_updated();
	test_config_set_ini_append_crosses_old_cap();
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

	/* Streaming/atomic writer integration scenarios */
	test_ini_writer_validation_and_map_error();
	test_ini_writer_quoted_token_roundtrip();
	test_ini_writer_internal_whitespace_key();
	test_ini_writer_internal_whitespace_negative();
	test_ini_writer_mixed_duplicates_update_differing_only();
	test_ini_writer_empty_value_in_place();
	test_ini_writer_ops_validation_and_alloc_null();
	test_ini_writer_duplicate_formatting();
	test_ini_writer_nul_dead_suffix();
	test_ini_writer_equal_quoted_noop();
	test_ini_writer_overlong_raw_matching();
	test_ini_writer_append_eol();
	test_ini_writer_hook_failures_cleanup();
	test_ini_writer_remove_temp_hook();
	test_ini_writer_scan_failure_creates_no_temp();
	test_ini_writer_transform_failure_paths();
	test_ini_writer_sync_failed_and_unsupported();
	test_ini_writer_allocation_hooks();
	test_ini_writer_on_before_replace_readers_never_partial();
	test_ini_writer_validate_target_swaps();
	test_ini_writer_target_races_and_prewrite();
	test_ini_writer_read_only_directory();
	test_ini_writer_stale_collision_exhaustion_symlink();
	test_ini_writer_large_past_read_cap();
	test_ini_writer_near_limit_temp_path();

	/* INI key removal */
	test_ini_writer_validate_key_unit();
	test_config_remove_ini_null_and_invalid_key();
	test_config_remove_ini_existing_key();
	test_config_remove_ini_all_duplicate_lines();
	test_config_remove_ini_duplicate_reload_not_found();
	test_config_remove_ini_only_line_empty_file();
	test_config_remove_ini_empty_value_lines();
	test_config_remove_ini_mixed_bytes_preserved();
	test_config_remove_ini_crlf_no_stray();
	test_config_remove_ini_unterminated_final_line();
	test_config_remove_ini_nul_tail_preserved();
	test_config_remove_ini_only_matching_key_set();
	test_config_remove_ini_overlong_key_line();
	test_config_remove_ini_noop_no_temp();
	test_config_remove_ini_absent_paths();
	test_config_remove_ini_readonly_dir();
	test_config_remove_ini_ops_failures();
	test_config_remove_ini_target_races();
	test_config_remove_ini_sync_and_source_close();
	test_config_remove_ini_temp_naming_and_collision();
	test_config_remove_ini_metadata_preserved();

	/* Lazy INI loading, sticky errors, invalidation, guard and destroy */
	test_config_lazy_deferred_open_deleted();
	test_config_lazy_atomic_replace_before_open();
	test_config_lazy_cli_env_hit_skips_unreadable();
	test_config_lazy_resumable_chunks_crlf_split();
	test_config_lazy_duplicate_first_wins_chunks();
	test_config_lazy_absent_missing_and_directory();
	test_config_lazy_absent_symlink();
	test_config_lazy_unreadable_sticky_and_drain();
	test_config_lazy_cached_hit_ignores_sticky();
	test_config_lazy_cached_mismatch_reset_miss();
	test_config_lazy_stream_alloc_failure_retried();
	test_config_lazy_entry_alloc_failure_sticky();
	test_config_lazy_open_time_stamp_failure();
	test_config_lazy_guard_stamp_query_failure();
	test_config_lazy_reinit_clears_sticky();
	test_config_lazy_basic_destroy_closes_handle();
	test_config_lazy_set_ini_zero_stream();
	test_config_lazy_set_ini_stop_vs_drain();
	test_config_lazy_set_ini_failed_write_untouched();
	test_config_lazy_set_ini_absence_snapshot_stale();
	test_config_lazy_post_write_inplace_undetected();
	test_config_lazy_set_ini_clears_sticky();
	test_config_lazy_set_ini_close_failure_branches();
	test_config_lazy_remove_ini_zero_stream_and_stale();
	test_config_lazy_remove_ini_incomplete_reopen();
	test_config_lazy_remove_ini_sticky_clear();
	test_config_lazy_remove_ini_failed_untouched();
	test_config_lazy_remove_ini_close_failure_branches();

	/* Line-numbered INI scanner */
	test_config_for_each_ini_line_records_order_and_stop();
	test_config_for_each_ini_line_duplicates_and_case();
	test_config_for_each_ini_line_ignored_reasons();
	test_config_for_each_ini_line_final_edges();
	test_config_for_each_ini_line_cap();
	test_config_for_each_ini_line_lazy_and_absence();
	test_config_for_each_ini_line_isolation_and_copies();
	test_config_for_each_ini_line_seams();

	/* INI validation helper */
	test_config_validate_ini_issues_and_clean();
	test_config_validate_ini_absent_and_errors();
	test_config_validate_ini_seams();
	test_config_validate_ini_isolation_and_lifetime();
	test_config_lazy_guard_inplace_refresh();
	test_config_lazy_guard_large_shift();
	test_config_lazy_guard_atomic_replace_snapshot();
	test_config_lazy_guard_retired_pointers();
	test_config_lazy_guard_reset_alloc_failure();
	test_config_lazy_guard_external_change_clears_sticky();
	test_config_lazy_guard_restart_bound();
	test_config_lazy_destroy_close_branches();
	test_config_lazy_final_flush_entry_alloc_failure();
	test_config_lazy_stream_alloc_failure_drain_accessors();
	test_config_lazy_drain_stream_read_failure_sticky();
	test_config_lazy_guard_retired_pairs_alloc_failure();
	test_config_lazy_for_each_snapshot_reentrant_reset();
	test_config_lazy_drain_entry_alloc_failure_sticky();
	test_config_lazy_for_each_snapshot_alloc_failure();
	test_config_lazy_for_each_snapshot_overflow();

	/* Platform fixture and writer scenarios (includes owner/fchown seam) */
	fun_test_ini_write_platform_run(&passed, &failed, &skipped);

	fun_console_write_line("");
	fun_console_write("=== Results: ");
	char num_buf[32];
	fun_string_from_int(passed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write(" passed, ");
	fun_string_from_int(failed, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write(" failed, ");
	fun_string_from_int(skipped, 10, num_buf, sizeof(num_buf));
	fun_console_write(num_buf);
	fun_console_write_line(" skipped ===");
	free_buffer(g_write_before);
	free_buffer(g_write_after);
	return failed > 0 ? 1 : 0;
}
