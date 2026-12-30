/*
 * Error taxonomy suite: asserts that arch file/stream failures surface as the
 * documented ERROR_CODE_* values instead of raw errno/GetLastError numbers.
 *
 * Shared source: compiles on Windows (MinGW) and Linux without #ifdef.
 * Platform-only mapping rows live in test_map_<platform>.c.
 */
#include "error_map_tests.h"
#include "test_error_seam.h"

#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include "fundamental/stream/stream.h"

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
	test_error_remove_if_present(path);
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

	error_expect(
		ERROR_RESULT_FILE_NOT_FOUND.code == ERROR_CODE_FILE_NOT_FOUND &&
			ERROR_RESULT_FILE_NOT_FOUND.message != NULL &&
			ERROR_RESULT_FILE_NOT_REGULAR.code == ERROR_CODE_FILE_NOT_REGULAR &&
			ERROR_RESULT_FILE_NOT_REGULAR.message != NULL &&
			ERROR_RESULT_FILE_EOF.code == ERROR_CODE_FILE_EOF &&
			ERROR_RESULT_FILE_EOF.message != NULL &&
			ERROR_RESULT_FILE_IO_FAILED.code == ERROR_CODE_FILE_IO_FAILED &&
			ERROR_RESULT_FILE_IO_FAILED.message != NULL &&
			ERROR_RESULT_FILE_NOT_OPEN.code == ERROR_CODE_FILE_NOT_OPEN &&
			ERROR_RESULT_FILE_NOT_OPEN.message != NULL,
		"file_error_result_statics_match_codes");

	error_expect(ERROR_CODE_MEMORY_ALLOCATION_FAILED == 260 &&
					 ERROR_CODE_MEMORY_OPERATION_FAILED == 261 &&
					 ERROR_CODE_INVALID_ARGUMENT == 262,
				 "memory_error_codes_match_documented_values");

	error_expect(ERROR_RESULT_MEMORY_ALLOCATION_FAILED.code ==
						 ERROR_CODE_MEMORY_ALLOCATION_FAILED &&
					 ERROR_RESULT_MEMORY_ALLOCATION_FAILED.message != NULL &&
					 ERROR_RESULT_MEMORY_OPERATION_FAILED.code ==
						 ERROR_CODE_MEMORY_OPERATION_FAILED &&
					 ERROR_RESULT_MEMORY_OPERATION_FAILED.message != NULL &&
					 ERROR_RESULT_INVALID_ARGUMENT.code ==
						 ERROR_CODE_INVALID_ARGUMENT &&
					 ERROR_RESULT_INVALID_ARGUMENT.message != NULL,
				 "memory_error_result_statics_match_codes");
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
	const char *payload = "0123456789abcdef";
	if (!test_error_create_unreadable_file(PERMISSION_FILE, payload, 16)) {
		error_expect(0, "read_permission_denied (setup)");
		return;
	}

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

	FileHandle denied_handle = { 0 };
	ErrorResult denied =
		fun_async_await_result(fun_file_open(&denied_handle, PERMISSION_FILE,
											 FUN_FILE_READ, FILE_MODE_AUTO),
							   -1);
	if (fun_error_is_ok(denied)) {
		fun_console_write_line("skipped stream_open_permission_denied "
							   "(permissions not enforced)");
		(void)fun_async_await_result(fun_file_close(&denied_handle), -1);
	} else {
		error_expect(denied.code == ERROR_CODE_PERMISSION_DENIED,
					 "stream_open_permission_denied");
	}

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
	if (!test_error_create_file(LOCK_FILE, NULL, 0)) {
		error_expect(0, "lock_contention_is_lock_timeout (setup)");
		return;
	}

	FileLockHandle held = { 0 };
	FileLockHandle contender = { 0 };
	ErrorResult first = fun_lock_file(LOCK_FILE, &held);
	if (!fun_error_is_ok(first)) {
		error_expect(0, "lock_contention_is_lock_timeout (first lock)");
		remove_if_present(LOCK_FILE);
		return;
	}

	ErrorResult second = fun_file_lock_with_timeout(LOCK_FILE, 300, &contender);
	error_expect(second.code == ERROR_CODE_LOCK_TIMEOUT,
				 "lock_contention_is_lock_timeout");
	if (second.code == ERROR_CODE_NO_ERROR)
		fun_unlock_file(contender);

	fun_unlock_file(held);
	remove_if_present(LOCK_FILE);
}

