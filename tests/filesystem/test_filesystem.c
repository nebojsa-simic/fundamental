#include "fundamental/console/console.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include <stdbool.h>

#include "test_filesystem_seam.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define RED_CROSS "\033[0;31m✗\033[0m"
#define MAX_PATH_COMPONENTS 32
#define CANARY ((const char *)0xA5A5)
#define CREATE_FILE_NEW_PATH "test_output/create_file_new.txt"
#define CREATE_FILE_TRUNCATE_PATH "test_output/create_file_truncate.txt"
#define CREATE_FILE_MISSING_PARENT_PATH \
	"test_output/create_file_missing_parent/file.txt"
#define CREATE_FILE_CANARY_PATH "test_output/create_file_canary.txt"
#define CREATE_FILE_INVALID_TARGET_PATH \
	"test_output/create_file_invalid_root_result.txt"
#define CREATE_FILE_MODE_PROBE_PATH "test_output/create_file_mode_probe.txt"
#define CREATE_FILE_MODE_022_PATH "test_output/create_file_mode_022.txt"
#define CREATE_FILE_MODE_000_PATH "test_output/create_file_mode_000.txt"
#define CREATE_FILE_MODE_077_PATH "test_output/create_file_mode_077.txt"
#define CREATE_FILE_CLOSE_FAILURE_PATH \
	"test_output/create_file_close_failure.txt"
#define MODE_FALLBACK_PATH_CAPACITY 1024
#define MODE_FALLBACK_PATH_MAX 4

static char g_mode_fallback_paths[MODE_FALLBACK_PATH_MAX]
								 [MODE_FALLBACK_PATH_CAPACITY];
static size_t g_mode_fallback_path_count;

static int g_passed;
static int g_failures;
static int g_skips;

// Static work memory for walk tests (40 KB, allocated in BSS)
static unsigned char g_walk_work_mem[40960];

// Helper to store path strings for tests - each path gets its own storage
static char test_path_strings[16][256];
static const char *test_path_components[16][MAX_PATH_COMPONENTS];
static int test_path_string_index = 0;

// Helper function to create Path from string for testing
static Path make_path_from_string(const char *str)
{
	Path path = { 0 };

	if (test_path_string_index >= 16)
		test_path_string_index = 0;
	char *destination = test_path_strings[test_path_string_index];
	const char **slots = test_path_components[test_path_string_index];
	path.components = slots;
	path.count = 0;
	path.is_absolute = false;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;
	destination[0] = '\0';
	if (str != NULL) {
		(void)fun_path_from_cstr(str, destination, sizeof test_path_strings[0],
								 &path);
	}
	test_path_string_index++;
	return path;
}

static int directory_exists(const char *path)
{
	boolResult result = fun_directory_exists(make_path_from_string(path));
	return fun_error_is_ok(result.error) && result.value;
}

static void remove_dir(const char *path)
{
	(void)fun_filesystem_remove_directory(make_path_from_string(path));
}

// Helper: create a small file with dummy content
static void create_test_file(const char *path)
{
	(void)test_filesystem_write_fixture(path, "test", 4);
}

// Helper function to print test result
static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		g_passed++;
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
	} else {
		g_failures++;
		fun_console_write(RED_CROSS);
		fun_console_write(" ");
		fun_console_write_line(test_name);
	}
}

static void print_skip_result(const char *test_name);

// Test: fun_filesystem_create_directory
static void test_fun_filesystem_create_directory(void)
{
	const char *test_path = "test_output/basic_dir";
	Path path = make_path_from_string(test_path);

	// Remove if exists from previous run
	remove_dir(test_path);

	// Create directory
	ErrorResult result = fun_filesystem_create_directory(path);

	// Verify via fun_directory_exists
	if (result.code == ERROR_CODE_NO_ERROR && directory_exists(test_path)) {
		remove_dir(test_path);
		print_test_result("fun_filesystem_create_directory", 1);
	} else {
		print_test_result("fun_filesystem_create_directory", 0);
	}
}

// Test: fun_filesystem_create_directory_nested
static void test_fun_filesystem_create_directory_nested(void)
{
	const char *test_path = "test_output/nested/level1/level2";
	Path path = make_path_from_string(test_path);

	// Clean up from previous run
	remove_dir("test_output/nested/level1/level2");
	remove_dir("test_output/nested/level1");
	remove_dir("test_output/nested");

	// Create nested directories
	ErrorResult result = fun_filesystem_create_directory(path);

	// Verify all levels exist
	int exists = directory_exists("test_output/nested") &&
				 directory_exists("test_output/nested/level1") &&
				 directory_exists("test_output/nested/level1/level2");

	if (result.code == ERROR_CODE_NO_ERROR && exists) {
		remove_dir("test_output/nested/level1/level2");
		remove_dir("test_output/nested/level1/level2");
		remove_dir("test_output/nested/level1");
		remove_dir("test_output/nested");
		print_test_result("fun_filesystem_create_directory_nested", 1);
	} else {
		print_test_result("fun_filesystem_create_directory_nested", 0);
	}
}

// Test: fun_filesystem_create_directory idempotent
static void test_fun_filesystem_create_directory_idempotent(void)
{
	const char *test_path = "test_output/idempotent_dir";
	Path path = make_path_from_string(test_path);

	remove_dir(test_path);

	// Create twice - should succeed both times
	fun_filesystem_create_directory(path);
	ErrorResult result = fun_filesystem_create_directory(path);

	if (result.code == ERROR_CODE_NO_ERROR) {
		remove_dir(test_path);
		print_test_result("fun_filesystem_create_directory_idempotent", 1);
	} else {
		print_test_result("fun_filesystem_create_directory_idempotent", 0);
	}
}

// Test: fun_filesystem_create_directory invalid
static void test_fun_filesystem_create_directory_invalid(void)
{
	// NULL path
	Path null_path;
	null_path.components = NULL;
	null_path.count = 0;
	null_path.is_absolute = false;
	null_path.capacity = 0;
	null_path.root = NULL;

	ErrorResult result = fun_filesystem_create_directory(null_path);

	if (result.code != ERROR_CODE_NO_ERROR) {
		print_test_result("fun_filesystem_create_directory_null", 1);
	} else {
		print_test_result("fun_filesystem_create_directory_null", 0);
	}
}

// Test: fun_filesystem_remove_directory
static void test_fun_filesystem_remove_directory(void)
{
	const char *test_path = "test_output/rem_dir_test";
	Path path = make_path_from_string(test_path);

	// Clean start using library API
	remove_dir(test_path);

	// Create and verify it succeeded
	ErrorResult create_result = fun_filesystem_create_directory(path);
	if (create_result.code != ERROR_CODE_NO_ERROR) {
		print_test_result("fun_filesystem_remove_directory", 0);
		return;
	}

	// Verify directory exists
	if (!directory_exists(test_path)) {
		print_test_result("fun_filesystem_remove_directory", 0);
		return;
	}

	// Remove
	ErrorResult result = fun_filesystem_remove_directory(path);

	if (result.code == ERROR_CODE_NO_ERROR && !directory_exists(test_path)) {
		print_test_result("fun_filesystem_remove_directory", 1);
	} else {
		print_test_result("fun_filesystem_remove_directory", 0);
	}
}

// Test: fun_filesystem_remove_directory not found
static void test_fun_filesystem_remove_directory_not_found(void)
{
	Path path = make_path_from_string("test_output/does_not_exist");

	ErrorResult result = fun_filesystem_remove_directory(path);

	if (result.code == ERROR_CODE_DIRECTORY_NOT_FOUND) {
		print_test_result("fun_filesystem_remove_directory_not_found", 1);
	} else {
		print_test_result("fun_filesystem_remove_directory_not_found", 0);
	}
}

// Test: fun_filesystem_list_directory — verify output is TSV format
static void test_fun_filesystem_list_directory(void)
{
	const char *test_path = "test_output/list_test";
	Path path = make_path_from_string(test_path);

	remove_dir(test_path);
	fun_filesystem_create_directory(path);

	// Create one subdirectory so the listing has an entry to check
	fun_filesystem_create_directory(
		make_path_from_string("test_output/list_test/subdir"));

	MemoryResult buffer_result = fun_memory_allocate(4096);
	if (fun_error_is_error(buffer_result.error)) {
		print_test_result("fun_filesystem_list_directory", 0);
		return;
	}
	Memory buffer = buffer_result.value;
	ErrorResult result = fun_filesystem_list_directory(path, buffer);

	if (result.code == ERROR_CODE_NO_ERROR) {
		// Verify TSV format: output must contain a tab character
		const char *buf = (const char *)buffer;
		int has_tab = 0;
		for (size_t i = 0; buf[i] != '\0'; i++) {
			if (buf[i] == '\t') {
				has_tab = 1;
				break;
			}
		}
		fun_memory_free(&buffer);
		remove_dir("test_output/list_test/subdir");
		remove_dir(test_path);
		print_test_result("fun_filesystem_list_directory", has_tab);
	} else {
		fun_memory_free(&buffer);
		print_test_result("fun_filesystem_list_directory", 0);
	}
}

// Test: fun_path_join
static void test_fun_path_join(void)
{
	Path base, relative, output;
	const char *base_components[] = { "home", "user" };
	const char *rel_components[] = { "documents" };
	const char *out_components[MAX_PATH_COMPONENTS];

	base.components = base_components;
	base.count = 2;
	base.is_absolute = true;
	base.capacity = MAX_PATH_COMPONENTS;
	base.root = NULL;

	relative.components = rel_components;
	relative.count = 1;
	relative.is_absolute = false;
	relative.capacity = MAX_PATH_COMPONENTS;
	relative.root = NULL;

	output.components = out_components;
	output.capacity = MAX_PATH_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_join(base, relative, &output);

	if (result.code == ERROR_CODE_NO_ERROR && output.count == 3) {
		print_test_result("fun_path_join", 1);
	} else {
		print_test_result("fun_path_join", 0);
	}
}

// Test: fun_path_normalize
static void test_fun_path_normalize(void)
{
	Path path, output;
	const char *path_components[] = { "home", ".", "user", ".", "docs" };
	const char *out_components[MAX_PATH_COMPONENTS];

	path.components = path_components;
	path.count = 5;
	path.is_absolute = true;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_PATH_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_normalize(path, &output);

	// Should remove . components
	if (result.code == ERROR_CODE_NO_ERROR && output.count == 3) {
		print_test_result("fun_path_normalize", 1);
	} else {
		print_test_result("fun_path_normalize", 0);
	}
}

// Test: fun_path_get_parent
static void test_fun_path_get_parent(void)
{
	Path path, output;
	const char *path_components[] = { "home", "user", "documents", "file.txt" };
	const char *out_components[MAX_PATH_COMPONENTS];

	path.components = path_components;
	path.count = 4;
	path.is_absolute = true;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = MAX_PATH_COMPONENTS;
	output.root = NULL;

	ErrorResult result = fun_path_get_parent(path, &output);

	if (result.code == ERROR_CODE_NO_ERROR && output.count == 3) {
		print_test_result("fun_path_get_parent", 1);
	} else {
		print_test_result("fun_path_get_parent", 0);
	}
}

// Test: fun_path_get_filename
static void test_fun_path_get_filename(void)
{
	Path path, output;
	const char *path_components[] = { "home", "user", "documents", "file.txt" };
	const char *out_components[1];

	path.components = path_components;
	path.count = 4;
	path.is_absolute = true;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;

	output.components = out_components;
	output.capacity = 1;
	output.root = NULL;

	ErrorResult result = fun_path_get_filename(path, &output);

	if (result.code == ERROR_CODE_NO_ERROR && output.count == 1) {
		print_test_result("fun_path_get_filename", 1);
	} else {
		print_test_result("fun_path_get_filename", 0);
	}
}

// Test: fun_path_from_string and fun_path_to_string roundtrip
static void test_fun_path_roundtrip(void)
{
	char test_str[] = "/home/user/documents";
	Path path;
	const char *components[MAX_PATH_COMPONENTS];
	path.components = components;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;

	fun_path_from_string(test_str, &path);

	char output[512];
	ErrorResult result = fun_path_to_string(path, output, sizeof(output));

	// "/home/user/documents" has 3 components: home, user, documents
	if (result.code == ERROR_CODE_NO_ERROR && path.is_absolute &&
		path.count == 3) {
		print_test_result("fun_path_roundtrip", 1);
	} else {
		print_test_result("fun_path_roundtrip", 0);
	}
}

// Test: NULL parameters
static void test_fun_filesystem_null_parameters(void)
{
	// NULL Path components
	Path null_path;
	null_path.components = NULL;
	null_path.count = 0;
	null_path.is_absolute = false;
	null_path.capacity = 0;
	null_path.root = NULL;

	ErrorResult result = fun_filesystem_create_directory(null_path);

	// NULL output for path join
	Path base, relative, output;
	base.components = NULL;
	base.count = 0;
	base.is_absolute = false;
	base.capacity = 0;
	base.root = NULL;
	relative.components = NULL;
	relative.count = 0;
	relative.is_absolute = false;
	relative.capacity = 0;
	relative.root = NULL;
	output.components = NULL;
	output.capacity = MAX_PATH_COMPONENTS;
	output.root = NULL;

	result = fun_path_join(base, relative, &output);

	if (result.code != ERROR_CODE_NO_ERROR) {
		print_test_result("fun_filesystem_null_parameters", 1);
	} else {
		print_test_result("fun_filesystem_null_parameters", 0);
	}
}

// Test: inconsistent Path is rejected at the I/O boundary
static void test_fun_filesystem_inconsistent_path(void)
{
	const char *path_components[] = { "test_output", "inconsistent_dir" };
	Path bad = { path_components, 2, false, 1, NULL };

	ErrorResult create_result = fun_filesystem_create_directory(bad);
	ErrorResult remove_result = fun_filesystem_remove_directory(bad);

	int passed = create_result.code == ERROR_CODE_PATH_INVALID &&
				 remove_result.code == ERROR_CODE_PATH_INVALID;

	print_test_result("fun_filesystem_inconsistent_path", passed);
}

// Test: fun_file_size
static void test_fun_file_size(void)
{
	// Create a small file with known content
	const char *test_path = "test_output/size_test.txt";
	Path path = make_path_from_string(test_path);

	// Write known content through the fixture seam
	if (!test_filesystem_write_fixture(test_path, "hello", 5)) {
		print_test_result("fun_file_size", 0);
		return;
	}

	uint64_t size = 0;
	voidResult result = fun_file_size(path, &size);

	test_filesystem_remove_fixture(test_path);

	if (fun_error_is_ok(result.error) && size == 5) {
		print_test_result("fun_file_size", 1);
	} else {
		print_test_result("fun_file_size", 0);
	}
}

// Test: fun_file_size on non-existent file
static void test_fun_file_size_not_found(void)
{
	Path path = make_path_from_string("test_output/does_not_exist.txt");
	uint64_t size = 0;
	voidResult result = fun_file_size(path, &size);

	if (fun_error_is_error(result.error)) {
		print_test_result("fun_file_size_not_found", 1);
	} else {
		print_test_result("fun_file_size_not_found", 0);
	}
}

// Test: fun_file_size with null output
static void test_fun_file_size_null_output(void)
{
	Path path = make_path_from_string("test_output/size_test.txt");
	voidResult result = fun_file_size(path, NULL);

	if (fun_error_is_error(result.error)) {
		print_test_result("fun_file_size_null_output", 1);
	} else {
		print_test_result("fun_file_size_null_output", 0);
	}
}

// ===================================================================
// Walk Tests (6.1 - 6.7)
// ===================================================================

// 6.1: Create test tree under test_output/walk_test/
//   file_a.txt, file_b.txt, sub/file_c.txt, sub/deep/file_d.txt
static void setup_walk_test_tree(void)
{
	fun_filesystem_create_directory(
		make_path_from_string("test_output/walk_test"));
	fun_filesystem_create_directory(
		make_path_from_string("test_output/walk_test/sub"));
	fun_filesystem_create_directory(
		make_path_from_string("test_output/walk_test/sub/deep"));
	fun_filesystem_create_directory(
		make_path_from_string("test_output/walk_test_empty"));
	create_test_file("test_output/walk_test/file_a.txt");
	create_test_file("test_output/walk_test/file_b.txt");
	create_test_file("test_output/walk_test/sub/file_c.txt");
	create_test_file("test_output/walk_test/sub/deep/file_d.txt");
}

static void cleanup_walk_test_tree(void)
{
	test_filesystem_remove_fixture("test_output/walk_test/sub/deep/file_d.txt");
	test_filesystem_remove_fixture("test_output/walk_test/sub/file_c.txt");
	test_filesystem_remove_fixture("test_output/walk_test/file_a.txt");
	test_filesystem_remove_fixture("test_output/walk_test/file_b.txt");
	remove_dir("test_output/walk_test/sub/deep");
	remove_dir("test_output/walk_test/sub");
	remove_dir("test_output/walk_test");
	remove_dir("test_output/walk_test_empty");
}

