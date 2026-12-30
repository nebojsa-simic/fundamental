#include <stdint.h>
#include <stdbool.h>

#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "test_file_permission_seam.h"

#define GREEN_CHECK "\033[0;32m\342\234\223\033[0m"
#define TEST_FILE_PATH "./test_permission.tmp"
#define TEST_READ_ONLY_PATH "./test_readonly.tmp"

static int g_failures = 0;

static void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		return;
	}
	fun_console_write("FAIL: ");
	fun_console_write_line(test_name);
	g_failures++;
}

static void print_skipped(const char *test_name, const char *reason)
{
	fun_console_write("skipped ");
	fun_console_write(test_name);
	fun_console_write(" (");
	fun_console_write(reason);
	fun_console_write_line(")");
}

static void test_read_nonexistent_file(void)
{
	test_permission_delete_file(TEST_FILE_PATH);

	MemoryResult mem_res = fun_memory_allocate(1024);
	if (fun_error_is_error(mem_res.error) || mem_res.value == NULL) {
		print_test_result("read_nonexistent_file", 0);
		return;
	}
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = 1024,
					.offset = 0,
					.mode = FILE_MODE_AUTO };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);

	fun_memory_free(&buffer);
	print_test_result("read_nonexistent_file",
					  read_res.error.code == ERROR_CODE_FILE_NOT_FOUND);
}

static void test_read_file_no_permission(void)
{
	test_permission_delete_file(TEST_FILE_PATH);
	if (!test_permission_create_file(TEST_FILE_PATH, 0000)) {
		print_test_result("read_file_no_permission", 0);
		return;
	}

	/* Mode bits are advisory on some filesystems (and for root); the test
	 * only proves anything where the OS actually enforces them. */
	if (test_permission_can_read(TEST_FILE_PATH)) {
		print_skipped("read_file_no_permission",
					  "filesystem does not enforce permissions");
		test_permission_delete_file(TEST_FILE_PATH);
		return;
	}

	MemoryResult mem_res = fun_memory_allocate(1024);
	if (fun_error_is_error(mem_res.error) || mem_res.value == NULL) {
		test_permission_delete_file(TEST_FILE_PATH);
		print_test_result("read_file_no_permission", 0);
		return;
	}
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = 1024,
					.offset = 0,
					.mode = FILE_MODE_AUTO };

	AsyncResult read_res = fun_read_file_in_memory(params);
	if (fun_error_is_ok(read_res.error))
		fun_async_await(&read_res, -1);

	int passed = read_res.error.code == ERROR_CODE_PERMISSION_DENIED;
	fun_memory_free(&buffer);
	test_permission_delete_file(TEST_FILE_PATH);
	print_test_result("read_file_no_permission", passed);
}

static void test_write_to_readonly_file(void)
{
	test_permission_delete_file(TEST_READ_ONLY_PATH);
	if (!test_permission_create_file(TEST_READ_ONLY_PATH, 0444)) {
		print_test_result("write_to_readonly_file", 0);
		return;
	}

	if (test_permission_can_write(TEST_READ_ONLY_PATH)) {
		print_skipped("write_to_readonly_file",
					  "filesystem does not enforce permissions");
		test_permission_delete_file(TEST_READ_ONLY_PATH);
		return;
	}

	const char *data = "Test write";
	size_t length = (size_t)fun_string_length(data);
	MemoryResult mem_res = fun_memory_allocate(length);
	if (fun_error_is_error(mem_res.error) || mem_res.value == NULL) {
		test_permission_delete_file(TEST_READ_ONLY_PATH);
		print_test_result("write_to_readonly_file", 0);
		return;
	}
	Memory buffer = mem_res.value;
	fun_memory_copy((Memory)data, buffer, length);

	Write params = { .file_path = TEST_READ_ONLY_PATH,
					 .input = buffer,
					 .bytes_to_write = length,
					 .offset = 0,
					 .mode = FILE_MODE_AUTO,
					 .durability_mode = FILE_DURABILITY_ASYNC };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);

	int passed = write_res.error.code == ERROR_CODE_PERMISSION_DENIED;
	fun_memory_free(&buffer);
	test_permission_delete_file(TEST_READ_ONLY_PATH);
	print_test_result("write_to_readonly_file", passed);
}

static void test_write_to_directory(void)
{
	char data = 'x';
	Write params = { .file_path = ".",
					 .input = (Memory)&data,
					 .bytes_to_write = 1,
					 .offset = 0,
					 .mode = FILE_MODE_AUTO,
					 .durability_mode = FILE_DURABILITY_ASYNC };

	AsyncResult write_res = fun_write_memory_to_file(params);
	if (fun_error_is_ok(write_res.error))
		fun_async_await(&write_res, -1);

	print_test_result("write_to_directory",
					  write_res.error.code == ERROR_CODE_FILE_NOT_REGULAR);
}

static void test_read_directory(void)
{
	MemoryResult mem_res = fun_memory_allocate(1024);
	if (fun_error_is_error(mem_res.error) || mem_res.value == NULL) {
		print_test_result("read_directory", 0);
		return;
	}
	Memory buffer = mem_res.value;

	Read params = { .file_path = ".",
					.output = buffer,
					.bytes_to_read = 1024,
					.offset = 0,
					.mode = FILE_MODE_AUTO };

	AsyncResult read_res = fun_read_file_in_memory(params);
	if (fun_error_is_ok(read_res.error))
		fun_async_await(&read_res, -1);

	int passed = read_res.error.code == ERROR_CODE_FILE_NOT_REGULAR;
	fun_memory_free(&buffer);
	print_test_result("read_directory", passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file permission tests:");

	test_read_nonexistent_file();
	test_read_file_no_permission();
	test_write_to_readonly_file();
	test_write_to_directory();
	test_read_directory();

	if (g_failures == 0)
		fun_console_write_line("All file permission tests passed!");
	else
		fun_console_write_line("Some file permission tests failed!");
	fun_console_flush();
	return g_failures ? 1 : 0;
}
