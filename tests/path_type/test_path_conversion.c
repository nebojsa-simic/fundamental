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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = "C:";

	char buffer[512];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	// Explicit root renders verbatim followed by the platform separator.
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[64] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "home", expected, sizeof(expected));
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "user", expected, sizeof(expected));
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "documents", expected, sizeof(expected));
	int passed = (result.code == ERROR_CODE_NO_ERROR &&
				  fun_string_compare(buffer, expected) == 0);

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
	path.root = NULL;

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
	path.root = NULL;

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
	path.root = NULL;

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
	Path path = { components, 0, false, MAX_COMPONENTS, NULL };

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
	Path path = { components, 0, false, MAX_COMPONENTS, NULL };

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
	Path path = { components, 0, false, MAX_COMPONENTS, NULL };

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
	Path path = { components, 9, false, 2, NULL };

	ErrorResult result =
		fun_path_from_cstr("a/b/c", buffer, sizeof(buffer), &path);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 path.count == 9 && fun_string_compare(buffer, "a/b/c") == 0;

	print_test_result(test_name, passed);
}

static int fill_z(char *buffer, size_t size)
{
	for (size_t i = 0; i < size; i++)
		buffer[i] = 'Z';
	return 1;
}

static int all_z(const char *buffer, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		if (buffer[i] != 'Z')
			return 0;
	}
	return 1;
}

static void test_path_root_field_default_null(void)
{
	const char *test_name = "Path root field defaults to NULL";
	const char *components[2] = { "a", NULL };
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
	Path path = { components, 0, false, 2 };
#pragma GCC diagnostic pop

	int passed = path.root == NULL;
	print_test_result(test_name, passed);
}

