#define _DEFAULT_SOURCE
#include "test_platform.h"

#include "fundamental/async/async.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

/* Declared by <stdio.h>/<stdlib.h> on POSIX; both are banned in test sources. */
extern int rename(const char *oldpath, const char *newpath);
extern char *mkdtemp(char *template_name);

bool test_platform_create_symlink(const char *target_path,
								  const char *link_path)
{
	(void)unlink(link_path);
	return symlink(target_path, link_path) == 0;
}

bool test_platform_create_fifo(const char *path)
{
	(void)unlink(path);
	return mkfifo(path, 0600) == 0;
}

struct read_job {
	FileHandle *handle;
	uint64_t offset;
	size_t length;
	char *buffer;
	int failed;
};

static void *read_worker(void *argument)
{
	struct read_job *job = (struct read_job *)argument;
	size_t got = 0;
	ErrorResult error =
		fun_async_await_result(fun_file_read_at(job->handle, job->offset,
												job->buffer, job->length, &got),
							   -1);
	if (fun_error_is_error(error) || got != job->length)
		job->failed = 1;
	return NULL;
}

bool test_platform_concurrent_reads(const char *path, FileMode mode,
									uint64_t offset_a, uint64_t offset_b,
									size_t length, char *buffer_a,
									char *buffer_b, int *failures)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  mode),
			-1)))
		return false;

	struct read_job jobs[2] = {
		{ .handle = &handle,
		  .offset = offset_a,
		  .length = length,
		  .buffer = buffer_a,
		  .failed = 0 },
		{ .handle = &handle,
		  .offset = offset_b,
		  .length = length,
		  .buffer = buffer_b,
		  .failed = 0 },
	};
	pthread_t threads[2];
	bool started =
		pthread_create(&threads[0], NULL, read_worker, &jobs[0]) == 0 &&
		pthread_create(&threads[1], NULL, read_worker, &jobs[1]) == 0;
	if (started) {
		pthread_join(threads[0], NULL);
		pthread_join(threads[1], NULL);
	}
	(void)fun_async_await_result(fun_file_close(&handle), -1);

	*failures = jobs[0].failed + jobs[1].failed;
	return started;
}

bool test_platform_second_writer_opens(const char *path)
{
	int descriptor = open(path, O_RDWR);
	if (descriptor < 0)
		return false;
	close(descriptor);
	return true;
}

bool test_platform_rename_while_open(const char *path, const char *renamed_path)
{
	return rename(path, renamed_path) == 0;
}

static char g_fixture_dir[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];

static void fixture_remove_directory(const char *path)
{
	if (!path || path[0] == '\0')
		return;
	char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path = { .components = components,
					  .count = 0,
					  .is_absolute = false,
					  .capacity = FUN_PATH_MAX_COMPONENTS,
					  .root = NULL };
	if (fun_error_is_ok(
			fun_path_from_cstr(path, scratch, sizeof scratch, &dir_path)))
		(void)fun_filesystem_remove_directory(dir_path);
}

/*
 * Shared fixture-child helper for test_platform_fixture_dir and the probe:
 * build root + "/" + prefix + XXXXXX without fun_string_template, reject before
 * mkdtemp when the template length does not fit capacity, create the unique
 * directory and copy the created path into path_out with checked copies.
 */