// 6.2: Walk all entries; expect 4 files and 2 directories
static void test_fun_filesystem_walk_all(void)
{
	Path root = make_path_from_string("test_output/walk_test");
	FunWalkState state;
	ErrorResult init_err =
		fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init_err)) {
		print_test_result("fun_filesystem_walk_all", 0);
		return;
	}

	int file_count = 0, dir_count = 0;
	int entry_paths_ok = 1;
	char entry_path[512];
	FileEntry entry;
	boolResult r;
	while ((r = fun_filesystem_walk_next(&state, &entry, false)).value) {
		if (entry.path.capacity != FUN_WALK_MAX_COMPONENTS)
			entry_paths_ok = 0;
		if (fun_error_is_error(
				fun_path_to_string(entry.path, entry_path, sizeof(entry_path))))
			entry_paths_ok = 0;
		if (entry.is_directory)
			dir_count++;
		else
			file_count++;
	}
	fun_filesystem_walk_close(&state);

	print_test_result("fun_filesystem_walk_all",
					  file_count == 4 && dir_count == 2 && entry_paths_ok);
}

// 6.3: Skip every directory encountered; verify no depth > 0 entries seen
static void test_fun_filesystem_walk_skip_children(void)
{
	Path root = make_path_from_string("test_output/walk_test");
	FunWalkState state;
	ErrorResult init_err =
		fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init_err)) {
		print_test_result("fun_filesystem_walk_skip_children", 0);
		return;
	}

	int found_sub_children = 0;
	int total = 0;
	FileEntry entry;
	bool skip = false;
	boolResult r;
	while ((r = fun_filesystem_walk_next(&state, &entry, skip)).value) {
		total++;
		if (entry.is_directory) {
			skip = true; // Skip children of this directory
		} else {
			if (entry.depth > 0)
				found_sub_children = 1;
			skip = false;
		}
	}
	fun_filesystem_walk_close(&state);

	// Expect 3 entries at depth 0: file_a.txt, file_b.txt, sub/
	print_test_result("fun_filesystem_walk_skip_children",
					  found_sub_children == 0 && total == 3);
}

// 6.4: Skip directories at depth >= 1; verify no entries at depth >= 2 seen
static void test_fun_filesystem_walk_depth_limit(void)
{
	Path root = make_path_from_string("test_output/walk_test");
	FunWalkState state;
	ErrorResult init_err =
		fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init_err)) {
		print_test_result("fun_filesystem_walk_depth_limit", 0);
		return;
	}

	int found_deep = 0; // any entry at depth >= 2
	FileEntry entry;
	bool skip = false;
	boolResult r;
	while ((r = fun_filesystem_walk_next(&state, &entry, skip)).value) {
		if (entry.depth >= 2)
			found_deep = 1;
		skip = (entry.is_directory && entry.depth >= 1);
	}
	fun_filesystem_walk_close(&state);

	print_test_result("fun_filesystem_walk_depth_limit", found_deep == 0);
}

// 6.5: Walk an empty directory; first walk_next returns false
static void test_fun_filesystem_walk_empty(void)
{
	Path root = make_path_from_string("test_output/walk_test_empty");
	FunWalkState state;
	ErrorResult init_err =
		fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init_err)) {
		print_test_result("fun_filesystem_walk_empty", 0);
		return;
	}

	FileEntry entry;
	boolResult r = fun_filesystem_walk_next(&state, &entry, false);
	fun_filesystem_walk_close(&state);

	print_test_result("fun_filesystem_walk_empty", r.value == false);
}

// 6.6: Init, read one entry, call close; must not crash
static void test_fun_filesystem_walk_close(void)
{
	Path root = make_path_from_string("test_output/walk_test");
	FunWalkState state;
	ErrorResult init_err =
		fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init_err)) {
		print_test_result("fun_filesystem_walk_close", 0);
		return;
	}

	FileEntry entry;
	fun_filesystem_walk_next(&state, &entry, false); // read one entry
	fun_filesystem_walk_close(&state); // early close

	print_test_result("fun_filesystem_walk_close", 1);
}

// 6.7: Null args to walk_init return error
static void test_fun_filesystem_walk_null(void)
{
	Path root = make_path_from_string("test_output/walk_test");

	// NULL state pointer
	ErrorResult r1 = fun_filesystem_walk_init(NULL, g_walk_work_mem, root);
	int null_state_ok = fun_error_is_error(r1);

	// NULL work memory
	FunWalkState state;
	ErrorResult r2 = fun_filesystem_walk_init(&state, NULL, root);
	int null_mem_ok = fun_error_is_error(r2);

	// NULL components
	Path null_root;
	null_root.components = NULL;
	null_root.count = 0;
	null_root.is_absolute = false;
	null_root.capacity = 0;
	null_root.root = NULL;
	ErrorResult r3 =
		fun_filesystem_walk_init(&state, g_walk_work_mem, null_root);
	int null_root_ok = fun_error_is_error(r3);

	print_test_result("fun_filesystem_walk_null",
					  null_state_ok && null_mem_ok && null_root_ok);
}

// 7.1: Test path too long error
static void test_path_too_long(void)
{
	// Build a path with enough components to exceed 512 bytes
	// Each component is 31 chars + separator = 32 bytes
	// Need about 17 components to exceed 512 bytes
	static char long_path_string[600];
	static const char *components[FUN_PATH_MAX_COMPONENTS];

	// Build "/component1/component2/..." pattern
	long_path_string[0] = '/';
	size_t pos = 1;
	int comp_count = 0;

	for (int i = 0; i < 20; i++) {
		// Add 30-character component
		for (int j = 0; j < 30 && pos < sizeof(long_path_string) - 2; j++) {
			long_path_string[pos++] = 'a';
		}
		components[comp_count++] = &long_path_string[pos - 30];
		long_path_string[pos++] = '/';
	}
	long_path_string[pos - 1] = '\0'; // Remove trailing separator

	Path path;
	path.components = components;
	path.count = comp_count;
	path.is_absolute = true;
	path.capacity = MAX_PATH_COMPONENTS;
	path.root = NULL;

	ErrorResult result = fun_filesystem_create_directory(path);

	// Should fail with ERROR_CODE_PATH_TOO_LONG
	print_test_result("test_path_too_long",
					  result.code == ERROR_CODE_PATH_TOO_LONG);
}

// 7.2: Test remove_directory returns DIRECTORY_NOT_EMPTY for non-empty dir
static void test_remove_directory_not_empty_error_code(void)
{
	const char *test_path = "test_output/not_empty_dir";
	const char *file_path = "test_output/not_empty_dir/inside_file.txt";
	Path path = make_path_from_string(test_path);

	// Clean start
	test_filesystem_remove_fixture(file_path);
	remove_dir(test_path);

	// Create directory and put a file inside
	fun_filesystem_create_directory(path);
	create_test_file(file_path);

	// Try to remove the non-empty directory
	ErrorResult result = fun_filesystem_remove_directory(path);

	// Clean up
	test_filesystem_remove_fixture(file_path);
	remove_dir(test_path);

	// Should return DIRECTORY_NOT_EMPTY, not PERMISSION_DENIED
	print_test_result("test_remove_directory_not_empty_error_code",
					  result.code == ERROR_CODE_DIRECTORY_NOT_EMPTY);
}

// Test: fun_filesystem_create_file creates a new empty file
static void test_fun_filesystem_create_file_new(void)
{
	const char *test_path = CREATE_FILE_NEW_PATH;
	test_filesystem_remove_fixture(test_path);
	Path path = make_path_from_string(test_path);

	ErrorResult result = fun_filesystem_create_file(path);
	boolResult exists = fun_file_exists(path);
	uint64_t size = 1;
	voidResult size_result = fun_file_size(path, &size);

	test_filesystem_remove_fixture(test_path);

	int passed = result.code == ERROR_CODE_NO_ERROR &&
				 fun_error_is_ok(exists.error) && exists.value &&
				 fun_error_is_ok(size_result.error) && size == 0;
	print_test_result("fun_filesystem_create_file_new", passed);
}

// Test: fun_filesystem_create_file truncates an existing non-empty file
static void test_fun_filesystem_create_file_truncate(void)
{
	const char *test_path = CREATE_FILE_TRUNCATE_PATH;
	test_filesystem_remove_fixture(test_path);
	int wrote = test_filesystem_write_fixture(test_path, "payload", 7);
	Path path = make_path_from_string(test_path);
	uint64_t before = 0;
	voidResult before_result = fun_file_size(path, &before);

	ErrorResult result = fun_filesystem_create_file(path);

	uint64_t after = 1;
	voidResult after_result = fun_file_size(path, &after);
	boolResult exists = fun_file_exists(path);
	test_filesystem_remove_fixture(test_path);

	int passed = wrote && fun_error_is_ok(before_result.error) && before == 7 &&
				 result.code == ERROR_CODE_NO_ERROR &&
				 fun_error_is_ok(after_result.error) && after == 0 &&
				 fun_error_is_ok(exists.error) && exists.value;
	print_test_result("fun_filesystem_create_file_truncate", passed);
}

// Test: fun_filesystem_create_file fails when the parent directory is missing
static void test_fun_filesystem_create_file_missing_parent(void)
{
	const char *test_path = CREATE_FILE_MISSING_PARENT_PATH;
	test_filesystem_remove_fixture(test_path);
	Path path = make_path_from_string(test_path);

	ErrorResult result = fun_filesystem_create_file(path);
	boolResult exists = fun_file_exists(path);

	test_filesystem_remove_fixture(test_path);

	int passed = fun_error_is_error(result) && fun_error_is_ok(exists.error) &&
				 !exists.value;
	print_test_result("fun_filesystem_create_file_missing_parent", passed);
}

// Test: fun_filesystem_create_file rejects an empty relative Path
static void test_fun_filesystem_create_file_empty_relative(void)
{
	const char *slots[8];
	Path relative_empty = { slots, 0, false, 8, NULL };
	ErrorResult result = fun_filesystem_create_file(relative_empty);
	print_test_result("fun_filesystem_create_file_empty_relative",
					  result.code == ERROR_CODE_PATH_INVALID);
}

// Test: fun_filesystem_create_file rejects a NULL components Path
static void test_fun_filesystem_create_file_null_components(void)
{
	Path null_components = { NULL, 0, false, 0, NULL };
	Path null_components_nonzero = { NULL, 2, false, 2, NULL };
	ErrorResult empty_result = fun_filesystem_create_file(null_components);
	ErrorResult nonzero_result =
		fun_filesystem_create_file(null_components_nonzero);
	int passed = empty_result.code == ERROR_CODE_NULL_POINTER &&
				 nonzero_result.code == ERROR_CODE_NULL_POINTER;
	print_test_result("fun_filesystem_create_file_null_components", passed);
}

// Test: fun_filesystem_create_file rejects invalid root shapes
static void test_fun_filesystem_create_file_invalid_roots(void)
{
	int passed = 1;
	const char *canary_components[] = { "test_output",
										"create_file_canary.txt" };
	const char *relative_components[] = {
		"test_output", "create_file_invalid_root_result.txt"
	};

	test_filesystem_remove_fixture(CREATE_FILE_CANARY_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_INVALID_TARGET_PATH);
	if (!test_filesystem_write_fixture(CREATE_FILE_CANARY_PATH, "canary", 6))
		passed = 0;
	Path canary_path = make_path_from_string(CREATE_FILE_CANARY_PATH);
	uint64_t canary_size = 0;
	voidResult canary_size_result = fun_file_size(canary_path, &canary_size);
	if (fun_error_is_error(canary_size_result.error) || canary_size != 6)
		passed = 0;

	Path bad_canary_roots[4] = {
		{ canary_components, 2, false, 2, "C:" },
		{ canary_components, 2, true, 2, "" },
		{ canary_components, 2, true, 2, "C:/" },
		{ canary_components, 2, true, 2, "C:\\" },
	};
	for (size_t i = 0;
		 i < sizeof(bad_canary_roots) / sizeof(bad_canary_roots[0]); i++) {
		if (fun_filesystem_create_file(bad_canary_roots[i]).code !=
			ERROR_CODE_PATH_INVALID)
			passed = 0;
	}

	uint64_t canary_size_after = 0;
	voidResult canary_after_result =
		fun_file_size(canary_path, &canary_size_after);
	boolResult canary_exists = fun_file_exists(canary_path);
	if (fun_error_is_error(canary_after_result.error) ||
		canary_size_after != 6 || !fun_error_is_ok(canary_exists.error) ||
		!canary_exists.value)
		passed = 0;
	test_filesystem_remove_fixture(CREATE_FILE_CANARY_PATH);

	Path bad_relative_roots[4] = {
		{ relative_components, 2, false, 2, "C:" },
		{ relative_components, 2, true, 2, "" },
		{ relative_components, 2, true, 2, "C:/" },
		{ relative_components, 2, true, 2, "C:\\" },
	};
	for (size_t i = 0;
		 i < sizeof(bad_relative_roots) / sizeof(bad_relative_roots[0]); i++) {
		if (fun_filesystem_create_file(bad_relative_roots[i]).code !=
			ERROR_CODE_PATH_INVALID)
			passed = 0;
	}
	Path invalid_target_path =
		make_path_from_string(CREATE_FILE_INVALID_TARGET_PATH);
	boolResult invalid_target_exists = fun_file_exists(invalid_target_path);
	if (!fun_error_is_ok(invalid_target_exists.error) ||
		invalid_target_exists.value)
		passed = 0;
	test_filesystem_remove_fixture(CREATE_FILE_INVALID_TARGET_PATH);

	print_test_result("fun_filesystem_create_file_invalid_roots", passed);
}

static int create_file_mode_dir_supports_modes(void)
{
	const char *probe_path = CREATE_FILE_MODE_PROBE_PATH;
	test_filesystem_remove_fixture(probe_path);
	Path path = make_path_from_string(probe_path);
	unsigned int previous = 0;
	int set_ok = test_filesystem_seam_set_umask(077, &previous);
	ErrorResult result = fun_filesystem_create_file(path);
	int restore_ok = test_filesystem_seam_set_umask(previous, NULL);
	unsigned int mode = 0;
	int mode_ok = test_filesystem_seam_file_mode(probe_path, &mode);
	test_filesystem_remove_fixture(probe_path);
	return set_ok && restore_ok && result.code == ERROR_CODE_NO_ERROR &&
		   mode_ok && mode == 0600;
}

static int register_mode_fallback_path(const char *path)
{
	if (g_mode_fallback_path_count >= MODE_FALLBACK_PATH_MAX)
		return 0;
	char *slot = g_mode_fallback_paths[g_mode_fallback_path_count];
	if (fun_error_is_error(
			fun_string_copy(path, slot, MODE_FALLBACK_PATH_CAPACITY).error))
		return 0;
	g_mode_fallback_path_count++;
	return 1;
}

static void run_create_file_mode_case(const char *test_name,
									  const char *test_path, unsigned int mask,
									  unsigned int expected_mode)
{
	if (!test_filesystem_seam_file_mode_supported()) {
		print_skip_result(test_name);
		return;
	}
	char fallback_path[1024];
	const char *target_path = test_path;
	if (!create_file_mode_dir_supports_modes()) {
		if (!test_filesystem_seam_fixture_path(
				TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH, "", fallback_path,
				sizeof(fallback_path)) ||
			!register_mode_fallback_path(fallback_path)) {
			print_test_result(test_name, 0);
			return;
		}
		target_path = fallback_path;
	}
	test_filesystem_remove_fixture(target_path);
	Path path = make_path_from_string(target_path);
	unsigned int previous = 0;
	int set_ok = test_filesystem_seam_set_umask(mask, &previous);
	ErrorResult result = fun_filesystem_create_file(path);
	int restore_ok = test_filesystem_seam_set_umask(previous, NULL);

	boolResult exists = fun_file_exists(path);
	uint64_t size = 1;
	voidResult size_result = fun_file_size(path, &size);
	unsigned int mode = 0;
	int mode_ok = test_filesystem_seam_file_mode(target_path, &mode);
	test_filesystem_remove_fixture(target_path);

	int passed = set_ok && restore_ok && result.code == ERROR_CODE_NO_ERROR &&
				 fun_error_is_ok(exists.error) && exists.value &&
				 fun_error_is_ok(size_result.error) && size == 0 && mode_ok &&
				 mode == expected_mode;
	print_test_result(test_name, passed);
}

static void test_fun_filesystem_create_file_mode_022(void)
{
	run_create_file_mode_case("fun_filesystem_create_file_mode_022",
							  CREATE_FILE_MODE_022_PATH, 022, 0644);
}

