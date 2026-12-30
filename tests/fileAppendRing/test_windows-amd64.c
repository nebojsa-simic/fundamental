/*
 * Windows IoRing append tests.
 *
 * These live in their own Windows-only suite so the shared
 * tests/fileAppend/test.c stays platform-neutral (AGENTS.md forbids platform
 * #ifdef in shared test sources).
 */
#include <stdbool.h>
#include <windows.h>

#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define TEST_FILE_PATH ".\\test_append_ring.tmp"
#define MISSING_DIR_PATH ".\\no_such_ring_dir\\file.tmp"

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

static void expect(int condition, const char *name)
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

static bool create_test_file(const char *path, const char *content, size_t size)
{
	HANDLE handle = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
								FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE)
		return false;
	bool ok = true;
	if (size > 0) {
		DWORD written = 0;
		if (!WriteFile(handle, content, (DWORD)size, &written, NULL) ||
			(size_t)written != size)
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

static void delete_test_file(const char *path)
{
	(void)DeleteFileA(path);
}

static bool file_has_content(const char *path, const char *expected,
							 size_t size)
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
	char buffer[256];
	if (ok && (size > sizeof(buffer) || file_size != size))
		ok = false;
	size_t total = 0;
	if (ok && size > 0)
		ok = fun_error_is_ok(fun_async_await_result(
				 fun_file_read_at(&handle, 0, buffer, size, &total), -1)) &&
			 total == size;
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	return ok &&
		   fun_memory_compare((Memory)buffer, (Memory)expected, size).value ==
			   0;
}

static AsyncResult ring_append(const char *path, void *input, uint64_t bytes)
{
	Append params = { .file_path = path,
					  .input = input,
					  .bytes_to_append = bytes,
					  .mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_append_memory_to_file(params);
	fun_async_await(&result, 5000);
	if (result.error.code == ERROR_CODE_ASYNC_TIMEOUT) {
		/* The ring may still reference the buffer; do not free it. */
		fun_console_write_line(
			"FAIL: ring append timed out (buffer left allocated)");
		ExitProcess(1);
	}
	return result;
}

/* 1 = available, 0 = IoRing unavailable, -1 = probe fixture failed. */
static int ring_probe(void)
{
	MemoryResult mem_res = fun_memory_allocate(1);
	if (fun_error_is_error(mem_res.error))
		return -1;
	((char *)mem_res.value)[0] = 'r';

	delete_test_file(TEST_FILE_PATH);
	AsyncResult result = ring_append(TEST_FILE_PATH, mem_res.value, 1);
	fun_memory_free(&mem_res.value);
	delete_test_file(TEST_FILE_PATH);

	if (result.error.message != NULL &&
		fun_string_compare(result.error.message, "CreateIoRing failed") == 0)
		return 0;
	return result.status == ASYNC_COMPLETED ? 1 : -1;
}

static void test_append_ring_exact()
{
	const char *initial = "AB";
	const char *appended = "CD";
	const char *expected = "ABCD";
	size_t appended_size = (size_t)fun_string_length(appended);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, initial,
								  (size_t)fun_string_length(initial)));

	MemoryResult mem_res = fun_memory_allocate(appended_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input = mem_res.value;
	fun_memory_copy((Memory)appended, input, appended_size);

	AsyncResult result = ring_append(TEST_FILE_PATH, input, appended_size);
	expect(result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error) &&
			   file_has_content(TEST_FILE_PATH, expected,
								(size_t)fun_string_length(expected)),
		   "fun_append_ring_exact");

	fun_memory_free(&input);
	delete_test_file(TEST_FILE_PATH);
}

static void test_append_ring_missing_dir()
{
	const char *content = "data";
	size_t size = (size_t)fun_string_length(content);

	MemoryResult mem_res = fun_memory_allocate(size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input = mem_res.value;
	fun_memory_copy((Memory)content, input, size);

	AsyncResult result = ring_append(MISSING_DIR_PATH, input, size);
	expect(result.status == ASYNC_ERROR &&
			   result.error.code == ERROR_CODE_FILE_NOT_FOUND,
		   "fun_append_ring_missing_dir");

	fun_memory_free(&input);
}

static void test_append_ring_zero_bytes()
{
	const char *initial = "unchanged";
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, initial,
								  (size_t)fun_string_length(initial)));

	MemoryResult mem_res = fun_memory_allocate(1);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input = mem_res.value;

	AsyncResult result = ring_append(TEST_FILE_PATH, input, 0);
	expect(result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error) &&
			   file_has_content(TEST_FILE_PATH, initial,
								(size_t)fun_string_length(initial)),
		   "fun_append_ring_zero_bytes");

	fun_memory_free(&input);
	delete_test_file(TEST_FILE_PATH);
}

/*
 * A completed poll must already have appended the bytes. This cannot force the
 * empty-queue race, but it fails if the race is hit and never false-fails.
 */
