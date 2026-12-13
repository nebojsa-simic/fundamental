/*
 * Error taxonomy suite: asserts that arch file/stream failures surface as the
 * documented ERROR_CODE_* values instead of raw errno/GetLastError numbers.
 *
 * Shared source: compiles on Windows (MinGW) and Linux without #ifdef.
 * Platform-only mapping rows live in test_map_<platform>.c.
 */
#include "error_map_tests.h"

#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/stream/stream.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

#define MISSING_FILE "./error_taxonomy_missing.tmp"
#define MISSING_DIR_FILE "./error_taxonomy_missing_dir/out.tmp"
#define SMALL_FILE "./error_taxonomy_small.tmp"
#define PERMISSION_FILE "./error_taxonomy_permissions.tmp"
#define LOCK_FILE "./error_taxonomy_lock.tmp"

#define DIRECTORY_PATH "."

static int g_failures = 0;

void error_expect(int condition, const char *name)
{
	if (condition) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		return;
	}
	fun_console_write("FAIL: ");
	fun_console_write_line(name);
	g_failures++;
}

static uint16_t await_code(AsyncResult result)
{
	fun_async_await(&result, -1);
	return result.error.code;
}

static Memory allocate_buffer(uint64_t size)
{
	MemoryResult result = fun_memory_allocate((size_t)size);
	if (fun_error_is_error(result.error))
		return (Memory)0;
	return result.value;
}

static void remove_if_present(const char *path)
{
	chmod(path, 0666);
	remove(path);
}

static void test_error_result_width(void)
{
	ErrorResult compression =
		fun_error_result(ERROR_CODE_COMPRESSION_INVALID_DATA, "x");
	error_expect(compression.code == ERROR_CODE_COMPRESSION_INVALID_DATA,
				 "error_result_keeps_code_305");

	ErrorResult tls = fun_error_result(ERROR_CODE_TLS_HANDSHAKE_FAILED, "x");
	error_expect(tls.code == ERROR_CODE_TLS_HANDSHAKE_FAILED,
				 "error_result_keeps_code_600");

	ErrorResult ok = fun_error_result(ERROR_CODE_NO_ERROR, NULL);
	error_expect(fun_error_is_ok(ok), "error_result_zero_is_ok");

	error_expect(ERROR_RESULT_FILE_NOT_FOUND.code ==
					 ERROR_CODE_FILE_NOT_FOUND &&
				 ERROR_RESULT_FILE_NOT_FOUND.message != NULL &&
				 ERROR_RESULT_FILE_NOT_REGULAR.code ==
					 ERROR_CODE_FILE_NOT_REGULAR &&
				 ERROR_RESULT_FILE_NOT_REGULAR.message != NULL &&
				 ERROR_RESULT_FILE_EOF.code == ERROR_CODE_FILE_EOF &&
				 ERROR_RESULT_FILE_EOF.message != NULL &&
				 ERROR_RESULT_FILE_IO_FAILED.code ==
					 ERROR_CODE_FILE_IO_FAILED &&
				 ERROR_RESULT_FILE_IO_FAILED.message != NULL &&
				 ERROR_RESULT_FILE_NOT_OPEN.code == ERROR_CODE_FILE_NOT_OPEN &&
				 ERROR_RESULT_FILE_NOT_OPEN.message != NULL,
				 "file_error_result_statics_match_codes");
}

static void test_read_missing_file(void)
{
	Memory buffer = allocate_buffer(16);
	if (!buffer)
		return;
	remove_if_present(MISSING_FILE);

	Read params = { .file_path = MISSING_FILE,
					.output = buffer,
					.bytes_to_read = 16,
					.offset = 0,
					.mode = FILE_MODE_MMAP };
	error_expect(await_code(fun_read_file_in_memory(params)) ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "read_missing_file_is_file_not_found");
	fun_memory_free(&buffer);
}

static void test_read_past_end(void)
{
	Memory buffer = allocate_buffer(16);
	if (!buffer)
		return;
	remove_if_present(SMALL_FILE);

	const char *content = "tiny";
	Write write_params = { .file_path = SMALL_FILE,
						   .input = (Memory)content,
						   .bytes_to_write = 4,
						   .offset = 0,
						   .mode = FILE_MODE_MMAP };
	AsyncResult written = fun_write_memory_to_file(write_params);
	fun_async_await(&written, -1);
	if (fun_error_is_error(written.error)) {
		error_expect(0, "read_past_end (setup write)");
		fun_memory_free(&buffer);
		return;
	}

	Read read_params = { .file_path = SMALL_FILE,
						 .output = buffer,
						 .bytes_to_read = 16,
						 .offset = 0,
						 .mode = FILE_MODE_MMAP };
	error_expect(await_code(fun_read_file_in_memory(read_params)) ==
					 ERROR_CODE_FILE_EOF,
				 "read_past_end_is_file_eof");

	Read offset_params = { .file_path = SMALL_FILE,
						   .output = buffer,
						   .bytes_to_read = 4,
						   .offset = 100,
						   .mode = FILE_MODE_MMAP };
	error_expect(await_code(fun_read_file_in_memory(offset_params)) ==
					 ERROR_CODE_FILE_EOF,
				 "read_offset_past_end_is_file_eof");

	fun_memory_free(&buffer);
	remove_if_present(SMALL_FILE);
}