static void test_stream_errors(void)
{
	remove_if_present(MISSING_FILE);
	FileHandle missing_handle = { 0 };
	AsyncResult missing = fun_file_open(&missing_handle, MISSING_FILE,
										FUN_FILE_READ, FILE_MODE_AUTO);
	fun_async_await(&missing, -1);
	error_expect(missing.error.code == ERROR_CODE_FILE_NOT_FOUND,
				 "stream_open_missing_is_file_not_found");
	error_expect(!missing_handle.is_open,
				 "stream_open_missing_leaves_handle_closed");

	FileHandle directory_handle = { 0 };
	AsyncResult directory = fun_file_open(&directory_handle, DIRECTORY_PATH,
										  FUN_FILE_READ, FILE_MODE_AUTO);
	fun_async_await(&directory, -1);
	error_expect(directory.error.code == ERROR_CODE_FILE_NOT_REGULAR,
				 "stream_open_directory_is_file_not_regular");
	error_expect(!directory_handle.is_open,
				 "stream_open_directory_returns_closed_state");

	FunFileStreamState directory_state = { 0 };
	FunStream directory_stream = { 0 };
	AsyncResult failed_stream = fun_stream_from_file(
		&directory_state, &directory_handle, &directory_stream);
	fun_async_await(&failed_stream, -1);
	error_expect(failed_stream.error.code == ERROR_CODE_FILE_NOT_OPEN,
				 "stream_read_after_failed_open_is_file_not_open");
	if (directory_handle.is_open)
		(void)fun_async_await_result(fun_file_close(&directory_handle), -1);

	FunStream unopened = { 0 };
	char byte = 0;
	size_t got = 0;
	AsyncResult read = fun_stream_read(&unopened, &byte, 1, &got);
	fun_async_await(&read, -1);
	error_expect(read.error.code == ERROR_CODE_FILE_NOT_OPEN,
				 "stream_read_unopened_is_file_not_open");
}

static void test_notification_callback(String filePath)
{
	(void)filePath;
}

static void test_notification_missing_parent(void)
{
	char missing_parent[256];
	char separator = fun_path_separator();
	char separator_text[2] = { separator, '\0' };
	StringTemplateParam separator_params[] = {
		{ "sep", { .stringValue = separator_text } }
	};
	(void)fun_string_template(
		".${sep}error_taxonomy_missing_notify_dir${sep}out.tmp",
		separator_params, 1, missing_parent, sizeof(missing_parent));
	AsyncResult result = fun_register_file_change_notification(
		missing_parent, test_notification_callback);
	error_expect(result.status == ASYNC_ERROR &&
					 result.error.code == ERROR_CODE_FILE_NOT_FOUND &&
					 result.error.message != NULL,
				 "notification_missing_parent_is_file_not_found");
}

