#include <stdint.h>
#include <stdbool.h>

// Include headers for the fundamental library components being tested or used
#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include "fundamental/error/error.h"
#include "fundamental/async/async.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define TEST_FILENAME "test_read_file.tmp"
#define TEST_DIR "./"
#define TEST_FILE_PATH ".\\test_read_file.tmp"

/*
 * White-box include: the read suite checks the completion registry's
 * cancel/reap contract directly, because a genuinely pending ring transfer
 * cannot be produced through the public API. Pin the Windows version macros
 * before <windows.h> so winbase.h and ioringcompat.h agree on the
 * FILE_WRITE_FLAGS / FILE_FLUSH_MODE declarations.
 */
#include "../../arch/file/windows-amd64/ring_ntddi.h"
#include <windows.h>
#include "../../arch/file/windows-amd64/ring_shared.h"

typedef struct {
	Read parameters;
	HANDLE file_handle;
	HANDLE mapping_handle;
	LPVOID mapped_view;
	uint64_t adjusted_offset;
	Memory output_buffer;
} MMapState;

// --- Mock/Simplified Async Handling for Testing ---
// In a real scenario, this would interact with your async subsystem.
// For testing, we might simulate blocking completion or have a test-specific
// synchronous implementation. Here, we assume AsyncResult directly contains
// the final Error or can be waited upon simply.
// Let's assume a function `fun_async_wait_result` exists for testing.
// ErrorResult fun_async_wait_result(AsyncResult async_result); // Placeholder

// For simplicity in this example, we'll assume the AsyncResult returned
// *immediately* contains the final status for testing purposes.
// Adapt this based on your actual async implementation.
#define GET_FINAL_RESULT(async_result) (async_result.error)

static int g_failures = 0;

// Helper macro to check if an error occurred in the final result
#define ASSERT_NO_ERROR(result) CHECK_ASSERT(GET_FINAL_RESULT(result).code == 0)
#define ASSERT_ERROR(result) CHECK_ASSERT(GET_FINAL_RESULT(result).code != 0)

#define CHECK_ASSERT(condition)                            \
	do {                                                   \
		if (!(condition)) {                                \
			fun_console_write("FAIL: assertion failed: "); \
			fun_console_write_line(#condition);            \
			g_failures++;                                  \
			return;                                        \
		}                                                  \
	} while (0)

// Helper function to print test progress
void print_test_result(const char *test_name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(test_name);
}

// Helper function to compare two memory regions (from example)
int memoryCompare(const void *s1, const void *s2, size_t n)
{
	return fun_memory_compare((Memory)s1, (Memory)s2, n).value;
}

// --- Test File Helper Functions ---

// Creates a test file with specified content. Returns true on success.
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

// Deletes the test file.
void delete_test_file(const char *path)
{
	(void)DeleteFileA(path);
}

// --- Test Cases for fun_read_file_in_memory ---

void test_fun_read_file_in_memory_success()
{
	const char *content = "Hello Fundamental World!";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(content_size + 1);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	Read params = {
		.file_path = TEST_FILE_PATH,
		.output = buffer,
		.bytes_to_read = content_size,
		.offset = 0,
		.mode = FILE_MODE_AUTO // Or specific mode if testing that
	};

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	ASSERT_NO_ERROR(read_res);
	CHECK_ASSERT(memoryCompare(buffer, content, content_size) == 0);
	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_success");
}

void test_fun_read_file_in_memory_partial_start()
{
	const char *content = "Read only the first part.";
	size_t content_size = (size_t)fun_string_length(content);
	size_t bytes_to_read = 10;
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = 0 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	ASSERT_NO_ERROR(read_res);
	CHECK_ASSERT(memoryCompare(buffer, content, bytes_to_read) == 0);

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_partial_start");
}

void test_fun_read_file_in_memory_partial_offset()
{
	const char *content = "Start reading from an offset.";
	size_t content_size = (size_t)fun_string_length(content);
	uint64_t offset = 6; // Start at "reading"
	size_t bytes_to_read = 7; // Read "reading"
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = offset };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	ASSERT_NO_ERROR(read_res);
	CHECK_ASSERT(memoryCompare(buffer, content + offset, bytes_to_read) == 0);

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_partial_offset");
}

void test_fun_read_file_in_memory_empty_file()
{
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, "", 0)); // Create empty file

	size_t bytes_to_read = 10; // Try to read from empty file
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	// Fill buffer to ensure read doesn't leave old data if it reads 0 bytes
	(void)fun_memory_fill(buffer, bytes_to_read, 0xAAAAAAAAAAAAAAAAULL);

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = 0 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Reading past EOF is not necessarily an error, but should read 0 bytes.
	// The function API (.bytes_to_read REQUIRED - Exact bytes to read) implies
	// it might be an error if fewer bytes than requested are read.
	// Let's assume it's an error in this fundamental library context.
	ASSERT_ERROR(read_res);
	// Or, if reading 0 bytes successfully is expected:
	// ASSERT_NO_ERROR(read_res);
	// Check that buffer remains unchanged or check a returned 'bytes_read' value if API provided one.

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_empty_file");
}

void test_fun_read_file_in_memory_read_zero_bytes()
{
	const char *content = "Read zero bytes from this.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t bytes_to_read = 0;
	MemoryResult mem_res = fun_memory_allocate(1); // Allocate dummy byte
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	((char *)buffer)[0] = 'X'; // Mark buffer

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer, // Pass valid buffer even for 0 bytes
					.bytes_to_read = bytes_to_read,
					.offset = 5 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	// Reading zero bytes should succeed and do nothing.
	fun_async_await(&read_res, -1);
	ASSERT_NO_ERROR(read_res);
	CHECK_ASSERT(((char *)buffer)[0] == 'X'); // Buffer should be untouched

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_read_zero_bytes");
}

