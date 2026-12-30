// Include headers for the fundamental library components
#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include "fundamental/error/error.h"
#include "fundamental/async/async.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define TEST_FILENAME "test_write_file.tmp"
#define TEST_DIR "./"
#define TEST_FILE_PATH ".\\test_write_file.tmp"

#include <windows.h>

typedef struct {
	Write parameters;
	HANDLE file_handle;
	HANDLE mapping_handle;
	LPVOID mapped_view;
	uint64_t adjusted_offset;
	uint64_t original_file_size;
	bool file_extended;
} MMapWriteState;

// --- Mock/Simplified Async Handling for Testing ---
static int g_failures = 0;

#define CHECK_ASSERT(condition)                            \
	do {                                                   \
		if (!(condition)) {                                \
			fun_console_write("FAIL: assertion failed: "); \
			fun_console_write_line(#condition);            \
			g_failures++;                                  \
			return;                                        \
		}                                                  \
	} while (0)

#define GET_FINAL_RESULT(async_result) (async_result.error)
#define ASSERT_NO_ERROR(result) CHECK_ASSERT(GET_FINAL_RESULT(result).code == 0)
#define ASSERT_ERROR(result) CHECK_ASSERT(GET_FINAL_RESULT(result).code != 0)

// Helper function to print test progress
void print_test_result(const char *test_name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(test_name);
}

// Helper function to compare two memory regions
int memoryCompare(const void *s1, const void *s2, size_t n)
{
	return fun_memory_compare((Memory)s1, (Memory)s2, n).value;
}

static void free_file_content(char *content)
{
	Memory memory = content;
	fun_memory_free(&memory);
}

// --- Test File Helper Functions ---

// Reads a file and returns its content in a newly allocated buffer
bool read_file_content(const char *path, char **content, size_t *size)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return false;

	uint64_t file_size = 0;
	bool ok = fun_error_is_ok(
		fun_async_await_result(fun_file_size_of(&handle, &file_size), -1));
	MemoryResult mem = { 0 };
	if (ok) {
		mem = fun_memory_allocate(file_size > 0 ? (size_t)file_size : 1);
		ok = fun_error_is_ok(mem.error);
	}
	size_t got = 0;
	if (ok && file_size > 0)
		ok = fun_error_is_ok(fun_async_await_result(
				 fun_file_read_at(&handle, 0, mem.value, (size_t)file_size,
								  &got),
				 -1)) &&
			 got == (size_t)file_size;
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	if (!ok) {
		if (mem.value != NULL)
			fun_memory_free(&mem.value);
		return false;
	}
	*size = (size_t)file_size;
	*content = (char *)mem.value;
	return true;
}

// Creates a test file with specified content
bool create_test_file(const char *path, const char *content,
					  size_t content_size)
{
	HANDLE handle = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
								FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE)
		return false;

	bool ok = true;
	if (content_size > 0) {
		DWORD written = 0;
		if (!WriteFile(handle, content, (DWORD)content_size, &written, NULL) ||
			(size_t)written != content_size)
			ok = false;
	}

	if (!CloseHandle(handle))
		ok = false;

	if (!ok) {
		(void)DeleteFileA(path);
		return false;
	}

	return true;
}

// Deletes the test file
void delete_test_file(const char *path)
{
	(void)DeleteFileA(path);
}

// --- Test Cases for fun_write_memory_to_file ---

void test_fun_write_memory_to_file_success()
{
	const char *content = "Hello Fundamental Write World!";
	size_t content_size = (size_t)fun_string_length(content);

	// Allocate memory for input data
	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = content_size,
					 .offset = 0,
					 .mode = FILE_MODE_AUTO };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file was written correctly
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == content_size);
	CHECK_ASSERT(memoryCompare(file_content, content, content_size) == 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_success");
}