static void test_notification_overlong_path(void)
{
	Memory overlong_memory = allocate_buffer(601);
	Memory boundary_memory = allocate_buffer(513);
	Memory b_memory = allocate_buffer(250);
	Memory c_memory = allocate_buffer(7);
	if (!overlong_memory || !boundary_memory || !b_memory || !c_memory) {
		if (overlong_memory)
			(void)fun_memory_free(&overlong_memory);
		if (boundary_memory)
			(void)fun_memory_free(&boundary_memory);
		if (b_memory)
			(void)fun_memory_free(&b_memory);
		if (c_memory)
			(void)fun_memory_free(&c_memory);
		error_expect(0, "notification_overlong_path_setup");
		return;
	}
	char *overlong = (char *)overlong_memory;
	char *boundary = (char *)boundary_memory;
	char separator = fun_path_separator();

	(void)fun_memory_fill(overlong_memory, 601,
						  (uint64_t)'a' * 0x0101010101010101ULL);
	overlong[0] = '.';
	overlong[1] = separator;
	overlong[600] = '\0';
	AsyncResult result = fun_register_file_change_notification(
		overlong, test_notification_callback);
	error_expect(result.status == ASYNC_ERROR &&
					 result.error.code == ERROR_CODE_PATH_TOO_LONG &&
					 result.state == NULL,
				 "notification_overlong_path_is_path_too_long_without_state");

	/* 511 bytes is the largest accepted path; the missing parent reports
	 * FILE_NOT_FOUND rather than PATH_TOO_LONG. Components stay <=255 so
	 * the OS rejects the missing parent rather than a component length. */
	(void)fun_memory_fill(boundary_memory, 513,
						  (uint64_t)'a' * 0x0101010101010101ULL);
	(void)fun_memory_fill(b_memory, 250, (uint64_t)'b' * 0x0101010101010101ULL);
	(void)fun_memory_fill(c_memory, 7, (uint64_t)'c' * 0x0101010101010101ULL);
	size_t pos = 0;
	boundary[pos++] = '.';
	boundary[pos++] = separator;
	pos += 250;
	boundary[pos++] = separator;
	fun_memory_copy(b_memory, (Memory)(boundary + pos), 250);
	pos += 250;
	boundary[pos++] = separator;
	fun_memory_copy(c_memory, (Memory)(boundary + pos), 7);
	pos += 7;
	boundary[pos] = '\0';
	(void)fun_memory_free(&b_memory);
	(void)fun_memory_free(&c_memory);
	result = fun_register_file_change_notification(boundary,
												   test_notification_callback);
	error_expect(result.status == ASYNC_ERROR &&
					 result.error.code == ERROR_CODE_FILE_NOT_FOUND &&
					 result.state == NULL,
				 "notification_511_byte_path_is_file_not_found");

	/* The exact 512-byte boundary is rejected before touching the OS. */
	boundary[511] = 'c';
	boundary[512] = '\0';
	result = fun_register_file_change_notification(boundary,
												   test_notification_callback);
	error_expect(result.status == ASYNC_ERROR &&
					 result.error.code == ERROR_CODE_PATH_TOO_LONG &&
					 result.state == NULL,
				 "notification_512_byte_path_is_path_too_long");
	(void)fun_memory_free(&overlong_memory);
	(void)fun_memory_free(&boundary_memory);
}

static void test_memory_error_codes(void)
{
	MemoryResult huge = fun_memory_allocate((size_t)-1);
	error_expect(huge.value == NULL &&
					 huge.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED,
				 "allocate_oversized_is_memory_allocation_failed");

	MemoryResult boundary =
		fun_memory_allocate((size_t)-1 - sizeof(size_t) - 4096);
	error_expect(boundary.value == NULL &&
					 boundary.error.code == ERROR_CODE_MEMORY_ALLOCATION_FAILED,
				 "allocate_precheck_boundary_is_memory_allocation_failed");

	Memory original = allocate_buffer(64);
	if (!original) {
		error_expect(0, "reallocate_oversized (setup)");
	} else {
		MemoryResult grown = fun_memory_reallocate(original, (size_t)-1);
		error_expect(grown.value == NULL &&
						 grown.error.code ==
							 ERROR_CODE_MEMORY_ALLOCATION_FAILED,
					 "reallocate_oversized_is_memory_allocation_failed");
		size_tResult originalSize = fun_memory_size(original);
		error_expect(fun_error_is_ok(originalSize.error) &&
						 originalSize.value == 64,
					 "reallocate_oversized_keeps_original_block");
		error_expect(fun_error_is_ok(fun_memory_free(&original).error),
					 "reallocate_oversized_original_is_freeable");
	}

	error_expect(fun_memory_fill(NULL, 8, 0).error.code ==
					 ERROR_CODE_NULL_POINTER,
				 "fill_null_is_null_pointer");

	char source[8] = { 0 };
	char destination[8] = { 0 };
	error_expect(fun_memory_copy(NULL, destination, 8).error.code ==
					 ERROR_CODE_NULL_POINTER,
				 "copy_null_source_is_null_pointer");
	error_expect(fun_memory_copy(source, NULL, 8).error.code ==
					 ERROR_CODE_NULL_POINTER,
				 "copy_null_destination_is_null_pointer");

	size_tResult nullSize = fun_memory_size(NULL);
	error_expect(nullSize.value == 0 &&
					 nullSize.error.code == ERROR_CODE_NULL_POINTER,
				 "size_null_is_null_pointer_with_zero_value");

	MemoryResult nullRealloc = fun_memory_reallocate(NULL, 64);
	error_expect(nullRealloc.value == NULL &&
					 nullRealloc.error.code == ERROR_CODE_NO_ERROR &&
					 nullRealloc.error.message == NULL,
				 "reallocate_null_is_null_with_no_error");
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running error taxonomy tests:");

	test_error_result_width();
	test_memory_error_codes();
	test_notification_missing_parent();
	test_notification_overlong_path();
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