#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "test_platform.h"

#include <stdbool.h>
#include <stdint.h>

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"
#define PAGE 4096u

static int g_failures;
static int g_skipped;

static void expect(bool condition, const char *name)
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

static void skip(const char *name, const char *reason)
{
	fun_console_write("skipped ");
	fun_console_write(name);
	fun_console_write(" (");
	fun_console_write(reason);
	fun_console_write_line(")");
	g_skipped++;
}

static ErrorResult await_result(AsyncResult result)
{
	return fun_async_await_result(result, -1);
}

static ErrorResult await_zero(AsyncResult result)
{
	return fun_async_await_result(result, 0);
}

static bool open_handle(FileHandle *handle, const char *path,
						FunFileFlags flags, FileMode mode)
{
	*handle = (FileHandle){ 0 };
	return fun_error_is_ok(
		await_result(fun_file_open(handle, path, flags, mode)));
}

static bool write_direct(const char *path, const char *data, size_t length)
{
	FileHandle handle;
	if (!open_handle(&handle, path,
					 (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE |
									FUN_FILE_FOLLOW_LINKS),
					 FILE_MODE_MMAP))
		return false;
	ErrorResult error = fun_error_is_ok(await_result(
							fun_file_write_at(&handle, 0, data, length))) ?
							ERROR_RESULT_NO_ERROR :
							ERROR_RESULT_FILE_IO_FAILED;
	(void)await_result(fun_file_close(&handle));
	return fun_error_is_ok(error);
}

static bool read_direct(const char *path, char *out, size_t length)
{
	FileHandle handle;
	if (!open_handle(&handle, path,
					 (FunFileFlags)(FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS),
					 FILE_MODE_MMAP))
		return false;
	size_t got = 0;
	ErrorResult error =
		await_result(fun_file_read_at(&handle, 0, out, length, &got));
	(void)await_result(fun_file_close(&handle));
	return fun_error_is_ok(error) && got == length;
}

static bool file_size_is(FileHandle *handle, uint64_t expected)
{
	uint64_t size = 0;
	return fun_error_is_ok(await_result(fun_file_size_of(handle, &size))) &&
		   size == expected;
}

static bool ring_available(void)
{
	const char *path = "fh_ring_probe.tmp";
	if (!write_direct(path, "ring", 4))
		return false;

	FileHandle handle;
	bool available = false;
	if (open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_RING_BASED)) {
		char buffer[4] = { 0 };
		size_t got = 0;
		ErrorResult error = await_result(
			fun_file_read_at(&handle, 0, buffer, sizeof buffer, &got));
		available =
			fun_error_is_ok(error) && got == 4 &&
			fun_memory_compare((Memory)(buffer), (Memory)("ring"), 4).value ==
				0;
		(void)await_result(fun_file_close(&handle));
	}
	return available;
}

static void test_open_read_does_not_create(void)
{
	const char *path = "fh_missing.tmp";

	FileHandle handle = { 0 };
	ErrorResult error = await_result(
		fun_file_open(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP));
	bool refused = error.code == ERROR_CODE_FILE_NOT_FOUND;
	bool not_created = !fun_error_is_ok(await_result(fun_file_open(
		&handle, path,
		(FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_REQUIRE_EXISTING),
		FILE_MODE_MMAP)));
	expect(refused && not_created, "open_read_does_not_create");
}

static void test_open_invalid_flags(void)
{
	FileHandle handle = { 0 };
	const char *path = "fh_flags.tmp";

	ErrorResult append_without_write = await_result(
		fun_file_open(&handle, path, FUN_FILE_APPEND, FILE_MODE_MMAP));
	ErrorResult truncate_without_write = await_result(
		fun_file_open(&handle, path, FUN_FILE_TRUNCATE, FILE_MODE_MMAP));
	ErrorResult no_direction = await_result(
		fun_file_open(&handle, path, FUN_FILE_FOLLOW_LINKS, FILE_MODE_MMAP));

	expect(append_without_write.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
			   truncate_without_write.code ==
				   ERROR_CODE_FILE_INVALID_ARGUMENT &&
			   no_direction.code == ERROR_CODE_FILE_INVALID_ARGUMENT,
		   "open_invalid_flags");
}