static void test_path_to_string_explicit_root_and_root_only(void)
{
	const char *test_name = "fun_path_to_string - explicit root root-only";
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	const char *components[1] = { NULL };
	Path root_only = { components, 0, true, 1, "C:" };
	char buffer[64];
	ErrorResult result = fun_path_to_string(root_only, buffer, sizeof(buffer));
	char expected[16] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	int passed = result.code == ERROR_CODE_NO_ERROR &&
				 fun_string_compare(buffer, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_to_string_extended_device_roots(void)
{
	const char *test_name = "fun_path_to_string - extended/device roots";
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	const char *components[] = { "dir" };
	Path extended = { components, 1, true, 1, "\\\\?\\C:" };
	Path device = { components, 1, true, 1, "\\\\.\\C:" };
	Path extended_only = { components, 0, true, 1, "\\\\?\\C:" };
	Path device_only = { components, 0, true, 1, "\\\\.\\C:" };
	char buffer[64];
	char expected[64];
	expected[0] = '\0';
	(void)fun_string_join("\\\\?\\C:", sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "dir", expected, sizeof(expected));
	int passed =
		fun_error_is_ok(fun_path_to_string(extended, buffer, sizeof(buffer))) &&
		fun_string_compare(buffer, expected) == 0;
	(void)fun_string_join("\\\\.\\C:", sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "dir", expected, sizeof(expected));
	passed =
		passed &&
		fun_error_is_ok(fun_path_to_string(device, buffer, sizeof(buffer))) &&
		fun_string_compare(buffer, expected) == 0;
	expected[0] = '\0';
	(void)fun_string_join("\\\\?\\C:", sep_text, expected, sizeof(expected));
	passed = passed &&
			 fun_error_is_ok(
				 fun_path_to_string(extended_only, buffer, sizeof(buffer))) &&
			 fun_string_compare(buffer, expected) == 0;
	expected[0] = '\0';
	(void)fun_string_join("\\\\.\\C:", sep_text, expected, sizeof(expected));
	passed = passed &&
			 fun_error_is_ok(
				 fun_path_to_string(device_only, buffer, sizeof(buffer))) &&
			 fun_string_compare(buffer, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_to_string_empty_absolute_null_components(void)
{
	const char *test_name =
		"fun_path_to_string - count 0 NULL components roots";
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char buffer[64];
	Path relative = { NULL, 0, false, 0, NULL };
	Path explicit_root = { NULL, 0, true, 0, "C:" };
	int passed =
		fun_error_is_ok(fun_path_to_string(relative, buffer, sizeof(buffer))) &&
		fun_string_compare(buffer, ".") == 0;
	char expected[16] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	passed = passed &&
			 fun_error_is_ok(
				 fun_path_to_string(explicit_root, buffer, sizeof(buffer))) &&
			 fun_string_compare(buffer, expected) == 0;

	Path rootless = { NULL, 0, true, 0, NULL };
	if (fun_error_is_ok(fun_path_to_string(rootless, buffer, sizeof(buffer)))) {
		if (sep == '/') {
			passed = passed && fun_string_compare(buffer, "/") == 0;
		} else {
			size_t len = (size_t)fun_string_length(buffer);
			passed =
				passed && len >= 3 && buffer[len - 1] == sep &&
				(buffer[1] == ':' || (buffer[0] == '\\' && buffer[1] == '\\'));
		}
	} else {
		passed = 0;
	}
	print_test_result(test_name, passed);
}

static void test_path_to_string_root_buffer_boundary(void)
{
	const char *test_name = "fun_path_to_string - root prefix buffer boundary";
	const char *components[] = { "dir" };
	Path path = { components, 1, true, 1, "C:" };
	char exact[7];
	char small[6];
	fill_z(small, sizeof(small));
	ErrorResult ok_result = fun_path_to_string(path, exact, sizeof(exact));
	ErrorResult small_result = fun_path_to_string(path, small, sizeof(small));
	char sep = fun_path_separator();
	char expected[16] = "C:";
	char sep_text[2] = { sep, '\0' };
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "dir", expected, sizeof(expected));
	int passed = ok_result.code == ERROR_CODE_NO_ERROR &&
				 fun_string_compare(exact, expected) == 0 &&
				 small_result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 all_z(small, sizeof(small));
	print_test_result(test_name, passed);
}

static void test_path_root_invariants_conversion(void)
{
	const char *test_name = "root invariants rejected by conversion";
	const char *components[] = { "a" };
	const char *bad_roots[] = { "C:/", "C:\\" };
	char buffer[32];
	fill_z(buffer, sizeof(buffer));
	Path relative_root = { components, 1, false, 1, "C:" };
	Path empty_root = { components, 1, true, 1, "" };
	int passed =
		!fun_path_is_valid(relative_root) && !fun_path_is_valid(empty_root) &&
		fun_path_to_string(relative_root, buffer, sizeof(buffer)).code ==
			ERROR_CODE_PATH_INVALID &&
		all_z(buffer, sizeof(buffer));
	for (size_t i = 0; i < sizeof(bad_roots) / sizeof(bad_roots[0]); i++) {
		Path bad = { components, 1, true, 1, bad_roots[i] };
		passed = passed && !fun_path_is_valid(bad) &&
				 fun_path_to_string(bad, buffer, sizeof(buffer)).code ==
					 ERROR_CODE_PATH_INVALID;
	}
	print_test_result(test_name, passed);
}

static void test_path_structural_noncanonical_root_verbatim(void)
{
	const char *test_name = "structurally valid non-canonical root verbatim";
	const char *components[] = { "child" };
	Path path = { components, 1, true, 1, "custom:root" };
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[64] = "custom:root";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "child", expected, sizeof(expected));
	char buffer[64];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));
	int passed = fun_path_is_valid(path) &&
				 result.code == ERROR_CODE_NO_ERROR &&
				 fun_string_compare(buffer, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_conversion_validation_precedence(void)
{
	const char *test_name = "conversion validation precedence";
	const char *components[] = { "a", "b", "c" };
	char buffer[32];
	fill_z(buffer, sizeof(buffer));
	Path nonempty_null_bad_root = { NULL, 1, true, 4, "C:/" };
	Path nonempty_null_overcap = { NULL, 1, true, 0, NULL };
	Path empty_null_bad_root = { NULL, 0, true, 0, "C:/" };
	Path nonempty_bad_root_overcap = { components, 3, true, 2, "C:/" };
	int passed =
		fun_path_to_string(nonempty_null_bad_root, buffer, sizeof(buffer))
				.code == ERROR_CODE_NULL_POINTER &&
		fun_path_to_string(nonempty_null_overcap, buffer, sizeof(buffer)).code ==
			ERROR_CODE_NULL_POINTER &&
		fun_path_to_string(empty_null_bad_root, buffer, sizeof(buffer)).code ==
			ERROR_CODE_PATH_INVALID &&
		fun_path_to_string(nonempty_bad_root_overcap, buffer, sizeof(buffer))
				.code == ERROR_CODE_PATH_INVALID;
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[16] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	Path empty_null_valid_root = { NULL, 0, true, 0, "C:" };
	passed = passed &&
			 fun_error_is_ok(fun_path_to_string(empty_null_valid_root, buffer,
												sizeof(buffer))) &&
			 fun_string_compare(buffer, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_from_string_capacity_preserves_input(void)
{
	const char *test_name =
		"fun_path_from_string - capacity failure preserves input";
	char buffer[] = "root//dir/file";
	const char *slots[2];
	const char *sentinel = "K:";
	const char *canary = "CANARY";
	slots[0] = canary;
	slots[1] = NULL;
	Path dest = { slots, 7, true, 1, sentinel };
	ErrorResult result = fun_path_from_string(buffer, &dest);
	int passed = result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 fun_string_compare(buffer, "root//dir/file") == 0 &&
				 dest.count == 7 && dest.is_absolute == true &&
				 dest.capacity == 1 && dest.root == sentinel &&
				 dest.components == slots && slots[0] == canary;
	print_test_result(test_name, passed);
}

static void test_path_all_null_components_render(void)
{
	const char *test_name =
		"fun_path_to_string - relative all-NULL components render empty";
	const char *components[1] = { NULL };
	Path path = { components, 1, false, 1, NULL };
	char buffer[8];
	for (size_t i = 0; i < sizeof(buffer); i++)
		buffer[i] = 'Z';
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));
	int passed = result.code == ERROR_CODE_NO_ERROR && buffer[0] == '\0' &&
				 !fun_path_is_valid(path);
	const char *empty_components[1] = { NULL };
	Path empty = { empty_components, 0, false, 1, NULL };
	char dot_buffer[8];
	ErrorResult dot_result =
		fun_path_to_string(empty, dot_buffer, sizeof(dot_buffer));
	passed = passed && dot_result.code == ERROR_CODE_NO_ERROR &&
			 fun_string_compare(dot_buffer, ".") == 0;
	print_test_result(test_name, passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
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
	test_path_from_string_capacity_preserves_input();
	test_path_all_null_components_render();

	// Root model tests
	test_path_root_field_default_null();
	test_path_to_string_explicit_root_and_root_only();
	test_path_to_string_extended_device_roots();
	test_path_to_string_empty_absolute_null_components();
	test_path_to_string_root_buffer_boundary();
	test_path_root_invariants_conversion();
	test_path_structural_noncanonical_root_verbatim();
	test_path_conversion_validation_precedence();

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