void test_fun_write_memory_to_file_with_offset()
{
	const char *initial_content = "0123456789ABCDEF";
	const char *new_content = "WRITE";
	size_t initial_size = (size_t)fun_string_length(initial_content);
	size_t new_size = (size_t)fun_string_length(new_content);
	uint64_t offset = 5;

	// Create initial file
	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));

	// Allocate memory for new content
	MemoryResult mem_res = fun_memory_allocate(new_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(new_content), input_buffer, new_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = new_size,
					 .offset = offset };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file content
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == initial_size); // File size shouldn't change

	// Check that data was written at correct offset
	CHECK_ASSERT(memoryCompare(file_content, "01234", 5) ==
				 0); // Before offset unchanged
	CHECK_ASSERT(memoryCompare(file_content + offset, "WRITE", new_size) ==
				 0); // New content at offset
	CHECK_ASSERT(memoryCompare(file_content + offset + new_size, "ABCDEF", 6) ==
				 0); // After unchanged

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_with_offset");
}

void test_fun_write_memory_to_file_extend_file()
{
	const char *initial_content = "Short";
	const char *new_content = "This extends the file beyond its original size";
	size_t initial_size = (size_t)fun_string_length(initial_content);
	size_t new_size = (size_t)fun_string_length(new_content);
	uint64_t offset = 10; // Beyond current file size

	// Create initial file
	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));

	// Allocate memory for new content
	MemoryResult mem_res = fun_memory_allocate(new_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(new_content), input_buffer, new_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = new_size,
					 .offset = offset };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file was extended
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == offset + new_size);

	// Check original content
	CHECK_ASSERT(memoryCompare(file_content, initial_content, initial_size) ==
				 0);
	// Check gap is zero-filled (implementation dependent)
	// Check new content at offset
	CHECK_ASSERT(memoryCompare(file_content + offset, new_content, new_size) ==
				 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_extend_file");
}

void test_fun_write_memory_to_file_new_file()
{
	const char *content = "Creating a new file from scratch!";
	size_t content_size = (size_t)fun_string_length(content);

	// Ensure file doesn't exist
	delete_test_file(TEST_FILE_PATH);

	// Allocate memory for content
	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = content_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file was created and written
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == content_size);
	CHECK_ASSERT(memoryCompare(file_content, content, content_size) == 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_new_file");
}

void test_fun_write_memory_to_file_zero_bytes()
{
	const char *initial_content = "Don't change this content";
	size_t initial_size = (size_t)fun_string_length(initial_content);

	// Create initial file
	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));

	// Allocate minimal memory (even for zero bytes)
	MemoryResult mem_res = fun_memory_allocate(1);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = 0,
					 .offset = 5 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res); // Writing zero bytes should succeed

	// Verify file content is unchanged
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == initial_size);
	CHECK_ASSERT(memoryCompare(file_content, initial_content, initial_size) ==
				 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_zero_bytes");
}

void test_fun_write_memory_to_file_overwrite_complete()
{
	const char *initial_content = "Replace this entirely";
	const char *new_content = "Completely new content!";
	size_t initial_size = (size_t)fun_string_length(initial_content);
	size_t new_size = (size_t)fun_string_length(new_content);

	// Create initial file
	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));

	// Allocate memory for new content
	MemoryResult mem_res = fun_memory_allocate(new_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(new_content), input_buffer, new_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = new_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file content
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));

	// File size should be max of original and new content
	size_t expected_size = (new_size > initial_size) ? new_size : initial_size;
	CHECK_ASSERT(file_size == expected_size);
	CHECK_ASSERT(memoryCompare(file_content, new_content, new_size) == 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_overwrite_complete");
}