static void test_open_already_open(void)
{
	const char *path = "fh_reopen.tmp";
	if (!write_direct(path, "x", 1))
		return;

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	ErrorResult second = await_result(
		fun_file_open(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP));
	(void)await_result(fun_file_close(&handle));
	expect(opened && second.code == ERROR_CODE_FILE_INVALID_ARGUMENT,
		   "open_already_open");
}

static void test_read_window(void)
{
	const char *path = "fh_window.tmp";
	const char *content = "0123456789";
	if (!write_direct(path, content, 10)) {
		expect(false, "read_window");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(
		&handle, path, (FunFileFlags)(FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS),
		FILE_MODE_MMAP);
	char exact[12] = { 0 };
	char inner[8] = { 0 };
	char end[4] = { 0x7f, 0x7f, 0x7f, 0x7f };
	char past[4] = { 0x7f, 0x7f, 0x7f, 0x7f };
	size_t got_exact = 0, got_inner = 0, got_end = 0, got_past = 0;
	bool ok = opened && file_size_is(&handle, 10);
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_at(&handle, 0, exact, 10, &got_exact))) &&
		 got_exact == 10 &&
		 fun_memory_compare((Memory)(exact), (Memory)(content), 10).value == 0;
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_at(&handle, 6, inner, 4, &got_inner))) &&
		 got_inner == 4 &&
		 fun_memory_compare((Memory)(inner), (Memory)("6789"), 4).value == 0;
	ok = ok &&
		 fun_error_is_ok(
			 await_result(fun_file_read_at(&handle, 8, end, 4, &got_end))) &&
		 got_end == 2 &&
		 fun_memory_compare((Memory)(end), (Memory)("89"), 2).value == 0;
	ok = ok &&
		 fun_error_is_ok(
			 await_result(fun_file_read_at(&handle, 10, past, 4, &got_past))) &&
		 got_past == 0 && past[0] == 0x7f;
	(void)await_result(fun_file_close(&handle));
	expect(ok, "read_window");
}

static void test_zero_capacity(void)
{
	const char *path = "fh_zero.tmp";
	if (!write_direct(path, "abc", 3)) {
		expect(false, "zero_capacity");
		return;
	}

	FileHandle read_handle, write_handle, closed = { 0 };
	bool opened_read =
		open_handle(&read_handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	bool opened_write =
		open_handle(&write_handle, path, FUN_FILE_WRITE, FILE_MODE_MMAP);
	size_t got = 123;
	ErrorResult open_case =
		await_result(fun_file_read_at(&read_handle, 0, NULL, 0, &got));
	bool zero_ok = fun_error_is_ok(open_case) && got == 0;

	got = 123;
	ErrorResult write_only =
		await_result(fun_file_read_at(&write_handle, 0, NULL, 0, &got));
	got = 123;
	ErrorResult closed_case =
		await_result(fun_file_read_at(&closed, 0, NULL, 0, &got));

	(void)await_result(fun_file_close(&read_handle));
	(void)await_result(fun_file_close(&write_handle));
	expect(opened_read && opened_write && zero_ok &&
			   write_only.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
			   closed_case.code == ERROR_CODE_FILE_NOT_OPEN,
		   "zero_capacity");
}

static void test_page_boundary_read(void)
{
	const char *path = "fh_page.tmp";
	char content[2 * PAGE];
	for (size_t i = 0; i < sizeof content; i++)
		content[i] = (char)(i % 251);
	if (!write_direct(path, content, sizeof content)) {
		expect(false, "page_boundary_read");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	char head[3] = { 0 }, tail[4] = { 0 }, whole[PAGE] = { 0 };
	size_t got_head = 0, got_tail = 0, got_whole = 0;
	bool ok = opened;
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_at(&handle, PAGE - 1, head, 3, &got_head))) &&
		 got_head == 3 &&
		 fun_memory_compare((Memory)(head), (Memory)(content + PAGE - 1), 3)
				 .value == 0;
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_at(&handle, 2 * PAGE - 1, tail, 4, &got_tail))) &&
		 got_tail == 1 && tail[0] == content[2 * PAGE - 1];
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_at(&handle, PAGE, whole, PAGE, &got_whole))) &&
		 got_whole == PAGE &&
		 fun_memory_compare((Memory)(whole), (Memory)(content + PAGE), PAGE)
				 .value == 0;
	(void)await_result(fun_file_close(&handle));
	expect(ok, "page_boundary_read");
}

