#include "fundamental/filesystem/filesystem.h"
#include "fundamental/console/console.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"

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

static void test_path_get_component_valid_index(void)
{
	const char *test_name = "fun_path_get_component - valid index";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 3;
	path.is_absolute = true;

	String component = fun_path_get_component(path, 1);

	int passed =
		(component != NULL && fun_string_compare(component, "user") == 0);

	print_test_result(test_name, passed);
}

static void test_path_get_component_invalid_index(void)
{
	const char *test_name = "fun_path_get_component - invalid index";
	Path path;
	const char *path_components[] = { "home", "user" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 2;
	path.is_absolute = true;

	String component = fun_path_get_component(path, 5);

	int passed = (component == NULL);

	print_test_result(test_name, passed);
}

static void test_path_get_component_zero_index(void)
{
	const char *test_name = "fun_path_get_component - index 0";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 3;
	path.is_absolute = true;

	String component = fun_path_get_component(path, 0);

	int passed =
		(component != NULL && fun_string_compare(component, "home") == 0);

	print_test_result(test_name, passed);
}

static void test_path_component_count(void)
{
	const char *test_name = "fun_path_component_count";
	Path path;
	const char *path_components[] = { "home", "user", "documents", "file.txt" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 4;
	path.is_absolute = true;

	size_t count = fun_path_component_count(path);

	int passed = (count == 4);

	print_test_result(test_name, passed);
}

static void test_path_component_count_empty(void)
{
	const char *test_name = "fun_path_component_count - empty path";
	Path path;

	path.components = NULL;
	path.count = 0;
	path.is_absolute = false;
	path.capacity = 0;
	path.root = NULL;

	size_t count = fun_path_component_count(path);

	int passed = (count == 0);

	print_test_result(test_name, passed);
}

static void test_path_is_valid_valid_path(void)
{
	const char *test_name = "fun_path_is_valid - valid path";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 3;
	path.is_absolute = true;

	int result = fun_path_is_valid(path);

	int passed = (result == 1);

	print_test_result(test_name, passed);
}

static void test_path_is_valid_empty_path(void)
{
	const char *test_name = "fun_path_is_valid - empty path";
	Path path;

	path.components = NULL;
	path.count = 0;
	path.is_absolute = false;
	path.capacity = 0;
	path.root = NULL;

	int result = fun_path_is_valid(path);

	int passed = (result == 0);

	print_test_result(test_name, passed);
}

static void test_path_get_component_last(void)
{
	const char *test_name = "fun_path_get_component - last component";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };

	path.components = path_components;
	path.capacity = MAX_COMPONENTS;
	path.root = NULL;
	path.count = 3;
	path.is_absolute = true;

	String component = fun_path_get_component(path, 2);

	int passed =
		(component != NULL && fun_string_compare(component, "documents") == 0);

	print_test_result(test_name, passed);
}

static void test_path_get_component_out_of_bounds_zero_count(void)
{
	const char *test_name = "fun_path_get_component - out of bounds (count=0)";
	Path path;

	path.components = NULL;
	path.count = 0;
	path.is_absolute = false;
	path.capacity = 0;
	path.root = NULL;

	String component = fun_path_get_component(path, 0);

	int passed = (component == NULL);

	print_test_result(test_name, passed);
}

static void test_path_is_valid_count_exceeds_capacity(void)
{
	const char *test_name = "fun_path_is_valid - count exceeds capacity";
	Path path;
	const char *path_components[] = { "home", "user", "documents" };

	path.components = path_components;
	path.capacity = 2;
	path.root = NULL;
	path.count = 3;
	path.is_absolute = true;

	int passed = (fun_path_is_valid(path) == false);

	print_test_result(test_name, passed);
}

static void test_path_is_valid_null_components_non_empty(void)
{
	const char *test_name = "fun_path_is_valid - NULL components non-empty";
	Path path;

	path.components = NULL;
	path.capacity = 4;
	path.root = NULL;
	path.count = 1;
	path.is_absolute = false;

	int passed = (fun_path_is_valid(path) == false);

	print_test_result(test_name, passed);
}

static void test_path_get_component_inconsistent_path(void)
{
	const char *test_name = "fun_path_get_component - count exceeds capacity";
	Path path;
	const char *path_components[] = { "home", "user" };

	path.components = path_components;
	path.capacity = 1;
	path.root = NULL;
	path.count = 2;
	path.is_absolute = false;

	int passed = (fun_path_get_component(path, 0) == NULL);

	print_test_result(test_name, passed);
}

static void test_path_get_component_null_components_non_empty(void)
{
	const char *test_name = "fun_path_get_component - NULL components";
	Path path;

	path.components = NULL;
	path.capacity = 4;
	path.root = NULL;
	path.count = 1;
	path.is_absolute = false;

	int passed = (fun_path_get_component(path, 0) == NULL);

	print_test_result(test_name, passed);
}

static void test_path_component_count_inconsistent(void)
{
	const char *test_name = "fun_path_component_count - count exceeds capacity";
	Path path;
	const char *path_components[] = { "home", "user" };

	path.components = path_components;
	path.capacity = 1;
	path.root = NULL;
	path.count = 2;
	path.is_absolute = false;

	int passed = (fun_path_component_count(path) == 0);

	print_test_result(test_name, passed);
}

static void test_path_root_invariant_access_and_validation(void)
{
	const char *test_name = "root invariants reject access and validation";
	const char *components[] = { "home", "user" };
	Path invalid_slot[3];
	invalid_slot[0] = (Path){ .components = components,
							  .count = 2,
							  .is_absolute = false,
							  .capacity = MAX_COMPONENTS,
							  .root = "C:" };
	invalid_slot[1] = (Path){ .components = components,
							  .count = 2,
							  .is_absolute = true,
							  .capacity = MAX_COMPONENTS,
							  .root = "" };
	invalid_slot[2] = (Path){ .components = components,
							  .count = 2,
							  .is_absolute = true,
							  .capacity = MAX_COMPONENTS,
							  .root = "C:/" };
	int passed = 1;
	for (int i = 0; i < 3; i++) {
		passed = passed && fun_path_is_valid(invalid_slot[i]) == false &&
				 fun_path_get_component(invalid_slot[i], 0) == NULL &&
				 fun_path_component_count(invalid_slot[i]) == 0;
	}
	Path valid = { .components = components,
				   .count = 2,
				   .is_absolute = true,
				   .capacity = MAX_COMPONENTS,
				   .root = "C:" };
	passed = passed && fun_path_is_valid(valid) &&
			 fun_path_get_component(valid, 0) != NULL &&
			 fun_path_component_count(valid) == 2;

	Path null_components_empty = { .components = NULL,
								   .count = 0,
								   .is_absolute = false,
								   .capacity = 0,
								   .root = NULL };
	passed = passed && fun_path_component_count(null_components_empty) == 0 &&
			 fun_path_get_component(null_components_empty, 0) == NULL &&
			 !fun_path_is_valid(null_components_empty);
	print_test_result(test_name, passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Path Component Access Tests");
	fun_console_write_line("");

	// Component access tests
	test_path_get_component_valid_index();
	test_path_get_component_invalid_index();
	test_path_get_component_zero_index();
	test_path_get_component_last();
	test_path_get_component_out_of_bounds_zero_count();
	test_path_get_component_inconsistent_path();
	test_path_get_component_null_components_non_empty();

	// Component count tests
	test_path_component_count();
	test_path_component_count_empty();
	test_path_component_count_inconsistent();

	// Validation tests
	test_path_is_valid_valid_path();
	test_path_is_valid_empty_path();
	test_path_is_valid_count_exceeds_capacity();
	test_path_is_valid_null_components_non_empty();
	test_path_root_invariant_access_and_validation();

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