static void test_fun_filesystem_create_file_mode_000(void)
{
	run_create_file_mode_case("fun_filesystem_create_file_mode_000",
							  CREATE_FILE_MODE_000_PATH, 000, 0644);
}

static void test_fun_filesystem_create_file_mode_077(void)
{
	run_create_file_mode_case("fun_filesystem_create_file_mode_077",
							  CREATE_FILE_MODE_077_PATH, 077, 0600);
}

// Test: direct platform call rejects a NULL path on Linux
static void test_fun_filesystem_create_file_platform_null(void)
{
	const char *name = "fun_filesystem_create_file_platform_null";
	if (!test_filesystem_seam_platform_file_create_null_supported()) {
		print_skip_result(name);
		return;
	}
	print_test_result(
		name, test_filesystem_seam_platform_file_create_null_rejected());
}

// Test: fun_filesystem_create_file reports a platform close failure
static void test_fun_filesystem_create_file_close_failure(void)
{
	const char *name = "fun_filesystem_create_file_close_failure";
	if (!test_filesystem_seam_platform_file_create_close_failure_supported()) {
		print_skip_result(name);
		return;
	}
	const char *test_path = CREATE_FILE_CLOSE_FAILURE_PATH;
	test_filesystem_remove_fixture(test_path);
	Path path = make_path_from_string(test_path);
	int hook_set =
		test_filesystem_seam_set_platform_file_create_close_failure(true);
	ErrorResult result = fun_filesystem_create_file(path);
	int hook_reset =
		test_filesystem_seam_set_platform_file_create_close_failure(false);

	boolResult exists = fun_file_exists(path);
	uint64_t size = 1;
	voidResult size_result = fun_file_size(path, &size);
	test_filesystem_remove_fixture(test_path);

	int passed = hook_set && hook_reset &&
				 result.code == ERROR_CODE_PERMISSION_DENIED &&
				 fun_error_is_ok(exists.error) && exists.value &&
				 fun_error_is_ok(size_result.error) && size == 0;
	print_test_result(name, passed);
}

// ===================================================================
// Shared test helpers
// ===================================================================

static void print_skip_result(const char *test_name)
{
	g_skips++;
	fun_console_write("- SKIP ");
	fun_console_write_line(test_name);
}

static int make_path_text(const char *text, char *scratch, size_t scratch_size,
						  const char **slots, size_t capacity, Path *out)
{
	if (fun_error_is_error(fun_string_copy(text, scratch, scratch_size).error))
		return 0;
	*out = (Path){ .components = slots,
				   .count = 0,
				   .is_absolute = false,
				   .capacity = capacity,
				   .root = NULL };
	return fun_error_is_ok(fun_path_from_string(scratch, out));
}

static ErrorResult create_dir_text(const char *text)
{
	char scratch[1024];
	const char *slots[64];
	Path path;
	if (!make_path_text(text, scratch, sizeof(scratch), slots, 64, &path))
		return ERROR_RESULT_PATH_INVALID;
	return fun_filesystem_create_directory(path);
}

static ErrorResult remove_dir_text(const char *text)
{
	char scratch[1024];
	const char *slots[64];
	Path path;
	if (!make_path_text(text, scratch, sizeof(scratch), slots, 64, &path))
		return ERROR_RESULT_PATH_INVALID;
	return fun_filesystem_remove_directory(path);
}

static int dir_exists_text(const char *text)
{
	char scratch[1024];
	const char *slots[64];
	Path path;
	if (!make_path_text(text, scratch, sizeof(scratch), slots, 64, &path))
		return 0;
	boolResult result = fun_directory_exists(path);
	return fun_error_is_ok(result.error) && result.value;
}

static ErrorResult list_dir_text(const char *text, Memory output)
{
	char scratch[1024];
	const char *slots[64];
	Path path;
	if (!make_path_text(text, scratch, sizeof(scratch), slots, 64, &path))
		return ERROR_RESULT_PATH_INVALID;
	return fun_filesystem_list_directory(path, output);
}

static void cleanup_dir_text(const char *text)
{
	char scratch[1024];
	const char *slots[64];
	Path path;
	if (make_path_text(text, scratch, sizeof(scratch), slots, 64, &path)) {
		(void)fun_filesystem_remove_directory(path);
		char canonical[1024];
		if (fun_error_is_ok(
				fun_path_to_string(path, canonical, sizeof(canonical))))
			(void)test_filesystem_seam_native_remove_dir(canonical);
	}
	(void)test_filesystem_seam_native_remove_dir(text);
}

static int render_equals(Path path, const char *expected)
{
	char buffer[1024];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));
	return result.code == ERROR_CODE_NO_ERROR &&
		   fun_string_compare(buffer, expected) == 0;
}

typedef struct {
	const char *input;
	const char *root;
	bool is_absolute;
	size_t count;
	const char *comps[4];
} CoreParseCase;

static int run_parse_case(const CoreParseCase *c)
{
	char buffer[256];
	const char *slots[32];
	Path path = { slots, 0, false, 32, NULL };
	if (fun_error_is_error(
			fun_string_copy(c->input, buffer, sizeof(buffer)).error))
		return 0;
	ErrorResult result = fun_path_from_string(buffer, &path);
	if (result.code != ERROR_CODE_NO_ERROR)
		return 0;
	if (c->root == NULL) {
		if (path.root != NULL)
			return 0;
	} else {
		if (path.root == NULL || path.root != buffer ||
			fun_string_compare(path.root, c->root) != 0)
			return 0;
	}
	if (path.is_absolute != c->is_absolute || path.count != c->count)
		return 0;
	for (size_t i = 0; i < c->count; i++) {
		if (path.components[i] == NULL ||
			fun_string_compare(path.components[i], c->comps[i]) != 0)
			return 0;
	}
	return 1;
}

static int check_malformed_windows(const char *input)
{
	char buffer[256];
	const char *slots[8];
	const char *sentinel = "K:";
	slots[0] = CANARY;
	Path dest = { slots, 7, false, 8, sentinel };
	if (fun_error_is_error(
			fun_string_copy(input, buffer, sizeof(buffer)).error))
		return 0;
	ErrorResult result = fun_path_from_string(buffer, &dest);
	return result.code == ERROR_CODE_PATH_INVALID && dest.count == 7 &&
		   dest.is_absolute == false && dest.capacity == 8 &&
		   dest.root == sentinel && dest.components == slots &&
		   slots[0] == CANARY && fun_string_compare(buffer, input) == 0;
}

static int expect_render(Path path, const char *expected)
{
	char buffer[512];
	ErrorResult result = fun_path_to_string(path, buffer, sizeof(buffer));
	return result.code == ERROR_CODE_NO_ERROR &&
		   fun_string_compare(buffer, expected) == 0;
}

static int expect_render_error(Path path, size_t buffer_size, int code)
{
	char buffer[8];
	for (size_t i = 0; i < sizeof(buffer); i++)
		buffer[i] = 'Z';
	ErrorResult result = fun_path_to_string(path, buffer, buffer_size);
	return result.code == code && buffer[0] == 'Z';
}

// ===================================================================
// Task 2.3 core parser/renderer/error tests (non-skipping per platform)
// ===================================================================

static void test_core_parser_windows(void)
{
	if (!test_filesystem_seam_windows_grammar())
		return;
	int passed = 1;

	CoreParseCase cases[] = {
		{ "C:\\Users\\Documents\\file.txt",
		  "C:",
		  true,
		  3,
		  { "Users", "Documents", "file.txt" } },
		{ "C:/Users/Documents/file.txt",
		  "C:",
		  true,
		  3,
		  { "Users", "Documents", "file.txt" } },
		{ "\\\\server\\share\\dir\\file.txt",
		  "\\\\server\\share",
		  true,
		  2,
		  { "dir", "file.txt" } },
		{ "//server/share/dir/file.txt",
		  "\\\\server\\share",
		  true,
		  2,
		  { "dir", "file.txt" } },
		{ "\\\\server\\share/dir", "\\\\server\\share", true, 1, { "dir" } },
		{ "//server\\share/dir/file",
		  "\\\\server\\share",
		  true,
		  2,
		  { "dir", "file" } },
		{ "\\\\?\\C:/dir", "\\\\?\\C:", true, 1, { "dir" } },
		{ "//?/C:\\dir", "\\\\?\\C:", true, 1, { "dir" } },
		{ "C:\\\\dir//file", "C:", true, 2, { "dir", "file" } },
		{ "dir//file", NULL, false, 2, { "dir", "file" } },
		{ "\\\\?\\C:\\dir\\file.txt",
		  "\\\\?\\C:",
		  true,
		  2,
		  { "dir", "file.txt" } },
		{ "\\\\.\\C:\\dir\\file.txt",
		  "\\\\.\\C:",
		  true,
		  2,
		  { "dir", "file.txt" } },
		{ "//?/C:/dir/file.txt", "\\\\?\\C:", true, 2, { "dir", "file.txt" } },
		{ "//./C:/dir/file.txt", "\\\\.\\C:", true, 2, { "dir", "file.txt" } },
		{ "\\\\?\\UNC\\server\\share\\dir",
		  "\\\\?\\UNC\\server\\share",
		  true,
		  1,
		  { "dir" } },
		{ "\\\\?\\UNC\\server\\share",
		  "\\\\?\\UNC\\server\\share",
		  true,
		  0,
		  { NULL } },
		{ "\\\\?\\UNC\\server\\share\\",
		  "\\\\?\\UNC\\server\\share",
		  true,
		  0,
		  { NULL } },
		{ "//?/UNC/server/share/dir",
		  "\\\\?\\UNC\\server\\share",
		  true,
		  1,
		  { "dir" } },
		{ "//?/UNC/server/share/",
		  "\\\\?\\UNC\\server\\share",
		  true,
		  0,
		  { NULL } },
		{ "\\foo\\bar", NULL, true, 2, { "foo", "bar" } },
		{ "/foo/bar", NULL, true, 2, { "foo", "bar" } },
		{ "\\\\server\\share", "\\\\server\\share", true, 0, { NULL } },
		{ "\\\\server\\share\\", "\\\\server\\share", true, 0, { NULL } },
		{ "//server/share/", "\\\\server\\share", true, 0, { NULL } },
		{ "C:\\", "C:", true, 0, { NULL } },
		{ "C:/", "C:", true, 0, { NULL } },
		{ "\\\\?\\C:\\", "\\\\?\\C:", true, 0, { NULL } },
		{ "\\\\.\\C:\\", "\\\\.\\C:", true, 0, { NULL } },
		{ "\\", NULL, true, 0, { NULL } },
		{ "/", NULL, true, 0, { NULL } },
		{ "c:\\foo", "c:", true, 1, { "foo" } },
		{ "1:\\foo", NULL, false, 2, { "1:", "foo" } },
		{ ":\\foo", NULL, false, 2, { ":", "foo" } },
		{ "C:", NULL, false, 1, { "C:" } },
		{ "C:foo", NULL, false, 1, { "C:foo" } },
		{ "C:dir\\file", NULL, false, 2, { "C:dir", "file" } },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		if (!run_parse_case(&cases[i])) {
			passed = 0;
			break;
		}
	}
	print_test_result("core Windows path parsing", passed);

	const char *malformed[] = {
		"\\\\server",
		"\\\\server\\",
		"\\\\",
		"\\\\?\\",
		"\\\\.\\",
		"\\\\?\\UNC",
		"\\\\?\\UNC\\",
		"\\\\?\\UNC\\server",
		"\\\\?\\UNC\\server\\",
		"\\\\?\\C:",
		"\\\\.\\C:",
		"\\\\.\\UNC",
		"\\\\.\\UNC\\",
		"\\\\.\\UNC\\server",
		"\\\\.\\UNC\\server\\",
		"\\\\server\\\\share",
		"\\\\?\\UNC\\\\share",
		"\\\\.\\UNC\\server\\share",
		"\\\\\\",
		"///",
		"//server",
		"//",
		"//?/",
		"//./",
		"//?/C:",
		"//./C:",
		"//?/UNC",
		"//?/UNC/server",
		"//?/UNC/server/",
		"//?/UNC/",
		"//./UNC/server",
		"//./UNC/server/",
		"//./UNC/server/share",
		"//./UNC/",
		"\\\\?\\1:\\foo",
		"//?/1:/foo",
		"\\\\.\\1:\\foo",
		"//./1:/foo",
		"\\\\?\\1:",
		"//?/1:",
		"\\\\.\\1:",
		"//./1:",
	};
	passed = 1;
	for (size_t i = 0; i < sizeof(malformed) / sizeof(malformed[0]); i++) {
		if (!check_malformed_windows(malformed[i])) {
			passed = 0;
			break;
		}
	}
	print_test_result("core Windows malformed prefix rejection", passed);

	// fun_path_from_cstr scratch/root/canonicalization semantics
	int from_cstr_ok = 1;
	{
		char scratch[64];
		const char *slots[16];
		Path path = { slots, 0, false, 16, NULL };
		ErrorResult result =
			fun_path_from_cstr("//?/C:/dir", scratch, sizeof(scratch), &path);
		from_cstr_ok = result.code == ERROR_CODE_NO_ERROR &&
					   path.root == scratch &&
					   fun_string_compare(path.root, "\\\\?\\C:") == 0 &&
					   path.count == 1 && path.components[0] == scratch + 7 &&
					   fun_string_compare(path.components[0], "dir") == 0;

		// Copy-size failure leaves scratch and destination untouched.
		char tiny[4] = { 'X', 'X', 'X', 'X' };
		const char *sentinel = "K:";
		Path dest = { slots, 5, true, 4, sentinel };
		ErrorResult small =
			fun_path_from_cstr("//?/C:/dir", tiny, sizeof(tiny), &dest);
		from_cstr_ok = from_cstr_ok &&
					   small.code == ERROR_CODE_BUFFER_TOO_SMALL &&
					   tiny[0] == 'X' && tiny[1] == 'X' && tiny[2] == 'X' &&
					   tiny[3] == 'X' && dest.count == 5 &&
					   dest.is_absolute == true && dest.capacity == 4 &&
					   dest.root == sentinel && dest.components == slots;

		// Post-copy malformed failure leaves destination untouched and
		// scratch holding exactly the copied bytes (no canonicalization).
		char copy_buf[64];
		Path malformed_dest = { slots, 6, false, 5, sentinel };
		ErrorResult bad = fun_path_from_cstr("//?/C:", copy_buf,
											 sizeof(copy_buf), &malformed_dest);
		from_cstr_ok =
			from_cstr_ok && bad.code == ERROR_CODE_PATH_INVALID &&
			fun_string_compare(copy_buf, "//?/C:") == 0 &&
			malformed_dest.count == 6 && malformed_dest.is_absolute == false &&
			malformed_dest.capacity == 5 && malformed_dest.root == sentinel &&
			malformed_dest.components == slots;
	}
	print_test_result("core fun_path_from_cstr Windows semantics",
					  from_cstr_ok);
}

static void test_core_windows_capacity_preserves_input(void)
{
	if (!test_filesystem_seam_windows_grammar())
		return;
	int passed = 1;
	const char *slots[2] = { CANARY, CANARY };
	const char *sentinel = "K:";

	char unc_buffer[] = "//server/share/a/b/c";
	Path unc_dest = { slots, 0, false, 2, NULL };
	ErrorResult result = fun_path_from_string(unc_buffer, &unc_dest);
	passed = result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
			 fun_string_compare(unc_buffer, "//server/share/a/b/c") == 0 &&
			 unc_dest.count == 0 && unc_dest.root == NULL &&
			 unc_dest.is_absolute == false && unc_dest.components == slots &&
			 unc_dest.capacity == 2 && slots[0] == CANARY;

	char scratch_a[64];
	Path dest_a = { slots, 7, true, 1, sentinel };
	result =
		fun_path_from_cstr("//?/C:/a/b", scratch_a, sizeof(scratch_a), &dest_a);
	passed = passed && result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
			 fun_string_compare(scratch_a, "//?/C:/a/b") == 0 &&
			 dest_a.count == 7 && dest_a.is_absolute == true &&
			 dest_a.capacity == 1 && dest_a.root == sentinel &&
			 dest_a.components == slots;

	char scratch_b[64];
	Path dest_b = { slots, 7, true, 2, sentinel };
	result = fun_path_from_cstr("//server/share/a/b/c", scratch_b,
								sizeof(scratch_b), &dest_b);
	passed = passed && result.code == ERROR_CODE_BUFFER_TOO_SMALL &&
			 fun_string_compare(scratch_b, "//server/share/a/b/c") == 0 &&
			 dest_b.count == 7 && dest_b.is_absolute == true &&
			 dest_b.capacity == 2 && dest_b.root == sentinel &&
			 dest_b.components == slots;
	print_test_result("core Windows capacity failure preserves input/scratch",
					  passed);
}

