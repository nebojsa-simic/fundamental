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
#define TEST_FILENAME "test_read_file.tmp"

static void report(const char *name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(name);
}

static bool create_test_file(const char *path, const char *content, size_t len)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return false;
	if (len > 0 && write(fd, content, len) != (ssize_t)len) {
		close(fd);
		unlink(path);
		return false;
	}
	close(fd);
	return true;
}

static bool test_fun_read_file_in_memory_basic(void)
{
	const char *content = "Hello, World!";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len)) {
		return false;
	}

	MemoryResult buf = fun_memory_allocate(len + 1);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}
	fun_memory_fill(buf.value, len + 1, 0);

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = len,
					.offset = 0,
					.mode = FILE_MODE_AUTO };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_COMPLETED) &&
				   fun_error_is_ok(result.error);

	if (success) {
		success =
			(fun_memory_compare((Memory)(buf.value), (Memory)(content), len)
				 .value == 0);
	}

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success) {
		report("test_fun_read_file_in_memory_basic");
	}
	return success;
}

static bool test_fun_read_file_in_memory_offset(void)
{
	const char *content = "0123456789";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len)) {
		return false;
	}

	char buffer[6] = { 0 };

	MemoryResult buf = fun_memory_allocate(5);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = 5,
					.offset = 2,
					.mode = FILE_MODE_AUTO };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_COMPLETED) &&
				   fun_error_is_ok(result.error);
	if (success) {
		fun_memory_copy(buf.value, (Memory)buffer, 5);
		success = (fun_string_compare(buffer, "23456") == 0);
	}

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success) {
		report("test_fun_read_file_in_memory_offset");
	}
	return success;
}

static bool test_fun_read_file_in_memory_null_pointer(void)
{
	Read params = { .file_path = NULL,
					.output = NULL,
					.bytes_to_read = 0,
					.offset = 0,
					.mode = FILE_MODE_AUTO };
	AsyncResult result = fun_read_file_in_memory(params);

	bool success = (result.status == ASYNC_ERROR) &&
				   !fun_error_is_ok(result.error);

	if (success) {
		report("test_fun_read_file_in_memory_null_pointer");
	}
	return success;
}

/* -----------------------------------------------------------------------
 * Buffer validation tests (tasks 6.5, 6.6)
 * --------------------------------------------------------------------- */

/* Read exactly the right number of bytes — should succeed */
static bool test_fun_read_file_exact_buffer(void)
{
	const char *content = "ExactFit";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len))
		return false;

	MemoryResult buf = fun_memory_allocate(len);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = len,
					.offset = 0,
					.mode = FILE_MODE_MMAP };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success =
		(result.status == ASYNC_COMPLETED) && fun_error_is_ok(result.error) &&
		fun_memory_compare((Memory)(buf.value), (Memory)(content), len).value ==
			0;

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_read_file_exact_buffer");
	return success;
}

/*
 * Request more bytes than the buffer can hold — should return an error.
 *
 * fun_memory_size() returns 4096 for any allocation.  The buffer-too-small
 * check in fileRead.c compares bytes_to_read > fun_memory_size(), so we
 * must request more than 4096 bytes to trigger it.
 */
static bool test_fun_read_file_buffer_too_small(void)
{
	const char *content = "TooSmall";
	size_t file_len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, file_len))
		return false;

	MemoryResult buf = fun_memory_allocate(4096);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read =
						5000, /* > 4096 reported by fun_memory_size */
					.offset = 0,
					.mode = FILE_MODE_MMAP };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_ERROR) &&
				   fun_error_is_error(result.error);

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_read_file_buffer_too_small");
	return success;
}

/* Reading past the end of the file must fail instead of faulting. */
static bool test_fun_read_file_past_end(void)
{
	const char *content = "tiny";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len))
		return false;

	MemoryResult buf = fun_memory_allocate(16);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = 16,
					.offset = 0,
					.mode = FILE_MODE_MMAP };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_ERROR) &&
				   result.error.code == ERROR_CODE_FILE_EOF;

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_read_file_past_end");
	return success;
}