static void test_read_directory(void)
{
	Memory buffer = allocate_buffer(16);
	if (!buffer)
		return;

	Read params = { .file_path = DIRECTORY_PATH,
					.output = buffer,
					.bytes_to_read = 16,
					.offset = 0,
					.mode = FILE_MODE_MMAP };
	error_expect(await_code(fun_read_file_in_memory(params)) ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "read_directory_is_file_not_regular");
	fun_memory_free(&buffer);
}

static void test_read_permission_denied(void)
{
	remove_if_present(PERMISSION_FILE);
	FILE *seed = fopen(PERMISSION_FILE, "wb");
	if (!seed) {
		error_expect(0, "read_permission_denied (setup)");
		return;
	}
	const char *payload = "0123456789abcdef";
	(void)fwrite(payload, 1, 16, seed);
	fclose(seed);
	/* Mode bits are advisory on some filesystems; the read below decides. */
	chmod(PERMISSION_FILE, 0000);

	Memory buffer = allocate_buffer(16);
	if (!buffer) {
		remove_if_present(PERMISSION_FILE);
		return;
	}

	Read params = { .file_path = PERMISSION_FILE,
					.output = buffer,
					.bytes_to_read = 16,
					.offset = 0,
					.mode = FILE_MODE_MMAP };
	uint16_t code = await_code(fun_read_file_in_memory(params));
	if (code == ERROR_CODE_NO_ERROR) {
		/* A filesystem that ignores mode bits still opens the file. */
		fun_console_write_line(
			"skipped read_permission_denied (permissions not enforced)");
	} else {
		error_expect(code == ERROR_CODE_PERMISSION_DENIED,
					 "read_permission_denied");
	}

	AsyncResult denied = fun_stream_create_file_read(PERMISSION_FILE, buffer,
													 16, FILE_MODE_AUTO);
	fun_async_await(&denied, -1);
	if (denied.error.code == ERROR_CODE_NO_ERROR) {
		fun_console_write_line("skipped stream_open_permission_denied "
							   "(permissions not enforced)");
	} else {
		error_expect(denied.error.code == ERROR_CODE_PERMISSION_DENIED,
					 "stream_open_permission_denied");
	}
	if (denied.state)
		fun_stream_destroy((FileStream *)denied.state);

	fun_memory_free(&buffer);
	remove_if_present(PERMISSION_FILE);
}

static void test_write_and_append_errors(void)
{
	char data = 'x';
	Write write_missing = { .file_path = MISSING_DIR_FILE,
							.input = (Memory)&data,
							.bytes_to_write = 1 };
	error_expect(await_code(fun_write_memory_to_file(write_missing)) ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "write_missing_dir_is_file_not_found");

	Append append_missing = { .file_path = MISSING_DIR_FILE,
							  .input = (Memory)&data,
							  .bytes_to_append = 1 };
	error_expect(await_code(fun_append_memory_to_file(append_missing)) ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "append_missing_dir_is_file_not_found");

	Write write_directory = { .file_path = DIRECTORY_PATH,
							  .input = (Memory)&data,
							  .bytes_to_write = 1 };
	error_expect(await_code(fun_write_memory_to_file(write_directory)) ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "write_directory_is_file_not_regular");

	Append append_directory = { .file_path = DIRECTORY_PATH,
								.input = (Memory)&data,
								.bytes_to_append = 1 };
	error_expect(await_code(fun_append_memory_to_file(append_directory)) ==
					 ERROR_CODE_FILE_NOT_REGULAR,
				 "append_directory_is_file_not_regular");
}

static void test_lock_missing_file(void)
{
	FileLockHandle handle = { 0 };
	remove_if_present(MISSING_FILE);
	error_expect(fun_lock_file(MISSING_FILE, &handle).code ==
					 ERROR_CODE_FILE_NOT_FOUND,
				 "lock_missing_file_is_file_not_found");
}

static void test_lock_contention(void)
{
	remove_if_present(LOCK_FILE);
	FILE *seed = fopen(LOCK_FILE, "w");
	if (!seed) {
		error_expect(0, "lock_contention_is_lock_timeout (setup)");
		return;
	}
	fclose(seed);

	FileLockHandle held = { 0 };
	FileLockHandle contender = { 0 };
	ErrorResult first = fun_lock_file(LOCK_FILE, &held);
	if (!fun_error_is_ok(first)) {
		error_expect(0, "lock_contention_is_lock_timeout (first lock)");
		remove(LOCK_FILE);
		return;
	}

	ErrorResult second = fun_file_lock_with_timeout(LOCK_FILE, 300, &contender);
	error_expect(second.code == ERROR_CODE_LOCK_TIMEOUT,
				 "lock_contention_is_lock_timeout");
	if (second.code == ERROR_CODE_NO_ERROR)
		fun_unlock_file(contender);

	fun_unlock_file(held);
	remove(LOCK_FILE);
}

