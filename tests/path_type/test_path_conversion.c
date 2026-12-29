#include "fundamental/filesystem/filesystem.h"
#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m\033[0m"

#define MAX_COMPONENTS 32

static int tests_passed = 0;
static int tests_failed = 0;

static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		tests_passed++;
	} else {
		fun_console_write(RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		tests_failed++;
	}
}

static void test_path_from_string_absolute_unix(void)
{
	const char *test_name = "fun_path_from_string - absolute Unix path";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	char path_str[] = "/home/user/documents/file.txt";
	ErrorResult result = fun_path_from_string(path_str, &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR &&
				  path.is_absolute == true && path.count == 4);

	print_test_result(test_name, passed);
}

static void test_path_from_string_relative(void)
{
	const char *test_name = "fun_path_from_string - relative path";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	char path_str[] = "documents/file.txt";
	ErrorResult result = fun_path_from_string(path_str, &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR &&
				  path.is_absolute == false && path.count == 2);

	print_test_result(test_name, passed);
}

static void test_path_from_string_with_dot_components(void)
{
	const char *test_name = "fun_path_from_string - path with . and ..";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	char path_str[] = "./documents/../file.txt";
	ErrorResult result = fun_path_from_string(path_str, &path);

	// Should preserve . and .. without normalization
	int passed = (result.code == ERROR_CODE_NO_ERROR && path.count == 4);

	print_test_result(test_name, passed);
}

static void test_path_from_string_multiple_separators(void)
{
	const char *test_name = "fun_path_from_string - multiple separators";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	char path_str[] = "/home//user///documents";
	ErrorResult result = fun_path_from_string(path_str, &path);

	// Multiple separators should be treated as single separator
	int passed = (result.code == ERROR_CODE_NO_ERROR && path.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_from_string_trailing_separator(void)
{
	const char *test_name = "fun_path_from_string - trailing separator";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	char path_str[] = "/home/user/";
	ErrorResult result = fun_path_from_string(path_str, &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR && path.count == 2);

	print_test_result(test_name, passed);
}

static void test_path_from_string_null_input(void)
{
	const char *test_name = "fun_path_from_string - NULL input";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	ErrorResult result = fun_path_from_string(NULL, &path);

	int passed = (result.code == ERROR_CODE_NULL_POINTER);

	print_test_result(test_name, passed);
}

static void test_path_from_string_empty_string(void)
{
	const char *test_name = "fun_path_from_string - empty string";
	Path path;
	const char *components[MAX_COMPONENTS];
	path.components = components;
	path.capacity = MAX_COMPONENTS;

	ErrorResult result = fun_path_from_string("", &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR && path.count == 0 &&
				  path.is_absolute == false);

	print_test_result(test_name, passed);
}

static void test_path_to_string_absolute(void)
{
	const char *test_name = "fun_path_to_string - absolute path";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };
	path.components = path_components;
	path.count = 3;
	path.is_absolute = true;
	path.capacity = 3;

	char buffer[512];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	// Should start with separator
	int passed = (result.code == ERROR_CODE_NO_ERROR &&
				  (buffer[0] == '/' || buffer[0] == '\\'));

	print_test_result(test_name, passed);
}

static void test_path_to_string_relative(void)
{
	const char *test_name = "fun_path_to_string - relative path";
	Path path;
	const char *path_components[] = { "documents", "file.txt" };
	path.components = path_components;
	path.count = 2;
	path.is_absolute = false;
	path.capacity = 2;

	char buffer[512];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	// Should NOT start with separator
	int passed = (result.code == ERROR_CODE_NO_ERROR && buffer[0] != '/' &&
				  buffer[0] != '\\');

	print_test_result(test_name, passed);
}

static void test_path_to_string_empty_path(void)
{
	const char *test_name = "fun_path_to_string - empty path";
	Path path;
	path.components = NULL;
	path.count = 0;
	path.is_absolute = false;
	path.capacity = 0;

	char buffer[512];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	int passed = (result.code == ERROR_CODE_NO_ERROR &&
				  fun_string_compare(buffer, ".") == 0);

	print_test_result(test_name, passed);
}

static void test_path_to_string_buffer_too_small(void)
{
	const char *test_name = "fun_path_to_string - buffer too small";
	Path path;
	const char *path_components[] = { "verylongcomponentname" };
	path.components = path_components;
	path.count = 1;
	path.is_absolute = false;
	path.capacity = 1;

	char buffer[5];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL);

	print_test_result(test_name, passed);
}