void test_fun_read_file_in_memory_offset_beyond_eof()
{
	const char *content = "Offset beyond EOF.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t bytes_to_read = 10;
	uint64_t offset = content_size + 5; // Offset past end of file
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	(void)fun_memory_fill(buffer, bytes_to_read,
						  0xBBBBBBBBBBBBBBBBULL); // Fill buffer

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = offset };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Attempting to read starting past EOF. Should likely fail as exact bytes are required.
	ASSERT_ERROR(read_res);
	CHECK_ASSERT(GET_FINAL_RESULT(read_res).code == ERROR_CODE_FILE_EOF);
	// Or, if reading 0 bytes is expected:
	// ASSERT_NO_ERROR(read_res);
	// CHECK_ASSERT(... buffer is unchanged or check bytes read result ...);

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_offset_beyond_eof");
}

void test_fun_read_file_in_memory_read_beyond_eof()
{
	const char *content = "Read beyond EOF.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	uint64_t offset = 10; // "beyond EOF." (12 chars)
	size_t bytes_to_read = 20; // Request more than available
	size_t actual_available = content_size - offset; // Should be 12

	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read, // Requesting exact 20 bytes
					.offset = offset };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Since the API requires reading the *exact* number of bytes,
	// reading fewer bytes than requested should be an error.
	ASSERT_ERROR(read_res);
	CHECK_ASSERT(GET_FINAL_RESULT(read_res).code == ERROR_CODE_FILE_EOF);
	// If the API allowed partial reads, the check would be:
	// ASSERT_NO_ERROR(read_res);
	// // Check that only actual_available bytes were read and buffer content is correct
	// CHECK_ASSERT(memoryCompare(buffer, content + offset, actual_available) == 0);
	// // Need a way to know how many bytes were *actually* read if API supports it.

	// Cleanup
	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_read_beyond_eof");
}

void test_fun_read_file_in_memory_non_existent_file()
{
	delete_test_file(TEST_FILE_PATH); // Ensure it doesn't exist

	size_t bytes_to_read = 10;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = 0 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Should fail because the file doesn't exist.
	ASSERT_ERROR(read_res);
	CHECK_ASSERT(GET_FINAL_RESULT(read_res).code == ERROR_CODE_FILE_NOT_FOUND);

	// Cleanup
	fun_memory_free(&buffer);
	// No need to delete file here
	print_test_result("fun_read_file_in_memory_non_existent_file");
}