static void test_core_parser_posix(void)
{
	if (test_filesystem_seam_windows_grammar())
		return;
	int passed = 1;
	CoreParseCase cases[] = {
		{ "//tmp/x", NULL, true, 2, { "tmp", "x" } },
		{ "/a//b", NULL, true, 2, { "a", "b" } },
		{ "///foo", NULL, true, 1, { "foo" } },
		{ "////tmp/x", NULL, true, 2, { "tmp", "x" } },
		{ "C:/foo", NULL, false, 2, { "C:", "foo" } },
		{ "C:\\foo", NULL, false, 1, { "C:\\foo" } },
		{ "\\\\server", NULL, false, 1, { "\\\\server" } },
		{ "dir\\name", NULL, false, 1, { "dir\\name" } },
		{ "/tmp/dir\\name", NULL, true, 2, { "tmp", "dir\\name" } },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		if (!run_parse_case(&cases[i])) {
			passed = 0;
			break;
		}
	}
	print_test_result("core POSIX path parsing", passed);

	const char *render_inputs[] = { "//tmp/x", "/a//b", "///foo", "////tmp/x" };
	const char *render_outputs[] = { "/tmp/x", "/a/b", "/foo", "/tmp/x" };
	passed = 1;
	for (size_t i = 0; i < sizeof(render_inputs) / sizeof(render_inputs[0]);
		 i++) {
		char buffer[128];
		const char *slots[16];
		Path path;
		if (!make_path_text(render_inputs[i], buffer, sizeof(buffer), slots, 16,
							&path) ||
			!expect_render(path, render_outputs[i])) {
			passed = 0;
			break;
		}
	}
	print_test_result("core POSIX render normalization", passed);
}

static void test_core_render_common(void)
{
	int passed = 1;
	const char *comp_dir[] = { "dir" };
	Path explicit_root = { comp_dir, 1, true, 1, "C:" };
	char expected[32] = "C:";
	char sep_text[2] = { fun_path_separator(), '\0' };
	(void)fun_string_join(expected, sep_text, expected, sizeof(expected));
	(void)fun_string_join(expected, "dir", expected, sizeof(expected));
	passed = passed && expect_render(explicit_root, expected);

	Path empty_relative = { NULL, 0, false, 0, NULL };
	passed = passed && expect_render(empty_relative, ".");
	Path empty_absolute_null = { NULL, 0, true, 0, NULL };
	if (fun_path_separator() == '/') {
		passed = passed && expect_render(empty_absolute_null, "/");
	} else {
		char absolute_buffer[128];
		if (fun_error_is_ok(fun_path_to_string(empty_absolute_null,
											   absolute_buffer,
											   sizeof(absolute_buffer)))) {
			size_t len = (size_t)fun_string_length(absolute_buffer);
			passed = passed && len >= 3 &&
					 absolute_buffer[len - 1] == fun_path_separator();
		} else {
			passed = 0;
		}
	}

	// Validation precedence combinations.
	const char *components[] = { "a", "b", "c" };
	char string_buffer[32];
	Path nonempty_null_bad_root = { NULL, 1, true, 4, "C:/" };
	Path count0_null_bad_root = { NULL, 0, true, 0, "C:/" };
	Path nonempty_bad_overcap = { components, 3, true, 2, "C:" };
	Path invalid_relative_root = { components, 1, false, 1, "C:" };
	Path trailing_root = { components, 1, true, 1, "C:/" };
	Path empty_root = { components, 1, true, 1, "" };
	passed =
		passed &&
		fun_path_to_string(nonempty_null_bad_root, string_buffer,
						   sizeof(string_buffer))
				.code == ERROR_CODE_NULL_POINTER &&
		fun_path_to_string(count0_null_bad_root, string_buffer,
						   sizeof(string_buffer))
				.code == ERROR_CODE_PATH_INVALID &&
		fun_path_to_string(nonempty_bad_overcap, string_buffer,
						   sizeof(string_buffer))
				.code == ERROR_CODE_PATH_INVALID &&
		fun_path_to_string(invalid_relative_root, string_buffer,
						   sizeof(string_buffer))
				.code == ERROR_CODE_PATH_INVALID &&
		fun_path_to_string(trailing_root, string_buffer, sizeof(string_buffer))
				.code == ERROR_CODE_PATH_INVALID &&
		fun_path_to_string(empty_root, string_buffer, sizeof(string_buffer))
				.code == ERROR_CODE_PATH_INVALID &&
		!fun_path_is_valid(invalid_relative_root) &&
		!fun_path_is_valid(trailing_root) && !fun_path_is_valid(empty_root) &&
		fun_path_get_component(trailing_root, 0) == NULL &&
		fun_path_component_count(trailing_root) == 0;

	// Destination contract: capacity 0 before components pointer.
	Path producer_base = { components, 1, false, 1, NULL };
	Path producer_rel = { components, 1, false, 2, NULL };
	Path zero_cap_null = { NULL, 0, false, 0, NULL };
	Path pos_cap_null = { NULL, 0, false, 8, NULL };
	passed = passed &&
			 fun_path_join(producer_base, producer_rel, &zero_cap_null).code ==
				 ERROR_CODE_BUFFER_TOO_SMALL &&
			 fun_path_join(producer_base, producer_rel, &pos_cap_null).code ==
				 ERROR_CODE_NULL_POINTER;
	Path empty_input = { NULL, 0, false, 0, NULL };
	Path empty_dest = { NULL, 4, false, 0, "K:" };
	passed = passed &&
			 fun_path_normalize(empty_input, &empty_dest).code ==
				 ERROR_CODE_NO_ERROR &&
			 empty_dest.count == 0 && empty_dest.root == NULL;
	print_test_result("core renderer validation precedence and roots", passed);
}

static void test_core_render_windows(void)
{
	if (!test_filesystem_seam_windows_grammar())
		return;
	int passed = 1;

	const char *unc_comps[] = { "dir", "file" };
	const char *unc_only_slots[4];
	const char *ext_unc_comps[] = { "dir" };
	const char *C_components[] = { "Users", "Temp" };
	const char *dir_components[] = { "dir" };
	const char *long_slot[4];

	Path unc = { unc_comps, 2, true, 2, "\\\\server\\share" };
	Path unc_only = { unc_only_slots, 0, true, 4, "\\\\server\\share" };
	Path ext_unc = { ext_unc_comps, 1, true, 1, "\\\\?\\UNC\\server\\share" };
	Path ext_unc_only = { unc_only_slots, 0, true, 4,
						  "\\\\?\\UNC\\server\\share" };
	Path ext = { dir_components, 1, true, 1, "\\\\?\\C:" };
	Path ext_only = { unc_only_slots, 0, true, 4, "\\\\?\\C:" };
	Path dev = { dir_components, 1, true, 1, "\\\\.\\C:" };
	Path dev_only = { unc_only_slots, 0, true, 4, "\\\\.\\C:" };
	Path drive = { C_components, 2, true, 2, "C:" };
	Path drive_only = { unc_only_slots, 0, true, 4, "C:" };

	passed = passed && expect_render(unc, "\\\\server\\share\\dir\\file") &&
			 expect_render(unc_only, "\\\\server\\share\\") &&
			 expect_render(ext_unc, "\\\\?\\UNC\\server\\share\\dir") &&
			 expect_render(ext_unc_only, "\\\\?\\UNC\\server\\share\\") &&
			 expect_render(ext, "\\\\?\\C:\\dir") &&
			 expect_render(ext_only, "\\\\?\\C:\\") &&
			 expect_render(dev, "\\\\.\\C:\\dir") &&
			 expect_render(dev_only, "\\\\.\\C:\\") &&
			 expect_render(drive, "C:\\Users\\Temp") &&
			 expect_render(drive_only, "C:\\");

	// Create-file target shapes rendered by the shared renderer.
	const char *cf1[] = { "Users", "Temp", "file.txt" };
	const char *cf2[] = { "Temp", "file.txt" };
	const char *cf3[] = { "Users", "Temp", "file.txt" };
	Path shape_drive = { cf1, 3, true, 3, "C:" };
	Path shape_ext = { cf2, 2, true, 2, "\\\\?\\C:" };
	Path shape_dev = { cf2, 2, true, 2, "\\\\.\\C:" };
	Path shape_unc = { cf3, 3, true, 3, "\\\\localhost\\C$" };
	passed =
		passed && expect_render(shape_drive, "C:\\Users\\Temp\\file.txt") &&
		expect_render(shape_ext, "\\\\?\\C:\\Temp\\file.txt") &&
		expect_render(shape_dev, "\\\\.\\C:\\Temp\\file.txt") &&
		expect_render(shape_unc, "\\\\localhost\\C$\\Users\\Temp\\file.txt");

	// Malformed Windows prefix precedes zero destination capacity.
	char malformed_buf[] = "\\\\server";
	Path zero_dest = { NULL, 0, false, 0, NULL };
	ErrorResult malformed_zero =
		fun_path_from_string(malformed_buf, &zero_dest);
	passed = passed && malformed_zero.code == ERROR_CODE_PATH_INVALID &&
			 zero_dest.count == 0 && zero_dest.root == NULL;

	// Empty absolute Path with NULL components under synthetic roots.
	Path rootless_empty = { NULL, 0, true, 0, NULL };
	Path explicit_empty = { NULL, 0, true, 0, "C:" };
	passed = passed && expect_render(explicit_empty, "C:\\");
	// Rootless absolute renders resolved current root; check platform-appropriate
	// shape without hardcoding a drive letter.
	char rootless_buf[128];
	if (fun_error_is_ok(fun_path_to_string(rootless_empty, rootless_buf,
										   sizeof(rootless_buf)))) {
		size_t len = (size_t)fun_string_length(rootless_buf);
		passed = passed && len >= 3 && rootless_buf[len - 1] == '\\' &&
				 (rootless_buf[1] == ':' ||
				  (rootless_buf[0] == '\\' && rootless_buf[1] == '\\'));
	} else {
		passed = 0;
	}
	(void)long_slot;
	print_test_result("core Windows named render cases", passed);
}

static void test_core_render_rootless_hooks(void)
{
	if (!test_filesystem_seam_windows_grammar() ||
		!test_filesystem_seam_hooks_supported())
		return;
	int passed = 0;
	const char *comps[] = { "foo", "bar" };
	const char *one[] = { "foo" };
	const char *slots[4];
	Path rooted = { comps, 2, true, 2, NULL };
	Path rooted_one = { one, 1, true, 1, NULL };
	Path root_only = { slots, 0, true, 4, NULL };
	Path root_only_null = { NULL, 0, true, 0, NULL };

	test_filesystem_seam_set_current_root("C:");
	passed = expect_render(rooted, "C:\\foo\\bar") &&
			 expect_render(root_only, "C:\\") &&
			 expect_render(root_only_null, "C:\\");
	test_filesystem_seam_set_current_root("\\\\server\\share");
	passed = passed && expect_render(rooted_one, "\\\\server\\share\\foo") &&
			 expect_render(root_only, "\\\\server\\share\\") &&
			 expect_render(root_only_null, "\\\\server\\share\\");
	test_filesystem_seam_set_current_root_failure(true);
	passed = passed &&
			 expect_render_error(rooted_one, sizeof("Z"), // tiny buffer
								 ERROR_CODE_PATH_INVALID) &&
			 expect_render_error(rooted, 4, ERROR_CODE_PATH_INVALID);
	test_filesystem_seam_reset_hooks();
	print_test_result("core Windows rootless render hooks", passed);
}

static void test_core_hand_built_root_rejection(void)
{
	int passed = 1;
	const char *comps[] = { "a", "b" };
	Path bad_relative = { comps, 2, false, 2, "C:" };
	Path bad_empty = { comps, 2, true, 2, "" };
	Path bad_trailing_slash = { comps, 2, true, 2, "C:/" };
	Path bad_trailing_back = { comps, 2, true, 2, "C:\\" };
	Path bad_paths[] = { bad_relative, bad_empty, bad_trailing_slash,
						 bad_trailing_back };
	for (size_t i = 0; i < sizeof(bad_paths) / sizeof(bad_paths[0]); i++) {
		passed = passed && !fun_path_is_valid(bad_paths[i]) &&
				 expect_render_error(bad_paths[i], 32, ERROR_CODE_PATH_INVALID);
	}
	print_test_result("core hand-built root invariant rejection", passed);
}

// ===================================================================
// Task 2.4 directory I/O tests
// ===================================================================

static int to_forward_slashes(const char *input, char *output,
							  size_t output_size)
{
	size_t len = (size_t)fun_string_length(input);
	if (len + 1 > output_size)
		return 0;
	for (size_t i = 0; i <= len; i++) {
		char c = input[i];
		if (c == '\\')
			c = '/';
		output[i] = c;
	}
	return 1;
}

static int rooted_from_absolute(const char *absolute, const char *root,
								char *out, size_t out_size)
{
	if (absolute == NULL || root == NULL)
		return 0;
	size_t root_len = (size_t)fun_string_length(root);
	size_t abs_len = (size_t)fun_string_length(absolute);
	if (abs_len <= root_len)
		return 0;
	char prefix[1024];
	if (fun_error_is_error(
			fun_string_substring(absolute, 0, root_len, prefix, sizeof(prefix))
				.error) ||
		fun_string_compare(prefix, root) != 0)
		return 0;
	return fun_error_is_ok(fun_string_substring(absolute, root_len,
												abs_len - root_len, out,
												out_size)
							   .error);
}

static void test_unc_directory_io(void)
{
	const char *name = "UNC directory parent create/list/remove";
	if (!test_filesystem_seam_windows_grammar())
		return;
	if (!test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_UNC)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char parent[1024] = { 0 };
	char leaf[1024] = { 0 };
	char file[1024] = { 0 };
	char nonempty[1024] = { 0 };
	char nonfile[1024] = { 0 };
	char root_expected[128] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path base_path;
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;

	if (!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_UNC, "", base,
										   sizeof(base)) ||
		!test_filesystem_seam_append(base, "parent", parent, sizeof(parent)) ||
		!test_filesystem_seam_append(parent, "leaf", leaf, sizeof(leaf)) ||
		!test_filesystem_seam_append(leaf, "data.txt", file, sizeof(file)) ||
		!test_filesystem_seam_expected_root(TEST_FS_FIXTURE_UNC, root_expected,
											sizeof(root_expected)))
		passed = 0;

	if (passed && (!make_path_text(base, scratch, sizeof(scratch), slots, 64,
								   &base_path) ||
				   base_path.root == NULL ||
				   fun_string_compare(base_path.root, root_expected) != 0))
		passed = 0;

	if (passed && create_dir_text(leaf).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && (!dir_exists_text(parent) || !dir_exists_text(leaf) ||
				   !test_filesystem_seam_native_exists(leaf)))
		passed = 0;

	if (passed && !test_filesystem_write_fixture(file, "x", 1))
		passed = 0;
	if (passed) {
		ErrorResult list_result = list_dir_text(leaf, (Memory)(void *)buffer);
		if (list_result.code != ERROR_CODE_NO_ERROR ||
			fun_string_index_of((const char *)(void *)buffer, "data.txt", 0) <
				0)
			passed = 0;
	}

	if (passed) {
		if (!test_filesystem_seam_append(base, "nonempty", nonempty,
										 sizeof(nonempty)) ||
			!test_filesystem_seam_append(nonempty, "keep.txt", nonfile,
										 sizeof(nonfile)))
			passed = 0;
	}
	if (passed && create_dir_text(nonempty).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !test_filesystem_write_fixture(nonfile, "k", 1))
		passed = 0;
	if (passed) {
		ErrorResult nonempty_result = remove_dir_text(nonempty);
		if (nonempty_result.code != ERROR_CODE_DIRECTORY_NOT_EMPTY ||
			!test_filesystem_seam_native_exists(nonempty) ||
			!test_filesystem_seam_native_exists(nonfile))
			passed = 0;
	}

	test_filesystem_remove_fixture(file);
	test_filesystem_remove_fixture(nonfile);
	cleanup_dir_text(leaf);
	cleanup_dir_text(parent);
	cleanup_dir_text(nonempty);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf)))
		passed = 0;
	char share_root[128];
	if (passed &&
		test_filesystem_seam_root_with_separator(
			TEST_FS_FIXTURE_UNC_ROOT, share_root, sizeof(share_root)) &&
		!test_filesystem_seam_native_exists(share_root))
		passed = 0;
	if (passed && (test_filesystem_seam_native_exists("localhost") ||
				   test_filesystem_seam_native_exists("server") ||
				   test_filesystem_seam_native_exists("share")))
		passed = 0;

	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

