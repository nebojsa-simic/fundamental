/*
 * Stream module suite: pull-based FunStream over a caller-owned FileHandle and
 * over a caller-owned memory buffer.
 *
 * Shared source: compiles on Windows (MinGW) and Linux without #ifdef. The
 * file fixtures are the checked-in reference data under testData/; the suite
 * creates nothing and removes nothing.
 */
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/stream/stream.h"

#include <stdint.h>

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

#define PAGE_SIZE 4096
#define LARGE_SIZE (2 * PAGE_SIZE + 2048)
#define SMALL_SIZE 10
#define MEMORY_SIZE 100

#define EMPTY_FILE "testData/empty.txt"
#define SMALL_FILE "testData/small.txt"
#define LARGE_FILE "testData/large.txt"

/* testData/small.txt and testData/large.txt have no trailing newline. */
static const uint8_t g_small_content[SMALL_SIZE] = { 'T', 'e', 's', 't', ' ',
													 'd', 'a', 't', 'a', '.' };

static uint8_t g_read_buffer[LARGE_SIZE];
static uint8_t g_memory[MEMORY_SIZE];
static int g_failures = 0;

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

static void fill_pattern(uint8_t *data, size_t length)
{
	for (size_t i = 0; i < length; i++)
		data[i] = (uint8_t)((i * 7u + 3u) & 0xffu);
}

static bool bytes_equal(const uint8_t *a, const uint8_t *b, size_t length)
{
	for (size_t i = 0; i < length; i++) {
		if (a[i] != b[i])
			return false;
	}
	return true;
}

static bool all_bytes_are(const uint8_t *data, size_t length, uint8_t value)
{
	for (size_t i = 0; i < length; i++) {
		if (data[i] != value)
			return false;
	}
	return true;
}

static bool open_read(FileHandle *handle, const char *path)
{
	*handle = (FileHandle){ 0 };
	return fun_error_is_ok(fun_async_await_result(
		fun_file_open(handle, path, FUN_FILE_READ, FILE_MODE_MMAP), -1));
}

static ErrorResult construct_file_stream(FunFileStreamState *state,
										 FileHandle *handle, FunStream *stream)
{
	return fun_async_await_result(fun_stream_from_file(state, handle, stream),
								  -1);
}

static ErrorResult read_stream(FunStream *stream, void *dest, size_t capacity,
							   size_t *got)
{
	return fun_async_await_result(fun_stream_read(stream, dest, capacity, got),
								  -1);
}