void test_fun_read_file_in_memory_null_output_buffer()
{
	const char *content = "Test null buffer.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	// Intentionally set output buffer pointer to NULL
	Memory null_buffer_ptr = NULL;

	Read params = { .file_path = TEST_FILE_PATH,
					.output = null_buffer_ptr, // Pass address of NULL pointer
					.bytes_to_read = 5,
					.offset = 0 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Should fail due to NULL buffer.
	ASSERT_ERROR(read_res);
	CHECK_ASSERT(null_buffer_ptr ==
				 NULL); // Ensure the pointer itself wasn't modified

	// Test with the pointer *to* the Memory variable being NULL
	// This depends on how NULL checks are done internally.
	// If the function dereferences `parameters.output` before checking
	// the Memory variable it points to, this could crash.
	// If it checks `parameters.output` itself first, it might handle it.
	// Let's assume passing NULL for the 'output' field causes the error.
	Read params_null_output_field = {
		.file_path = TEST_FILE_PATH,
		.output = NULL, // Pass NULL directly for the pointer-to-Memory
		.bytes_to_read = 5,
		.offset = 0
	};
	// This call's behavior depends heavily on implementation details
	// and might even be considered undefined behavior if not handled explicitly.
	// Assuming it's designed to handle `output == NULL` as an error:
	// read_res = fun_read_file_in_memory(params_null_output_field);
	// ASSERT_ERROR(read_res);

	// Cleanup
	delete_test_file(TEST_FILE_PATH);
	print_test_result("fun_read_file_in_memory_null_output_buffer");
}

void test_fun_read_file_in_memory_null_file_path()
{
	// Use a valid buffer setup
	size_t bytes_to_read = 10;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	// Create a NULL String (assuming String has identifiable null state)
	String null_path = { 0 }; // Or however a null/invalid string is represented

	Read params = { .file_path = null_path, // Use the null String
					.output = buffer,
					.bytes_to_read = bytes_to_read,
					.offset = 0 };

	AsyncResult read_res = fun_read_file_in_memory(params);
	fun_async_await(&read_res, -1);
	// Should fail due to null/invalid file path.
	ASSERT_ERROR(read_res);

	// Cleanup
	fun_memory_free(&buffer);
	print_test_result("fun_read_file_in_memory_null_file_path");
}

// --- Ring-based read tests (Windows only) ---
//
// These follow tests/fileRead/test_linux.c's harness rather than the CHECK_ASSERT()
// style above: each case returns nothing, reports GREEN_CHECK or FAIL, and
// cli_main() counts the failures so the suite exits non-zero.

static int g_ring_failures = 0;

static AsyncResult ring_read(const char *path, void *buffer, uint64_t bytes,
							 uint64_t offset)
{
	Read params = { .file_path = path,
					.output = buffer,
					.bytes_to_read = bytes,
					.offset = offset,
					.mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_read_file_in_memory(params);
	fun_async_await(&result, 5000);
	if (result.error.code == ERROR_CODE_ASYNC_TIMEOUT) {
		/*
		 * The ring may still write into the buffer until a later drain reaps
		 * the cancelled request. Do not free it: end the suite.
		 */
		fun_console_write_line(
			"FAIL: ring read timed out (buffer left allocated)");
		ExitProcess(1);
	}
	return result;
}

static void ring_expect(int condition, const char *name)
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

/*
 * Probe the ring strategy once: 1 = available, 0 = IoRing unavailable on this
 * Windows build, -1 = the probe fixture itself failed. An unavailable IoRing
 * reports the "CreateIoRing failed" setup error; the ring cases then skip
 * instead of failing.
 */
static int ring_probe(void)
{
	const char *content = "ring";
	size_t len = (size_t)fun_string_length(content);
	if (!create_test_file(TEST_FILE_PATH, content, len))
		return -1;

	MemoryResult mem_res = fun_memory_allocate(len);
	if (fun_error_is_error(mem_res.error)) {
		delete_test_file(TEST_FILE_PATH);
		return -1;
	}

	AsyncResult result = ring_read(TEST_FILE_PATH, mem_res.value, len, 0);
	bool unavailable =
		result.error.message != NULL &&
		fun_string_compare(result.error.message, "CreateIoRing failed") == 0;
	bool completed = result.status == ASYNC_COMPLETED;
	fun_memory_free(&mem_res.value);
	delete_test_file(TEST_FILE_PATH);
	if (unavailable)
		return 0;
	return completed ? 1 : -1;
}

static void test_fun_read_file_ring_exact()
{
	const char *content = "Ring exact read.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result = ring_read(TEST_FILE_PATH, buffer, content_size, 0);
	ring_expect(result.status == ASYNC_COMPLETED &&
					fun_error_is_ok(result.error) &&
					fun_memory_compare((Memory)(buffer), (Memory)(content),
									   content_size)
							.value == 0,
				"fun_read_file_ring_exact");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_offset_inside()
{
	const char *content = "0123456789";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t offset = 3;
	size_t bytes_to_read = 4;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result =
		ring_read(TEST_FILE_PATH, buffer, bytes_to_read, offset);
	ring_expect(
		result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error) &&
			fun_memory_compare((Memory)(buffer), (Memory)(content + offset),
							   bytes_to_read)
					.value == 0,
		"fun_read_file_ring_offset_inside");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

/*
 * A completed poll must already have delivered the bytes. The first poll can
 * land before the I/O finishes, and the old code then consumed an empty queue
 * record and reported success with an untouched buffer. This cannot force that
 * race, but it fails if the race is hit and never false-fails.
 */
static void test_fun_read_file_ring_poll_once()
{
	const char *content = "poll once";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(content_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	(void)fun_memory_fill(buffer, content_size, 0xAAAAAAAAAAAAAAAAULL);

	Read params = { .file_path = TEST_FILE_PATH,
					.output = buffer,
					.bytes_to_read = content_size,
					.offset = 0,
					.mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_read_file_in_memory(params);
	AsyncStatus first;
	if (result.poll == NULL || result.status != ASYNC_PENDING) {
		first = result.status;
	} else {
		first = result.poll(&result);
	}

	bool expect;
	if (first == ASYNC_COMPLETED) {
		expect = fun_error_is_ok(result.error) &&
				 fun_memory_compare((Memory)(buffer), (Memory)(content),
									content_size)
						 .value == 0;
	} else if (first == ASYNC_ERROR) {
		expect = false;
	} else {
		fun_async_await(&result, 5000);
		expect = result.status == ASYNC_COMPLETED &&
				 fun_error_is_ok(result.error) &&
				 fun_memory_compare((Memory)(buffer), (Memory)(content),
									content_size)
						 .value == 0;
	}
	ring_expect(expect, "fun_read_file_ring_poll_once");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_short_read()
{
	const char *content = "ABCD";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t bytes_to_read = 16;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result = ring_read(TEST_FILE_PATH, buffer, bytes_to_read, 0);
	ring_expect(result.status == ASYNC_ERROR &&
					result.error.code == ERROR_CODE_FILE_EOF,
				"fun_read_file_ring_short_read");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_offset_past_eof()
{
	const char *content = "tiny";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t bytes_to_read = 4;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result =
		ring_read(TEST_FILE_PATH, buffer, bytes_to_read, content_size + 6);
	ring_expect(result.status == ASYNC_ERROR &&
					result.error.code == ERROR_CODE_FILE_EOF,
				"fun_read_file_ring_offset_past_eof");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_offset_at_eof()
{
	const char *content = "tiny";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	size_t bytes_to_read = 4;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result =
		ring_read(TEST_FILE_PATH, buffer, bytes_to_read, content_size);
	ring_expect(result.status == ASYNC_ERROR &&
					result.error.code == ERROR_CODE_FILE_EOF,
				"fun_read_file_ring_offset_at_eof");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_empty_file()
{
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, "", 0));

	size_t bytes_to_read = 8;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result = ring_read(TEST_FILE_PATH, buffer, bytes_to_read, 0);
	ring_expect(result.status == ASYNC_ERROR &&
					result.error.code == ERROR_CODE_FILE_EOF,
				"fun_read_file_ring_empty_file");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_zero_bytes()
{
	const char *content = "Read zero bytes from this.";
	size_t content_size = (size_t)fun_string_length(content);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, content, content_size));

	MemoryResult mem_res = fun_memory_allocate(1);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	((char *)buffer)[0] = 'X';

	AsyncResult result = ring_read(TEST_FILE_PATH, buffer, 0, 5);
	ring_expect(result.status == ASYNC_COMPLETED &&
					fun_error_is_ok(result.error) && ((char *)buffer)[0] == 'X',
				"fun_read_file_ring_zero_bytes");

	fun_memory_free(&buffer);
	delete_test_file(TEST_FILE_PATH);
}

static void test_fun_read_file_ring_missing_file()
{
	delete_test_file(TEST_FILE_PATH);

	size_t bytes_to_read = 4;
	MemoryResult mem_res = fun_memory_allocate(bytes_to_read);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;

	AsyncResult result = ring_read(TEST_FILE_PATH, buffer, bytes_to_read, 0);
	ring_expect(result.status == ASYNC_ERROR &&
					result.error.code == ERROR_CODE_FILE_NOT_FOUND,
				"fun_read_file_ring_missing_file");

	fun_memory_free(&buffer);
}

// --- Ring completion routing (issue #26) ---
//
// Every ring strategy shares one completion queue per operation kind. These
// cases cover the two defects that sharing produced: a request could consume
// another request's record, and a cancelled request's record could complete
// somebody else.

/*
 * Fault injection for the ring submit path. SubmitIoRing is a kernel32 export;
 * this definition satisfies the symbol for the whole test binary, so the library
 * under test calls it, and it forwards to the real export unless a fault is
 * armed. The library is not modified: a post-build submit failure cannot be
 * produced through the file API any other way.
 */
typedef HRESULT(WINAPI *SubmitIoRingFn)(HIORING, UINT32, UINT32, UINT32 *);

static SubmitIoRingFn real_submit_io_ring;
/* 0 = none, 1 = submit then fail, 2 = fail without submitting. */
static int g_submit_fault;

HRESULT WINAPI SubmitIoRing(HIORING ring, UINT32 wait_operations,
							UINT32 milliseconds, UINT32 *submitted)
{
	if (!real_submit_io_ring)
		real_submit_io_ring = (SubmitIoRingFn)GetProcAddress(
			GetModuleHandleA("kernel32.dll"), "SubmitIoRing");

	if (g_submit_fault == 1) {
		real_submit_io_ring(ring, wait_operations, milliseconds, submitted);
		return E_FAIL;
	}
	if (g_submit_fault == 2) {
		if (submitted)
			*submitted = 0;
		return E_FAIL;
	}
	return real_submit_io_ring(ring, wait_operations, milliseconds, submitted);
}

/*
 * Second interposition: hide a number of pops so a request's completion stays
 * queued while its own poll sees an empty queue. That lets a test drain the
 * record into another request's slot before that request is cancelled, which is
 * the only way to reach the slot-filled cancellation path deterministically.
 */
typedef HRESULT(WINAPI *PopIoRingCompletionFn)(HIORING, IORING_CQE *);

static PopIoRingCompletionFn real_pop_io_ring_completion;
static int g_hide_pops;

HRESULT WINAPI PopIoRingCompletion(HIORING ring, IORING_CQE *cqe)
{
	if (!real_pop_io_ring_completion)
		real_pop_io_ring_completion = (PopIoRingCompletionFn)GetProcAddress(
			GetModuleHandleA("kernel32.dll"), "PopIoRingCompletion");

	if (g_hide_pops > 0) {
		g_hide_pops--;
		return S_FALSE;
	}
	return real_pop_io_ring_completion(ring, cqe);
}

static DWORD current_handle_count(void)
{
	DWORD count = 0;
	GetProcessHandleCount(GetCurrentProcess(), &count);
	return count;
}

#define ROUTE_FILE_A ".\\test_read_route_a.tmp"
#define ROUTE_FILE_B ".\\test_read_route_b.tmp"
#define ROUTE_SIZE 64
#define RING_PIPE_PATH "\\\\.\\pipe\\fundamental_ring_cancel_probe"

static AsyncResult ring_start(const char *path, void *buffer, uint64_t bytes,
							  uint64_t offset, FileMode mode,
							  FileAdaptiveState *adaptive)
{
	Read params = { .file_path = path,
					.output = buffer,
					.bytes_to_read = bytes,
					.offset = offset,
					.mode = mode,
					.adaptive = adaptive };
	return fun_read_file_in_memory(params);
}

/* Poll a non-cancelling result until it is terminal or the poll budget ends. */
static AsyncStatus ring_poll_to_end(AsyncResult *result, int max_polls)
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

static void fill_pattern(char *buffer, size_t size, char seed)
{
	for (size_t i = 0; i < size; i++)
		buffer[i] = (char)(seed + (i % 7));
}

static bool matches_pattern(const char *buffer, size_t size, char seed)
{
	for (size_t i = 0; i < size; i++) {
		if (buffer[i] != (char)(seed + (i % 7)))
			return false;
	}
	return true;
}

/*
 * Two requests are in flight on one ring; the first one's record is queued and
 * left unpolled while the second is polled first. The transfers differ in size
 * (8 bytes vs 64): if the second request consumes the first one's record it sees
 * a short completion and reports a false FILE_EOF, so this case fails on the
 * pre-routing code. Each result must report its own status and its own data.
 */
static void test_fun_read_file_ring_routes_by_owner(bool adaptive_mode)
{
	const size_t short_size = 8;
	const size_t long_size = 64;
	char short_content[8];
	char long_content[64];
	fill_pattern(short_content, short_size, 'A');
	fill_pattern(long_content, long_size, 'B');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_A, short_content, short_size));
	CHECK_ASSERT(create_test_file(ROUTE_FILE_B, long_content, long_size));

	FileMode mode = adaptive_mode ? FILE_MODE_AUTO : FILE_MODE_RING_BASED;
	FileAdaptiveState adaptive = { .iops_ema = 1000.0f, .last_op_ns = 1 };

	MemoryResult short_mem = fun_memory_allocate(short_size);
	MemoryResult long_mem = fun_memory_allocate(long_size);
	CHECK_ASSERT(short_mem.error.code == 0 && long_mem.error.code == 0);
	Memory short_buffer = short_mem.value;
	Memory long_buffer = long_mem.value;
	(void)fun_memory_fill(short_buffer, short_size, 0xEEEEEEEEEEEEEEEEULL);
	(void)fun_memory_fill(long_buffer, long_size, 0xEEEEEEEEEEEEEEEEULL);

	/* The short request's record is queued and left unpolled. */
	AsyncResult short_read = ring_start(ROUTE_FILE_A, short_buffer, short_size,
										0, mode,
										adaptive_mode ? &adaptive : NULL);
	Sleep(100);
	AsyncResult long_read = ring_start(ROUTE_FILE_B, long_buffer, long_size, 0,
									   mode, adaptive_mode ? &adaptive : NULL);

	AsyncStatus long_status = ring_poll_to_end(&long_read, 5000);
	AsyncStatus short_status = ring_poll_to_end(&short_read, 5000);

	bool ok =
		long_status == ASYNC_COMPLETED && fun_error_is_ok(long_read.error) &&
		matches_pattern(long_buffer, long_size, 'B') &&
		short_status == ASYNC_COMPLETED && fun_error_is_ok(short_read.error) &&
		matches_pattern(short_buffer, short_size, 'A');
	ring_expect(ok, adaptive_mode ?
						"fun_read_file_ring_routes_by_owner_adaptive" :
						"fun_read_file_ring_routes_by_owner");

	/* Free only buffers whose transfer is over, and do not try to delete a file
	   whose ring handle may still be open. */
	if (short_status != ASYNC_PENDING)
		fun_memory_free(&short_buffer);
	if (long_status != ASYNC_PENDING)
		fun_memory_free(&long_buffer);
	if (short_status != ASYNC_PENDING && long_status != ASYNC_PENDING) {
		delete_test_file(ROUTE_FILE_A);
		delete_test_file(ROUTE_FILE_B);
	}
}

/*
 * Cancelling at the await deadline must stop exposing the request state, and a
 * later ring read must not receive the cancelled request's completion. The
 * cancellation branch is only reachable when the transfer has not landed in the
 * completion queue yet, which a cached read can beat, so the case reports what
 * it exercised instead of failing.
 */
static void test_fun_read_file_ring_cancel_releases_request()
{
	char content[ROUTE_SIZE];
	fill_pattern(content, ROUTE_SIZE, 'C');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_A, content, ROUTE_SIZE));

	MemoryResult mem_res = fun_memory_allocate(ROUTE_SIZE);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	(void)fun_memory_fill(buffer, ROUTE_SIZE, 0xEEEEEEEEEEEEEEEEULL);

	AsyncResult result = ring_start(ROUTE_FILE_A, buffer, ROUTE_SIZE, 0,
									FILE_MODE_RING_BASED, NULL);
	bool created = result.poll != NULL;
	voidResult awaited = created ? fun_async_await(&result, 0) :
								   (voidResult){ .error = result.error };
	/*
	 * The result must no longer expose the operation state. A terminal poll
	 * (file_poll_terminal) may remain so the result stays await-safe; what must
	 * be gone is the operation state it pointed at.
	 */
	bool state_cleared = result.state == NULL;
	bool deletable = !created;
	bool ok;

	if (!created) {
		ok = false;
	} else if (awaited.error.code == ERROR_CODE_ASYNC_TIMEOUT) {
		/* The buffer stays allocated: the transfer may still be writing into
		   it until a later drain reaps the cancelled record. It is leaked on
		   purpose, like ring_read() does after a timeout. */
		MemoryResult later_mem = fun_memory_allocate(ROUTE_SIZE);
		CHECK_ASSERT(later_mem.error.code == 0 && later_mem.value != NULL);
		Memory later_buffer = later_mem.value;
		AsyncResult later = ring_start(ROUTE_FILE_A, later_buffer, ROUTE_SIZE,
									   0, FILE_MODE_RING_BASED, NULL);
		bool later_created = later.poll != NULL;
		AsyncStatus later_status =
			later_created ? ring_poll_to_end(&later, 5000) : ASYNC_ERROR;
		ok = later_created && state_cleared &&
			 later_status == ASYNC_COMPLETED && fun_error_is_ok(later.error) &&
			 matches_pattern(later_buffer, ROUTE_SIZE, 'C');
		fun_console_write_line("cancelled ring read: timeout path exercised");
		if (later_status == ASYNC_COMPLETED) {
			fun_memory_free(&later_buffer);
			/* The later read's drains reaped the cancelled request, so its
			   handle is closed and the file can be deleted. */
			deletable = true;
		}
	} else {
		ok = state_cleared && result.status == ASYNC_COMPLETED &&
			 fun_error_is_ok(result.error) &&
			 matches_pattern(buffer, ROUTE_SIZE, 'C');
		fun_console_write_line(
			"cancelled ring read: transfer beat the cancellation, "
			"cancellation path not exercised");
		fun_memory_free(&buffer);
		deletable = true;
	}
	ring_expect(ok, "fun_read_file_ring_cancel_releases_request");

	if (deletable)
		delete_test_file(ROUTE_FILE_A);
}

/*
 * White-box: a completion can be drained into a request's slot before that
 * request is cancelled, and then no further record arrives for its id. The
 * cancellation must still release it, and it must never release a live request
 * whose slot is filled.
 */
static int g_released_requests = 0;

static void count_request_release(void *owner)
{
	(void)owner;
	g_released_requests++;
}

static void test_fun_read_file_ring_reaps_cancelled_request()
{
	RingShared shared = { 0 };
	ErrorResult ensure = ring_shared_ensure(&shared, IORING_VERSION_1);
	if (fun_error_is_error(ensure)) {
		ring_expect(0, "fun_read_file_ring_reaps_cancelled_request");
		return;
	}

	RingRequest cancelled = { 0 };
	RingRequest live = { 0 };
	ring_shared_init_request(&cancelled, count_request_release, &cancelled);
	ring_shared_init_request(&live, count_request_release, &live);
	cancelled.id = 101;
	cancelled.has_completion = true;
	live.id = 102;
	live.has_completion = true;

	ring_shared_lock(&shared);
	ring_shared_register(&shared, &cancelled);
	ring_shared_register(&shared, &live);
	ring_shared_unlock(&shared);

	g_released_requests = 0;
	ring_shared_cancel(&shared, &cancelled);
	bool cancelled_released = g_released_requests == 1;
	bool live_kept = shared.pending == &live;

	IORING_CQE completion = { 0 };
	ErrorResult poll_error = ERROR_RESULT_NO_ERROR;
	AsyncStatus live_status =
		ring_shared_poll(&shared, &live, &completion, &poll_error);
	bool live_completed = live_status == ASYNC_COMPLETED;

	ring_shared_unregister(&shared, &live);
	/* The registry has no teardown helper (library contexts live until process
	   exit); this white-box ring is closed here so a test run leaks no handle. */
	CloseIoRing(shared.handle);
	ring_expect(cancelled_released && live_kept && live_completed &&
					shared.pending == NULL,
				"fun_read_file_ring_reaps_cancelled_request");
}

/*
 * Named-pipe read: a ring read on a pipe with no data is genuinely pending, so
 * this is the only public-API way to reach the await cancellation path. It must
 * time out, stop exposing the request state, and leave a later ring read
 * correct once the cancelled transfer completes.
 */
static void test_fun_read_file_ring_cancel_by_pipe()
{
	HANDLE server = CreateNamedPipeA(RING_PIPE_PATH, PIPE_ACCESS_DUPLEX,
									 PIPE_TYPE_BYTE | PIPE_WAIT,
									 PIPE_UNLIMITED_INSTANCES, ROUTE_SIZE,
									 ROUTE_SIZE, 0, NULL);
	if (server == INVALID_HANDLE_VALUE) {
		ring_expect(0, "fun_read_file_ring_cancel_by_pipe_server");
		return;
	}

	MemoryResult mem_res = fun_memory_allocate(ROUTE_SIZE);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory buffer = mem_res.value;
	(void)fun_memory_fill(buffer, ROUTE_SIZE, 0xEEEEEEEEEEEEEEEEULL);

	AsyncResult result = ring_start(RING_PIPE_PATH, buffer, ROUTE_SIZE, 0,
									FILE_MODE_RING_BASED, NULL);
	bool created = result.poll != NULL;
	AsyncStatus first = created ? result.poll(&result) : ASYNC_ERROR;
	voidResult awaited = created ? fun_async_await(&result, 50) :
								   (voidResult){ .error = result.error };
	bool cancelled = awaited.error.code == ERROR_CODE_ASYNC_TIMEOUT;
	bool detached = result.state == NULL && result.poll == NULL;

	/* Let the cancelled transfer complete, then prove a later read is correct. */
	char data[ROUTE_SIZE];
	fill_pattern(data, ROUTE_SIZE, 'Z');
	DWORD written = 0;
	bool pipe_written = cancelled &&
						WriteFile(server, data, ROUTE_SIZE, &written, NULL) &&
						written == ROUTE_SIZE;
	Sleep(50);

	char content[ROUTE_SIZE];
	fill_pattern(content, ROUTE_SIZE, 'Z');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_A, content, ROUTE_SIZE));
	MemoryResult later_mem = fun_memory_allocate(ROUTE_SIZE);
	CHECK_ASSERT(later_mem.error.code == 0 && later_mem.value != NULL);
	Memory later_buffer = later_mem.value;
	AsyncResult later = ring_start(ROUTE_FILE_A, later_buffer, ROUTE_SIZE, 0,
								   FILE_MODE_RING_BASED, NULL);
	bool later_created = later.poll != NULL;
	AsyncStatus later_status = later_created ? ring_poll_to_end(&later, 5000) :
											   ASYNC_ERROR;
	bool later_ok = later_created && later_status == ASYNC_COMPLETED &&
					matches_pattern(later_buffer, ROUTE_SIZE, 'Z');

	ring_expect(created && first == ASYNC_PENDING && pipe_written &&
					cancelled && detached && later_ok,
				"fun_read_file_ring_cancel_by_pipe");

	/* `buffer` is leaked on purpose: the cancelled pipe transfer may still be
	   writing into it until the later read drains its record. */
	if (later_status == ASYNC_COMPLETED)
		fun_memory_free(&later_buffer);
	CloseHandle(server);
	delete_test_file(ROUTE_FILE_A);
}