static bool fixture_create_child(const char *root, const char *prefix,
								 char *path_out, size_t capacity)
{
	if (capacity > 0 && path_out)
		path_out[0] = '\0';
	char with_separator[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	voidResult separator_join =
		fun_string_join(root, "/", with_separator, sizeof with_separator);
	if (fun_error_is_error(separator_join.error))
		return false;
	char with_prefix[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	voidResult prefix_join = fun_string_join(with_separator, prefix,
											 with_prefix, sizeof with_prefix);
	if (fun_error_is_error(prefix_join.error))
		return false;
	char template_name[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	voidResult suffix_join = fun_string_join(
		with_prefix, "XXXXXX", template_name, sizeof template_name);
	if (fun_error_is_error(suffix_join.error))
		return false;
	/* mkdtemp preserves the template length, so reject before creating a
	   directory when the rendered path cannot fit the caller's buffer. */
	if (fun_string_length(template_name) >= capacity)
		return false;
	char *created = mkdtemp(template_name);
	if (!created)
		return false;
	if (fun_error_is_error(
			fun_string_copy(created, path_out, capacity).error)) {
		fixture_remove_directory(created);
		if (capacity > 0 && path_out)
			path_out[0] = '\0';
		return false;
	}
	return true;
}

void test_platform_fixture_dir(char *path_out, size_t capacity)
{
	if (capacity > 0)
		path_out[0] = '\0';
	g_fixture_dir[0] = '\0';

	if (!fixture_create_child("/tmp", "fundamental-filehandle.", path_out,
							  capacity))
		return;
	if (chdir(path_out) != 0) {
		fixture_remove_directory(path_out);
		if (capacity > 0)
			path_out[0] = '\0';
		return;
	}
	if (fun_error_is_error(
			fun_string_copy(path_out, g_fixture_dir, sizeof g_fixture_dir)
				.error)) {
		(void)chdir("/");
		fixture_remove_directory(path_out);
		if (capacity > 0)
			path_out[0] = '\0';
		g_fixture_dir[0] = '\0';
		return;
	}
}

bool test_platform_fixture_path_drive_preserved(void)
{
	return true;
}

void test_platform_cleanup_fixtures(void)
{
	if (g_fixture_dir[0] == '\0')
		return;

	(void)chdir("/");
	char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path = { .components = components,
					  .count = 0,
					  .is_absolute = false,
					  .capacity = FUN_PATH_MAX_COMPONENTS,
					  .root = NULL };
	if (fun_error_is_ok(fun_path_from_cstr(g_fixture_dir, scratch,
										   sizeof scratch, &dir_path))) {
		char listing[4096];
		listing[0] = '\0';
		if (fun_error_is_ok(fun_filesystem_list_directory(dir_path, listing))) {
			StringLength length = fun_string_length(listing);
			StringPosition pos = 0;
			while (pos < (StringPosition)length) {
				StringPosition newline =
					fun_string_index_of(listing, "\n", pos);
				StringLength line_length =
					(newline < 0) ? length - (StringLength)pos :
									(StringLength)newline - (StringLength)pos;
				char line[512];
				if (line_length > 0 &&
					fun_error_is_ok(fun_string_substring(listing, (size_t)pos,
														 (size_t)line_length,
														 line, sizeof line)
										.error)) {
					StringPosition tab = fun_string_index_of(line, "\t", 0);
					if (tab >= 0) {
						char with_slash[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
						char path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
						if (fun_error_is_ok(fun_string_join(g_fixture_dir, "/",
															with_slash,
															sizeof with_slash)
												.error) &&
							fun_error_is_ok(fun_string_join(with_slash,
															line + tab + 1,
															path, sizeof path)
												.error))
							(void)unlink(path);
					}
				}
				if (newline < 0)
					break;
				pos = newline + 1;
			}
		}
		(void)fun_filesystem_remove_directory(dir_path);
	}
	g_fixture_dir[0] = '\0';
}

#define PROBE_ROOT_PREFIX "fhprobe-"
#define PROBE_ROOT_SUFFIX "-dir"
#define PROBE_CONTROL_CHILD "control"
#define PROBE_CHILD_PREFIX "fixture."
/* U+3042 HIRAGANA LETTER A: 3 UTF-8 bytes. 48 repeats with the ASCII
   prefix/suffix make a 156-byte component (within NAME_MAX) and a full
   fixture path well above 128 UTF-8 bytes under the fixed /tmp root. */
#define PROBE_REPEAT 48
static const char PROBE_CHAR_UTF8[] = "\xE3\x81\x82";

static bool probe_append_component(char *out, size_t out_size, size_t repeat)
{
	size_t prefix_length = (size_t)fun_string_length(PROBE_ROOT_PREFIX);
	size_t suffix_length = (size_t)fun_string_length(PROBE_ROOT_SUFFIX);
	size_t char_length = (size_t)fun_string_length(PROBE_CHAR_UTF8);
	if (prefix_length + repeat * char_length + suffix_length >= out_size)
		return false;
	if (fun_error_is_error(
			fun_string_copy(PROBE_ROOT_PREFIX, out, out_size).error))
		return false;
	size_t position = prefix_length;
	for (size_t i = 0; i < repeat; i++) {
		if (fun_error_is_error(fun_memory_copy((Memory)PROBE_CHAR_UTF8,
											   (Memory)(out + position),
											   char_length)
								   .error))
			return false;
		position += char_length;
	}
	return fun_error_is_ok(
		fun_string_copy(PROBE_ROOT_SUFFIX, out + position, out_size - position)
			.error);
}

static bool probe_join_path(char *out, size_t out_size, const char *left,
							const char *right, char separator)
{
	char base[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	char separator_text[2] = { separator, '\0' };
	size_t left_length = (size_t)fun_string_length(left);
	if (left_length > 0 && left[left_length - 1] == separator) {
		if (fun_error_is_error(fun_string_copy(left, base, sizeof base).error))
			return false;
	} else {
		if (fun_error_is_error(
				fun_string_join(left, separator_text, base, sizeof base).error))
			return false;
	}
	return fun_error_is_ok(fun_string_join(base, right, out, out_size).error);
}

TestCaseOutcome test_platform_fixture_long_path_probe(char *path_out,
													  size_t capacity)
{
	if (capacity > 0)
		path_out[0] = '\0';
	if (capacity < TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY)
		return TEST_CASE_FAIL;

	TestCaseOutcome outcome = TEST_CASE_SKIP;
	char base[] = "/tmp/fundamental-filehandle-probe.XXXXXX";
	char control_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };
	char root_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };
	char fixture_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };

	if (!mkdtemp(base)) {
		base[0] = '\0';
		goto cleanup;
	}

	/* Precondition (a): a short-ASCII control child under the unique base
	   proves /tmp is writable and the library path pipeline works. */
	if (!probe_join_path(control_path, sizeof control_path, base,
						 PROBE_CONTROL_CHILD, '/')) {
		outcome = TEST_CASE_FAIL;
		goto cleanup;
	}
	{
		char control_scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		const char *control_components[FUN_PATH_MAX_COMPONENTS];
		Path control_dir = { .components = control_components,
							 .count = 0,
							 .is_absolute = false,
							 .capacity = FUN_PATH_MAX_COMPONENTS,
							 .root = NULL };
		char rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (fun_error_is_error(fun_path_from_cstr(control_path, control_scratch,
												  sizeof control_scratch,
												  &control_dir)) ||
			fun_error_is_error(fun_filesystem_create_directory(control_dir)))
			goto cleanup;
		bool round_trip = fun_error_is_ok(fun_path_to_string(
							  control_dir, rendered, sizeof rendered)) &&
						  fun_string_compare(rendered, control_path) == 0;
		ErrorResult removed = fun_filesystem_remove_directory(control_dir);
		if (!round_trip || fun_error_is_error(removed))
			goto cleanup;
	}

	/* The preconditions passed; from here every failure is a regression. */
	outcome = TEST_CASE_FAIL;
	{
		char root_component[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (!probe_append_component(root_component, sizeof root_component,
									PROBE_REPEAT) ||
			!probe_join_path(root_path, sizeof root_path, base, root_component,
							 '/'))
			goto cleanup;
	}
	{
		char root_scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		const char *root_components[FUN_PATH_MAX_COMPONENTS];
		Path root_dir = { .components = root_components,
						  .count = 0,
						  .is_absolute = false,
						  .capacity = FUN_PATH_MAX_COMPONENTS,
						  .root = NULL };
		char rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (fun_error_is_error(fun_path_from_cstr(
				root_path, root_scratch, sizeof root_scratch, &root_dir)) ||
			fun_error_is_error(fun_filesystem_create_directory(root_dir)) ||
			fun_error_is_error(
				fun_path_to_string(root_dir, rendered, sizeof rendered)) ||
			fun_string_compare(rendered, root_path) != 0 ||
			fun_string_length(rendered) < 128 ||
			fun_string_index_of(rendered, PROBE_CHAR_UTF8, 0) < 0)
			goto cleanup;
	}
	if (!fixture_create_child(root_path, PROBE_CHILD_PREFIX, fixture_path,
							  sizeof fixture_path))
		goto cleanup;
	{
		StringLength length = fun_string_length(fixture_path);
		if (length < 128 ||
			fun_string_index_of(fixture_path, PROBE_CHAR_UTF8, 0) < 0 ||
			length >= capacity ||
			fun_error_is_error(
				fun_string_copy(fixture_path, path_out, capacity).error))
			goto cleanup;
		outcome = TEST_CASE_PASS;
	}

cleanup:
	fixture_remove_directory(fixture_path);
	fixture_remove_directory(root_path);
	fixture_remove_directory(control_path);
	fixture_remove_directory(base);
	return outcome;
}

struct writer_job {
	const char *path;
	size_t length;
	int ok;
};

static void *fifo_writer(void *argument)
{
	struct writer_job *job = (struct writer_job *)argument;
	int fd = open(job->path, O_WRONLY);
	if (fd < 0)
		return NULL;
	job->ok = write(fd, "data", job->length) == (ssize_t)job->length;
	close(fd);
	return NULL;
}

TestCaseOutcome test_platform_unknown_size_read(const char *scratch_path)
{
	if (!test_platform_create_fifo(scratch_path))
		return TEST_CASE_SKIP;

	/*
	 * The writer blocks in open(O_WRONLY) until a reader exists, so the
	 * reading handle is opened first and the writer joined before the read
	 * is submitted: joining after the read would submit it against a pipe
	 * the writer may not have written to yet, so the completion would not
	 * be the fixture's 4 buffered bytes.
	 *
	 * This order relies on fun_file_open completing the OS open
	 * synchronously (arch/file/linux-amd64/fileHandle.c does): the open is
	 * what unblocks the writer. A deferred open would leave the join below
	 * waiting on a writer that is still in open(O_WRONLY), which is a hang
	 * rather than a failure.
	 *
	 * The job is static because the detach on the open-failure path below
	 * can outlive this frame: a detached writer must not point at stack
	 * storage of a function that has returned. The suite is sequential and
	 * concurrent runs are separate processes, so one static is safe.
	 */
	static struct writer_job job;
	job.path = scratch_path;
	job.length = 4;
	job.ok = 0;
	pthread_t writer;
	if (pthread_create(&writer, NULL, fifo_writer, &job) != 0) {
		unlink(scratch_path);
		return TEST_CASE_SKIP;
	}

	FileHandle handle = { 0 };
	bool opened = fun_error_is_ok(fun_async_await_result(
		fun_file_open(&handle, scratch_path,
					  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
					  FILE_MODE_RING_BASED),
		-1));

	if (!opened) {
		/* No reader ever existed, so the writer is still blocked in
		   open(O_WRONLY): joining it would hang. Detach it and let the
		   process exit reap it, so the case reports a failure. */
		(void)pthread_detach(writer);
		unlink(scratch_path);
		return TEST_CASE_FAIL;
	}

	/* The writer has written 4 bytes and closed its end. */
	pthread_join(writer, NULL);

	char buffer[16] = { 0 };
	size_t got = 0;
	bool ok =
		job.ok &&
		fun_error_is_ok(fun_async_await_result(
			fun_file_read_at(&handle, 0, buffer, sizeof buffer, &got), -1)) &&
		got == 4 &&
		fun_memory_compare((Memory)(buffer), (Memory)("data"), 4).value == 0;
	(void)fun_async_await_result(fun_file_close(&handle), -1);

	unlink(scratch_path);
	return ok ? TEST_CASE_PASS : TEST_CASE_FAIL;
}

TestCaseOutcome test_platform_write_non_regular(const char *scratch_path)
{
	if (!test_platform_create_fifo(scratch_path))
		return TEST_CASE_SKIP;

	FileHandle handle = { 0 };
	bool opened = fun_error_is_ok(fun_async_await_result(
		fun_file_open(&handle, scratch_path,
					  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_FOLLOW_LINKS),
					  FILE_MODE_AUTO),
		-1));
	ErrorResult error =
		fun_async_await_result(fun_file_write_at(&handle, 0, "data", 4), -1);
	if (opened)
		(void)fun_async_await_result(fun_file_close(&handle), -1);
	unlink(scratch_path);
	return (opened && error.code == ERROR_CODE_FILE_IO_FAILED) ?
			   TEST_CASE_PASS :
			   TEST_CASE_FAIL;
}

TestCaseOutcome test_platform_open_permission_denied(const char *scratch_path)
{
	if (geteuid() == 0)
		return TEST_CASE_SKIP; /* root bypasses the permission check */

	int fd = open(scratch_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return TEST_CASE_SKIP;
	close(fd);
	(void)chmod(scratch_path, 0);

	FileHandle handle = { 0 };
	ErrorResult error = fun_async_await_result(
		fun_file_open(&handle, scratch_path, FUN_FILE_READ, FILE_MODE_MMAP),
		-1);
	(void)chmod(scratch_path, 0600);
	unlink(scratch_path);
	return (error.code == ERROR_CODE_PERMISSION_DENIED) ? TEST_CASE_PASS :
														  TEST_CASE_FAIL;
}

TestCaseOutcome test_platform_cancelled_ring_close(const char *scratch_path)
{
	if (!test_platform_create_fifo(scratch_path))
		return TEST_CASE_SKIP;

	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, scratch_path,
						  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_RING_BASED),
			-1))) {
		unlink(scratch_path);
		return TEST_CASE_SKIP;
	}

	/* Heap buffer deliberately leaked: the kernel may still touch it until the
	   ring fd is torn down by the cancellation. */
	MemoryResult buffer = fun_memory_allocate(16);
	if (fun_error_is_error(buffer.error)) {
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		unlink(scratch_path);
		return TEST_CASE_SKIP;
	}
	size_t got = 0;
	/* On Linux the poll that submits also waits for the completion
	   (io_uring_enter with min_complete=1), so a request cannot be observed
	   "submitted but pending" through this API: cancellation here releases the
	   ring the setup step created. The in-flight teardown is exercised by the
	   Windows close-refusal case instead. */
	ErrorResult waited = fun_async_await_result(
		fun_file_read_at(&handle, 0, buffer.value, 16, &got), 0);
	bool timed_out = waited.code == ERROR_CODE_ASYNC_TIMEOUT;
	bool ok =
		timed_out &&
		fun_error_is_ok(fun_async_await_result(fun_file_close(&handle), -1));
	unlink(scratch_path);
	return ok ? TEST_CASE_PASS : TEST_CASE_FAIL;
}