static void test_empty_file(void)
{
	const char *path = "fh_empty.tmp";
	if (!write_direct(path, "", 0)) {
		expect(false, "empty_file");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	char buffer[8] = { 0x5a, 0x5a };
	size_t got = 99;
	bool ok = opened &&
			  fun_error_is_ok(await_result(
				  fun_file_read_at(&handle, 0, buffer, 8, &got))) &&
			  got == 0 && buffer[0] == 0x5a;

	size_t total = 99;
	MemoryResult allocation = fun_memory_allocate(8);
	if (fun_error_is_error(allocation.error)) {
		(void)await_result(fun_file_close(&handle));
		expect(false, "empty_file");
		return;
	}
	ok = ok &&
		 fun_error_is_ok(await_result(
			 fun_file_read_whole(&handle, allocation.value, &total))) &&
		 total == 0;
	fun_memory_free(&allocation.value);
	(void)await_result(fun_file_close(&handle));
	expect(ok, "empty_file");
}

static void test_read_whole(void)
{
	const char *path = "fh_whole.tmp";
	char content[2 * PAGE + 17];
	for (size_t i = 0; i < sizeof content; i++)
		content[i] = (char)((i * 7) % 253);
	if (!write_direct(path, content, sizeof content)) {
		expect(false, "read_whole");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	size_t total = 0;
	MemoryResult fit = fun_memory_allocate(sizeof content);
	MemoryResult small = fun_memory_allocate(64);
	bool ok = opened && fit.value && small.value &&
			  fun_error_is_ok(await_result(
				  fun_file_read_whole(&handle, fit.value, &total))) &&
			  total == sizeof content &&
			  fun_memory_compare((Memory)(fit.value), (Memory)(content),
								 sizeof content)
					  .value == 0;
	ErrorResult too_small =
		await_result(fun_file_read_whole(&handle, small.value, &total));
	ok = ok && too_small.code == ERROR_CODE_BUFFER_TOO_SMALL;
	fun_memory_free(&fit.value);
	fun_memory_free(&small.value);
	(void)await_result(fun_file_close(&handle));
	expect(ok, "read_whole");
}

static void test_write_extend_and_zero_length(void)
{
	const char *path = "fh_write.tmp";
	FileHandle handle = { 0 };
	bool opened = open_handle(
		&handle, path, (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE),
		FILE_MODE_MMAP);
	bool ok =
		opened &&
		fun_error_is_ok(await_result(fun_file_write_at(&handle, 0, NULL, 0))) &&
		file_size_is(&handle, 0);
	ok = ok &&
		 fun_error_is_ok(
			 await_result(fun_file_write_at(&handle, 10, "AB", 2))) &&
		 file_size_is(&handle, 12);
	(void)await_result(fun_file_close(&handle));

	char buffer[16] = { 0 };
	ok = ok && read_direct(path, buffer, 12) && buffer[10] == 'A' &&
		 buffer[11] == 'B';
	expect(ok, "write_extend_and_zero_length");
}

static void test_append_handle(void)
{
	const char *path = "fh_append.tmp";
	if (!write_direct(path, "AAA", 3)) {
		expect(false, "append_handle");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path,
							  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_APPEND |
											 FUN_FILE_FOLLOW_LINKS),
							  FILE_MODE_MMAP);
	bool ok = opened && file_size_is(&handle, 3);
	ok = ok &&
		 fun_error_is_ok(
			 await_result(fun_file_write_at(&handle, 0, "BBB", 3))) &&
		 file_size_is(&handle, 6);
	ErrorResult non_zero = await_result(fun_file_write_at(&handle, 1, "C", 1));
	ok = ok && non_zero.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
		 file_size_is(&handle, 6);
	(void)await_result(fun_file_close(&handle));

	char buffer[8] = { 0 };
	ok = ok && read_direct(path, buffer, 6) &&
		 fun_memory_compare((Memory)(buffer), (Memory)("AAABBB"), 6).value == 0;
	expect(ok, "append_handle");
}

static void test_truncate_on_open(void)
{
	const char *path = "fh_trunc.tmp";
	const char *fresh = "fh_trunc_new.tmp";
	const char *never = "fh_trunc_missing.tmp";
	bool ok = write_direct(path, "content", 7);

	FileHandle handle;
	ok = ok &&
		 open_handle(&handle, path,
					 (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE),
					 FILE_MODE_MMAP) &&
		 file_size_is(&handle, 0);
	(void)await_result(fun_file_close(&handle));

	ok = ok &&
		 open_handle(&handle, fresh,
					 (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE),
					 FILE_MODE_MMAP) &&
		 file_size_is(&handle, 0);
	(void)await_result(fun_file_close(&handle));

	FileHandle missing = { 0 };
	ErrorResult refused = await_result(
		fun_file_open(&missing, never,
					  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE |
									 FUN_FILE_REQUIRE_EXISTING),
					  FILE_MODE_MMAP));
	ok = ok && refused.code == ERROR_CODE_FILE_NOT_FOUND;
	expect(ok, "truncate_on_open");
}