/*
 * Fault injection: hide one pop so the ordinary read's poll drains the pending
 * pipe read's record into its slot while the pipe read's own poll saw an empty
 * queue. The cancellation of the pipe read then has to reap a slot-filled entry;
 * without that reap its state and pipe handle leak, which the process handle
 * count exposes (both handles must be released, so two fewer handles than
 * before the cancellation).
 */
static void test_fun_read_file_ring_reaps_slot_filled_cancel()
{
	HANDLE server = CreateNamedPipeA(RING_PIPE_PATH, PIPE_ACCESS_DUPLEX,
									 PIPE_TYPE_BYTE | PIPE_WAIT,
									 PIPE_UNLIMITED_INSTANCES, ROUTE_SIZE,
									 ROUTE_SIZE, 0, NULL);
	if (server == INVALID_HANDLE_VALUE) {
		ring_expect(0, "fun_read_file_ring_reaps_slot_filled_cancel_server");
		return;
	}

	char content[ROUTE_SIZE];
	fill_pattern(content, ROUTE_SIZE, 'B');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_B, content, ROUTE_SIZE));

	MemoryResult x_mem = fun_memory_allocate(ROUTE_SIZE);
	MemoryResult y_mem = fun_memory_allocate(ROUTE_SIZE);
	CHECK_ASSERT(x_mem.error.code == 0 && y_mem.error.code == 0);

	AsyncResult plain = ring_start(ROUTE_FILE_B, y_mem.value, ROUTE_SIZE, 0,
								   FILE_MODE_RING_BASED, NULL);
	AsyncResult pipe = ring_start(RING_PIPE_PATH, x_mem.value, ROUTE_SIZE, 0,
								  FILE_MODE_RING_BASED, NULL);
	bool created = plain.poll != NULL && pipe.poll != NULL;

	char data[ROUTE_SIZE];
	fill_pattern(data, ROUTE_SIZE, 'A');
	DWORD written = 0;
	bool wrote = created &&
				 WriteFile(server, data, ROUTE_SIZE, &written, NULL) &&
				 written == ROUTE_SIZE;
	Sleep(50);

	DWORD before = current_handle_count();
	g_hide_pops = 1; /* the pipe read's own poll sees an empty queue */
	AsyncResult *results[2] = { &pipe, &plain };
	voidResult all = created ? fun_async_await_all(results, 2, 0) :
							   (voidResult){ .error = ERROR_RESULT_NO_ERROR };
	g_hide_pops = 0;
	DWORD after = current_handle_count();

	bool pipe_cancelled = all.error.code == ERROR_CODE_ASYNC_TIMEOUT &&
						  pipe.status == ASYNC_ERROR && pipe.state == NULL &&
						  pipe.poll == NULL;
	bool plain_ok = plain.status == ASYNC_COMPLETED &&
					matches_pattern(y_mem.value, ROUTE_SIZE, 'B');
	ring_expect(created && wrote && pipe_cancelled && plain_ok &&
					after + 2 == before,
				"fun_read_file_ring_reaps_slot_filled_cancel");

	/* The pipe read's buffer is leaked on purpose: a cancelled transfer may
	   still be writing into it. */
	fun_memory_free(&y_mem.value);
	if (plain.status == ASYNC_COMPLETED)
		delete_test_file(ROUTE_FILE_B);
	CloseHandle(server);
}