static void test_forward_slash_unc_directory_io(void)
{
	const char *name = "forward-slash UNC create/list/remove";
	if (!test_filesystem_seam_windows_grammar())
		return;
	if (!test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_UNC)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char file[1024] = { 0 };
	char forward_base[1024] = { 0 };
	char forward_leaf[1024] = { 0 };
	char canonical[1024] = { 0 };
	char root_expected[128] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path path;
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;

	if (!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_UNC, "", base,
										   sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
		!test_filesystem_seam_append(leaf, "data.txt", file, sizeof(file)) ||
		!test_filesystem_seam_expected_root(TEST_FS_FIXTURE_UNC, root_expected,
											sizeof(root_expected)) ||
		!to_forward_slashes(base, forward_base, sizeof(forward_base)) ||
		!to_forward_slashes(leaf, forward_leaf, sizeof(forward_leaf)))
		passed = 0;

	if (passed && (!make_path_text(forward_leaf, scratch, sizeof(scratch),
								   slots, 64, &path) ||
				   path.root == NULL ||
				   fun_string_compare(path.root, root_expected) != 0 ||
				   !render_equals(path, leaf)))
		passed = 0;

	if (passed && create_dir_text(forward_leaf).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !test_filesystem_seam_native_exists(leaf))
		passed = 0;
	if (passed && !test_filesystem_write_fixture(file, "d", 1))
		passed = 0;
	if (passed) {
		ErrorResult list_result =
			list_dir_text(forward_leaf, (Memory)(void *)buffer);
		if (list_result.code != ERROR_CODE_NO_ERROR ||
			fun_string_index_of((const char *)(void *)buffer, "data.txt", 0) <
				0)
			passed = 0;
	}
	test_filesystem_remove_fixture(file);
	if (passed && (remove_dir_text(forward_leaf).code != ERROR_CODE_NO_ERROR ||
				   remove_dir_text(forward_base).code != ERROR_CODE_NO_ERROR))
		passed = 0;
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf)))
		passed = 0;
	// Canonical rendered path was used for the target check.
	(void)canonical;
	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

static void test_extended_or_device_directory_io(TestFilesystemFixtureKind kind,
												 const char *name)
{
	if (!test_filesystem_seam_windows_grammar())
		return;
	if (!test_filesystem_seam_fixture_available(kind)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char file[1024] = { 0 };
	char root_expected[128] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path leaf_path;
	Path base_path;
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;

	if (!test_filesystem_seam_fixture_path(kind, "", base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
		!test_filesystem_seam_append(leaf, "data.txt", file, sizeof(file)) ||
		!test_filesystem_seam_expected_root(kind, root_expected,
											sizeof(root_expected)))
		passed = 0;
	if (passed && (!make_path_text(leaf, scratch, sizeof(scratch), slots, 64,
								   &leaf_path) ||
				   leaf_path.root == NULL ||
				   fun_string_compare(leaf_path.root, root_expected) != 0))
		passed = 0;
	if (passed && create_dir_text(leaf).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !test_filesystem_seam_native_exists(leaf))
		passed = 0;
	if (passed && !test_filesystem_write_fixture(file, "d", 1))
		passed = 0;
	if (passed) {
		ErrorResult list_result = list_dir_text(leaf, (Memory)(void *)buffer);
		if (list_result.code != ERROR_CODE_NO_ERROR ||
			fun_string_index_of((const char *)(void *)buffer, "data.txt", 0) <
				0)
			passed = 0;
	}
	test_filesystem_remove_fixture(file);
	if (passed && (remove_dir_text(leaf).code != ERROR_CODE_NO_ERROR ||
				   remove_dir_text(base).code != ERROR_CODE_NO_ERROR))
		passed = 0;
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf)))
		passed = 0;

	// The unique directory name must not have been created relative to cwd.
	if (passed) {
		char base_scratch[1024];
		if (!make_path_text(base, base_scratch, sizeof(base_scratch), slots, 64,
							&base_path) ||
			base_path.count == 0) {
			passed = 0;
		} else {
			const char *relative_name =
				base_path.components[base_path.count - 1];
			if (test_filesystem_seam_native_exists(relative_name))
				passed = 0;
		}
	}
	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

static void test_root_only_directory_targets(void)
{
	if (test_filesystem_seam_windows_grammar()) {
		int all_ok = 1;
		int tested = 0;
		TestFilesystemFixtureKind kinds[] = { TEST_FS_FIXTURE_DRIVE_ROOT,
											  TEST_FS_FIXTURE_UNC_ROOT,
											  TEST_FS_FIXTURE_EXTENDED,
											  TEST_FS_FIXTURE_DEVICE,
											  TEST_FS_FIXTURE_EXTENDED_UNC };
		for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
			if (!test_filesystem_seam_root_available(kinds[i])) {
				print_skip_result(
					"root-only Windows directory target (root unavailable)");
				continue;
			}
			tested++;
			char root[1024];
			char with_sep[1024];
			if (!test_filesystem_seam_expected_root(kinds[i], root,
													sizeof(root)) ||
				!test_filesystem_seam_root_with_separator(kinds[i], with_sep,
														  sizeof(with_sep))) {
				all_ok = 0;
				continue;
			}
			const char *slots[4];
			Path root_only = { slots, 0, true, 4, root };
			ErrorResult created = fun_filesystem_create_directory(root_only);
			if (created.code != ERROR_CODE_NO_ERROR ||
				!test_filesystem_seam_native_exists(with_sep))
				all_ok = 0;
		}
		if (tested == 0)
			print_skip_result("root-only Windows directory targets");
		else
			print_test_result("root-only Windows directory targets", all_ok);

		if (test_filesystem_seam_root_available(TEST_FS_FIXTURE_DRIVE_ROOT)) {
			char b1[] = "\\";
			char b2[] = "/";
			const char *slots1[4];
			const char *slots2[4];
			Path p1 = { slots1, 0, false, 4, NULL };
			Path p2 = { slots2, 0, false, 4, NULL };
			ErrorResult r1 = fun_path_from_string(b1, &p1);
			ErrorResult r2 = fun_path_from_string(b2, &p2);
			int ok = r1.code == ERROR_CODE_NO_ERROR &&
					 r2.code == ERROR_CODE_NO_ERROR && fun_path_is_valid(p1) &&
					 fun_filesystem_create_directory(p1).code ==
						 ERROR_CODE_NO_ERROR &&
					 fun_filesystem_create_directory(p2).code ==
						 ERROR_CODE_NO_ERROR &&
					 dir_exists_text("\\") && dir_exists_text("/");
			print_test_result("root-only Windows rootless directory targets",
							  ok);
		} else {
			print_skip_result("root-only Windows rootless directory targets");
		}
	} else {
		const char *slots[4];
		char scratch[] = "/";
		Path root_only = { slots, 0, false, 4, NULL };
		ErrorResult result = fun_path_from_string(scratch, &root_only);
		int ok = result.code == ERROR_CODE_NO_ERROR &&
				 fun_filesystem_create_directory(root_only).code ==
					 ERROR_CODE_NO_ERROR &&
				 dir_exists_text("/");
		print_test_result("root-only POSIX directory target", ok);
	}
}

static void test_rooted_directory_io(void)
{
	const char *drive_name = "rooted directory I/O under drive cwd";
	const char *unc_name = "rooted directory I/O under UNC cwd";
	if (!test_filesystem_seam_windows_grammar() ||
		!test_filesystem_seam_cwd_supported()) {
		return;
	}
	if (!test_filesystem_seam_root_available(TEST_FS_FIXTURE_DRIVE_ROOT)) {
		print_skip_result(drive_name);
	} else {
		int passed = 1;
		char saved_cwd[1024];
		int cwd_changed = 0;
		char root_expected[128] = { 0 };
		char base[1024] = { 0 };
		char leaf[1024] = { 0 };
		char rooted_dir[1024] = { 0 };
		char rooted_leaf[1024] = { 0 };
		char drive_root[1024] = { 0 };
		char scratch[1024];
		const char *slots[64];
		Path path;
		Memory buffer = NULL;
		MemoryResult alloc = fun_memory_allocate(4096);
		if (fun_error_is_error(alloc.error)) {
			print_test_result(drive_name, 0);
			return;
		}
		buffer = alloc.value;
		if (!test_filesystem_seam_get_cwd(saved_cwd, sizeof(saved_cwd)) ||
			!test_filesystem_seam_expected_root(TEST_FS_FIXTURE_DRIVE_ROOT,
												root_expected,
												sizeof(root_expected)) ||
			!test_filesystem_seam_root_with_separator(
				TEST_FS_FIXTURE_DRIVE_ROOT, drive_root, sizeof(drive_root)) ||
			!test_filesystem_seam_root_fixture_path(TEST_FS_FIXTURE_DRIVE_ROOT,
													"", base, sizeof(base)) ||
			!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
			!rooted_from_absolute(base, root_expected, rooted_dir,
								  sizeof(rooted_dir)) ||
			!rooted_from_absolute(leaf, root_expected, rooted_leaf,
								  sizeof(rooted_leaf)))
			passed = 0;
		if (passed) {
			if (!test_filesystem_seam_set_cwd(drive_root))
				passed = 0;
			else
				cwd_changed = 1;
		}
		if (passed && create_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR)
			passed = 0;
		if (passed && (!test_filesystem_seam_native_exists(base) ||
					   !test_filesystem_seam_native_exists(leaf)))
			passed = 0;
		if (passed) {
			if (!make_path_text(rooted_leaf, scratch, sizeof(scratch), slots,
								64, &path) ||
				path.root != NULL || !path.is_absolute ||
				!render_equals(path, leaf))
				passed = 0;
		}
		if (passed) {
			ErrorResult list_result =
				list_dir_text(rooted_dir, (Memory)(void *)buffer);
			if (list_result.code != ERROR_CODE_NO_ERROR ||
				fun_string_index_of((const char *)(void *)buffer, "leaf", 0) <
					0)
				passed = 0;
		}
		if (passed &&
			(remove_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR ||
			 remove_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR))
			passed = 0;
		if (cwd_changed) {
			if (!test_filesystem_seam_restore_cwd(saved_cwd))
				passed = 0;
			cwd_changed = 0;
		}
		cleanup_dir_text(leaf);
		cleanup_dir_text(base);
		if (passed && (test_filesystem_seam_native_exists(base) ||
					   test_filesystem_seam_native_exists(leaf)))
			passed = 0;
		fun_memory_free(&buffer);
		print_test_result(drive_name, passed);
	}

	if (!test_filesystem_seam_root_available(TEST_FS_FIXTURE_UNC_ROOT) ||
		!test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_UNC)) {
		print_skip_result(unc_name);
		return;
	}
	int passed = 1;
	char saved_cwd[1024];
	int cwd_changed = 0;
	char root_expected[128] = { 0 };
	char temp_cwd[1024] = { 0 };
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char rooted_dir[1024] = { 0 };
	char rooted_leaf[1024] = { 0 };
	char wrong_path[1024] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path path;
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(unc_name, 0);
		return;
	}
	buffer = alloc.value;
	if (!test_filesystem_seam_get_cwd(saved_cwd, sizeof(saved_cwd)) ||
		!test_filesystem_seam_expected_root(
			TEST_FS_FIXTURE_UNC_ROOT, root_expected, sizeof(root_expected)) ||
		!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_UNC, "", temp_cwd,
										   sizeof(temp_cwd)) ||
		!test_filesystem_seam_root_fixture_path(TEST_FS_FIXTURE_UNC_ROOT, "",
												base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
		!rooted_from_absolute(base, root_expected, rooted_dir,
							  sizeof(rooted_dir)) ||
		!rooted_from_absolute(leaf, root_expected, rooted_leaf,
							  sizeof(rooted_leaf)) ||
		!test_filesystem_seam_append(temp_cwd, rooted_leaf + 1, wrong_path,
									 sizeof(wrong_path)))
		passed = 0;
	if (passed && create_dir_text(temp_cwd).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed) {
		if (!test_filesystem_seam_set_cwd(temp_cwd))
			passed = 0;
		else
			cwd_changed = 1;
	}
	if (passed && create_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && (!test_filesystem_seam_native_exists(base) ||
				   !test_filesystem_seam_native_exists(leaf) ||
				   test_filesystem_seam_native_exists(wrong_path)))
		passed = 0;
	if (passed) {
		if (!make_path_text(rooted_leaf, scratch, sizeof(scratch), slots, 64,
							&path) ||
			path.root != NULL || !path.is_absolute ||
			!render_equals(path, leaf))
			passed = 0;
	}
	if (passed) {
		ErrorResult list_result =
			list_dir_text(rooted_dir, (Memory)(void *)buffer);
		if (list_result.code != ERROR_CODE_NO_ERROR ||
			fun_string_index_of((const char *)(void *)buffer, "leaf", 0) < 0)
			passed = 0;
	}
	if (passed && (remove_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR ||
				   remove_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR))
		passed = 0;
	if (cwd_changed) {
		if (!test_filesystem_seam_restore_cwd(saved_cwd))
			passed = 0;
		cwd_changed = 0;
	}
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	cleanup_dir_text(temp_cwd);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf) ||
				   test_filesystem_seam_native_exists(temp_cwd)))
		passed = 0;
	fun_memory_free(&buffer);
	print_test_result(unc_name, passed);
}

static void test_forced_current_root_failure_directory(void)
{
	const char *name = "forced current-root failure rejects directory I/O";
	if (!test_filesystem_seam_windows_grammar() ||
		!test_filesystem_seam_hooks_supported())
		return;
	int passed = 1;
	char root_expected[128] = { 0 };
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char rooted_dir[1024] = { 0 };
	char rooted_leaf[1024] = { 0 };
	char relative_guess[1024] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path p_dir;
	Path p_leaf;
	char leaf_scratch[1024];
	const char *leaf_slots[64];
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;
	if (!test_filesystem_seam_expected_root(
			TEST_FS_FIXTURE_DRIVE_ROOT, root_expected, sizeof(root_expected)) ||
		!test_filesystem_seam_root_fixture_path(TEST_FS_FIXTURE_DRIVE_ROOT, "",
												base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
		!rooted_from_absolute(base, root_expected, rooted_dir,
							  sizeof(rooted_dir)) ||
		!rooted_from_absolute(leaf, root_expected, rooted_leaf,
							  sizeof(rooted_leaf)) ||
		!make_path_text(rooted_dir, scratch, sizeof(scratch), slots, 64,
						&p_dir))
		passed = 0;
	if (passed) {
		if (!make_path_text(rooted_leaf, leaf_scratch, sizeof(leaf_scratch),
							leaf_slots, 64, &p_leaf))
			passed = 0;
	}
	if (passed) {
		// Relative component guess for cleanup/negative checks.
		size_t dir_len = (size_t)fun_string_length(rooted_dir);
		if (fun_error_is_error(fun_string_substring(rooted_dir + 1, 0,
													dir_len - 1, relative_guess,
													sizeof(relative_guess))
								   .error))
			passed = 0;
	}
	if (passed) {
		test_filesystem_seam_set_current_root_failure(true);
		ErrorResult c1 = fun_filesystem_create_directory(p_dir);
		ErrorResult c2 = fun_filesystem_create_directory(p_leaf);
		ErrorResult r1 = fun_filesystem_remove_directory(p_dir);
		ErrorResult l1 =
			fun_filesystem_list_directory(p_dir, (Memory)(void *)buffer);
		test_filesystem_seam_reset_hooks();
		if (c1.code != ERROR_CODE_PATH_INVALID ||
			c2.code != ERROR_CODE_PATH_INVALID ||
			r1.code != ERROR_CODE_PATH_INVALID ||
			l1.code != ERROR_CODE_PATH_INVALID)
			passed = 0;
	}
	test_filesystem_seam_reset_hooks();
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf) ||
				   test_filesystem_seam_native_exists(rooted_dir + 1) ||
				   test_filesystem_seam_native_exists(rooted_leaf + 1)))
		passed = 0;
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	(void)test_filesystem_seam_native_remove_dir(rooted_dir + 1);
	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

