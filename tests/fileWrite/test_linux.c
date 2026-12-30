#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include "fundamental/async/async.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define TEST_FILENAME "test_write_file.tmp"

static void report(const char *name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(name);
}

static bool create_empty_test_file(const char *path)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return false;
	close(fd);
	return true;
}

static bool read_file_into(const char *path, char *buffer, size_t capacity,
						   size_t *got_out)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return false;
	size_t got = 0;
	bool ok = fun_error_is_ok(fun_async_await_result(
		fun_file_read_at(&handle, 0, buffer, capacity, &got), -1));
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	if (ok && got_out != NULL)
		*got_out = got;
	return ok;
}

static bool test_fun_write_memory_to_file_basic(void)
{
	const char *content = "Hello, World!";
	size_t len = (size_t)fun_string_length(content);

	if (!create_empty_test_file(TEST_FILENAME)) {
		return false;
	}

	MemoryResult buf = fun_memory_allocate(len);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}
	fun_memory_copy((Memory)content, buf.value, len);

	Write params = { .file_path = TEST_FILENAME,
					 .input = buf.value,
					 .bytes_to_write = len,
					 .offset = 0,
					 .mode = FILE_MODE_AUTO };

	AsyncResult result = fun_write_memory_to_file(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_COMPLETED) &&
				   fun_error_is_ok(result.error);

	if (success) {
		char read_buf[256] = { 0 };
		size_t got = 0;
		success =
			read_file_into(TEST_FILENAME, read_buf, sizeof(read_buf), &got) &&
			got == len &&
			fun_memory_compare((Memory)read_buf, (Memory)content, len).value ==
				0;
	}

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_write_memory_to_file_basic");
	return success;
}

static bool test_fun_write_memory_to_file_offset(void)
{
	const char *content = "WORLD";
	size_t len = (size_t)fun_string_length(content);

	if (!create_empty_test_file(TEST_FILENAME)) {
		return false;
	}

	MemoryResult buf = fun_memory_allocate(len);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}
	fun_memory_copy((Memory)content, buf.value, len);

	Write params = { .file_path = TEST_FILENAME,
					 .input = buf.value,
					 .bytes_to_write = len,
					 .offset = 2,
					 .mode = FILE_MODE_AUTO };

	AsyncResult result = fun_write_memory_to_file(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_COMPLETED) &&
				   fun_error_is_ok(result.error);

	if (success) {
		char read_buf[256] = { 0 };
		size_t got = 0;
		success =
			read_file_into(TEST_FILENAME, read_buf, sizeof(read_buf), &got) &&
			got == len + 2 &&
			fun_memory_compare((Memory)(read_buf + 2), (Memory)content, len)
					.value == 0;
	}

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_write_memory_to_file_offset");
	return success;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file write module tests:");

	int failures = 0;
	if (!test_fun_write_memory_to_file_basic())
		failures++;
	if (!test_fun_write_memory_to_file_offset())
		failures++;

	if (failures == 0) {
		fun_console_write_line("All file write tests passed!");
		fun_console_flush();
		return 0;
	}
	{
		char count[32];
		fun_string_from_int((int64_t)failures, 10, count, sizeof(count));
		fun_console_write(count);
		fun_console_write_line(" file write tests failed");
	}
	fun_console_flush();
	return 1;
}