void test_fun_write_memory_to_file_large_data()
{
	const size_t large_size = 1024 * 1024; // 1MB

	// Create large data pattern
	MemoryResult mem_res = fun_memory_allocate(large_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;

	// Fill with pattern
	for (size_t i = 0; i < large_size; i++) {
		((char *)input_buffer)[i] = (char)(i % 256);
	}

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = large_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_NO_ERROR(write_res);

	// Verify file content
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == large_size);
	CHECK_ASSERT(memoryCompare(file_content, input_buffer, large_size) == 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_large_data");
}

// --- Error Case Tests ---

void test_fun_write_memory_to_file_null_input_buffer()
{
	Memory null_buffer = NULL;

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = null_buffer,
					 .bytes_to_write = 10,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_ERROR(write_res);

	print_test_result("fun_write_memory_to_file_null_input_buffer");
}

void test_fun_write_memory_to_file_null_file_path()
{
	const char *content = "Test content";
	size_t content_size = (size_t)fun_string_length(content);

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	String null_path = { 0 }; // Or however null string is represented

	Write params = { .file_path = null_path,
					 .input = input_buffer,
					 .bytes_to_write = content_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_ERROR(write_res);

	// Cleanup
	fun_memory_free(&input_buffer);
	print_test_result("fun_write_memory_to_file_null_file_path");
}

void test_fun_write_memory_to_file_invalid_path()
{
	const char *content = "Test content";
	size_t content_size = (size_t)fun_string_length(content);

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	// Use invalid path (directory that doesn't exist)
	const char *invalid_path = "/nonexistent/directory/file.txt";

	Write params = { .file_path = invalid_path,
					 .input = input_buffer,
					 .bytes_to_write = content_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_ERROR(write_res);

	// Cleanup
	fun_memory_free(&input_buffer);
	print_test_result("fun_write_memory_to_file_invalid_path");
}

void test_fun_write_memory_to_file_readonly_file()
{
	const char *initial_content = "Read only content";
	const char *new_content = "Should not be written";
	size_t initial_size = (size_t)fun_string_length(initial_content);
	size_t new_size = (size_t)fun_string_length(new_content);

	// Create file and make it read-only
	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));
	CHECK_ASSERT(SetFileAttributesA(TEST_FILE_PATH, FILE_ATTRIBUTE_READONLY) !=
				 0); // Read-only permission

	MemoryResult mem_res = fun_memory_allocate(new_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(new_content), input_buffer, new_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = new_size,
					 .offset = 0 };

	AsyncResult write_res = fun_write_memory_to_file(params);
	fun_async_await(&write_res, -1);
	ASSERT_ERROR(write_res); // Should fail due to read-only permissions

	// Verify original content is unchanged
	CHECK_ASSERT(SetFileAttributesA(TEST_FILE_PATH, FILE_ATTRIBUTE_NORMAL) !=
				 0); // Restore attributes for cleanup
	char *file_content;
	size_t file_size;
	CHECK_ASSERT(read_file_content(TEST_FILE_PATH, &file_content, &file_size));
	CHECK_ASSERT(file_size == initial_size);
	CHECK_ASSERT(memoryCompare(file_content, initial_content, initial_size) ==
				 0);

	// Cleanup
	free_file_content(file_content);
	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_write_memory_to_file_readonly_file");
}

// --- Ring-based write tests (Windows only) ---

static int g_ring_failures = 0;

static void ring_write_expect(int condition, const char *name)
{
	if (condition) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		return;
	}
	fun_console_write("FAIL: ");
	fun_console_write_line(name);
	g_ring_failures++;
}

static bool file_has_content(const char *path, const void *expected,
							 size_t size)
{
	char *file_content;
	size_t file_size;
	if (!read_file_content(path, &file_content, &file_size))
		return false;
	bool ok = file_size == size &&
			  memoryCompare(file_content, expected, size) == 0;
	free_file_content(file_content);
	return ok;
}