static void test_directory_validation_and_errors(void)
{
	const char *name = "directory operations reject invalid path shapes";
	int passed = 1;
	const char *comps[] = { "fun_fs_invalid_should_not_exist" };
	const char *two_comps[] = { "a", "b" };
	const char *slots[8];
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;

	Path bad_roots[3];
	bad_roots[0] = (Path){ comps, 1, false, 1, "C:" };
	bad_roots[1] = (Path){ comps, 1, true, 1, "" };
	bad_roots[2] = (Path){ comps, 1, true, 1, "C:/" };
	for (size_t i = 0; i < 3; i++) {
		ErrorResult cr = fun_filesystem_create_directory(bad_roots[i]);
		ErrorResult rr = fun_filesystem_remove_directory(bad_roots[i]);
		ErrorResult lr =
			fun_filesystem_list_directory(bad_roots[i], (Memory)(void *)buffer);
		if (cr.code != ERROR_CODE_PATH_INVALID ||
			rr.code != ERROR_CODE_PATH_INVALID ||
			lr.code != ERROR_CODE_PATH_INVALID)
			passed = 0;
	}
	if (test_filesystem_seam_native_exists(comps[0])) {
		test_filesystem_seam_native_remove_dir(comps[0]);
		passed = 0;
	}

	Path null_components = { NULL, 0, false, 0, NULL };
	Path null_combined_root = { NULL, 0, true, 4, "C:/" };
	Path null_combined_cap = { NULL, 5, false, 2, NULL };
	Path null_paths[3] = { null_components, null_combined_root,
						   null_combined_cap };
	for (size_t i = 0; i < 3; i++) {
		if (fun_filesystem_create_directory(null_paths[i]).code !=
				ERROR_CODE_NULL_POINTER ||
			fun_filesystem_remove_directory(null_paths[i]).code !=
				ERROR_CODE_NULL_POINTER ||
			fun_filesystem_list_directory(null_paths[i], (Memory)(void *)buffer)
					.code != ERROR_CODE_NULL_POINTER)
			passed = 0;
	}

	Path relative_empty = { slots, 0, false, 8, NULL };
	if (fun_filesystem_create_directory(relative_empty).code !=
			ERROR_CODE_PATH_INVALID ||
		fun_filesystem_remove_directory(relative_empty).code !=
			ERROR_CODE_PATH_INVALID ||
		fun_filesystem_list_directory(relative_empty, (Memory)(void *)buffer)
				.code != ERROR_CODE_PATH_INVALID)
		passed = 0;

	Path over_capacity = { two_comps, 2, false, 1, NULL };
	uint64_t size = 0;
	if (fun_filesystem_list_directory(over_capacity, (Memory)(void *)buffer)
				.code != ERROR_CODE_PATH_INVALID ||
		fun_file_exists(over_capacity).error.code != ERROR_CODE_PATH_INVALID ||
		fun_directory_exists(over_capacity).error.code !=
			ERROR_CODE_PATH_INVALID ||
		fun_path_exists(over_capacity).error.code != ERROR_CODE_PATH_INVALID ||
		fun_file_size(over_capacity, &size).error.code !=
			ERROR_CODE_PATH_INVALID)
		passed = 0;

	Path invalid_root = { comps, 1, false, 1, "C:" };
	if (fun_file_exists(invalid_root).error.code != ERROR_CODE_PATH_INVALID ||
		fun_directory_exists(invalid_root).error.code !=
			ERROR_CODE_PATH_INVALID ||
		fun_path_exists(invalid_root).error.code != ERROR_CODE_PATH_INVALID ||
		fun_file_size(invalid_root, &size).error.code !=
			ERROR_CODE_PATH_INVALID)
		passed = 0;

	if (fun_filesystem_list_directory(over_capacity, NULL).code !=
			ERROR_CODE_NULL_POINTER ||
		fun_filesystem_list_directory(invalid_root, NULL).code !=
			ERROR_CODE_NULL_POINTER ||
		fun_filesystem_list_directory(relative_empty, NULL).code !=
			ERROR_CODE_NULL_POINTER)
		passed = 0;

	const char *null_entry_slots[4] = { NULL, NULL, NULL, NULL };
	Path null_component_path = { null_entry_slots, 1, false, 4, NULL };
	if (fun_path_is_valid(null_component_path) ||
		fun_filesystem_create_directory(null_component_path).code !=
			ERROR_CODE_PATH_INVALID ||
		fun_filesystem_remove_directory(null_component_path).code !=
			ERROR_CODE_PATH_INVALID ||
		fun_filesystem_list_directory(null_component_path,
									  (Memory)(void *)buffer)
				.code != ERROR_CODE_PATH_INVALID ||
		fun_filesystem_list_directory(null_component_path, NULL).code !=
			ERROR_CODE_NULL_POINTER)
		passed = 0;

	TestFilesystemFixtureKind explicit_kind =
		test_filesystem_seam_windows_grammar() ?
			TEST_FS_FIXTURE_EXTENDED :
			TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH;
	if (!test_filesystem_seam_fixture_available(explicit_kind)) {
		print_skip_result("explicit-root all-NULL directory/walk rejection");
	} else {
		char base[1024] = { 0 };
		char victim[1024] = { 0 };
		int explicit_ok = test_filesystem_seam_fixture_path(
							  explicit_kind, "", base, sizeof(base)) &&
						  test_filesystem_seam_append(base, "victim", victim,
													  sizeof(victim)) &&
						  create_dir_text(victim).code == ERROR_CODE_NO_ERROR;
		if (explicit_ok) {
			Path explicit_null = { null_entry_slots, 1, true, 4, victim };
			char list_buf[128];
			for (size_t i = 0; i < sizeof(list_buf); i++)
				list_buf[i] = 'X';
			uint64_t explicit_size = 12345;
			explicit_ok =
				fun_filesystem_create_directory(explicit_null).code ==
					ERROR_CODE_PATH_INVALID &&
				fun_filesystem_list_directory(explicit_null,
											  (Memory)(void *)list_buf)
						.code == ERROR_CODE_PATH_INVALID &&
				list_buf[0] == 'X' &&
				fun_filesystem_list_directory(explicit_null, NULL).code ==
					ERROR_CODE_NULL_POINTER &&
				fun_file_exists(explicit_null).error.code ==
					ERROR_CODE_PATH_INVALID &&
				!fun_file_exists(explicit_null).value &&
				fun_directory_exists(explicit_null).error.code ==
					ERROR_CODE_PATH_INVALID &&
				!fun_directory_exists(explicit_null).value &&
				fun_path_exists(explicit_null).error.code ==
					ERROR_CODE_PATH_INVALID &&
				!fun_path_exists(explicit_null).value &&
				fun_file_size(explicit_null, &explicit_size).error.code ==
					ERROR_CODE_PATH_INVALID &&
				explicit_size == 12345 &&
				fun_file_size(explicit_null, NULL).error.code ==
					ERROR_CODE_NULL_POINTER &&
				fun_filesystem_remove_directory(explicit_null).code ==
					ERROR_CODE_PATH_INVALID &&
				test_filesystem_seam_native_exists(victim);
			FunWalkState explicit_state;
			if (fun_filesystem_walk_init(&explicit_state, g_walk_work_mem,
										 explicit_null)
					.code != ERROR_CODE_PATH_INVALID)
				explicit_ok = 0;
			fun_filesystem_walk_close(&explicit_state);
			if (!test_filesystem_seam_native_exists(victim))
				explicit_ok = 0;
		}
		passed = passed && explicit_ok;
		cleanup_dir_text(victim);
		cleanup_dir_text(base);
	}

	// 512-byte renderer buffer overflow for existence/size APIs.
	static char short_segs[20][40];
	static const char *short_comps[20];
	for (int i = 0; i < 20; i++) {
		for (int j = 0; j < 30; j++)
			short_segs[i][j] = (char)('a' + (i % 26));
		short_segs[i][30] = '\0';
		short_comps[i] = short_segs[i];
	}
	Path too_long_512 = { short_comps, 20, false, 20, NULL };
	if (fun_file_exists(too_long_512).error.code !=
			ERROR_CODE_BUFFER_TOO_SMALL ||
		fun_directory_exists(too_long_512).error.code !=
			ERROR_CODE_BUFFER_TOO_SMALL ||
		fun_path_exists(too_long_512).error.code !=
			ERROR_CODE_BUFFER_TOO_SMALL ||
		fun_file_size(too_long_512, &size).error.code !=
			ERROR_CODE_BUFFER_TOO_SMALL)
		passed = 0;

	// 4096-byte native renderer buffer overflow for directory operations.
	static char long_segs[140][40];
	static const char *long_comps[140];
	for (int i = 0; i < 140; i++) {
		for (int j = 0; j < 30; j++)
			long_segs[i][j] = (char)('a' + (i % 26));
		long_segs[i][30] = '\0';
		long_comps[i] = long_segs[i];
	}
	Path too_long_4096 = { long_comps, 140, false, 160, NULL };
	if (fun_filesystem_create_directory(too_long_4096).code !=
			ERROR_CODE_PATH_TOO_LONG ||
		fun_filesystem_remove_directory(too_long_4096).code !=
			ERROR_CODE_PATH_TOO_LONG ||
		fun_filesystem_list_directory(too_long_4096, (Memory)(void *)buffer)
				.code != ERROR_CODE_PATH_TOO_LONG)
		passed = 0;
	if (test_filesystem_seam_native_exists(comps[0]))
		passed = 0;
	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

static void test_posix_double_slash_directory_io(void)
{
	const char *name = "POSIX // fixture create/list/remove";
	if (test_filesystem_seam_windows_grammar())
		return;
	if (!test_filesystem_seam_fixture_available(
			TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char single_base[1024] = { 0 };
	char single_leaf[1024] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path path;
	Memory buffer = NULL;
	MemoryResult alloc = fun_memory_allocate(4096);
	if (fun_error_is_error(alloc.error)) {
		print_test_result(name, 0);
		return;
	}
	buffer = alloc.value;

	if (!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH,
										   "", base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)))
		passed = 0;
	if (passed) {
		if (!make_path_text(leaf, scratch, sizeof(scratch), slots, 64, &path) ||
			path.root != NULL || !path.is_absolute)
			passed = 0;
	}
	// Build expected single-slash paths via library rendering.
	if (passed) {
		char leaf_scratch[1024];
		const char *leaf_slots[64];
		Path leaf_path;
		if (!make_path_text(leaf, leaf_scratch, sizeof(leaf_scratch),
							leaf_slots, 64, &leaf_path) ||
			fun_error_is_error(fun_path_to_string(leaf_path, single_leaf,
												  sizeof(single_leaf))))
			passed = 0;
		char base_scratch[1024];
		const char *base_slots[64];
		Path base_path;
		if (!make_path_text(base, base_scratch, sizeof(base_scratch),
							base_slots, 64, &base_path) ||
			fun_error_is_error(fun_path_to_string(base_path, single_base,
												  sizeof(single_base))))
			passed = 0;
	}
	if (passed && (create_dir_text(leaf).code != ERROR_CODE_NO_ERROR ||
				   !test_filesystem_seam_native_exists(single_leaf)))
		passed = 0;
	if (passed) {
		ErrorResult list_result = list_dir_text(base, (Memory)(void *)buffer);
		if (list_result.code != ERROR_CODE_NO_ERROR ||
			fun_string_index_of((const char *)(void *)buffer, "leaf", 0) < 0)
			passed = 0;
	}
	if (passed && (remove_dir_text(leaf).code != ERROR_CODE_NO_ERROR ||
				   remove_dir_text(base).code != ERROR_CODE_NO_ERROR))
		passed = 0;
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(single_base) ||
				   test_filesystem_seam_native_exists(single_leaf)))
		passed = 0;
	fun_memory_free(&buffer);
	print_test_result(name, passed);
}

// ===================================================================
// Task 3.2 walk root preservation tests
// ===================================================================

static int pointer_in_walk_mem(const void *pointer)
{
	uintptr_t addr = (uintptr_t)pointer;
	uintptr_t base = (uintptr_t)g_walk_work_mem;
	return addr >= base && addr < base + sizeof(g_walk_work_mem);
}

static int walk_first_entry_matches(Path root, const char *expected_root,
									const char *expected_rendered,
									int expect_directory, int *had_entry)
{
	*had_entry = 0;
	FunWalkState state;
	ErrorResult init = fun_filesystem_walk_init(&state, g_walk_work_mem, root);
	if (fun_error_is_error(init)) {
		fun_filesystem_walk_close(&state);
		return 0;
	}
	FileEntry entry;
	boolResult next = fun_filesystem_walk_next(&state, &entry, false);
	int ok = 1;
	if (next.error.code != ERROR_CODE_NO_ERROR)
		ok = 0;
	if (next.value) {
		*had_entry = 1;
		char rendered[1024];
		if (!entry.path.is_absolute ||
			entry.path.capacity != FUN_WALK_MAX_COMPONENTS) {
			ok = 0;
		}
		if (entry.path.count > 0 &&
			!pointer_in_walk_mem(entry.path.components[0])) {
			ok = 0;
		}
		if (expected_root == NULL) {
			if (entry.path.root != NULL)
				ok = 0;
		} else {
			if (entry.path.root == NULL ||
				!pointer_in_walk_mem(entry.path.root) ||
				fun_string_compare(entry.path.root, expected_root) != 0)
				ok = 0;
		}
		if (fun_error_is_error(
				fun_path_to_string(entry.path, rendered, sizeof(rendered)))) {
			ok = 0;
		} else if (expected_rendered != NULL &&
				   fun_string_compare(rendered, expected_rendered) != 0) {
			ok = 0;
		} else if (expected_root != NULL) {
			size_t root_len = (size_t)fun_string_length(expected_root);
			size_t rendered_len = (size_t)fun_string_length(rendered);
			if (rendered_len <= root_len ||
				rendered[root_len] != fun_path_separator() ||
				(rendered_len > root_len + 1 &&
				 rendered[root_len + 1] == fun_path_separator()))
				ok = 0;
		}
		if (expect_directory >= 0 &&
			(entry.is_directory ? 1 : 0) != expect_directory)
			ok = 0;
	}
	fun_filesystem_walk_close(&state);
	return ok;
}

static void test_walk_fixture_entries_kind(TestFilesystemFixtureKind kind,
										   const char *name)
{
	if (!test_filesystem_seam_windows_grammar())
		return;
	bool available = kind == TEST_FS_FIXTURE_DRIVE_ROOT ?
						 test_filesystem_seam_root_available(kind) :
						 test_filesystem_seam_fixture_available(kind);
	if (!available) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char file[1024] = { 0 };
	char root_expected[128] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path base_path;
	if (!test_filesystem_seam_fixture_path(kind, "", base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf.txt", file, sizeof(file)) ||
		!test_filesystem_seam_expected_root(kind, root_expected,
											sizeof(root_expected)))
		passed = 0;
	if (passed && create_dir_text(base).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !test_filesystem_write_fixture(file, "x", 1))
		passed = 0;
	if (passed &&
		!make_path_text(base, scratch, sizeof(scratch), slots, 64, &base_path))
		passed = 0;
	if (passed) {
		int had_entry = 0;
		if (!walk_first_entry_matches(base_path, root_expected, file, false,
									  &had_entry) ||
			!had_entry)
			passed = 0;
	}
	test_filesystem_remove_fixture(file);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(file)))
		passed = 0;
	print_test_result(name, passed);
}