/*
 * Fault injection: a submit that fails after the entry was built must report
 * ASYNC_ERROR, must not disturb a later ring operation, and must release the
 * failed request's state and handle once the ring is drained. Both variants are
 * covered: the entry reached the ring (and completes) before the call failed,
 * and the entry was never submitted (a later submit flushes it).
 */
static void test_fun_read_file_ring_submit_failure(int fault, const char *name)
{
	char content[ROUTE_SIZE];
	fill_pattern(content, 8, 'A');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_A, content, 8));
	fill_pattern(content, 8, 'B');
	CHECK_ASSERT(create_test_file(ROUTE_FILE_B, content, 8));

	MemoryResult a_mem = fun_memory_allocate(8);
	MemoryResult b_mem = fun_memory_allocate(8);
	CHECK_ASSERT(a_mem.error.code == 0 && b_mem.error.code == 0);

	DWORD before = current_handle_count();

	g_submit_fault = fault;
	AsyncResult failed =
		ring_start(ROUTE_FILE_A, a_mem.value, 8, 0, FILE_MODE_RING_BASED, NULL);
	/*
	 * Since the one-shot functions are wrappers over the handle API, the ring
	 * submit happens while the wrapper's constructor builds the inner
	 * operation, and the failure is reported when the wrapper is polled. Keep
	 * the fault armed until the result is terminal; the code and message are
	 * unchanged.
	 */
	if (failed.poll != NULL)
		fun_async_await(&failed, 5000);
	g_submit_fault = 0;

	bool api_error =
		failed.status == ASYNC_ERROR && failed.error.message != NULL &&
		fun_string_compare(failed.error.message, "SubmitIoRing failed") == 0;

	/* A later ring read drains the ring, which must release the failed request. */
	AsyncResult later =
		ring_start(ROUTE_FILE_B, b_mem.value, 8, 0, FILE_MODE_RING_BASED, NULL);
	bool later_created = later.poll != NULL;
	AsyncStatus later_status = later_created ? ring_poll_to_end(&later, 5000) :
											   ASYNC_ERROR;
	bool later_ok = later_created && later_status == ASYNC_COMPLETED &&
					matches_pattern(b_mem.value, 8, 'B');

	/*
	 * The failed request's file handle must be released once the later read
	 * drains its record. DeleteFile is not proof any more: handles share delete
	 * access, so an open handle no longer blocks it. The process handle count is
	 * the observable that catches the leak.
	 */
	DWORD after = current_handle_count();
	bool released = after <= before;
	(void)DeleteFileA(ROUTE_FILE_A);
	ring_expect(api_error && later_ok && released, name);

	fun_memory_free(&a_mem.value);
	if (later_status == ASYNC_COMPLETED) {
		fun_memory_free(&b_mem.value);
		DeleteFileA(ROUTE_FILE_B);
	}
}