static void test_path_from_cstr_zero_buffer(void)
{
	const char *test_name = "fun_path_from_cstr - zero buffer writes nothing";
	char buffer[4] = { 'X', 'X', 'X', '\0' };
	const char *components[MAX_COMPONENTS];
	Path path = { components, 0, false, MAX_COMPONENTS };

	ErrorResult result = fun_path_from_cstr("abc", buffer, 0, &path);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 buffer[0] == 'X' && path.count == 0;

	print_test_result(test_name, passed);
}

static void test_path_from_cstr_exact_fit(void)
{
	const char *test_name = "fun_path_from_cstr - exact fit";
	char buffer[4];
	const char *components[MAX_COMPONENTS];
	Path path = { components, 0, false, MAX_COMPONENTS };

	ErrorResult result =
		fun_path_from_cstr("abc", buffer, sizeof(buffer), &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && path.count == 1 &&
				 path.components[0] == buffer &&
				 fun_string_compare(path.components[0], "abc") == 0;

	print_test_result(test_name, passed);
}

static void test_path_from_cstr_too_small(void)
{
	const char *test_name = "fun_path_from_cstr - too small writes nothing";
	char buffer[3] = { 'X', 'X', '\0' };
	const char *components[MAX_COMPONENTS];
	Path path = { components, 0, false, MAX_COMPONENTS };

	ErrorResult result =
		fun_path_from_cstr("abc", buffer, sizeof(buffer), &path);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 buffer[0] == 'X' && buffer[1] == 'X' && path.count == 0;

	print_test_result(test_name, passed);
}

static void test_path_from_cstr_component_capacity(void)
{
	const char *test_name =
		"fun_path_from_cstr - component capacity leaves destination untouched";
	char buffer[16];
	const char *components[3];
	Path path = { components, 9, false, 2 };

	ErrorResult result =
		fun_path_from_cstr("a/b/c", buffer, sizeof(buffer), &path);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 path.count == 9 && fun_string_compare(buffer, "a/b/c") == 0;

	print_test_result(test_name, passed);
}

int main(void)
{
	fun_console_write_line("Path Conversion Tests");
	fun_console_write_line("");

	// String to Path tests
	test_path_from_string_absolute_unix();
	test_path_from_string_relative();
	test_path_from_string_with_dot_components();
	test_path_from_string_multiple_separators();
	test_path_from_string_trailing_separator();
	test_path_from_string_null_input();
	test_path_from_string_empty_string();

	// Const-string to Path tests
	test_path_from_cstr_zero_buffer();
	test_path_from_cstr_exact_fit();
	test_path_from_cstr_too_small();
	test_path_from_cstr_component_capacity();

	// Path to String tests
	test_path_to_string_absolute();
	test_path_to_string_relative();
	test_path_to_string_empty_path();
	test_path_to_string_buffer_too_small();

	fun_console_write_line("");
	fun_console_write_line("=== Results ===");
	{
		char count[32];
		fun_string_from_int((int64_t)tests_passed, 10, count, sizeof(count));
		fun_console_write("Passed: ");
		fun_console_write_line(count);
		fun_string_from_int((int64_t)tests_failed, 10, count, sizeof(count));
		fun_console_write("Failed: ");
		fun_console_write_line(count);
	}
	fun_console_flush();

	return tests_failed > 0 ? 1 : 0;
}