static AsyncResult ring_write(const char *path, void *input, uint64_t bytes,
							  uint64_t offset)
{
	Write params = { .file_path = path,
					 .input = input,
					 .bytes_to_write = bytes,
					 .offset = offset,
					 .mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_write_memory_to_file(params);
	fun_async_await(&result, 5000);
	if (result.error.code == ERROR_CODE_ASYNC_TIMEOUT) {
		/* The ring may still reference the buffer; do not free it. */
		fun_console_write_line(
			"FAIL: ring write timed out (buffer left allocated)");
		ExitProcess(1);
	}
	return result;
}

/*
 * Probe the ring strategy once: 1 = available, 0 = IoRing unavailable on this
 * Windows build, -1 = the probe fixture itself failed.
 */
static int ring_write_probe(void)
{
	MemoryResult mem_res = fun_memory_allocate(1);
	if (fun_error_is_error(mem_res.error))
		return -1;
	((char *)mem_res.value)[0] = 'r';

	delete_test_file(TEST_FILE_PATH);
	AsyncResult result = ring_write(TEST_FILE_PATH, mem_res.value, 1, 0);
	fun_memory_free(&mem_res.value);
	delete_test_file(TEST_FILE_PATH);

	if (result.error.message != NULL &&
		fun_string_compare(result.error.message, "CreateIoRing failed") == 0)
		return 0;
	return result.status == ASYNC_COMPLETED ? 1 : -1;
}

static void test_fun_write_memory_to_file_ring_exact()
{
	const char *content = "Ring write data.";
	size_t content_size = (size_t)fun_string_length(content);
	delete_test_file(TEST_FILE_PATH);

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	AsyncResult result =
		ring_write(TEST_FILE_PATH, input_buffer, content_size, 0);
	ring_write_expect(
		result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error) &&
			file_has_content(TEST_FILE_PATH, content, content_size),
		"fun_write_memory_to_file_ring_exact");

	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_write_memory_to_file_ring_offset()
{
	const char *initial_content = "0123456789ABCDEF";
	const char *new_content = "WRITE";
	size_t initial_size = (size_t)fun_string_length(initial_content);
	size_t new_size = (size_t)fun_string_length(new_content);
	const char *expected = "01234WRITEABCDEF";
	size_t expected_size = (size_t)fun_string_length(expected);
	uint64_t offset = 5;

	CHECK_ASSERT(
		create_test_file(TEST_FILE_PATH, initial_content, initial_size));

	MemoryResult mem_res = fun_memory_allocate(new_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(new_content), input_buffer, new_size);

	AsyncResult result =
		ring_write(TEST_FILE_PATH, input_buffer, new_size, offset);
	ring_write_expect(
		result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error) &&
			file_has_content(TEST_FILE_PATH, expected, expected_size),
		"fun_write_memory_to_file_ring_offset");

	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_write_memory_to_file_ring_missing_dir()
{
	const char *path = ".\\no_such_ring_dir\\file.tmp";
	const char *content = "data";
	size_t content_size = (size_t)fun_string_length(content);

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	AsyncResult result = ring_write(path, input_buffer, content_size, 0);
	ring_write_expect(result.status == ASYNC_ERROR &&
						  result.error.code == ERROR_CODE_FILE_NOT_FOUND,
					  "fun_write_memory_to_file_ring_missing_dir");

	fun_memory_free(&input_buffer);
}

/*
 * A completed poll must already have written the bytes. This cannot force the
 * empty-queue race, but it fails if the race is hit and never false-fails.
 */
static void test_fun_write_memory_to_file_ring_poll_once()
{
	const char *content = "poll-once-write";
	size_t content_size = (size_t)fun_string_length(content);
	delete_test_file(TEST_FILE_PATH);

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input_buffer = mem_res.value;
	fun_memory_copy((Memory)(content), input_buffer, content_size);

	Write params = { .file_path = TEST_FILE_PATH,
					 .input = input_buffer,
					 .bytes_to_write = content_size,
					 .offset = 0,
					 .mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_write_memory_to_file(params);

	int expect = 0;
	if (result.poll == NULL) {
		expect = 0;
	} else {
		AsyncStatus first = result.poll(&result);
		if (first == ASYNC_COMPLETED) {
			expect = fun_error_is_ok(result.error) &&
					 file_has_content(TEST_FILE_PATH, content, content_size);
		} else if (first == ASYNC_ERROR) {
			expect = 0;
		} else {
			fun_async_await(&result, 5000);
			expect = result.status == ASYNC_COMPLETED &&
					 fun_error_is_ok(result.error) &&
					 file_has_content(TEST_FILE_PATH, content, content_size);
		}
	}
	ring_write_expect(expect, "fun_write_memory_to_file_ring_poll_once");

	fun_memory_free(&input_buffer);
	delete_test_file(TEST_FILE_PATH);
}

/*
 * Four ring writes to distinct files, all submitted before any poll and polled
 * in reverse order. Each result must be its own completion and each file must
 * hold only its own data. The IoRing completes cached writes during submit, so
 * this asserts correct behaviour rather than reproducing an interleaving.
 */
#define WRITE_ROUTE_COUNT 4
#define WRITE_ROUTE_SIZE 128

static void fill_write_pattern(char *buffer, size_t size, char seed)
{
	for (size_t i = 0; i < size; i++)
		buffer[i] = (char)(seed + (i % 7));
}

static AsyncStatus write_poll_to_end(AsyncResult *result, int max_polls)
{
	if (result->poll == NULL)
		return result->status;
	AsyncStatus status = result->status;
	for (int i = 0; i < max_polls; i++) {
		status = result->poll(result);
		if (status != ASYNC_PENDING)
			break;
		Sleep(1);
	}
	return status;
}

static void test_fun_write_memory_to_file_ring_routes_by_owner()
{
	char paths[WRITE_ROUTE_COUNT][40];
	char expected[WRITE_ROUTE_COUNT][WRITE_ROUTE_SIZE];
	Memory input[WRITE_ROUTE_COUNT];
	AsyncResult results[WRITE_ROUTE_COUNT];
	bool ok = true;
	bool all_terminal = true;

	for (int i = 0; i < WRITE_ROUTE_COUNT; i++) {
		StringTemplateParam template_params[] = { { "i", { .intValue = i } } };
		fun_string_template(".\\test_write_route_#{i}.tmp", template_params, 1,
							paths[i], sizeof(paths[i]));
		delete_test_file(paths[i]);
		fill_write_pattern(expected[i], WRITE_ROUTE_SIZE, (char)('A' + i));

		MemoryResult mem_res = fun_memory_allocate(WRITE_ROUTE_SIZE);
		CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
		input[i] = mem_res.value;
		fun_memory_copy((Memory)expected[i], input[i], WRITE_ROUTE_SIZE);

		Write params = { .file_path = paths[i],
						 .input = input[i],
						 .bytes_to_write = WRITE_ROUTE_SIZE,
						 .offset = 0,
						 .mode = FILE_MODE_RING_BASED };
		results[i] = fun_write_memory_to_file(params);
	}

	for (int i = WRITE_ROUTE_COUNT - 1; i >= 0; i--) {
		AsyncStatus status = write_poll_to_end(&results[i], 5000);
		if (status == ASYNC_PENDING) {
			/* Not terminal: the transfer may still read the input buffer, so
			   it is leaked rather than freed below. */
			all_terminal = false;
		}
		ok = ok && status == ASYNC_COMPLETED &&
			 fun_error_is_ok(results[i].error) &&
			 file_has_content(paths[i], expected[i], WRITE_ROUTE_SIZE);
	}
	ring_write_expect(ok, "fun_write_memory_to_file_ring_routes_by_owner");

	for (int i = 0; i < WRITE_ROUTE_COUNT; i++) {
		if (all_terminal) {
			fun_memory_free(&input[i]);
			delete_test_file(paths[i]);
		}
	}
}

// --- Main Test Runner ---

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file write module tests:");

	// Basic functionality tests
	test_fun_write_memory_to_file_success();
	test_fun_write_memory_to_file_with_offset();
	test_fun_write_memory_to_file_extend_file();
	test_fun_write_memory_to_file_new_file();
	test_fun_write_memory_to_file_zero_bytes();
	test_fun_write_memory_to_file_overwrite_complete();
	test_fun_write_memory_to_file_large_data();

	// Error case tests
	test_fun_write_memory_to_file_null_input_buffer();
	test_fun_write_memory_to_file_null_file_path();
	test_fun_write_memory_to_file_invalid_path();
	test_fun_write_memory_to_file_readonly_file();

	int ring = ring_write_probe();
	if (ring > 0) {
		test_fun_write_memory_to_file_ring_exact();
		test_fun_write_memory_to_file_ring_offset();
		test_fun_write_memory_to_file_ring_missing_dir();
		test_fun_write_memory_to_file_ring_poll_once();
		test_fun_write_memory_to_file_ring_routes_by_owner();
	} else if (ring == 0) {
		fun_console_write_line("skipped ring tests (IoRing unavailable)");
	} else {
		ring_write_expect(0, "fun_write_ring_probe_fixture");
	}

	if (g_failures != 0 || g_ring_failures != 0) {
		char count[32];
		fun_string_from_int((int64_t)(g_failures + g_ring_failures), 10, count,
							sizeof(count));
		fun_console_write(count);
		fun_console_write_line(" file write test(s) failed");
		fun_console_flush();
		return 1;
	}

	fun_console_write_line("All file write tests passed!");
	fun_console_flush();
	return 0;
}