/*
 * Two threads create and poll ring reads on the same strategy context at the
 * same time. This exercises the ring lock and the registry across threads: a
 * missed unlock deadlocks, and a registry mismatch reports the wrong data.
 */
#define RING_THREAD_COUNT 2
#define RING_THREAD_ITERATIONS 50

typedef struct {
	const char *path;
	size_t size;
	char seed;
	int failures;
} RingThreadArgs;

static DWORD WINAPI ring_read_thread(LPVOID parameter)
{
	RingThreadArgs *args = (RingThreadArgs *)parameter;
	for (int i = 0; i < RING_THREAD_ITERATIONS; i++) {
		MemoryResult mem_res = fun_memory_allocate(args->size);
		if (fun_error_is_error(mem_res.error)) {
			args->failures++;
			return 1;
		}
		Memory buffer = mem_res.value;
		AsyncResult result = ring_start(args->path, buffer, args->size, 0,
										FILE_MODE_RING_BASED, NULL);
		bool created = result.poll != NULL;
		AsyncStatus status = created ? ring_poll_to_end(&result, 5000) :
									   ASYNC_ERROR;
		if (!created || status != ASYNC_COMPLETED ||
			!fun_error_is_ok(result.error) ||
			!matches_pattern(buffer, args->size, args->seed))
			args->failures++;
		/* Free only a buffer whose transfer is over; a failed transfer may
		   still write into it. */
		if (status == ASYNC_COMPLETED)
			fun_memory_free(&buffer);
	}
	return 0;
}