static void test_direction_and_flush(void)
{
	const char *path = "fh_direction.tmp";
	if (!write_direct(path, "abc", 3)) {
		expect(false, "direction_and_flush");
		return;
	}

	FileHandle reader, writer;
	bool opened_read =
		open_handle(&reader, path, FUN_FILE_READ, FILE_MODE_MMAP);
	bool opened_write =
		open_handle(&writer, path, FUN_FILE_WRITE, FILE_MODE_MMAP);

	ErrorResult write_on_reader =
		await_result(fun_file_write_at(&reader, 0, "x", 1));
	char byte = 0;
	size_t got = 0;
	ErrorResult read_on_writer =
		await_result(fun_file_read_at(&writer, 0, &byte, 1, &got));
	ErrorResult flush_on_reader =
		await_result(fun_file_flush(&reader, FILE_DURABILITY_SYNC));

	bool ok = opened_read && opened_write &&
			  write_on_reader.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
			  read_on_writer.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
			  flush_on_reader.code == ERROR_CODE_FILE_INVALID_ARGUMENT &&
			  fun_error_is_ok(await_result(
				  fun_file_flush(&writer, FILE_DURABILITY_SYNC))) &&
			  fun_error_is_ok(
				  await_result(fun_file_flush(&writer, FILE_DURABILITY_ASYNC)));

	(void)await_result(fun_file_close(&reader));
	(void)await_result(fun_file_close(&writer));
	expect(ok, "direction_and_flush");
}

static void test_misuse_and_await_zero(void)
{
	FileHandle handle = { 0 };
	size_t got = 0;
	ErrorResult null_handle =
		await_result(fun_file_read_at(NULL, 0, NULL, 0, &got));
	ErrorResult null_got =
		await_result(fun_file_read_at(&handle, 0, NULL, 0, NULL));
	ErrorResult closed = await_result(fun_file_close(&handle));

	const char *path = "fh_await_zero.tmp";
	FileHandle missing = { 0 };
	ErrorResult failed_open = await_zero(
		fun_file_open(&missing, path, FUN_FILE_READ, FILE_MODE_MMAP));

	expect(null_handle.code == ERROR_CODE_NULL_POINTER &&
			   null_got.code == ERROR_CODE_NULL_POINTER &&
			   closed.code == ERROR_CODE_FILE_NOT_OPEN &&
			   failed_open.code == ERROR_CODE_FILE_NOT_FOUND,
		   "misuse_and_await_zero");
}