static void test_stream_errors(void)
{
	Memory buffer = allocate_buffer(16);
	if (!buffer)
		return;

	remove_if_present(MISSING_FILE);
	AsyncResult missing = fun_stream_create_file_read(MISSING_FILE, buffer, 16,
													  FILE_MODE_AUTO);
	fun_async_await(&missing, -1);
	error_expect(missing.error.code == ERROR_CODE_FILE_NOT_FOUND,
				 "stream_open_missing_is_file_not_found");
	if (missing.state)
		fun_stream_destroy((FileStream *)missing.state);

	AsyncResult directory = fun_stream_create_file_read(
		DIRECTORY_PATH, buffer, 16, FILE_MODE_AUTO);
	fun_async_await(&directory, -1);
	error_expect(directory.error.code == ERROR_CODE_FILE_NOT_REGULAR,
				 "stream_open_directory_is_file_not_regular");
	error_expect(directory.state != NULL,
				 "stream_open_directory_returns_state");

	if (directory.state) {
		FileStream *stream = (FileStream *)directory.state;
		uint64_t bytes_read = 0;
		AsyncResult read = fun_stream_read(stream, &bytes_read);
		fun_async_await(&read, -1);
		error_expect(read.error.code == ERROR_CODE_FILE_NOT_OPEN,
					 "stream_read_after_failed_open_is_file_not_open");
		fun_stream_destroy(stream);
	}

	AsyncResult write_directory = fun_stream_open(
		DIRECTORY_PATH, STREAM_MODE_WRITE, buffer, 16, FILE_MODE_AUTO);
	fun_async_await(&write_directory, -1);
	error_expect(write_directory.error.code == ERROR_CODE_FILE_NOT_REGULAR,
				 "stream_open_directory_write_is_file_not_regular");
	if (write_directory.state) {
		FileStream *stream = (FileStream *)write_directory.state;
		char payload = 'x';
		AsyncResult write = fun_stream_write(stream, (Memory)&payload, 1);
		fun_async_await(&write, -1);
		error_expect(write.error.code == ERROR_CODE_FILE_NOT_OPEN,
					 "stream_write_after_failed_open_is_file_not_open");
		fun_stream_destroy(stream);
	}

	AsyncResult append_directory = fun_stream_open(
		DIRECTORY_PATH, STREAM_MODE_APPEND, buffer, 16, FILE_MODE_AUTO);
	fun_async_await(&append_directory, -1);
	error_expect(append_directory.error.code == ERROR_CODE_FILE_NOT_REGULAR,
				 "stream_open_directory_append_is_file_not_regular");
	if (append_directory.state) {
		FileStream *stream = (FileStream *)append_directory.state;
		char payload = 'x';
		AsyncResult write = fun_stream_write(stream, (Memory)&payload, 1);
		fun_async_await(&write, -1);
		error_expect(write.error.code == ERROR_CODE_FILE_NOT_OPEN,
					 "stream_append_after_failed_open_is_file_not_open");
		fun_stream_destroy(stream);
	}

	FileStream unopened;
	memset(&unopened, 0, sizeof(unopened));
	uint64_t bytes_read = 0;
	AsyncResult read = fun_stream_read(&unopened, &bytes_read);
	fun_async_await(&read, -1);
	error_expect(read.error.code == ERROR_CODE_FILE_NOT_OPEN,
				 "stream_read_unopened_is_file_not_open");

	char data = 'x';
	AsyncResult write = fun_stream_write(&unopened, (Memory)&data, 1);
	fun_async_await(&write, -1);
	error_expect(write.error.code == ERROR_CODE_FILE_NOT_OPEN,
				 "stream_write_unopened_is_file_not_open");

	fun_memory_free(&buffer);
}

int main(void)
{
	fun_console_write_line("Running error taxonomy tests:");

	test_error_result_width();
	test_read_missing_file();
	test_read_past_end();
	test_read_directory();
	test_read_permission_denied();
	test_write_and_append_errors();
	test_lock_missing_file();
	test_lock_contention();
	test_stream_errors();
	run_error_map_tests();

	remove_if_present(MISSING_FILE);
	remove_if_present(SMALL_FILE);

	if (g_failures)
		fun_console_write_line("Error taxonomy tests failed");
	else
		fun_console_write_line("All error taxonomy tests passed");
	fun_console_flush();
	return g_failures ? 1 : 0;
}