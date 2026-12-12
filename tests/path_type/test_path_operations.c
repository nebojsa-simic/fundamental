#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"

#define MAX_COMPONENTS 32

static int tests_passed = 0;
static int tests_failed = 0;

static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		printf("%s %s\n", GREEN_CHECK, test_name);
		tests_passed++;
	} else {
		printf("%s %s\n", RED_CROSS, test_name);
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

	relative.components = rel_components;
	relative.count = 1;
	relative.is_absolute = false;

	output.components = out_components;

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

	relative.components = rel_components;
	relative.count = 2;
	relative.is_absolute = false;

	output.components = out_components;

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

	relative.components = rel_components;
	relative.count = 2;
	relative.is_absolute = false;

	output.components = out_components;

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

	relative.components = NULL;
	relative.count = 0;
	relative.is_absolute = false;

	output.components = out_components;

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

	output.components = out_components;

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

	output.components = out_components;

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

	output.components = out_components;

	ErrorResult result = fun_path_normalize(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 3);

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

	output.components = out_components;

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

	output.components = out_components;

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

	output.components = out_components;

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

	output.components = out_components;

	ErrorResult result = fun_path_get_filename(path, &output);

	int passed = (result.code == ERROR_CODE_NO_ERROR && output.count == 1);

	print_test_result(test_name, passed);
}

/* A path with more components than FUN_PATH_MAX_COMPONENTS must be rejected
 * instead of writing past the caller's array (the shape of the config
 * executable-directory overflow). */
static void test_path_component_capacity(void)
{
	const char *test_name =
		"fun_path_from_cstr - rejects more than FUN_PATH_MAX_COMPONENTS";
	char buffer[2048];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path path = { components, 0, false };
	size_t offset = 0;

	for (size_t i = 0; i < FUN_PATH_MAX_COMPONENTS + 44; i++) {
		buffer[offset++] = 'd';
		buffer[offset++] = '/';
	}
	buffer[offset] = '\0';

	ErrorResult result =
		fun_path_from_cstr(buffer, buffer, sizeof(buffer), &path);

	int passed = (result.code == ERROR_CODE_BUFFER_TOO_SMALL) &&
				 path.count == FUN_PATH_MAX_COMPONENTS;

	print_test_result(test_name, passed);
}

/* Join must never write more components than the output can hold. */
static void test_path_join_component_capacity(void)
{
	const char *test_name = "fun_path_join - caps at FUN_PATH_MAX_COMPONENTS";
	const char *base_components[FUN_PATH_MAX_COMPONENTS];
	const char *rel_components[8];
	const char *out_components[FUN_PATH_MAX_COMPONENTS + 1];
	Path base, relative, output;

	for (size_t i = 0; i < FUN_PATH_MAX_COMPONENTS; i++)
		base_components[i] = "d";
	for (size_t i = 0; i < 8; i++)
		rel_components[i] = "e";

	base = (Path){ base_components, FUN_PATH_MAX_COMPONENTS, false };
	relative = (Path){ rel_components, 8, false };
	output = (Path){ out_components, 0, false };

	ErrorResult result = fun_path_join(base, relative, &output);
	int passed = (result.code == ERROR_CODE_NO_ERROR) &&
				 output.count <= FUN_PATH_MAX_COMPONENTS;

	print_test_result(test_name, passed);
}

int main(void)
{
	printf("=== Path Operations Tests ===\n\n");

	// Capacity tests
	test_path_component_capacity();
	test_path_join_component_capacity();

	// Join tests
	test_path_join_base_relative();
	test_path_join_with_dot_dot();
	test_path_join_with_dot();
	test_path_join_empty_relative();

	// Normalize tests
	test_path_normalize_with_dot();
	test_path_normalize_with_dot_dot();
	test_path_normalize_already_clean();

	// Parent/Filename tests
	test_path_get_parent_nested();
	test_path_get_parent_single();
	test_path_get_filename_nested();
	test_path_get_filename_single();

	printf("\n=== Results ===\n");
	printf("Passed: %d\n", tests_passed);
	printf("Failed: %d\n", tests_failed);

	return tests_failed > 0 ? 1 : 0;
}
