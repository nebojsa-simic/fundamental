#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include "fundamental/console/console.h"
#include "fundamental/string/string.h"

#include "../file_fixture.h"
#include "test_file_exists_seam.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"

#define MAX_TEST_COMPONENTS 16

// Helper: build a Path from a const char* string using caller-provided scratch space
static Path make_path(const char *str, char *buf, size_t buf_size,
					  const char **comps)
{
	Path p;
	p.components = comps;
	p.capacity = MAX_TEST_COMPONENTS;
	p.count = 0;
	p.is_absolute = false;
	p.root = NULL;
	if (str == NULL || buf == NULL)
		return p;
	size_t len = 0;
	while (str[len] && len < buf_size - 1) {
		buf[len] = str[len];
		len++;
	}
	buf[len] = '\0';
	fun_path_from_string(buf, &p);
	return p;
}

// Convenience macro: declare a Path named 'pvar' from string literal 'str'
#define MAKE_PATH(pvar, str)                        \
	char pvar##_buf_[512];                          \
	const char *pvar##_comps_[MAX_TEST_COMPONENTS]; \
	Path pvar = make_path(str, pvar##_buf_, sizeof(pvar##_buf_), pvar##_comps_)

// ============================================================================
// Fixture setup / teardown
//
// Fixture paths live under a unique per-run directory
// (test_output_file_exists_<pid>_<counter>) so concurrent suite processes do
// not share or delete each other's files. The test creates what it needs and
// removes only its own tree afterwards.
// ============================================================================

static int g_failures = 0;
static char g_fixture_root[128];
static unsigned g_fixture_counter;

static int init_fixture_root(void)
{
	g_fixture_counter++;
	char pid_text[32];
	char counter_text[32];
	char pid_prefix[128];
	char prefix[128];
	if (fun_error_is_error(
			fun_string_from_int((int64_t)test_file_exists_seam_process_id(), 10,
								pid_text, sizeof(pid_text))
				.error) ||
		fun_error_is_error(fun_string_from_int((int64_t)g_fixture_counter, 10,
											   counter_text,
											   sizeof(counter_text))
							   .error) ||
		fun_error_is_error(fun_string_join("test_output_file_exists_", pid_text,
										   pid_prefix, sizeof(pid_prefix))
							   .error) ||
		fun_error_is_error(
			fun_string_join(pid_prefix, "_", prefix, sizeof(prefix)).error) ||
		fun_error_is_error(fun_string_join(prefix, counter_text, g_fixture_root,
										   sizeof(g_fixture_root))
							   .error))
		return 0;
	return 1;
}

static void fixture_child_path(const char *suffix, char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return;
	out[0] = '\0';
	if (suffix == NULL || suffix[0] == '\0') {
		if (fun_error_is_error(
				fun_string_copy(g_fixture_root, out, out_size).error))
			out[0] = '\0';
		return;
	}
	char base[192];
	if (fun_error_is_error(
			fun_string_join(g_fixture_root, "/", base, sizeof(base)).error) ||
		fun_error_is_error(fun_string_join(base, suffix, out, out_size).error))
		out[0] = '\0';
}

// Convenience macro: declare a Path named 'pvar' under the fixture root
#define MAKE_FIXTURE_PATH(pvar, suffix)                             \
	char pvar##_src_[256];                                          \
	fixture_child_path((suffix), pvar##_src_, sizeof(pvar##_src_)); \
	MAKE_PATH(pvar, pvar##_src_)

static int create_fixture_file(const char *suffix)
{
	char path[256];
	fixture_child_path(suffix, path, sizeof(path));
	return test_fixture_create(path) ? 1 : 0;
}

static void remove_fixture_file(const char *suffix)
{
	char path[256];
	fixture_child_path(suffix, path, sizeof(path));
	(void)test_fixture_remove(path);
}

static int create_fixture_dir(const char *suffix)
{
	MAKE_FIXTURE_PATH(dir_path, suffix);
	return fun_error_is_ok(fun_filesystem_create_directory(dir_path));
}

static void remove_fixture_dir(const char *suffix)
{
	MAKE_FIXTURE_PATH(dir_path, suffix);
	(void)fun_filesystem_remove_directory(dir_path);
}

static void setup_fixtures(void)
{
	if (!init_fixture_root() || !create_fixture_dir("") ||
		!create_fixture_dir("existing_dir") ||
		!create_fixture_dir("dir_exists_test") ||
		!create_fixture_dir("path_exists_dir") ||
		!create_fixture_file("file_exists_test.txt") ||
		!create_fixture_file("existing_file.txt") ||
		!create_fixture_file("path_exists_file.txt")) {
		fun_console_write_line("FAIL: fixture setup");
		g_failures++;
	}
}

static void cleanup_fixtures(void)
{
	if (g_fixture_root[0] == '\0')
		return;
	remove_fixture_file("file_exists_test.txt");
	remove_fixture_file("existing_file.txt");
	remove_fixture_file("path_exists_file.txt");
	remove_fixture_dir("existing_dir");
	remove_fixture_dir("dir_exists_test");
	remove_fixture_dir("path_exists_dir");
	remove_fixture_dir("");
}

// Helper function to print test result
static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
	} else {
		fun_console_write(RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		g_failures++;
	}
}

// ============================================================================
// Tests for fun_file_exists
// ============================================================================

static void test_fun_file_exists_existing_file(void)
{
	int passed = 0;

	// Test file exists
	MAKE_FIXTURE_PATH(test_path, "file_exists_test.txt");
	boolResult result = fun_file_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == true) {
		passed = 1;
	}

	print_test_result("fun_file_exists: existing file", passed);
}

static void test_fun_file_exists_nonexistent_file(void)
{
	int passed = 0;

	// Test file doesn't exist
	MAKE_FIXTURE_PATH(test_path, "nonexistent_file.txt");
	boolResult result = fun_file_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_file_exists: nonexistent file", passed);
}

static void test_fun_file_exists_directory_path(void)
{
	int passed = 0;

	// Test that file_exists returns false for directory
	MAKE_FIXTURE_PATH(test_path, "existing_dir");
	boolResult result = fun_file_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_file_exists: directory path", passed);
}

static void test_fun_file_exists_invalid_path(void)
{
	int passed = 0;

	// NULL components with count>0 causes fun_path_to_string to return error
	Path null_path = { NULL, 1, false, 0, NULL };
	boolResult result = fun_file_exists(null_path);

	if (fun_error_is_error(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_file_exists: NULL path", passed);
}

// ============================================================================
// Tests for fun_directory_exists
// ============================================================================

static void test_fun_directory_exists_existing_directory(void)
{
	int passed = 0;

	// Test directory exists
	MAKE_FIXTURE_PATH(test_path, "dir_exists_test");
	boolResult result = fun_directory_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == true) {
		passed = 1;
	}

	print_test_result("fun_directory_exists: existing directory", passed);
}

static void test_fun_directory_exists_nonexistent_directory(void)
{
	int passed = 0;

	// Test directory doesn't exist
	MAKE_FIXTURE_PATH(test_path, "nonexistent_dir");
	boolResult result = fun_directory_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_directory_exists: nonexistent directory", passed);
}

static void test_fun_directory_exists_file_path(void)
{
	int passed = 0;

	// Test that directory_exists returns false for file
	MAKE_FIXTURE_PATH(test_path, "existing_file.txt");
	boolResult result = fun_directory_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_directory_exists: file path", passed);
}

static void test_fun_directory_exists_invalid_path(void)
{
	int passed = 0;

	// NULL components with count>0 causes fun_path_to_string to return error
	Path null_path = { NULL, 1, false, 0, NULL };
	boolResult result = fun_directory_exists(null_path);

	if (fun_error_is_error(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_directory_exists: NULL path", passed);
}

// ============================================================================
// Tests for fun_path_exists
// ============================================================================

static void test_fun_path_exists_existing_file(void)
{
	int passed = 0;

	// Test path exists (as file)
	MAKE_FIXTURE_PATH(test_path, "path_exists_file.txt");
	boolResult result = fun_path_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == true) {
		passed = 1;
	}

	print_test_result("fun_path_exists: existing file", passed);
}

static void test_fun_path_exists_existing_directory(void)
{
	int passed = 0;

	// Test path exists (as directory)
	MAKE_FIXTURE_PATH(test_path, "path_exists_dir");
	boolResult result = fun_path_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == true) {
		passed = 1;
	}

	print_test_result("fun_path_exists: existing directory", passed);
}

static void test_fun_path_exists_nonexistent_path(void)
{
	int passed = 0;

	// Test path doesn't exist
	MAKE_FIXTURE_PATH(test_path, "nonexistent_path");
	boolResult result = fun_path_exists(test_path);

	if (fun_error_is_ok(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_path_exists: nonexistent path", passed);
}

static void test_fun_path_exists_invalid_path(void)
{
	int passed = 0;

	// NULL components with count>0 causes fun_path_to_string to return error
	Path null_path = { NULL, 1, false, 0, NULL };
	boolResult result = fun_path_exists(null_path);

	if (fun_error_is_error(result.error) && result.value == false) {
		passed = 1;
	}

	print_test_result("fun_path_exists: NULL path", passed);
}

// ============================================================================
// Main
// ============================================================================

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("=== File Existence Tests ===");
	fun_console_write_line("");
	setup_fixtures();

	fun_console_write_line("-- fun_file_exists tests --");
	test_fun_file_exists_existing_file();
	test_fun_file_exists_nonexistent_file();
	test_fun_file_exists_directory_path();
	test_fun_file_exists_invalid_path();

	fun_console_write_line("");
	fun_console_write_line("-- fun_directory_exists tests --");
	test_fun_directory_exists_existing_directory();
	test_fun_directory_exists_nonexistent_directory();
	test_fun_directory_exists_file_path();
	test_fun_directory_exists_invalid_path();

	fun_console_write_line("");
	fun_console_write_line("-- fun_path_exists tests --");
	test_fun_path_exists_existing_file();
	test_fun_path_exists_existing_directory();
	test_fun_path_exists_nonexistent_path();
	test_fun_path_exists_invalid_path();

	cleanup_fixtures();

	fun_console_write_line("");
	if (g_failures == 0) {
		fun_console_write_line("=== Tests Complete ===");
	} else {
		fun_console_write_line("=== Tests FAILED ===");
	}

	return g_failures ? 1 : 0;
}
