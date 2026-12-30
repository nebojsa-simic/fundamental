#include "fundamental/filesystem/filesystem.h"
#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define RED_CROSS "\033[0;31m\u2717\033[0m"

#define MAX_COMPONENTS 32

/* A value the implementation must never read as a component. */
#define CANARY ((const char *)0xA5A5)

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

static void test_path_join_base_relative(void)
{
	const char *test_name = "fun_path_join - base and relative";
	Path base, relative, output;
	const char *base_components[] = { "home", "user" };
	const char *rel_components[] = { "documents" };
	const char *out_components[MAX_COMPONENTS];

	base.components = base_components;
	base.count = 2;
	base.is_absolute = true;
	base.capacity = MAX_COMPONENTS;
	base.root = NULL;

	relative.components = rel_components;
	relative.count = 1;
	relative.is_absolute = false;
	relative.capacity = MAX_COMPONENTS;
	relative.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_join(base, relative, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3 &&
				  output.is_absolute == true);

	print_test_result(test_name, passed);
}

static void test_path_join_with_dot_dot(void)
{
	const char *test_name = "fun_path_join - with .. component";
	Path base, relative, output;
	const char *base_components[] = { "home", "user", "documents" };
	const char *rel_components[] = { "..", "pictures" };
	const char *out_components[MAX_COMPONENTS];

	base.components = base_components;
	base.count = 3;
	base.is_absolute = true;
	base.capacity = MAX_COMPONENTS;
	base.root = NULL;

	relative.components = rel_components;
	relative.count = 2;
	relative.is_absolute = false;
	relative.capacity = MAX_COMPONENTS;
	relative.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_join(base, relative, &output);

	// Should remove "documents" and add "pictures"
	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_join_with_dot(void)
{
	const char *test_name = "fun_path_join - with . component";
	Path base, relative, output;
	const char *base_components[] = { "home", "user" };
	const char *rel_components[] = { ".", "documents" };
	const char *out_components[MAX_COMPONENTS];

	base.components = base_components;
	base.count = 2;
	base.is_absolute = true;
	base.capacity = MAX_COMPONENTS;
	base.root = NULL;

	relative.components = rel_components;
	relative.count = 2;
	relative.is_absolute = false;
	relative.capacity = MAX_COMPONENTS;
	relative.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_join(base, relative, &output);

	// . should be ignored
	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_join_empty_relative(void)
{
	const char *test_name = "fun_path_join - empty relative";
	Path base, relative, output;
	const char *base_components[] = { "home", "user" };
	const char *out_components[MAX_COMPONENTS];

	base.components = base_components;
	base.count = 2;
	base.is_absolute = true;
	base.capacity = MAX_COMPONENTS;
	base.root = NULL;

	relative.components = NULL;
	relative.count = 0;
	relative.is_absolute = false;
	relative.capacity = 0;
	relative.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_join(base, relative, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 2);

	print_test_result(test_name, passed);
}

static void test_path_normalize_with_dot(void)
{
	const char *test_name = "fun_path_normalize - with . components";
	Path path, output;
	const char *path_components[] = { "home", ".", "user", ".", "documents" };
	const char *out_components[MAX_COMPONENTS];

	path.components = path_components;
	path.count = 5;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_normalize(path, &output);

	// All . should be removed
	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_normalize_with_dot_dot(void)
{
	const char *test_name = "fun_path_normalize - with .. components";
	Path path, output;
	const char *path_components[] = { "home", "user", "..", "documents" };
	const char *out_components[MAX_COMPONENTS];

	path.components = path_components;
	path.count = 4;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_normalize(path, &output);

	// user and .. should cancel out
	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 2);

	print_test_result(test_name, passed);
}

static void test_path_normalize_already_clean(void)
{
	const char *test_name = "fun_path_normalize - already clean";
	Path path, output;
	const char *path_components[] = { "home", "user", "documents" };
	const char *out_components[MAX_COMPONENTS];

	path.components = path_components;
	path.count = 3;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_normalize(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_normalize_array_alias(void)
{
	const char *test_name = "fun_path_normalize - array alias";
	const char *components[] = { "home", ".", "user" };
	Path path = { components, 3, false, 3, NULL };
	Path output = { components, 0, false, 3, NULL };

	ErrorResult result = fun_path_normalize(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 2 &&
				  fun_string_compare(components[0], "home") == 0 &&
				  fun_string_compare(components[1], "user") == 0);

	print_test_result(test_name, passed);
}

static void test_path_normalize_struct_alias(void)
{
	const char *test_name = "fun_path_normalize - struct alias";
	const char *components[] = { "home", ".", "user", "..", "documents" };
	Path path = { components, 5, false, 5, NULL };

	ErrorResult result = fun_path_normalize(path, &path);

	int passed = (result.code == ERROR_CODE_NO_ERROR && path.count == 2 &&
				  fun_string_compare(components[0], "home") == 0 &&
				  fun_string_compare(components[1], "documents") == 0);

	print_test_result(test_name, passed);
}

static void test_path_get_parent_nested(void)
{
	const char *test_name = "fun_path_get_parent - nested path";
	Path path, output;
	const char *path_components[] = { "home", "user", "documents", "file.txt" };
	const char *out_components[MAX_COMPONENTS];

	path.components = path_components;
	path.count = 4;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_get_parent(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

	print_test_result(test_name, passed);
}

static void test_path_get_parent_single(void)
{
	const char *test_name = "fun_path_get_parent - single component";
	Path path, output;
	const char *path_components[] = { "home" };
	const char *out_components[MAX_COMPONENTS];

	path.components = path_components;
	path.count = 1;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_get_parent(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 0);

	print_test_result(test_name, passed);
}

static void test_path_get_filename_nested(void)
{
	const char *test_name = "fun_path_get_filename - nested path";
	Path path, output;
	const char *path_components[] = { "home", "user", "documents", "file.txt" };
	const char *out_components[1];

	path.components = path_components;
	path.count = 4;
	path.is_absolute = true;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = 1;
	output.root = NULL;

	ErrorResult result = fun_path_get_filename(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 1);

	print_test_result(test_name, passed);
}

static void test_path_get_filename_single(void)
{
	const char *test_name = "fun_path_get_filename - single component";
	Path path, output;
	const char *path_components[] = { "file.txt" };
	const char *out_components[1];

	path.components = path_components;
	path.count = 1;
	path.is_absolute = false;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = 1;
	output.root = NULL;

	ErrorResult result = fun_path_get_filename(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 1);

	print_test_result(test_name, passed);
}

/* ------------------------------------------------------------------
 * Capacity contract
 * ------------------------------------------------------------------ */

static void test_path_from_string_overflow(void)
{
	const char *test_name =
		"fun_path_from_string - capacity overflow writes nothing";
	const char *slots[5];
	char buffer[256] = "a/b/c/d/e";
	Path output = { slots, 99, true, 4, NULL };
	slots[4] = CANARY;

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 99 && output.is_absolute == true &&
				 slots[4] == CANARY &&
				 fun_string_compare(buffer, "a/b/c/d/e") == 0;

	print_test_result(test_name, passed);
}

static void test_path_from_string_exact_fit(void)
{
	const char *test_name = "fun_path_from_string - exact fit";
	const char *slots[5];
	char buffer[256] = "a/b/c/d";
	Path output = { slots, 0, false, 4, NULL };
	slots[4] = CANARY;

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && output.count == 4 &&
				 slots[4] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_join_overflow(void)
{
	const char *test_name = "fun_path_join - capacity overflow writes nothing";
	const char *base_components[] = { "a", "b", "c", "d" };
	const char *rel_components[] = { "e" };
	const char *slots[5];
	Path base = { base_components, 4, false, 4, NULL };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { slots, 77, true, 4, NULL };
	slots[4] = CANARY;

	ErrorResult result = fun_path_join(base, relative, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 77 && output.is_absolute == true &&
				 slots[4] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_join_exact_fit(void)
{
	const char *test_name = "fun_path_join - exact fit";
	const char *base_components[] = { "a", "b" };
	const char *rel_components[] = { "c" };
	const char *slots[4];
	Path base = { base_components, 2, false, 2, NULL };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { slots, 0, false, 3, NULL };
	slots[3] = CANARY;

	ErrorResult result = fun_path_join(base, relative, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && output.count == 3 &&
				 slots[3] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_normalize_overflow(void)
{
	const char *test_name =
		"fun_path_normalize - capacity overflow writes nothing";
	const char *path_components[] = { "a", "b", "c", "d" };
	const char *slots[3];
	Path path = { path_components, 4, false, 4, NULL };
	Path output = { slots, 42, true, 2, NULL };
	slots[2] = CANARY;

	ErrorResult result = fun_path_normalize(path, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 42 && output.is_absolute == true &&
				 slots[2] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_get_parent_overflow(void)
{
	const char *test_name =
		"fun_path_get_parent - capacity overflow writes nothing";
	const char *path_components[] = { "a", "b", "c", "d" };
	const char *slots[3];
	Path path = { path_components, 4, false, 4, NULL };
	Path output = { slots, 42, true, 2, NULL };
	slots[2] = CANARY;

	ErrorResult result = fun_path_get_parent(path, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 42 && output.is_absolute == true &&
				 slots[2] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_get_parent_exact_fit(void)
{
	const char *test_name = "fun_path_get_parent - exact fit";
	const char *path_components[] = { "a", "b", "c", "d" };
	const char *slots[4];
	Path path = { path_components, 4, false, 4, NULL };
	Path output = { slots, 0, false, 3, NULL };
	slots[3] = CANARY;

	ErrorResult result = fun_path_get_parent(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && output.count == 3 &&
				 slots[3] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_get_filename_zero_capacity(void)
{
	const char *test_name = "fun_path_get_filename - zero capacity";
	const char *path_components[] = { "file.txt" };
	const char *slots[1];
	Path path = { path_components, 1, false, 1, NULL };
	Path output = { slots, 9, true, 0, NULL };
	slots[0] = CANARY;

	ErrorResult result = fun_path_get_filename(path, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 9 && output.is_absolute == true &&
				 slots[0] == CANARY;

	print_test_result(test_name, passed);
}

static void test_path_destination_null_components(void)
{
	const char *test_name = "destination with NULL components and capacity > 0";
	char buffer[16] = "a/b";
	Path output = { NULL, 0, false, 8, NULL };

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_NULL_POINTER);

	print_test_result(test_name, passed);
}

static void test_path_zero_capacity_empty_result(void)
{
	const char *test_name = "zero capacity destination accepts empty result";
	char buffer[4] = "";
	Path output = { NULL, 5, false, 0, NULL };

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && output.count == 0 &&
				 fun_path_is_valid(output) == false;

	print_test_result(test_name, passed);
}

static void test_path_zero_capacity_non_empty_result(void)
{
	const char *test_name =
		"zero capacity destination rejects non-empty result";
	char buffer[8] = "a/b";
	Path output = { NULL, 0, false, 0, NULL };

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 output.count == 0;

	print_test_result(test_name, passed);
}

static void test_producers_zero_capacity(void)
{
	const char *test_name =
		"producers - zero capacity rejects non-empty results";
	const char *slots[1];
	const char *components[] = { "a", "b" };
	const char *relative_components[] = { "c" };
	char buffer[8] = "a/b";
	Path base = { components, 2, false, 2, NULL };
	Path relative = { relative_components, 1, false, 1, NULL };
	Path output = { slots, 0, false, 0, NULL };
	Path null_output = { NULL, 0, false, 0, NULL };

	ErrorResult join_result = fun_path_join(base, relative, &output);
	ErrorResult join_null = fun_path_join(base, relative, &null_output);
	ErrorResult normalize_result = fun_path_normalize(base, &output);
	ErrorResult parent_result = fun_path_get_parent(base, &output);
	ErrorResult from_result = fun_path_from_string(buffer, &output);

	int passed = join_result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 join_null.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 normalize_result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 parent_result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 from_result.code == ERROR_CODE_BUFFER_TOO_SMALL;

	print_test_result(test_name, passed);
}

static void test_path_destination_count_ignored(void)
{
	const char *test_name = "destination count is ignored";
	char buffer[8] = "a/b";
	const char *slots[8];
	Path output = { slots, 99, false, 8, NULL };

	ErrorResult result = fun_path_from_string(buffer, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR) && output.count == 2;

	print_test_result(test_name, passed);
}

static void test_path_input_inconsistent(void)
{
	const char *test_name = "inconsistent input Path is rejected";
	const char *components[] = { "a", "b", "c" };
	const char *slots[8];
	const char *rel_components[] = { "d" };
	Path bad = { components, 3, false, 2, NULL };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { slots, 0, false, 8, NULL };
	Path parent_out = { slots, 0, false, 8, NULL };
	Path filename_out = { slots, 0, false, 1, NULL };
	Path normalize_out = { slots, 0, false, 8, NULL };

	ErrorResult join_result = fun_path_join(bad, relative, &output);
	ErrorResult normalize_result = fun_path_normalize(bad, &normalize_out);
	ErrorResult parent_result = fun_path_get_parent(bad, &parent_out);
	ErrorResult filename_result = fun_path_get_filename(bad, &filename_out);
	PathComponent component = fun_path_get_component(bad, 0);
	char string_buffer[32];
	ErrorResult to_string_result =
		fun_path_to_string(bad, string_buffer, sizeof(string_buffer));

	int passed = join_result.code == ERROR_CODE_PATH_INVALID &&
				 normalize_result.code == ERROR_CODE_PATH_INVALID &&
				 parent_result.code == ERROR_CODE_PATH_INVALID &&
				 filename_result.code == ERROR_CODE_PATH_INVALID &&
				 to_string_result.code == ERROR_CODE_PATH_INVALID &&
				 fun_path_is_valid(bad) == false && component == NULL;

	print_test_result(test_name, passed);
}

static void test_path_null_components_precedence(void)
{
	const char *test_name = "NULL components takes precedence over capacity";
	Path bad = { NULL, 3, false, 0, NULL };
	char string_buffer[32];

	ErrorResult result =
		fun_path_to_string(bad, string_buffer, sizeof(string_buffer));

	int passed = (result.code == ERROR_CODE_NULL_POINTER) &&
				 fun_path_get_component(bad, 0) == NULL;

	print_test_result(test_name, passed);
}

static void test_path_to_string_empty_buffer(void)
{
	const char *test_name = "fun_path_to_string - empty path needs two bytes";
	Path path = { NULL, 0, false, 0, NULL };
	char buffer[1];

	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL);

	print_test_result(test_name, passed);
}

static void test_path_join_preserves_root_identity(void)
{
	const char *test_name = "fun_path_join - borrows base root";
	const char *root = "\\\\server\\share";
	const char *base_components[] = { "dir" };
	const char *rel_components[] = { "file" };
	const char *out_components[MAX_COMPONENTS];
	Path base = { base_components, 1, true, 1, root };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { out_components, 0, false, MAX_COMPONENTS, NULL };

	ErrorResult result = fun_path_join(base, relative, &output);
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[64] = "\\\\server\\share";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "dir", expected, sizeof(expected));
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "file", expected, sizeof(expected));
	char rendered[64];
	int passed = result.code == ERROR_CODE_NO_ERROR && output.root == root &&
				 output.is_absolute == true && output.count == 2 &&
				 fun_error_is_ok(
					 fun_path_to_string(output, rendered, sizeof(rendered))) &&
				 fun_string_compare(rendered, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_join_empty_absolute_base_root(void)
{
	const char *test_name = "fun_path_join - empty absolute base root";
	const char *root = "C:";
	const char *base_components[MAX_COMPONENTS];
	const char *rel_components[] = { "foo" };
	const char *out_components[MAX_COMPONENTS];
	Path base = { base_components, 0, true, MAX_COMPONENTS, root };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { out_components, 0, false, MAX_COMPONENTS, NULL };

	ErrorResult result = fun_path_join(base, relative, &output);
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[32] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "foo", expected, sizeof(expected));
	char rendered[32];
	int passed = result.code == ERROR_CODE_NO_ERROR && output.root == root &&
				 output.is_absolute == true && output.count == 1 &&
				 fun_error_is_ok(
					 fun_path_to_string(output, rendered, sizeof(rendered))) &&
				 fun_string_compare(rendered, expected) == 0;
	print_test_result(test_name, passed);
}

static void test_path_join_root_only_absolute_dotdot(void)
{
	const char *test_name = "fun_path_join - .. onto root-only absolute base";
	const char *root = "C:";
	const char *base_components[MAX_COMPONENTS];
	const char *rootless_components[MAX_COMPONENTS];
	const char *rel_components[] = { ".." };
	const char *out_components[MAX_COMPONENTS];
	Path base = { base_components, 0, true, MAX_COMPONENTS, root };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { out_components, 0, false, MAX_COMPONENTS, NULL };
	ErrorResult result = fun_path_join(base, relative, &output);
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[32] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	char rendered[32];
	int passed = result.code == ERROR_CODE_NO_ERROR && output.count == 0 &&
				 output.root == root && output.is_absolute == true &&
				 fun_error_is_ok(
					 fun_path_to_string(output, rendered, sizeof(rendered))) &&
				 fun_string_compare(rendered, expected) == 0;

	Path rootless = { rootless_components, 0, true, MAX_COMPONENTS, NULL };
	Path rootless_out = { out_components, 0, false, MAX_COMPONENTS, NULL };
	result = fun_path_join(rootless, relative, &rootless_out);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 rootless_out.count == 0 && rootless_out.root == NULL &&
			 rootless_out.is_absolute == true;
	if (fun_error_is_ok(
			fun_path_to_string(rootless_out, rendered, sizeof(rendered)))) {
		if (sep == '/') {
			passed = passed && fun_string_compare(rendered, "/") == 0;
		} else {
			size_t len = (size_t)fun_string_length(rendered);
			passed = passed && len >= 3 && rendered[len - 1] == sep &&
					 (rendered[1] == ':' ||
					  (rendered[0] == '\\' && rendered[1] == '\\'));
		}
	} else {
		passed = 0;
	}

	const char *empty_components[MAX_COMPONENTS];
	Path empty_base = { empty_components, 0, false, MAX_COMPONENTS, NULL };
	Path empty_out = { out_components, 0, false, MAX_COMPONENTS, NULL };
	result = fun_path_join(empty_base, relative, &empty_out);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 empty_out.count == 1 && empty_out.root == NULL &&
			 empty_out.is_absolute == false &&
			 fun_string_compare(empty_out.components[0], "..") == 0;
	print_test_result(test_name, passed);
}

static void test_path_normalize_preserves_root(void)
{
	const char *test_name = "fun_path_normalize - preserves root";
	const char *root = "\\\\server\\share";
	const char *components[] = { "a", "..", "b" };
	const char *out_components[MAX_COMPONENTS];
	Path path = { components, 3, true, 3, root };
	Path output = { out_components, 0, false, MAX_COMPONENTS, NULL };
	ErrorResult result = fun_path_normalize(path, &output);
	int passed = result.code == ERROR_CODE_NO_ERROR && output.count == 1 &&
				 output.root == root && output.is_absolute == true &&
				 fun_string_compare(output.components[0], "b") == 0;

	const char *empty_components[MAX_COMPONENTS];
	Path empty = { empty_components, 0, true, MAX_COMPONENTS, "C:" };
	Path empty_out = { out_components, 0, false, MAX_COMPONENTS, NULL };
	result = fun_path_normalize(empty, &empty_out);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 empty_out.count == 0 && empty_out.root == empty.root &&
			 empty_out.is_absolute == true;

	Path rel_empty = { empty_components, 0, false, MAX_COMPONENTS, NULL };
	Path rel_out = { out_components, 0, false, MAX_COMPONENTS, "K:" };
	result = fun_path_normalize(rel_empty, &rel_out);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 rel_out.count == 0 && rel_out.root == NULL &&
			 rel_out.is_absolute == false;
	print_test_result(test_name, passed);
}

static void test_path_parent_filename_preserve_root(void)
{
	const char *test_name = "parent/filename preserve root and absoluteness";
	const char *root = "C:";
	const char *child_components[] = { "foo" };
	const char *file_components[] = { "dir", "file.txt" };
	const char *out_components[MAX_COMPONENTS];
	Path child = { child_components, 1, true, 1, root };
	Path parent = { out_components, 0, false, MAX_COMPONENTS, NULL };
	ErrorResult result = fun_path_get_parent(child, &parent);
	char sep = fun_path_separator();
	char sep_text[2] = { sep, '\0' };
	char expected[16] = "C:";
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	char rendered[16];
	int passed = result.code == ERROR_CODE_NO_ERROR && parent.count == 0 &&
				 parent.root == root && parent.is_absolute == true &&
				 fun_error_is_ok(
					 fun_path_to_string(parent, rendered, sizeof(rendered))) &&
				 fun_string_compare(rendered, expected) == 0;

	const char *empty_components[MAX_COMPONENTS];
	Path empty = { empty_components, 0, true, MAX_COMPONENTS, root };
	Path empty_parent = { out_components, 0, false, MAX_COMPONENTS, NULL };
	Path empty_filename = { out_components, 0, false, MAX_COMPONENTS, NULL };
	result = fun_path_get_parent(empty, &empty_parent);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 empty_parent.count == 0 && empty_parent.root == root &&
			 empty_parent.is_absolute == true;
	result = fun_path_get_filename(empty, &empty_filename);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 empty_filename.count == 0 && empty_filename.root == root &&
			 empty_filename.is_absolute == true;

	Path rel_empty = { empty_components, 0, false, MAX_COMPONENTS, NULL };
	Path rel_parent = { out_components, 0, false, MAX_COMPONENTS, "K:" };
	Path rel_filename = { out_components, 0, false, MAX_COMPONENTS, "K:" };
	result = fun_path_get_parent(rel_empty, &rel_parent);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 rel_parent.count == 0 && rel_parent.root == NULL &&
			 rel_parent.is_absolute == false;
	result = fun_path_get_filename(rel_empty, &rel_filename);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 rel_filename.count == 0 && rel_filename.root == NULL &&
			 rel_filename.is_absolute == false;

	Path file = { file_components, 2, true, 2, root };
	Path filename = { out_components, 0, false, MAX_COMPONENTS, NULL };
	result = fun_path_get_filename(file, &filename);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 filename.count == 1 && filename.root == root &&
			 filename.is_absolute == true &&
			 fun_string_compare(filename.components[0], "file.txt") == 0;
	print_test_result(test_name, passed);
}

static void test_path_producer_failure_leaves_destination_unchanged(void)
{
	const char *test_name = "producer errors leave destination unchanged";
	const char *base_components[] = { "a", "b" };
	const char *rel_components[] = { "c" };
	const char *slots[4];
	slots[0] = CANARY;
	Path base = { base_components, 2, false, 2, NULL };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path output = { slots, 77, false, 0, "K:" };

	ErrorResult result = fun_path_join(base, relative, &output);
	int passed = result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
				 output.count == 77 && output.is_absolute == false &&
				 output.root == (const char *)"K:" && slots[0] == CANARY;

	Path bad_input = { base_components, 2, false, 2, "C:/" };
	result = fun_path_normalize(bad_input, &output);
	passed = passed && result.code == ERROR_CODE_PATH_INVALID &&
			 output.count == 77 && output.is_absolute == false &&
			 output.root == (const char *)"K:" && slots[0] == CANARY;
	result = fun_path_get_parent(bad_input, &output);
	passed = passed && result.code == ERROR_CODE_PATH_INVALID &&
			 output.count == 77 && output.root == (const char *)"K:";
	result = fun_path_get_filename(bad_input, &output);
	passed = passed && result.code == ERROR_CODE_PATH_INVALID &&
			 output.count == 77 && output.root == (const char *)"K:";
	print_test_result(test_name, passed);
}

static void test_path_producer_validation_precedence(void)
{
	const char *test_name = "producer validation precedence";
	const char *components[] = { "a", "b", "c" };
	const char *rel_components[] = { "c" };
	const char *empty_components[MAX_COMPONENTS];
	const char *slots[8];
	Path base = { components, 2, false, 2, NULL };
	Path relative = { rel_components, 1, false, 1, NULL };
	Path zero_capacity_null = { NULL, 0, false, 0, NULL };
	Path nonnull_capacity_null = { NULL, 0, false, 8, NULL };

	ErrorResult result = fun_path_join(base, relative, &zero_capacity_null);
	int passed = result.code == ERROR_CODE_BUFFER_TOO_SMALL;
	result = fun_path_join(base, relative, &nonnull_capacity_null);
	passed = passed && result.code == ERROR_CODE_NULL_POINTER;

	Path empty = { empty_components, 0, false, MAX_COMPONENTS, NULL };
	Path empty_out = { NULL, 9, false, 0, "K:" };
	result = fun_path_normalize(empty, &empty_out);
	passed = passed && result.code == ERROR_CODE_NO_ERROR &&
			 empty_out.count == 0 && empty_out.root == NULL;

	Path nonempty_null_bad_root = { NULL, 1, false, 4, "C:/" };
	Path nonempty_null_overcap = { NULL, 1, false, 0, NULL };
	Path empty_null_bad_root = { NULL, 0, false, 0, "C:/" };
	Path bad_root_overcap = { components, 3, false, 2, "C:/" };
	Path dest = { slots, 0, false, 8, NULL };
	passed = passed &&
			 fun_path_normalize(nonempty_null_bad_root, &dest).code ==
				 ERROR_CODE_NULL_POINTER &&
			 fun_path_get_parent(nonempty_null_overcap, &dest).code ==
				 ERROR_CODE_NULL_POINTER &&
			 fun_path_normalize(empty_null_bad_root, &dest).code ==
				 ERROR_CODE_PATH_INVALID &&
			 fun_path_normalize(bad_root_overcap, &dest).code ==
				 ERROR_CODE_PATH_INVALID &&
			 fun_path_join(bad_root_overcap, relative, &dest).code ==
				 ERROR_CODE_PATH_INVALID;
	print_test_result(test_name, passed);
}

static void test_path_join_invalid_root_shapes_isolated(void)
{
	const char *test_name = "fun_path_join - isolated invalid root shapes";
	const char *valid_components[] = { "a" };
	const char *relative_components[] = { "b" };
	const char *slots[4];
	Path valid_base = { valid_components, 1, false, 1, NULL };
	Path valid_relative = { relative_components, 1, false, 1, NULL };
	Path bad_inputs[3];
	bad_inputs[0] = (Path){ .components = valid_components,
							.count = 1,
							.is_absolute = false,
							.capacity = 1,
							.root = "C:" };
	bad_inputs[1] = (Path){ .components = valid_components,
							.count = 1,
							.is_absolute = true,
							.capacity = 1,
							.root = "" };
	bad_inputs[2] = (Path){ .components = valid_components,
							.count = 1,
							.is_absolute = true,
							.capacity = 1,
							.root = "C:/" };
	int passed = 1;
	for (int i = 0; i < 3; i++) {
		Path output = { slots, 9, true, 4, "K:" };
		ErrorResult result =
			fun_path_join(bad_inputs[i], valid_relative, &output);
		passed = passed && result.code == ERROR_CODE_PATH_INVALID &&
				 output.count == 9 && output.is_absolute == true &&
				 output.capacity == 4 && output.root == (const char *)"K:" &&
				 output.components == slots;

		Path output2 = { slots, 9, true, 4, "K:" };
		result = fun_path_join(valid_base, bad_inputs[i], &output2);
		passed = passed && result.code == ERROR_CODE_PATH_INVALID &&
				 output2.count == 9 && output2.is_absolute == true &&
				 output2.capacity == 4 && output2.root == (const char *)"K:" &&
				 output2.components == slots;
	}
	print_test_result(test_name, passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Path Operations Tests");
	fun_console_write_line("");

	// Capacity contract
	test_path_from_string_overflow();
	test_path_from_string_exact_fit();
	test_path_join_overflow();
	test_path_join_exact_fit();
	test_path_normalize_overflow();
	test_path_get_parent_overflow();
	test_path_get_parent_exact_fit();
	test_path_get_filename_zero_capacity();
	test_path_destination_null_components();
	test_path_zero_capacity_empty_result();
	test_path_zero_capacity_non_empty_result();
	test_producers_zero_capacity();
	test_path_destination_count_ignored();
	test_path_input_inconsistent();
	test_path_null_components_precedence();
	test_path_to_string_empty_buffer();

	// Join tests
	test_path_join_base_relative();
	test_path_join_with_dot_dot();
	test_path_join_with_dot();
	test_path_join_empty_relative();

	// Normalize tests
	test_path_normalize_with_dot();
	test_path_normalize_with_dot_dot();
	test_path_normalize_already_clean();
	test_path_normalize_array_alias();
	test_path_normalize_struct_alias();

	// Parent/Filename tests
	test_path_get_parent_nested();
	test_path_get_parent_single();
	test_path_get_filename_nested();
	test_path_get_filename_single();

	// Root propagation and validation precedence
	test_path_join_preserves_root_identity();
	test_path_join_empty_absolute_base_root();
	test_path_join_root_only_absolute_dotdot();
	test_path_normalize_preserves_root();
	test_path_parent_filename_preserve_root();
	test_path_producer_failure_leaves_destination_unchanged();
	test_path_producer_validation_precedence();
	test_path_join_invalid_root_shapes_isolated();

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
