#define _DEFAULT_SOURCE
#include "test_platform.h"

#include "fundamental/async/async.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

static char g_fixture_dir[256];

void test_platform_fixture_dir(char *path_out, size_t capacity)
{
	if (capacity > 0)
		path_out[0] = '\0';
	g_fixture_dir[0] = '\0';

	char template[] = "/tmp/fundamental-filehandle.XXXXXX";
	char *created = mkdtemp(template);
	if (!created || chdir(created) != 0)
		return;
	if (capacity > 0) {
		size_t length = strlen(created);
		if (length >= capacity)
			length = capacity - 1;
		memcpy(path_out, created, length);
		path_out[length] = '\0';
	}
	(void)snprintf(g_fixture_dir, sizeof g_fixture_dir, "%s", created);
}

void test_platform_cleanup_fixtures(void)
{
	if (g_fixture_dir[0] == '\0')
		return;

	(void)chdir("/");
	DIR *dir = opendir(g_fixture_dir);
	if (dir != NULL) {
		struct dirent *entry;
		while ((entry = readdir(dir)) != NULL) {
			if (strcmp(entry->d_name, ".") == 0 ||
				strcmp(entry->d_name, "..") == 0)
				continue;
			char path[512];
			(void)snprintf(path, sizeof path, "%s/%s", g_fixture_dir,
						   entry->d_name);
			(void)unlink(path);
		}
		closedir(dir);
	}
	(void)rmdir(g_fixture_dir);
	g_fixture_dir[0] = '\0';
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
		got == 4 && memcmp(buffer, "data", 4) == 0;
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