/* An offset beyond the end of the file must fail as well. */
static bool test_fun_read_file_offset_past_end(void)
{
	const char *content = "tiny";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len))
		return false;

	MemoryResult buf = fun_memory_allocate(4);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = 4,
					.offset = 100,
					.mode = FILE_MODE_MMAP };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_ERROR) &&
				   result.error.code == ERROR_CODE_FILE_EOF;

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_read_file_offset_past_end");
	return success;
}

/*
 * The IoRing strategy must report the same short-read error as mmap.
 *
 * Since the handle API clamps a read to the file's size, the wrapper turns a
 * request past the end into FILE_EOF before anything is submitted; the ring's
 * own short-completion check remains a safety net for a file that shrank after
 * the clamp. Either way the public result is FILE_EOF.
 */
static bool test_fun_read_file_ring_past_end(void)
{
	const char *content = "tiny";
	size_t len = (size_t)fun_string_length(content);

	if (!create_test_file(TEST_FILENAME, content, len))
		return false;

	/* Probe the ring path first: io_uring may be unavailable (seccomp). */
	MemoryResult exact = fun_memory_allocate(len);
	if (fun_error_is_error(exact.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read probe = { .file_path = TEST_FILENAME,
				   .output = exact.value,
				   .bytes_to_read = len,
				   .offset = 0,
				   .mode = FILE_MODE_RING_BASED };
	AsyncResult probe_result = fun_read_file_in_memory(probe);
	fun_async_await(&probe_result, -1);

	if (probe_result.error.message != NULL &&
		fun_string_compare(probe_result.error.message,
						   "io_uring_setup failed") == 0) {
		fun_console_write_line("skipped test_fun_read_file_ring_past_end "
							   "(io_uring unavailable)");
		fun_memory_free(&exact.value);
		unlink(TEST_FILENAME);
		return true;
	}

	bool probe_ok =
		fun_error_is_ok(probe_result.error) &&
		fun_memory_compare((Memory)(exact.value), (Memory)(content), len)
				.value == 0;
	fun_memory_free(&exact.value);
	if (!probe_ok) {
		unlink(TEST_FILENAME);
		return false;
	}

	MemoryResult buf = fun_memory_allocate(16);
	if (fun_error_is_error(buf.error)) {
		unlink(TEST_FILENAME);
		return false;
	}

	Read params = { .file_path = TEST_FILENAME,
					.output = buf.value,
					.bytes_to_read = 16,
					.offset = 0,
					.mode = FILE_MODE_RING_BASED };

	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, -1);

	bool success = (result.status == ASYNC_ERROR) &&
				   result.error.code == ERROR_CODE_FILE_EOF;

	fun_memory_free(&buf.value);
	unlink(TEST_FILENAME);

	if (success)
		report("test_fun_read_file_ring_past_end");
	return success;
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file read module tests:");

	int failures = 0;
	if (!test_fun_read_file_in_memory_basic())
		failures++;
	if (!test_fun_read_file_in_memory_offset())
		failures++;
	if (!test_fun_read_file_in_memory_null_pointer())
		failures++;
	if (!test_fun_read_file_exact_buffer())
		failures++;
	if (!test_fun_read_file_buffer_too_small())
		failures++;
	if (!test_fun_read_file_past_end())
		failures++;
	if (!test_fun_read_file_offset_past_end())
		failures++;
	if (!test_fun_read_file_ring_past_end())
		failures++;

	if (failures == 0) {
		fun_console_write_line("All file read tests passed!");
		fun_console_flush();
		return 0;
	}
	{
		char count[32];
		fun_string_from_int((int64_t)failures, 10, count, sizeof(count));
		fun_console_write(count);
		fun_console_write_line(" file read tests failed");
	}
	fun_console_flush();
	return 1;
}