static void test_append_ring_poll_once()
{
	const char *initial = "AB";
	const char *appended = "poll";
	const char *expected = "ABpoll";
	size_t appended_size = (size_t)fun_string_length(appended);
	CHECK_ASSERT(create_test_file(TEST_FILE_PATH, initial,
								  (size_t)fun_string_length(initial)));

	MemoryResult mem_res = fun_memory_allocate(appended_size);
	CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
	Memory input = mem_res.value;
	fun_memory_copy((Memory)appended, input, appended_size);

	Append params = { .file_path = TEST_FILE_PATH,
					  .input = input,
					  .bytes_to_append = appended_size,
					  .mode = FILE_MODE_RING_BASED };
	AsyncResult result = fun_append_memory_to_file(params);

	int ok = 0;
	if (result.poll == NULL) {
		ok = 0;
	} else {
		AsyncStatus first = result.poll(&result);
		if (first == ASYNC_COMPLETED) {
			ok = fun_error_is_ok(result.error) &&
				 file_has_content(TEST_FILE_PATH, expected,
								  (size_t)fun_string_length(expected));
		} else if (first == ASYNC_ERROR) {
			ok = 0;
		} else {
			fun_async_await(&result, 5000);
			ok = result.status == ASYNC_COMPLETED &&
				 fun_error_is_ok(result.error) &&
				 file_has_content(TEST_FILE_PATH, expected,
								  (size_t)fun_string_length(expected));
		}
	}
	expect(ok, "fun_append_ring_poll_once");

	fun_memory_free(&input);
	delete_test_file(TEST_FILE_PATH);
}

/*
 * Four ring appends to distinct files, all submitted before any poll and polled
 * in reverse order. Each result must be its own completion and each file must
 * hold only its own appended data. The IoRing completes cached appends during
 * submit, so this asserts correct behaviour rather than reproducing an
 * interleaving.
 */
#define APPEND_ROUTE_COUNT 4
#define APPEND_ROUTE_SIZE 96

static void fill_append_pattern(char *buffer, size_t size, char seed)
{
	for (size_t i = 0; i < size; i++)
		buffer[i] = (char)(seed + (i % 7));
}

static AsyncStatus append_poll_to_end(AsyncResult *result, int max_polls)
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

static void test_append_ring_routes_by_owner()
{
	char paths[APPEND_ROUTE_COUNT][40];
	char expected[APPEND_ROUTE_COUNT][APPEND_ROUTE_SIZE];
	Memory input[APPEND_ROUTE_COUNT];
	AsyncResult results[APPEND_ROUTE_COUNT];
	int ok = 1;
	int all_terminal = 1;

	for (int i = 0; i < APPEND_ROUTE_COUNT; i++) {
		StringTemplateParam template_params[] = { { "i", { .intValue = i } } };
		fun_string_template(".\\test_append_route_#{i}.tmp", template_params, 1,
							paths[i], sizeof(paths[i]));
		delete_test_file(paths[i]);
		CHECK_ASSERT(create_test_file(paths[i], "", 0));
		fill_append_pattern(expected[i], APPEND_ROUTE_SIZE, (char)('A' + i));

		MemoryResult mem_res = fun_memory_allocate(APPEND_ROUTE_SIZE);
		CHECK_ASSERT(mem_res.error.code == 0 && mem_res.value != NULL);
		input[i] = mem_res.value;
		fun_memory_copy((Memory)expected[i], input[i], APPEND_ROUTE_SIZE);

		Append params = { .file_path = paths[i],
						  .input = input[i],
						  .bytes_to_append = APPEND_ROUTE_SIZE,
						  .mode = FILE_MODE_RING_BASED };
		results[i] = fun_append_memory_to_file(params);
	}

	for (int i = APPEND_ROUTE_COUNT - 1; i >= 0; i--) {
		AsyncStatus status = append_poll_to_end(&results[i], 5000);
		if (status == ASYNC_PENDING) {
			/* Not terminal: the transfer may still read the input buffer, so
			   it is leaked rather than freed below. */
			all_terminal = 0;
		}
		if (status != ASYNC_COMPLETED || !fun_error_is_ok(results[i].error) ||
			!file_has_content(paths[i], expected[i], APPEND_ROUTE_SIZE))
			ok = 0;
	}
	expect(ok, "fun_append_ring_routes_by_owner");

	for (int i = 0; i < APPEND_ROUTE_COUNT; i++) {
		if (all_terminal) {
			fun_memory_free(&input[i]);
			delete_test_file(paths[i]);
		}
	}
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running Windows IoRing append tests:");

	int ring = ring_probe();
	if (ring > 0) {
		test_append_ring_exact();
		test_append_ring_missing_dir();
		test_append_ring_zero_bytes();
		test_append_ring_poll_once();
		test_append_ring_routes_by_owner();
	} else if (ring == 0) {
		fun_console_write_line("skipped ring tests (IoRing unavailable)");
	} else {
		expect(0, "fun_append_ring_probe_fixture");
	}

	if (g_failures != 0) {
		char count[32];
		fun_string_from_int((int64_t)g_failures, 10, count, sizeof(count));
		fun_console_write(count);
		fun_console_write_line(" ring test(s) failed");
		fun_console_flush();
		return 1;
	}

	fun_console_write_line("All IoRing append tests passed!");
	fun_console_flush();
	return 0;
}