/* Reads the whole large file with the given capacity and checks the count. */
static void check_read_all(const char *name, size_t capacity)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };

	if (!open_read(&handle, LARGE_FILE)) {
		expect(0, name);
		return;
	}
	if (fun_error_is_error(construct_file_stream(&state, &handle, &stream))) {
		expect(0, name);
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		return;
	}

	size_t total = 0;
	bool ok = true;
	while (ok) {
		size_t got = 0;
		ErrorResult read_error =
			read_stream(&stream, g_read_buffer, capacity, &got);
		if (fun_error_is_error(read_error)) {
			ok = false;
			break;
		}
		if (got == 0)
			break;
		if (got > capacity || total + got > LARGE_SIZE) {
			ok = false;
			break;
		}
		if (!all_bytes_are(g_read_buffer, got, 'B')) {
			ok = false;
			break;
		}
		total += got;
	}

	expect(ok && total == LARGE_SIZE, name);
	expect(state.offset == LARGE_SIZE, "stream offset reaches file size");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_file_stream_construction(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { .handle = NULL, .offset = 99 };
	FunStream stream = { 0 };

	if (!open_read(&handle, SMALL_FILE)) {
		expect(0, "file stream construction");
		return;
	}

	ErrorResult built = construct_file_stream(&state, &handle, &stream);
	expect(fun_error_is_ok(built) && state.handle == &handle &&
			   state.offset == 0 && stream.vtable != NULL &&
			   stream.state == &state,
		   "file stream construction");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_file_stream_empty_file(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };
	size_t got = 12345;

	if (!open_read(&handle, EMPTY_FILE) ||
		fun_error_is_error(construct_file_stream(&state, &handle, &stream))) {
		expect(0, "empty file first read is EOF");
		return;
	}

	ErrorResult first = read_stream(&stream, g_read_buffer, 16, &got);
	expect(fun_error_is_ok(first) && got == 0, "empty file first read is EOF");

	got = 12345;
	ErrorResult second = read_stream(&stream, g_read_buffer, 16, &got);
	expect(fun_error_is_ok(second) && got == 0,
		   "empty file repeated read is EOF");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_file_stream_capacity_one(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };
	uint8_t byte = 0;

	if (!open_read(&handle, SMALL_FILE) ||
		fun_error_is_error(construct_file_stream(&state, &handle, &stream))) {
		expect(0, "capacity 1 read matches the file");
		return;
	}

	bool ok = true;
	for (size_t i = 0; i < SMALL_SIZE && ok; i++) {
		size_t got = 0;
		ErrorResult read_error = read_stream(&stream, &byte, 1, &got);
		if (fun_error_is_error(read_error) || got != 1 ||
			byte != g_small_content[i])
			ok = false;
	}

	size_t got = 1;
	ErrorResult at_end = read_stream(&stream, &byte, 1, &got);
	expect(ok, "capacity 1 read matches the file");
	expect(fun_error_is_ok(at_end) && got == 0,
		   "capacity 1 ends with got zero");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_file_stream_short_read(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };

	if (!open_read(&handle, LARGE_FILE) ||
		fun_error_is_error(construct_file_stream(&state, &handle, &stream))) {
		expect(0, "read larger than the remainder is a short read");
		return;
	}

	state.offset = LARGE_SIZE - 5;
	size_t got = 0;
	ErrorResult read_error =
		read_stream(&stream, g_read_buffer, PAGE_SIZE, &got);
	expect(fun_error_is_ok(read_error) && got == 5 &&
			   all_bytes_are(g_read_buffer, got, 'B') &&
			   state.offset == LARGE_SIZE,
		   "read larger than the remainder is a short read");

	got = 12345;
	ErrorResult at_end = read_stream(&stream, g_read_buffer, PAGE_SIZE, &got);
	expect(fun_error_is_ok(at_end) && got == 0,
		   "read at EOF is a completed zero");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_memory_stream(void)
{
	FunMemoryStreamState state = { .data = NULL, .length = 0, .offset = 99 };
	FunStream stream = { 0 };

	ErrorResult built = fun_async_await_result(
		fun_stream_from_memory(&state, g_memory, MEMORY_SIZE, &stream), -1);
	expect(fun_error_is_ok(built) && state.data == g_memory &&
			   state.length == MEMORY_SIZE && state.offset == 0 &&
			   stream.vtable != NULL && stream.state == &state,
		   "memory stream construction");

	size_t total = 0;
	bool ok = true;
	bool first_read_terminal = false;
	while (ok) {
		size_t got = 0;
		AsyncResult result =
			fun_stream_read(&stream, g_read_buffer + total, 7, &got);
		if (total == 0)
			first_read_terminal = result.status == ASYNC_COMPLETED;
		(void)fun_async_await(&result, -1);
		if (fun_error_is_error(result.error)) {
			ok = false;
			break;
		}
		if (got == 0)
			break;
		if (got > 7 || total + got > MEMORY_SIZE) {
			ok = false;
			break;
		}
		total += got;
	}

	expect(first_read_terminal, "memory read is terminal before awaiting");
	expect(ok && total == MEMORY_SIZE &&
			   bytes_equal(g_read_buffer, g_memory, MEMORY_SIZE),
		   "memory stream delivers the whole buffer");
	expect(state.offset == MEMORY_SIZE, "memory stream offset reaches length");
}

static void test_memory_stream_empty(void)
{
	FunMemoryStreamState state = { 0 };
	FunStream stream = { 0 };
	size_t got = 12345;

	ErrorResult built = fun_async_await_result(
		fun_stream_from_memory(&state, NULL, 0, &stream), -1);
	expect(fun_error_is_ok(built), "null data with zero length is accepted");

	ErrorResult first = read_stream(&stream, g_read_buffer, 16, &got);
	expect(fun_error_is_ok(first) && got == 0,
		   "empty memory stream reads as EOF");
}

static void test_two_streams_one_handle(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state_a = { 0 };
	FunFileStreamState state_b = { 0 };
	FunStream stream_a = { 0 };
	FunStream stream_b = { 0 };
	size_t got_a = 0;
	size_t got_b = 0;

	if (!open_read(&handle, SMALL_FILE) ||
		fun_error_is_error(
			construct_file_stream(&state_a, &handle, &stream_a)) ||
		fun_error_is_error(
			construct_file_stream(&state_b, &handle, &stream_b))) {
		expect(0, "two streams do not interfere");
		return;
	}

	state_b.offset = 5;
	ErrorResult read_a = read_stream(&stream_a, g_read_buffer, 2, &got_a);
	ErrorResult read_b = read_stream(&stream_b, g_read_buffer + 8, 2, &got_b);
	expect(fun_error_is_ok(read_a) && got_a == 2 &&
			   bytes_equal(g_read_buffer, g_small_content, 2),
		   "first stream reads from zero");
	expect(fun_error_is_ok(read_b) && got_b == 2 &&
			   bytes_equal(g_read_buffer + 8, g_small_content + 5, 2) &&
			   state_b.offset == 7,
		   "second stream resumes at its own offset");

	ErrorResult next_a = read_stream(&stream_a, g_read_buffer, 2, &got_a);
	expect(fun_error_is_ok(next_a) && got_a == 2 &&
			   bytes_equal(g_read_buffer, g_small_content + 2, 2) &&
			   state_a.offset == 4,
		   "first stream keeps its own position");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_zero_capacity(void)
{
	FunMemoryStreamState memory_state = { 0 };
	FunStream memory_stream = { 0 };
	FileHandle handle = { 0 };
	FunFileStreamState file_state = { 0 };
	FunStream file_stream = { 0 };
	uint8_t byte = 0;
	size_t got = 12345;

	if (fun_error_is_error(fun_async_await_result(
			fun_stream_from_memory(&memory_state, g_memory, MEMORY_SIZE,
								   &memory_stream),
			-1))) {
		expect(0, "zero capacity does not touch the memory stream");
		return;
	}

	memory_state.offset = 3;
	ErrorResult zero_memory = read_stream(&memory_stream, NULL, 0, &got);
	expect(fun_error_is_ok(zero_memory) && got == 0 && memory_state.offset == 3,
		   "zero capacity does not touch the memory stream");
	ErrorResult after_zero = read_stream(&memory_stream, &byte, 1, &got);
	expect(fun_error_is_ok(after_zero) && got == 1 && byte == g_memory[3],
		   "zero capacity leaves the memory offset alone");

	if (!open_read(&handle, LARGE_FILE) ||
		fun_error_is_error(
			construct_file_stream(&file_state, &handle, &file_stream))) {
		expect(0, "zero capacity does not touch the file stream");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		return;
	}

	got = 12345;
	ErrorResult zero_file = read_stream(&file_stream, NULL, 0, &got);
	expect(fun_error_is_ok(zero_file) && got == 0 && file_state.offset == 0,
		   "zero capacity does not touch the file stream");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_null_parameters(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState file_state = { 0 };
	FunMemoryStreamState memory_state = { 0 };
	FunStream stream = { 0 };
	uint8_t byte = 0;
	size_t got = 0;

	if (!open_read(&handle, SMALL_FILE)) {
		expect(0, "null destination with non-zero capacity is rejected");
		return;
	}
	if (fun_error_is_error(
			construct_file_stream(&file_state, &handle, &stream))) {
		expect(0, "null destination with non-zero capacity is rejected");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		return;
	}

	expect(read_stream(NULL, &byte, 1, &got).code == ERROR_CODE_NULL_POINTER,
		   "null stream is rejected");
	expect(read_stream(&stream, NULL, 1, &got).code == ERROR_CODE_NULL_POINTER,
		   "null destination with non-zero capacity is rejected");
	expect(read_stream(&stream, &byte, 1, NULL).code == ERROR_CODE_NULL_POINTER,
		   "null got is rejected");
	expect(fun_error_is_ok(read_stream(&stream, NULL, 0, &got)) && got == 0,
		   "null destination with zero capacity is accepted");

	expect(fun_async_await_result(fun_stream_from_file(NULL, &handle, &stream),
								  -1)
				   .code == ERROR_CODE_NULL_POINTER,
		   "null file state is rejected");
	expect(fun_async_await_result(
			   fun_stream_from_file(&file_state, NULL, &stream), -1)
				   .code == ERROR_CODE_NULL_POINTER,
		   "null handle argument is rejected");
	expect(fun_async_await_result(
			   fun_stream_from_file(&file_state, &handle, NULL), -1)
				   .code == ERROR_CODE_NULL_POINTER,
		   "null stream output is rejected");
	expect(fun_async_await_result(
			   fun_stream_from_memory(NULL, g_memory, MEMORY_SIZE, &stream), -1)
				   .code == ERROR_CODE_NULL_POINTER,
		   "null memory state is rejected");
	expect(fun_async_await_result(fun_stream_from_memory(&memory_state, NULL,
														 MEMORY_SIZE, &stream),
								  -1)
				   .code == ERROR_CODE_NULL_POINTER,
		   "null data with non-zero length is rejected");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

static void test_closed_handle(void)
{
	FileHandle closed = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };
	FileHandle open_handle = { 0 };
	uint8_t byte = 0;
	size_t got = 0;

	expect(fun_async_await_result(
			   fun_stream_from_file(&state, &closed, &stream), -1)
				   .code == ERROR_CODE_FILE_NOT_OPEN,
		   "never-opened handle is file not open");

	if (!open_read(&open_handle, SMALL_FILE) ||
		fun_error_is_error(
			construct_file_stream(&state, &open_handle, &stream))) {
		expect(0, "closed handle read is file not open");
		return;
	}
	(void)fun_async_await_result(fun_file_close(&open_handle), -1);

	ErrorResult read_error = read_stream(&stream, &byte, 1, &got);
	expect(read_error.code == ERROR_CODE_FILE_NOT_OPEN,
		   "closed handle read is file not open");
}

static void test_null_vtable_stream(void)
{
	FunStream stream = { 0 };
	uint8_t byte = 0;
	size_t got = 0;

	ErrorResult read_error = read_stream(&stream, &byte, 1, &got);
	expect(read_error.code == ERROR_CODE_FILE_NOT_OPEN,
		   "stream with no vtable is file not open");

	got = 12345;
	ErrorResult zero_capacity = read_stream(&stream, NULL, 0, &got);
	expect(zero_capacity.code == ERROR_CODE_FILE_NOT_OPEN,
		   "stream with no vtable fails even at zero capacity");
}

static void test_non_owning_close(void)
{
	FileHandle handle = { 0 };
	FunFileStreamState state = { 0 };
	FunStream stream = { 0 };
	uint64_t size = 0;
	size_t got = 0;

	if (!open_read(&handle, LARGE_FILE) ||
		fun_error_is_error(construct_file_stream(&state, &handle, &stream))) {
		expect(0, "stream close leaves the handle open");
		return;
	}

	expect(stream.vtable->close(stream.state) == ASYNC_COMPLETED,
		   "stream close is a no-op");

	ErrorResult measured =
		fun_async_await_result(fun_file_size_of(&handle, &size), -1);
	expect(fun_error_is_ok(measured) && size == LARGE_SIZE,
		   "stream close leaves the handle open");

	ErrorResult direct = fun_async_await_result(
		fun_file_read_at(&handle, 0, g_read_buffer, 5, &got), -1);
	expect(fun_error_is_ok(direct) && got == 5 &&
			   all_bytes_are(g_read_buffer, got, 'B'),
		   "handle is readable after the stream close");
	(void)fun_async_await_result(fun_file_close(&handle), -1);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running stream module tests:");

	fill_pattern(g_memory, MEMORY_SIZE);

	test_file_stream_construction();
	test_file_stream_empty_file();
	test_file_stream_capacity_one();
	check_read_all("capacity page-1 reads the whole file", PAGE_SIZE - 1);
	check_read_all("capacity page reads the whole file", PAGE_SIZE);
	check_read_all("capacity page+1 reads the whole file", PAGE_SIZE + 1);
	check_read_all("capacity equal to file size", LARGE_SIZE);
	test_file_stream_short_read();
	test_memory_stream();
	test_memory_stream_empty();
	test_two_streams_one_handle();
	test_zero_capacity();
	test_null_parameters();
	test_closed_handle();
	test_null_vtable_stream();
	test_non_owning_close();

	if (g_failures)
		fun_console_write_line("Stream tests failed");
	else
		fun_console_write_line("All stream tests passed");
	fun_console_flush();
	return g_failures ? 1 : 0;
}