static void test_walk_rooted_cwd(void)
{
	const char *drive_name = "walk rooted root under drive cwd";
	const char *unc_name = "walk rooted root under UNC cwd";
	if (!test_filesystem_seam_windows_grammar() ||
		!test_filesystem_seam_cwd_supported())
		return;

	if (!test_filesystem_seam_root_available(TEST_FS_FIXTURE_DRIVE_ROOT)) {
		print_skip_result(drive_name);
	} else {
		int passed = 1;
		char saved_cwd[1024];
		int cwd_changed = 0;
		char root_expected[128] = { 0 };
		char base[1024] = { 0 };
		char leaf[1024] = { 0 };
		char rooted_dir[1024] = { 0 };
		char rooted_leaf[1024] = { 0 };
		char drive_root[1024] = { 0 };
		char scratch[1024];
		const char *slots[64];
		Path rooted_path;
		if (!test_filesystem_seam_get_cwd(saved_cwd, sizeof(saved_cwd)) ||
			!test_filesystem_seam_expected_root(TEST_FS_FIXTURE_DRIVE_ROOT,
												root_expected,
												sizeof(root_expected)) ||
			!test_filesystem_seam_root_with_separator(
				TEST_FS_FIXTURE_DRIVE_ROOT, drive_root, sizeof(drive_root)) ||
			!test_filesystem_seam_root_fixture_path(TEST_FS_FIXTURE_DRIVE_ROOT,
													"", base, sizeof(base)) ||
			!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
			!rooted_from_absolute(base, root_expected, rooted_dir,
								  sizeof(rooted_dir)) ||
			!rooted_from_absolute(leaf, root_expected, rooted_leaf,
								  sizeof(rooted_leaf)))
			passed = 0;
		if (passed) {
			if (!test_filesystem_seam_set_cwd(drive_root))
				passed = 0;
			else
				cwd_changed = 1;
		}
		if (passed && create_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR)
			passed = 0;
		if (passed && create_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR)
			passed = 0;
		if (passed && !make_path_text(rooted_dir, scratch, sizeof(scratch),
									  slots, 64, &rooted_path))
			passed = 0;
		if (passed) {
			int had_entry = 0;
			if (!walk_first_entry_matches(rooted_path, root_expected, leaf,
										  true, &had_entry) ||
				!had_entry)
				passed = 0;
		}
		if (passed &&
			(remove_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR ||
			 remove_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR))
			passed = 0;
		if (cwd_changed) {
			if (!test_filesystem_seam_restore_cwd(saved_cwd))
				passed = 0;
			cwd_changed = 0;
		}
		cleanup_dir_text(leaf);
		cleanup_dir_text(base);
		if (passed && (test_filesystem_seam_native_exists(base) ||
					   test_filesystem_seam_native_exists(leaf)))
			passed = 0;
		print_test_result(drive_name, passed);
	}

	if (!test_filesystem_seam_root_available(TEST_FS_FIXTURE_UNC_ROOT) ||
		!test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_UNC)) {
		print_skip_result(unc_name);
		return;
	}
	int passed = 1;
	char saved_cwd[1024];
	int cwd_changed = 0;
	char root_expected[128] = { 0 };
	char temp_cwd[1024] = { 0 };
	char base[1024] = { 0 };
	char leaf[1024] = { 0 };
	char rooted_dir[1024] = { 0 };
	char rooted_leaf[1024] = { 0 };
	char wrong_path[1024] = { 0 };
	char scratch[1024];
	const char *slots[64];
	Path rooted_path;
	if (!test_filesystem_seam_get_cwd(saved_cwd, sizeof(saved_cwd)) ||
		!test_filesystem_seam_expected_root(
			TEST_FS_FIXTURE_UNC_ROOT, root_expected, sizeof(root_expected)) ||
		!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_UNC, "", temp_cwd,
										   sizeof(temp_cwd)) ||
		!test_filesystem_seam_root_fixture_path(TEST_FS_FIXTURE_UNC_ROOT, "",
												base, sizeof(base)) ||
		!test_filesystem_seam_append(base, "leaf", leaf, sizeof(leaf)) ||
		!rooted_from_absolute(base, root_expected, rooted_dir,
							  sizeof(rooted_dir)) ||
		!rooted_from_absolute(leaf, root_expected, rooted_leaf,
							  sizeof(rooted_leaf)) ||
		!test_filesystem_seam_append(temp_cwd, rooted_leaf + 1, wrong_path,
									 sizeof(wrong_path)))
		passed = 0;
	if (passed && create_dir_text(temp_cwd).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed) {
		if (!test_filesystem_seam_set_cwd(temp_cwd))
			passed = 0;
		else
			cwd_changed = 1;
	}
	if (passed && create_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && create_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !make_path_text(rooted_dir, scratch, sizeof(scratch), slots,
								  64, &rooted_path))
		passed = 0;
	if (passed) {
		int had_entry = 0;
		if (!walk_first_entry_matches(rooted_path, root_expected, leaf, true,
									  &had_entry) ||
			!had_entry || test_filesystem_seam_native_exists(wrong_path))
			passed = 0;
	}
	if (passed && (remove_dir_text(rooted_leaf).code != ERROR_CODE_NO_ERROR ||
				   remove_dir_text(rooted_dir).code != ERROR_CODE_NO_ERROR))
		passed = 0;
	if (cwd_changed) {
		if (!test_filesystem_seam_restore_cwd(saved_cwd))
			passed = 0;
		cwd_changed = 0;
	}
	cleanup_dir_text(leaf);
	cleanup_dir_text(base);
	cleanup_dir_text(temp_cwd);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(leaf) ||
				   test_filesystem_seam_native_exists(temp_cwd)))
		passed = 0;
	print_test_result(unc_name, passed);
}

static void walk_entry_init_sentinel(FileEntry *entry, const char **slots,
									 const char *root)
{
	entry->path.components = slots;
	entry->path.count = 7;
	entry->path.is_absolute = true;
	entry->path.capacity = 9;
	entry->path.root = root;
	entry->name = "sentinel";
	entry->is_directory = true;
	entry->depth = 42;
}

static int walk_entry_sentinel_intact(const FileEntry *entry,
									  const char **slots, const char *root)
{
	return entry->path.components == slots && entry->path.count == 7 &&
		   entry->path.is_absolute == true && entry->path.capacity == 9 &&
		   entry->path.root == root && entry->name != NULL &&
		   fun_string_compare(entry->name, "sentinel") == 0 &&
		   entry->is_directory == true && entry->depth == 42;
}

static void test_walk_child_parse_failure(void)
{
	const char *name = "walk child component overflow returns error";
	TestFilesystemFixtureKind kind = test_filesystem_seam_windows_grammar() ?
										 TEST_FS_FIXTURE_EXTENDED :
										 TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH;
	if (!test_filesystem_seam_fixture_available(kind)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char current[1024] = { 0 };
	char next[1024] = { 0 };
	char child[1024] = { 0 };
	char base_scratch[1024];
	char current_scratch[1024];
	const char *base_slots[64];
	const char *current_slots[64];
	Path base_path;
	Path current_path = { 0 };

	if (!test_filesystem_seam_fixture_path(kind, "", base, sizeof(base)) ||
		!make_path_text(base, base_scratch, sizeof(base_scratch), base_slots,
						64, &base_path)) {
		print_test_result(name, 0);
		return;
	}
	if (base_path.count >= 32) {
		print_skip_result(name);
		return;
	}
	if (!test_filesystem_seam_append(base, "n", next, sizeof(next)))
		passed = 0;
	if (passed) {
		(void)fun_string_copy(next, current, sizeof(current));
		for (size_t count = base_path.count + 1; count < 32; count++) {
			if (!test_filesystem_seam_append(current, "n", next,
											 sizeof(next))) {
				passed = 0;
				break;
			}
			(void)fun_string_copy(next, current, sizeof(current));
		}
	}
	if (passed &&
		!test_filesystem_seam_append(current, "child", child, sizeof(child)))
		passed = 0;
	if (passed && create_dir_text(child).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed &&
		!make_path_text(current, current_scratch, sizeof(current_scratch),
						current_slots, 64, &current_path))
		passed = 0;
	if (passed) {
		const char *entry_slots[2] = { CANARY, CANARY };
		const char *entry_root = "K:";
		FunWalkState state;
		ErrorResult init =
			fun_filesystem_walk_init(&state, g_walk_work_mem, current_path);
		if (fun_error_is_error(init)) {
			passed = 0;
			fun_filesystem_walk_close(&state);
		} else {
			FileEntry entry;
			walk_entry_init_sentinel(&entry, entry_slots, entry_root);
			boolResult next_result =
				fun_filesystem_walk_next(&state, &entry, false);
			if (next_result.value != false ||
				next_result.error.code != ERROR_CODE_BUFFER_TOO_SMALL ||
				!walk_entry_sentinel_intact(&entry, entry_slots, entry_root))
				passed = 0;
			boolResult after_error =
				fun_filesystem_walk_next(&state, &entry, false);
			if (after_error.value != false ||
				after_error.error.code != ERROR_CODE_NO_ERROR ||
				!walk_entry_sentinel_intact(&entry, entry_slots, entry_root))
				passed = 0;
			fun_filesystem_walk_close(&state);
			fun_filesystem_walk_close(&state);
		}
	}

	if (passed || child[0] != '\0') {
		(void)remove_dir_text(child);
		if (current[0] != '\0' && current_path.count == 32) {
			for (size_t count = current_path.count; count >= base_path.count;
				 count--) {
				Path view = current_path;
				view.count = count;
				(void)fun_filesystem_remove_directory(view);
				if (count == base_path.count)
					break;
			}
		}
	}
	cleanup_dir_text(child);
	cleanup_dir_text(base);
	if (passed &&
		(test_filesystem_seam_native_exists(base) ||
		 (child[0] != '\0' && test_filesystem_seam_native_exists(child))))
		passed = 0;
	print_test_result(name, passed);
}

static void test_walk_child_path_too_long(void)
{
	const char *name = "walk child path too long returns error";
	bool windows = test_filesystem_seam_windows_grammar();
	TestFilesystemFixtureKind kind =
		windows ? TEST_FS_FIXTURE_EXTENDED : TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH;
	if (!test_filesystem_seam_fixture_available(kind)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char base[1024] = { 0 };
	char root_text[1024] = { 0 };
	char file_text[1024] = { 0 };
	char chunk[260] = { 0 };
	char long_name[260] = { 0 };
	char base_scratch[1024];
	char root_scratch[1024];
	const char *base_slots[64];
	const char *root_slots[64];
	Path base_path = { 0 };
	Path root_path = { 0 };
	/* Windows component max 255 and legacy arch path budget < 260; POSIX
	 * dirent buffer limits readable entry names to below 256. */
	size_t target_root_len = windows ? 257 : 320;
	size_t child_name_len = windows ? 255 : 200;
	if (!test_filesystem_seam_fixture_path(kind, "", base, sizeof(base)) ||
		!make_path_text(base, base_scratch, sizeof(base_scratch), base_slots,
						64, &base_path)) {
		print_test_result(name, 0);
		return;
	}
	if (base_path.count >= 32) {
		print_skip_result(name);
		return;
	}
	if (!fun_error_is_ok(
			fun_string_copy(base, root_text, sizeof(root_text)).error))
		passed = 0;
	while (passed && fun_string_length(root_text) < target_root_len) {
		size_t current_len = (size_t)fun_string_length(root_text);
		size_t needed = target_root_len - current_len - 1;
		size_t max_chunk = 200;
		if (needed == 0) {
			passed = 0;
			break;
		}
		size_t chunk_len = needed > max_chunk ? max_chunk : needed;
		size_t after = target_root_len - (current_len + 1 + chunk_len);
		if (after == 1 && chunk_len > 1)
			chunk_len--;
		for (size_t i = 0; i < chunk_len; i++)
			chunk[i] = 'a';
		chunk[chunk_len] = '\0';
		char next[1024];
		if (!test_filesystem_seam_append(root_text, chunk, next,
										 sizeof(next))) {
			passed = 0;
			break;
		}
		(void)fun_string_copy(next, root_text, sizeof(root_text));
	}
	for (size_t i = 0; i < child_name_len; i++)
		long_name[i] = 'b';
	long_name[child_name_len] = '\0';
	if (passed && !test_filesystem_seam_append(root_text, long_name, file_text,
											   sizeof(file_text)))
		passed = 0;
	if (passed && (fun_string_length(root_text) != target_root_len ||
				   fun_string_length(root_text) >= FUN_WALK_PATH_SIZE ||
				   fun_string_length(file_text) <= FUN_WALK_PATH_SIZE))
		passed = 0;
	if (passed && create_dir_text(root_text).code != ERROR_CODE_NO_ERROR)
		passed = 0;
	if (passed && !test_filesystem_write_fixture(file_text, "x", 1))
		passed = 0;
	if (passed && !make_path_text(root_text, root_scratch, sizeof(root_scratch),
								  root_slots, 64, &root_path))
		passed = 0;
	if (passed) {
		const char *entry_slots[2] = { CANARY, CANARY };
		const char *entry_root = "K:";
		FunWalkState state;
		ErrorResult init =
			fun_filesystem_walk_init(&state, g_walk_work_mem, root_path);
		if (fun_error_is_error(init)) {
			passed = 0;
			fun_filesystem_walk_close(&state);
		} else {
			FileEntry entry;
			walk_entry_init_sentinel(&entry, entry_slots, entry_root);
			boolResult next_result =
				fun_filesystem_walk_next(&state, &entry, false);
			if (next_result.value != false ||
				next_result.error.code != ERROR_CODE_PATH_TOO_LONG ||
				!walk_entry_sentinel_intact(&entry, entry_slots, entry_root))
				passed = 0;
			boolResult after_error =
				fun_filesystem_walk_next(&state, &entry, false);
			if (after_error.value != false ||
				after_error.error.code != ERROR_CODE_NO_ERROR ||
				!walk_entry_sentinel_intact(&entry, entry_slots, entry_root))
				passed = 0;
			fun_filesystem_walk_close(&state);
			fun_filesystem_walk_close(&state);
		}
	}
	test_filesystem_remove_fixture(file_text);
	if (root_path.count > base_path.count) {
		for (size_t count = root_path.count; count >= base_path.count;
			 count--) {
			Path view = root_path;
			view.count = count;
			(void)fun_filesystem_remove_directory(view);
			if (count == base_path.count)
				break;
		}
	}
	cleanup_dir_text(root_text);
	cleanup_dir_text(base);
	if (passed && (test_filesystem_seam_native_exists(base) ||
				   test_filesystem_seam_native_exists(root_text) ||
				   test_filesystem_seam_native_exists(file_text)))
		passed = 0;
	print_test_result(name, passed);
}

static void test_non_ascii_cwd_roundtrip(void)
{
	const char *name = "non-ASCII cwd round-trip";
	if (!test_filesystem_seam_windows_grammar() ||
		!test_filesystem_seam_cwd_supported())
		return;
	if (!test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_UNC)) {
		print_skip_result(name);
		return;
	}
	int passed = 1;
	char path[1024] = { 0 };
	char saved_cwd[1024] = { 0 };
	char current[1024] = { 0 };
	int cwd_changed = 0;
	const char *suffix = "caf\xc3\xa9";
	if (!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_UNC, suffix, path,
										   sizeof(path)) ||
		create_dir_text(path).code != ERROR_CODE_NO_ERROR ||
		!test_filesystem_seam_get_cwd(saved_cwd, sizeof(saved_cwd))) {
		passed = 0;
	}
	if (passed) {
		if (!test_filesystem_seam_set_cwd(path)) {
			cwd_changed = 0;
			passed = 0;
		} else {
			cwd_changed = 1;
		}
	}
	if (passed) {
		ErrorResult result = fun_filesystem_get_working_directory(current);
		if (result.code != ERROR_CODE_NO_ERROR ||
			fun_string_compare(current, path) != 0)
			passed = 0;
	}
	if (cwd_changed) {
		if (!test_filesystem_seam_restore_cwd(saved_cwd))
			passed = 0;
		cwd_changed = 0;
	}
	if (!passed && saved_cwd[0] != '\0')
		(void)test_filesystem_seam_restore_cwd(saved_cwd);
	{
		char path_scratch[1024];
		const char *path_slots[64];
		Path path_obj;
		int have_path = make_path_text(path, path_scratch, sizeof(path_scratch),
									   path_slots, 64, &path_obj);
		cleanup_dir_text(path);
		if (have_path && path_obj.count > 1) {
			Path parent_view = path_obj;
			parent_view.count = path_obj.count - 1;
			(void)fun_filesystem_remove_directory(parent_view);
		}
	}
	if (test_filesystem_seam_native_exists(path))
		passed = 0;
	print_test_result(name, passed);
}