static void test_fun_read_file_ring_concurrent_threads()
{
	char content[RING_THREAD_COUNT][ROUTE_SIZE];
	char paths[RING_THREAD_COUNT][40];
	RingThreadArgs args[RING_THREAD_COUNT];
	HANDLE threads[RING_THREAD_COUNT];
	int failures = 0;

	for (int i = 0; i < RING_THREAD_COUNT; i++) {
		StringTemplateParam template_params[] = { { "i", { .intValue = i } } };
		fun_string_template(".\\test_read_thread_#{i}.tmp", template_params, 1,
							paths[i], sizeof(paths[i]));
		delete_test_file(paths[i]);
		fill_pattern(content[i], ROUTE_SIZE, (char)('A' + i));
		CHECK_ASSERT(create_test_file(paths[i], content[i], ROUTE_SIZE));
		args[i] = (RingThreadArgs){ .path = paths[i],
									.size = ROUTE_SIZE,
									.seed = (char)('A' + i),
									.failures = 0 };
	}

	for (int i = 0; i < RING_THREAD_COUNT; i++) {
		threads[i] = CreateThread(NULL, 0, ring_read_thread, &args[i], 0, NULL);
		CHECK_ASSERT(threads[i] != NULL);
	}
	for (int i = 0; i < RING_THREAD_COUNT; i++) {
		DWORD waited = WaitForSingleObject(threads[i], 30000);
		CloseHandle(threads[i]);
		if (waited != WAIT_OBJECT_0) {
			/* A worker is still inside the ring: the stack frame holding its
			   arguments must not be torn down, and a hung lock is a failure. */
			fun_console_write_line("FAIL: ring read thread did not finish");
			ExitProcess(1);
		}
		failures += args[i].failures;
	}

	ring_expect(failures == 0, "fun_read_file_ring_concurrent_threads");

	for (int i = 0; i < RING_THREAD_COUNT; i++)
		delete_test_file(paths[i]);
}