static void test_close_releases(void)
{
	const char *path = "fh_close.tmp";
	if (!write_direct(path, "abc", 3)) {
		expect(false, "close_releases");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	bool first_close = fun_error_is_ok(await_result(fun_file_close(&handle)));
	ErrorResult second_close = await_result(fun_file_close(&handle));
	size_t got = 0;
	ErrorResult read_after =
		await_result(fun_file_read_at(&handle, 0, NULL, 0, &got));
	ErrorResult reopen = await_result(
		fun_file_open(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP));

	expect(opened && first_close &&
			   second_close.code == ERROR_CODE_FILE_NOT_OPEN &&
			   read_after.code == ERROR_CODE_FILE_NOT_OPEN &&
			   fun_error_is_ok(reopen),
		   "close_releases");
	(void)await_result(fun_file_close(&handle));
}

static void test_symlink_policy(void)
{
	const char *target = "fh_link_target.tmp";
	const char *link = "fh_link.tmp";
	if (!write_direct(target, "linked", 6)) {
		expect(false, "symlink_policy");
		return;
	}
	if (!test_platform_create_symlink(target, link)) {
		skip("symlink_policy", "symlinks unavailable");
		return;
	}

	FileHandle refused = { 0 };
	ErrorResult link_refused = await_result(
		fun_file_open(&refused, link, FUN_FILE_READ, FILE_MODE_MMAP));

	FileHandle followed;
	bool opened = open_handle(
		&followed, link, (FunFileFlags)(FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS),
		FILE_MODE_MMAP);
	char buffer[8] = { 0 };
	size_t got = 0;
	bool ok =
		opened &&
		fun_error_is_ok(
			await_result(fun_file_read_at(&followed, 0, buffer, 6, &got))) &&
		got == 6 &&
		fun_memory_compare((Memory)(buffer), (Memory)("linked"), 6).value == 0;
	(void)await_result(fun_file_close(&followed));
	expect(link_refused.code == ERROR_CODE_PATH_INVALID && ok,
		   "symlink_policy");
}

static void test_directory_refused(void)
{
	FileHandle handle = { 0 };
	ErrorResult error = await_result(
		fun_file_open(&handle, ".", FUN_FILE_READ, FILE_MODE_MMAP));
	expect(error.code == ERROR_CODE_FILE_NOT_REGULAR, "directory_refused");
}

static void test_fifo_policy(void)
{
	const char *path = "fh_fifo";
	if (!test_platform_create_fifo(path)) {
		skip("fifo_policy", "FIFO not supported here");
		return;
	}

	FileHandle refused = { 0 };
	ErrorResult without_flag = await_result(
		fun_file_open(&refused, path, FUN_FILE_READ, FILE_MODE_MMAP));

	FileHandle opened_handle = { 0 };
	ErrorResult with_flag = await_result(fun_file_open(
		&opened_handle, path,
		(FunFileFlags)(FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS), FILE_MODE_MMAP));
	uint64_t size = 0;
	ErrorResult sized = await_result(fun_file_size_of(&opened_handle, &size));
	(void)await_result(fun_file_close(&opened_handle));

	expect(without_flag.code == ERROR_CODE_FILE_NOT_REGULAR &&
			   fun_error_is_ok(with_flag) &&
			   sized.code == ERROR_CODE_FILE_NOT_REGULAR,
		   "fifo_policy");
}

static void test_concurrent_reads(void)
{
	const char *path = "fh_concurrent.tmp";
	char content[2 * PAGE];
	for (size_t i = 0; i < sizeof content; i++)
		content[i] = (char)((i * 3) % 249);
	if (!write_direct(path, content, sizeof content)) {
		expect(false, "concurrent_reads");
		return;
	}

	char first[64] = { 0 }, second[64] = { 0 };
	int failures = -1;
	bool started_mmap = test_platform_concurrent_reads(
		path, FILE_MODE_MMAP, 0, PAGE, sizeof first, first, second, &failures);
	bool mmap_ok =
		started_mmap && failures == 0 &&
		fun_memory_compare((Memory)(first), (Memory)(content), sizeof first)
				.value == 0 &&
		fun_memory_compare((Memory)(second), (Memory)(content + PAGE),
						   sizeof second)
				.value == 0;

	fun_memory_copy((Memory)(const char[sizeof(first)]){ 0 }, (Memory)first,
					sizeof(first));
	fun_memory_copy((Memory)(const char[sizeof(second)]){ 0 }, (Memory)second,
					sizeof(second));
	failures = -1;
	bool started_auto = test_platform_concurrent_reads(
		path, FILE_MODE_AUTO, 0, PAGE, sizeof first, first, second, &failures);
	bool auto_ok =
		started_auto && failures == 0 &&
		fun_memory_compare((Memory)(first), (Memory)(content), sizeof first)
				.value == 0 &&
		fun_memory_compare((Memory)(second), (Memory)(content + PAGE),
						   sizeof second)
				.value == 0;

	expect(mmap_ok, "concurrent_reads_mmap");
	expect(auto_ok, "concurrent_reads_adaptive");
}

static void test_result_status(void)
{
	const char *path = "fh_status.tmp";
	const char *missing = "fh_status_missing.tmp";
	bool ok = write_direct(path, "abc", 3);

	FileHandle handle = { 0 };
	AsyncResult opened =
		fun_file_open(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	ok = ok && opened.status == ASYNC_COMPLETED &&
		 opened.error.code == ERROR_CODE_NO_ERROR;

	uint64_t size = 0;
	AsyncResult sized = fun_file_size_of(&handle, &size);
	ok = ok && sized.status == ASYNC_COMPLETED && size == 3;

	AsyncResult flushed = fun_file_flush(&handle, FILE_DURABILITY_ASYNC);
	ok = ok && flushed.status == ASYNC_COMPLETED;

	AsyncResult closed = fun_file_close(&handle);
	ok = ok && closed.status == ASYNC_COMPLETED;

	FileHandle absent = { 0 };
	AsyncResult failed =
		fun_file_open(&absent, missing, FUN_FILE_READ, FILE_MODE_MMAP);
	ok = ok && failed.status == ASYNC_ERROR &&
		 failed.error.code == ERROR_CODE_FILE_NOT_FOUND;

	expect(ok, "result_status_matches_error");
}

static void test_unknown_size_read(void)
{
	TestCaseOutcome outcome =
		test_platform_unknown_size_read("fh_unknown_pipe");
	if (outcome == TEST_CASE_SKIP)
		skip("unknown_size_read", "no size-less target available");
	else
		expect(outcome == TEST_CASE_PASS, "unknown_size_read_short_completion");
}

static void test_write_non_regular(void)
{
	TestCaseOutcome outcome =
		test_platform_write_non_regular("fh_nonregular_pipe");
	if (outcome == TEST_CASE_SKIP)
		skip("write_non_regular", "fixture unavailable");
	else
		expect(outcome == TEST_CASE_PASS, "write_non_regular_is_io_failed");
}

static void test_open_permission_denied(void)
{
	TestCaseOutcome outcome =
		test_platform_open_permission_denied("fh_denied.tmp");
	if (outcome == TEST_CASE_SKIP)
		skip("open_permission_denied", "not enforceable here");
	else
		expect(outcome == TEST_CASE_PASS, "open_permission_denied");
}

static void test_ring_strategy(void)
{
	if (!ring_available()) {
		skip("ring_strategy", "ring unavailable");
		return;
	}

	const char *path = "fh_ring.tmp";
	const char *content = "ring strategy payload";
	size_t length = (size_t)fun_string_length(content);
	if (!write_direct(path, content, length)) {
		expect(false, "ring_strategy");
		return;
	}

	FileHandle reader;
	bool opened =
		open_handle(&reader, path, FUN_FILE_READ, FILE_MODE_RING_BASED);
	char buffer[32] = { 0 };
	size_t got = 0;
	bool ok =
		opened &&
		fun_error_is_ok(
			await_result(fun_file_read_at(&reader, 0, buffer, length, &got))) &&
		got == length &&
		fun_memory_compare((Memory)(buffer), (Memory)(content), length).value ==
			0;
	(void)await_result(fun_file_close(&reader));

	const char *out = "fh_ring_write.tmp";
	FileHandle writer;
	opened = open_handle(&writer, out,
						 (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE),
						 FILE_MODE_RING_BASED);
	ok = ok && opened &&
		 fun_error_is_ok(
			 await_result(fun_file_write_at(&writer, 0, content, length)));
	(void)await_result(fun_file_close(&writer));
	fun_memory_copy((Memory)(const char[sizeof(buffer)]){ 0 }, (Memory)buffer,
					sizeof(buffer));
	ok =
		ok && read_direct(out, buffer, length) &&
		fun_memory_compare((Memory)(buffer), (Memory)(content), length).value ==
			0;
	expect(ok, "ring_strategy");
}

static void test_ring_append(void)
{
	if (!ring_available()) {
		skip("ring_append", "ring unavailable");
		return;
	}

	const char *path = "fh_ring_append.tmp";
	if (!write_direct(path, "head-", 5)) {
		expect(false, "ring_append");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path,
							  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_APPEND),
							  FILE_MODE_RING_BASED);
	bool ok =
		opened &&
		fun_error_is_ok(await_result(fun_file_write_at(&handle, 0, "tail", 4)));
	(void)await_result(fun_file_close(&handle));

	char buffer[16] = { 0 };
	ok = ok && read_direct(path, buffer, 9) &&
		 fun_memory_compare((Memory)(buffer), (Memory)("head-tail"), 9).value ==
			 0;
	expect(ok, "ring_append");
}

static void test_one_shot_equivalence(void)
{
	const char *path = "fh_once.tmp";
	const char *missing = "fh_once_missing.tmp";
	bool ok = write_direct(path, "ABCDEFGH", 8);

	MemoryResult buffer = fun_memory_allocate(8);
	MemoryResult small = fun_memory_allocate(64);
	if (fun_error_is_error(buffer.error) || fun_error_is_error(small.error)) {
		expect(false, "one_shot_equivalence");
		return;
	}

	Read read_all = { .file_path = path,
					  .output = buffer.value,
					  .bytes_to_read = 8,
					  .offset = 0 };
	ok = ok &&
		 fun_error_is_ok(await_result(fun_read_file_in_memory(read_all))) &&
		 fun_memory_compare((Memory)(buffer.value), (Memory)("ABCDEFGH"), 8)
				 .value == 0;

	Read beyond = { .file_path = path,
					.output = buffer.value,
					.bytes_to_read = 8,
					.offset = 4 };
	ok = ok && await_result(fun_read_file_in_memory(beyond)).code ==
				   ERROR_CODE_FILE_EOF;

	Read too_big = { .file_path = path,
					 .output = small.value,
					 .bytes_to_read = 5000,
					 .offset = 0 };
	ok = ok && await_result(fun_read_file_in_memory(too_big)).code ==
				   ERROR_CODE_BUFFER_TOO_SMALL;

	Read missing_read = { .file_path = missing,
						  .output = small.value,
						  .bytes_to_read = 0,
						  .offset = 0 };
	ok = ok &&
		 await_result(fun_read_file_in_memory(missing_read)).code ==
			 ERROR_CODE_FILE_NOT_FOUND &&
		 await_zero(fun_read_file_in_memory(missing_read)).code ==
			 ERROR_CODE_FILE_NOT_FOUND;

	Write write_inner = { .file_path = path,
						  .input = (Memory) "XYZ",
						  .bytes_to_write = 3,
						  .offset = 0,
						  .mode = FILE_MODE_MMAP };
	ok = ok &&
		 fun_error_is_ok(await_result(fun_write_memory_to_file(write_inner)));
	char after[8] = { 0 };
	ok = ok && read_direct(path, after, 8) &&
		 fun_memory_compare((Memory)(after), (Memory)("XYZDEF"), 6).value == 0;
	fun_memory_free(&buffer.value);
	fun_memory_free(&small.value);
	expect(ok, "one_shot_equivalence");
}

static void test_one_shot_adaptive(void)
{
	const char *path = "fh_adaptive.tmp";
	if (!write_direct(path, "adaptive", 8)) {
		expect(false, "one_shot_adaptive");
		return;
	}

	FileAdaptiveState adaptive = { 0 };
	MemoryResult buffer = fun_memory_allocate(8);
	if (fun_error_is_error(buffer.error)) {
		expect(false, "one_shot_adaptive");
		return;
	}
	Read first = { .file_path = path,
				   .output = buffer.value,
				   .bytes_to_read = 8,
				   .offset = 0,
				   .mode = FILE_MODE_AUTO,
				   .adaptive = &adaptive };
	bool ok = fun_error_is_ok(await_result(fun_read_file_in_memory(first)));
	bool updated = adaptive.last_op_ns != 0;

	Read second = first;
	ok = ok && fun_error_is_ok(await_result(fun_read_file_in_memory(second)));
	fun_memory_free(&buffer.value);
	expect(ok && updated, "one_shot_adaptive");
}

static void test_one_shot_symlink_write(void)
{
	const char *target = "fh_once_link_target.tmp";
	const char *link = "fh_once_link.tmp";
	if (!write_direct(target, "before", 6)) {
		expect(false, "one_shot_symlink_write");
		return;
	}
	if (!test_platform_create_symlink(target, link)) {
		skip("one_shot_symlink_write", "symlinks unavailable");
		return;
	}

	Write request = { .file_path = link,
					  .input = (Memory) "after!",
					  .bytes_to_write = 6,
					  .offset = 0,
					  .mode = FILE_MODE_MMAP };
	bool ok = fun_error_is_ok(await_result(fun_write_memory_to_file(request)));
	char buffer[8] = { 0 };
	ok = ok && read_direct(target, buffer, 6) &&
		 fun_memory_compare((Memory)(buffer), (Memory)("after!"), 6).value == 0;
	expect(ok, "one_shot_symlink_write");
}

static void test_platform_sharing(void)
{
	const char *path = "fh_sharing.tmp";
	const char *renamed = "fh_sharing_renamed.tmp";
	if (!write_direct(path, "shared", 6)) {
		expect(false, "platform_sharing");
		return;
	}

	FileHandle handle;
	bool opened = open_handle(&handle, path, FUN_FILE_READ, FILE_MODE_MMAP);
	bool second_writer = opened && test_platform_second_writer_opens(path);
	bool renamed_ok = opened && test_platform_rename_while_open(path, renamed);

	(void)await_result(fun_file_close(&handle));
	(void)test_platform_rename_while_open(renamed, path);
	expect(opened, "platform_sharing_open");
	expect(second_writer, "platform_sharing_second_writer");
	expect(renamed_ok, "platform_sharing_rename");
}

static void test_platform_cancelled_ring(void)
{
	TestCaseOutcome outcome =
		test_platform_cancelled_ring_close("fh_cancel_scratch.tmp");
	if (outcome == TEST_CASE_SKIP)
		skip("platform_cancelled_ring_close", "not applicable");
	else
		expect(outcome == TEST_CASE_PASS, "platform_cancelled_ring_close");
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	char fixture_dir[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	test_platform_fixture_dir(fixture_dir, sizeof fixture_dir);

	fun_console_write_line("file handle tests");
	if (fixture_dir[0] == '\0') {
		fun_console_write_line("FAIL: fixture directory unavailable");
		fun_console_flush();
		return 1;
	}
	fun_console_write("fixtures: ");
	fun_console_write_line(fixture_dir);
	expect(test_platform_fixture_path_drive_preserved(),
		   "fixture_path_drive_preserved");

	char probe_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	TestCaseOutcome probe_outcome =
		test_platform_fixture_long_path_probe(probe_path, sizeof probe_path);
	if (probe_outcome == TEST_CASE_SKIP)
		skip("fixture_long_non_ascii_path", "temp root cannot host long path");
	else
		expect(probe_outcome == TEST_CASE_PASS, "fixture_long_non_ascii_path");

	test_open_read_does_not_create();
	test_open_invalid_flags();
	test_open_already_open();
	test_result_status();
	test_read_window();
	test_zero_capacity();
	test_page_boundary_read();
	test_empty_file();
	test_read_whole();
	test_write_extend_and_zero_length();
	test_append_handle();
	test_truncate_on_open();
	test_direction_and_flush();
	test_misuse_and_await_zero();
	test_close_releases();
	test_symlink_policy();
	test_directory_refused();
	test_fifo_policy();
	test_open_permission_denied();
	test_unknown_size_read();
	test_write_non_regular();
	test_concurrent_reads();
	test_ring_strategy();
	test_ring_append();
	test_one_shot_equivalence();
	test_one_shot_adaptive();
	test_one_shot_symlink_write();
	test_platform_sharing();
	test_platform_cancelled_ring();

	test_platform_cleanup_fixtures();

	fun_console_write_line("file handle tests done");
	if (g_skipped != 0)
		fun_console_write_line("some cases were skipped (see above)");
	if (g_failures != 0) {
		char summary[96];
		StringTemplateParam params[2] = {
			{ .key = "failed", .value = { .intValue = g_failures } },
			{ .key = "skipped", .value = { .intValue = g_skipped } },
		};
		if (fun_error_is_ok(
				fun_string_template("failed=#{failed} skipped=#{skipped}",
									params, 2, summary, sizeof summary)
					.error)) {
			fun_console_write("FAILED ");
			fun_console_write_line(summary);
		} else {
			fun_console_write_line("FAILED");
		}
		return 1;
	}
	fun_console_write_line("all file handle tests passed");
	return 0;
}