static void test_walk_root_only_bases(void)
{
	if (test_filesystem_seam_windows_grammar()) {
		int all_ok = 1;
		int tested = 0;
		int yielded = 0;
		int empty_roots = 0;
		int had_error = 0;
		TestFilesystemFixtureKind kinds[] = { TEST_FS_FIXTURE_DRIVE_ROOT,
											  TEST_FS_FIXTURE_UNC_ROOT,
											  TEST_FS_FIXTURE_EXTENDED,
											  TEST_FS_FIXTURE_DEVICE,
											  TEST_FS_FIXTURE_EXTENDED_UNC };
		for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
			if (!test_filesystem_seam_root_available(kinds[i])) {
				print_skip_result(
					"walk root-only base Windows (root unavailable)");
				continue;
			}
			tested++;
			char root_str[1024];
			if (!test_filesystem_seam_expected_root(kinds[i], root_str,
													sizeof(root_str))) {
				all_ok = 0;
				had_error = 1;
				continue;
			}
			const char *slots[4];
			Path root_only = { slots, 0, true, 4, root_str };
			FunWalkState state;
			ErrorResult init =
				fun_filesystem_walk_init(&state, g_walk_work_mem, root_only);
			if (fun_error_is_error(init)) {
				all_ok = 0;
				had_error = 1;
				fun_filesystem_walk_close(&state);
				continue;
			}
			FileEntry entry;
			boolResult next = fun_filesystem_walk_next(&state, &entry, false);
			if (next.error.code != ERROR_CODE_NO_ERROR) {
				all_ok = 0;
				had_error = 1;
			} else if (next.value) {
				yielded++;
				char rendered[1024];
				size_t root_len = (size_t)fun_string_length(root_str);
				if (!entry.path.is_absolute || entry.path.root == NULL ||
					fun_string_compare(entry.path.root, root_str) != 0 ||
					!pointer_in_walk_mem(entry.path.root) ||
					fun_error_is_error(fun_path_to_string(entry.path, rendered,
														  sizeof(rendered)))) {
					all_ok = 0;
				} else {
					size_t len = (size_t)fun_string_length(rendered);
					if (len <= root_len || rendered[root_len] != '\\' ||
						(len > root_len + 1 && rendered[root_len + 1] == '\\'))
						all_ok = 0;
				}
			} else {
				empty_roots++;
				print_skip_result("walk root-only base Windows (empty root)");
			}
			fun_filesystem_walk_close(&state);
		}
		/* Errors on any available root are failures; skip only when every
		 * tested root initialized successfully and was legitimately empty. */
		if (tested == 0)
			print_skip_result("walk root-only bases Windows");
		else if (had_error || !all_ok)
			print_test_result("walk root-only bases Windows", 0);
		else if (empty_roots == tested || yielded == 0)
			print_skip_result("walk root-only bases Windows");
		else
			print_test_result("walk root-only bases Windows", 1);

		if (test_filesystem_seam_root_available(TEST_FS_FIXTURE_DRIVE_ROOT)) {
			char b1[] = "\\";
			char b2[] = "/";
			const char *slots1[4];
			const char *slots2[4];
			Path p1 = { slots1, 0, false, 4, NULL };
			Path p2 = { slots2, 0, false, 4, NULL };
			ErrorResult c1 = fun_path_from_string(b1, &p1);
			ErrorResult c2 = fun_path_from_string(b2, &p2);
			char cwd[1024] = { 0 };
			char expected_root[4] = { 0 };
			int have_expected_root = 0;
			if (test_filesystem_seam_get_cwd(cwd, sizeof(cwd)) &&
				((cwd[0] >= 'A' && cwd[0] <= 'Z') ||
				 (cwd[0] >= 'a' && cwd[0] <= 'z')) &&
				cwd[1] == ':') {
				expected_root[0] = cwd[0];
				expected_root[1] = ':';
				expected_root[2] = '\0';
				have_expected_root = 1;
			}
			int ok = c1.code == ERROR_CODE_NO_ERROR &&
					 c2.code == ERROR_CODE_NO_ERROR && have_expected_root;
			int had1 = 0;
			int had2 = 0;
			if (ok) {
				ok = walk_first_entry_matches(p1, expected_root, NULL, -1,
											  &had1) &&
					 walk_first_entry_matches(p2, expected_root, NULL, -1,
											  &had2);
			}
			if (ok && (!had1 || !had2)) {
				print_skip_result(
					"walk root-only Windows rootless bases (empty root)");
			} else {
				print_test_result("walk root-only Windows rootless bases",
								  ok && had1 && had2);
			}
		} else {
			print_skip_result("walk root-only Windows rootless bases");
		}

		if (test_filesystem_seam_hooks_supported() &&
			test_filesystem_seam_fixture_available(TEST_FS_FIXTURE_EXTENDED)) {
			int ok = 1;
			char base[1024] = { 0 };
			char file[1024] = { 0 };
			char rooted[1024] = { 0 };
			char expected_rendered[1024] = { 0 };
			char drive_root_expected[128] = { 0 };
			char scratch[1024];
			const char *slots[64];
			Path rooted_path;
			if (!test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_EXTENDED, "",
												   base, sizeof(base)) ||
				!test_filesystem_seam_append(base, "leaf.txt", file,
											 sizeof(file)) ||
				!test_filesystem_seam_expected_root(
					TEST_FS_FIXTURE_DRIVE_ROOT, drive_root_expected,
					sizeof(drive_root_expected)))
				ok = 0;
			// Strip the \\?\ prefix and the drive root to build a rooted path.
			if (ok) {
				size_t base_len = (size_t)fun_string_length(base);
				size_t file_len = (size_t)fun_string_length(file);
				char drive_path[1024];
				char drive_file[1024];
				if (base_len <= 4 || file_len <= 4 ||
					fun_error_is_error(
						fun_string_substring(base, 4, base_len - 4, drive_path,
											 sizeof(drive_path))
							.error) ||
					fun_error_is_error(
						fun_string_substring(file, 4, file_len - 4, drive_file,
											 sizeof(drive_file))
							.error) ||
					!rooted_from_absolute(drive_path, drive_root_expected,
										  rooted, sizeof(rooted)) ||
					fun_error_is_error(
						fun_string_copy(drive_file, expected_rendered,
										sizeof(expected_rendered))
							.error))
					ok = 0;
			}
			if (ok && create_dir_text(base).code != ERROR_CODE_NO_ERROR)
				ok = 0;
			if (ok && !test_filesystem_write_fixture(file, "x", 1))
				ok = 0;
			if (ok && !make_path_text(rooted, scratch, sizeof(scratch), slots,
									  64, &rooted_path))
				ok = 0;
			if (ok) {
				test_filesystem_seam_set_current_root("C:");
				int had_entry = 0;
				if (!walk_first_entry_matches(rooted_path,
											  "C:", expected_rendered, false,
											  &had_entry) ||
					!had_entry)
					ok = 0;
				test_filesystem_seam_reset_hooks();
			}
			test_filesystem_seam_reset_hooks();
			test_filesystem_remove_fixture(file);
			cleanup_dir_text(base);
			print_test_result("walk rootless synthetic current root C:", ok);
		} else {
			print_skip_result("walk rootless synthetic current root C:");
		}
	} else {
		const char *slots[4];
		char scratch[] = "/";
		Path root_only = { slots, 0, false, 4, NULL };
		ErrorResult parsed = fun_path_from_string(scratch, &root_only);
		int ok = parsed.code == ERROR_CODE_NO_ERROR;
		int empty_root = 0;
		if (ok) {
			FunWalkState state;
			ErrorResult init =
				fun_filesystem_walk_init(&state, g_walk_work_mem, root_only);
			if (fun_error_is_error(init)) {
				ok = 0;
				fun_filesystem_walk_close(&state);
			} else {
				FileEntry entry;
				boolResult next =
					fun_filesystem_walk_next(&state, &entry, false);
				if (next.error.code != ERROR_CODE_NO_ERROR) {
					ok = 0;
				} else if (next.value) {
					char rendered[1024];
					size_t len = 0;
					if (entry.path.root != NULL || !entry.path.is_absolute ||
						entry.path.capacity != FUN_WALK_MAX_COMPONENTS ||
						fun_error_is_error(fun_path_to_string(
							entry.path, rendered, sizeof(rendered))))
						ok = 0;
					if (ok) {
						len = (size_t)fun_string_length(rendered);
						if (len == 0 || rendered[0] != '/' ||
							(len > 1 && rendered[1] == '/'))
							ok = 0;
					}
				} else {
					empty_root = 1;
				}
				fun_filesystem_walk_close(&state);
			}
		}
		if (empty_root)
			print_skip_result("walk root-only POSIX root base (empty root)");
		else
			print_test_result("walk root-only POSIX root base", ok);
	}
}

static void test_walk_init_root_shapes(void)
{
	int passed = 1;
	if (fun_filesystem_walk_memory_size() != FUN_WALK_MEMORY_SIZE)
		passed = 0;

	if (test_filesystem_seam_windows_grammar()) {
		TestFilesystemFixtureKind kinds[] = { TEST_FS_FIXTURE_DRIVE_ROOT,
											  TEST_FS_FIXTURE_UNC_ROOT,
											  TEST_FS_FIXTURE_EXTENDED,
											  TEST_FS_FIXTURE_DEVICE,
											  TEST_FS_FIXTURE_EXTENDED_UNC };
		for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
			if (!test_filesystem_seam_root_available(kinds[i])) {
				print_skip_result(
					"walk init root-only acceptance (root unavailable)");
				continue;
			}
			char root_str[1024];
			if (!test_filesystem_seam_expected_root(kinds[i], root_str,
													sizeof(root_str))) {
				passed = 0;
				continue;
			}
			const char *slots[4];
			Path root_only = { slots, 0, true, 4, root_str };
			FunWalkState state;
			ErrorResult init =
				fun_filesystem_walk_init(&state, g_walk_work_mem, root_only);
			if (fun_error_is_error(init))
				passed = 0;
			fun_filesystem_walk_close(&state);
		}
	} else {
		const char *slots[4];
		char scratch[] = "/";
		Path root_only = { slots, 0, false, 4, NULL };
		if (fun_path_from_string(scratch, &root_only).code !=
			ERROR_CODE_NO_ERROR)
			passed = 0;
		FunWalkState state;
		ErrorResult init =
			fun_filesystem_walk_init(&state, g_walk_work_mem, root_only);
		if (fun_error_is_error(init))
			passed = 0;
		fun_filesystem_walk_close(&state);
	}

	const char *comps[] = { "a" };
	const char *two_comps[] = { "a", "b" };
	const char *slots[4];
	FunWalkState state;
	for (size_t i = 0; i < FUN_WALK_MEMORY_SIZE; i += 257)
		g_walk_work_mem[i] = 0xEE;

	Path relative_empty = { slots, 0, false, 4, NULL };
	ErrorResult result =
		fun_filesystem_walk_init(&state, g_walk_work_mem, relative_empty);
	if (result.code != ERROR_CODE_PATH_INVALID)
		passed = 0;
	fun_filesystem_walk_close(&state);

	Path null_components = { NULL, 0, false, 0, NULL };
	result = fun_filesystem_walk_init(&state, g_walk_work_mem, null_components);
	if (result.code != ERROR_CODE_NULL_POINTER)
		passed = 0;
	fun_filesystem_walk_close(&state);

	Path null_invalid_root = { NULL, 0, true, 4, "C:/" };
	result =
		fun_filesystem_walk_init(&state, g_walk_work_mem, null_invalid_root);
	if (result.code != ERROR_CODE_NULL_POINTER)
		passed = 0;
	fun_filesystem_walk_close(&state);

	Path null_overcap = { NULL, 3, false, 2, NULL };
	result = fun_filesystem_walk_init(&state, g_walk_work_mem, null_overcap);
	if (result.code != ERROR_CODE_NULL_POINTER)
		passed = 0;
	fun_filesystem_walk_close(&state);

	Path overcap = { two_comps, 2, false, 1, NULL };
	result = fun_filesystem_walk_init(&state, g_walk_work_mem, overcap);
	if (result.code != ERROR_CODE_PATH_INVALID)
		passed = 0;
	fun_filesystem_walk_close(&state);

	static char long_root[600];
	for (int i = 0; i < 520; i++)
		long_root[i] = 'a';
	long_root[520] = '\0';
	Path overlong_root = { slots, 0, true, 4, long_root };
	result = fun_filesystem_walk_init(&state, g_walk_work_mem, overlong_root);
	if (result.code != ERROR_CODE_BUFFER_TOO_SMALL)
		passed = 0;
	fun_filesystem_walk_close(&state);

	Path invalid_roots[3];
	invalid_roots[0] = (Path){ comps, 1, false, 1, "C:" };
	invalid_roots[1] = (Path){ comps, 1, true, 1, "" };
	invalid_roots[2] = (Path){ comps, 1, true, 1, "C:/" };
	for (int i = 0; i < 3; i++) {
		result =
			fun_filesystem_walk_init(&state, g_walk_work_mem, invalid_roots[i]);
		if (result.code != ERROR_CODE_PATH_INVALID)
			passed = 0;
		fun_filesystem_walk_close(&state);
	}

	if (test_filesystem_seam_windows_grammar() &&
		test_filesystem_seam_hooks_supported()) {
		Path rootless = { comps, 1, true, 1, NULL };
		test_filesystem_seam_set_current_root_failure(true);
		result = fun_filesystem_walk_init(&state, g_walk_work_mem, rootless);
		test_filesystem_seam_reset_hooks();
		if (result.code != ERROR_CODE_PATH_INVALID)
			passed = 0;
		fun_filesystem_walk_close(&state);
	}
	print_test_result("walk init root-shape validation", passed);
}

// Setup and cleanup
static void setup_tests(void)
{
	fun_filesystem_create_directory(make_path_from_string("test_output"));
	setup_walk_test_tree();
}

static void cleanup_tests(void)
{
	remove_dir("test_output/basic_dir");
	remove_dir("test_output/idempotent_dir");
	remove_dir("test_output/rem_dir_test");
	remove_dir("test_output/list_test");
	remove_dir("test_output/nested/level1/level2");
	remove_dir("test_output/nested/level1");
	remove_dir("test_output/nested");
	cleanup_walk_test_tree();
	test_filesystem_remove_fixture(CREATE_FILE_NEW_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_TRUNCATE_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_MISSING_PARENT_PATH);
	remove_dir("test_output/create_file_missing_parent");
	test_filesystem_remove_fixture(CREATE_FILE_CANARY_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_INVALID_TARGET_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_MODE_PROBE_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_MODE_022_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_MODE_000_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_MODE_077_PATH);
	test_filesystem_remove_fixture(CREATE_FILE_CLOSE_FAILURE_PATH);
	for (size_t i = 0; i < g_mode_fallback_path_count; i++)
		test_filesystem_remove_fixture(g_mode_fallback_paths[i]);
	g_mode_fallback_path_count = 0;
	remove_dir("test_output");
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("=== Filesystem Module Tests (Path Type API) ===");
	fun_console_write_line("");

	setup_tests();

	// Directory operations
	test_fun_filesystem_create_directory();
	test_fun_filesystem_create_directory_nested();
	test_fun_filesystem_create_directory_idempotent();
	test_fun_filesystem_create_directory_invalid();
	test_fun_filesystem_remove_directory();
	test_fun_filesystem_remove_directory_not_found();
	test_fun_filesystem_list_directory();

	// Path operations
	test_fun_path_join();
	test_fun_path_normalize();
	test_fun_path_get_parent();
	test_fun_path_get_filename();
	test_fun_path_roundtrip();

	// File metadata
	test_fun_file_size();
	test_fun_file_size_not_found();
	test_fun_file_size_null_output();

	// Error handling
	test_fun_filesystem_null_parameters();
	test_fun_filesystem_inconsistent_path();

	// Create file tests
	test_fun_filesystem_create_file_new();
	test_fun_filesystem_create_file_truncate();
	test_fun_filesystem_create_file_missing_parent();
	test_fun_filesystem_create_file_empty_relative();
	test_fun_filesystem_create_file_null_components();
	test_fun_filesystem_create_file_invalid_roots();
	test_fun_filesystem_create_file_mode_022();
	test_fun_filesystem_create_file_mode_000();
	test_fun_filesystem_create_file_mode_077();
	test_fun_filesystem_create_file_platform_null();
	test_fun_filesystem_create_file_close_failure();

	// Walk tests
	test_fun_filesystem_walk_all();
	test_fun_filesystem_walk_skip_children();
	test_fun_filesystem_walk_depth_limit();
	test_fun_filesystem_walk_empty();
	test_fun_filesystem_walk_close();
	test_fun_filesystem_walk_null();

	// New tests for red team fixes
	test_path_too_long();
	test_remove_directory_not_empty_error_code();

	// Core path parser/renderer/error tests
	test_core_parser_windows();
	test_core_windows_capacity_preserves_input();
	test_core_parser_posix();
	test_core_render_common();
	test_core_render_windows();
	test_core_render_rootless_hooks();
	test_core_hand_built_root_rejection();

	// Directory I/O root tests
	test_unc_directory_io();
	test_forward_slash_unc_directory_io();
	test_extended_or_device_directory_io(TEST_FS_FIXTURE_EXTENDED,
										 "extended drive directory I/O");
	test_extended_or_device_directory_io(TEST_FS_FIXTURE_DEVICE,
										 "device drive directory I/O");
	test_root_only_directory_targets();
	test_rooted_directory_io();
	test_forced_current_root_failure_directory();
	test_directory_validation_and_errors();
	test_posix_double_slash_directory_io();

	// Walk root preservation tests
	test_walk_fixture_entries_kind(TEST_FS_FIXTURE_UNC,
								   "walk UNC entry root preserved");
	test_walk_fixture_entries_kind(TEST_FS_FIXTURE_EXTENDED,
								   "walk extended entry root preserved");
	test_walk_fixture_entries_kind(TEST_FS_FIXTURE_DEVICE,
								   "walk device entry root preserved");
	test_walk_fixture_entries_kind(TEST_FS_FIXTURE_EXTENDED_UNC,
								   "walk extended UNC entry root preserved");
	test_walk_fixture_entries_kind(TEST_FS_FIXTURE_DRIVE_ROOT,
								   "walk drive entry root preserved");
	test_walk_rooted_cwd();
	test_walk_root_only_bases();
	test_walk_child_parse_failure();
	test_walk_child_path_too_long();
	test_non_ascii_cwd_roundtrip();
	test_walk_init_root_shapes();

	cleanup_tests();

	fun_console_write_line("");
	fun_console_write_line("Tests completed.");
	fun_console_write_line("=== Results ===");
	{
		char count[32];
		fun_string_from_int((int64_t)g_passed, 10, count, sizeof(count));
		fun_console_write("Passed: ");
		fun_console_write_line(count);
		fun_string_from_int((int64_t)g_failures, 10, count, sizeof(count));
		fun_console_write("Failed: ");
		fun_console_write_line(count);
		fun_string_from_int((int64_t)g_skips, 10, count, sizeof(count));
		fun_console_write("Skipped: ");
		fun_console_write_line(count);
	}
	fun_console_flush();
	return g_failures > 0 ? 1 : 0;
}