// --- Main Test Runner ---

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file read module tests:");

	// Setup (e.g., ensure test directory exists if needed)
	// mkdir(TEST_DIR, 0777); // May need error checking

	test_fun_read_file_in_memory_success();
	test_fun_read_file_in_memory_partial_start();
	test_fun_read_file_in_memory_partial_offset();
	test_fun_read_file_in_memory_empty_file();
	test_fun_read_file_in_memory_read_zero_bytes();
	test_fun_read_file_in_memory_offset_beyond_eof();
	test_fun_read_file_in_memory_read_beyond_eof();
	test_fun_read_file_in_memory_non_existent_file();
	test_fun_read_file_in_memory_null_output_buffer();
	test_fun_read_file_in_memory_null_file_path();

	int ring = ring_probe();
	if (ring > 0) {
		test_fun_read_file_ring_exact();
		test_fun_read_file_ring_offset_inside();
		test_fun_read_file_ring_poll_once();
		test_fun_read_file_ring_short_read();
		test_fun_read_file_ring_offset_past_eof();
		test_fun_read_file_ring_offset_at_eof();
		test_fun_read_file_ring_empty_file();
		test_fun_read_file_ring_zero_bytes();
		test_fun_read_file_ring_missing_file();
		test_fun_read_file_ring_routes_by_owner(false);
		test_fun_read_file_ring_routes_by_owner(true);
		test_fun_read_file_ring_cancel_releases_request();
		test_fun_read_file_ring_reaps_cancelled_request();
		test_fun_read_file_ring_cancel_by_pipe();
		test_fun_read_file_ring_reaps_slot_filled_cancel();
		test_fun_read_file_ring_submit_failure(
			1, "fun_read_file_ring_submit_failure_submitted");
		test_fun_read_file_ring_submit_failure(
			2, "fun_read_file_ring_submit_failure_not_submitted");
		test_fun_read_file_ring_concurrent_threads();
	} else if (ring == 0) {
		fun_console_write_line("skipped ring tests (IoRing unavailable)");
	} else {
		ring_expect(0, "fun_read_file_ring_probe_fixture");
	}

	if (g_failures != 0 || g_ring_failures != 0) {
		char count[32];
		fun_string_from_int((int64_t)(g_failures + g_ring_failures), 10, count,
							sizeof(count));
		fun_console_write(count);
		fun_console_write_line(" file read test(s) failed");
		fun_console_flush();
		return 1;
	}

	fun_console_write_line("All file read tests passed!");
	fun_console_flush();
	return 0;
}
