#include "test_platform.h"

#include "fundamental/async/async.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

bool test_platform_create_symlink(const char *target_path,
								  const char *link_path)
{
	(void)DeleteFileA(link_path);
	return CreateSymbolicLinkA(link_path, target_path,
							   SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE) !=
		   0;
}

bool test_platform_create_fifo(const char *path)
{
	(void)path;
	return false;
}

struct read_job {
	FileHandle *handle;
	uint64_t offset;
	size_t length;
	char *buffer;
	int failed;
};

static DWORD WINAPI read_worker(LPVOID argument)
{
	struct read_job *job = (struct read_job *)argument;
	size_t got = 0;
	ErrorResult error =
		fun_async_await_result(fun_file_read_at(job->handle, job->offset,
												job->buffer, job->length, &got),
							   -1);
	if (fun_error_is_error(error) || got != job->length)
		job->failed = 1;
	return 0;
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
	HANDLE threads[2];
	threads[0] = CreateThread(NULL, 0, read_worker, &jobs[0], 0, NULL);
	threads[1] = CreateThread(NULL, 0, read_worker, &jobs[1], 0, NULL);
	bool started = threads[0] != NULL && threads[1] != NULL;
	if (started) {
		WaitForSingleObject(threads[0], 10000);
		WaitForSingleObject(threads[1], 10000);
	}
	for (int i = 0; i < 2; i++)
		if (threads[i] != NULL)
			CloseHandle(threads[i]);

	(void)fun_async_await_result(fun_file_close(&handle), -1);

	*failures = jobs[0].failed + jobs[1].failed;
	return started;
}

bool test_platform_second_writer_opens(const char *path)
{
	HANDLE writer =
		CreateFileA(path, GENERIC_WRITE,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					NULL, OPEN_EXISTING, 0, NULL);
	if (writer == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(writer);
	return true;
}

bool test_platform_rename_while_open(const char *path, const char *renamed_path)
{
	return MoveFileExA(path, renamed_path, MOVEFILE_REPLACE_EXISTING) != 0;
}

static char g_fixture_dir[MAX_PATH];

void test_platform_fixture_dir(char *path_out, size_t capacity)
{
	if (capacity == 0)
		return;
	path_out[0] = '\0';
	g_fixture_dir[0] = '\0';

	/* A per-run directory under %TEMP% keeps concurrent runs apart and keeps
	   fixtures out of the source tree. GetTempFileNameA picks an unused name
	   atomically; the file it creates is replaced by our directory. */
	char temp[MAX_PATH];
	DWORD length = GetTempPathA(MAX_PATH, temp);
	if (length == 0 || length >= MAX_PATH)
		return;
	if ((size_t)length + 40 >= capacity)
		return;
	char unique[MAX_PATH];
	if (GetTempFileNameA(temp, "fhd", 0, unique) == 0)
		return;
	(void)DeleteFileA(unique);
	if (!CreateDirectoryA(unique, NULL))
		return;
	DWORD attributes = GetFileAttributesA(unique);
	if (attributes == INVALID_FILE_ATTRIBUTES ||
		(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		(void)RemoveDirectoryA(unique);
		return;
	}
	if (!SetCurrentDirectoryA(unique)) {
		(void)RemoveDirectoryA(unique);
		return;
	}
	(void)snprintf(g_fixture_dir, sizeof g_fixture_dir, "%s", unique);
	(void)snprintf(path_out, capacity, "%s", g_fixture_dir);
}

void test_platform_cleanup_fixtures(void)
{
	if (g_fixture_dir[0] == '\0')
		return;

	char temp[MAX_PATH];
	if (GetTempPathA(MAX_PATH, temp) != 0)
		(void)SetCurrentDirectoryA(temp);

	char pattern[MAX_PATH];
	(void)snprintf(pattern, sizeof pattern, "%s\\*", g_fixture_dir);
	WIN32_FIND_DATAA entry;
	HANDLE find = FindFirstFileA(pattern, &entry);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			if (strcmp(entry.cFileName, ".") == 0 ||
				strcmp(entry.cFileName, "..") == 0)
				continue;
			char file[MAX_PATH];
			(void)snprintf(file, sizeof file, "%s\\%s", g_fixture_dir,
						   entry.cFileName);
			(void)DeleteFileA(file);
		} while (FindNextFileA(find, &entry));
		FindClose(find);
	}
	(void)RemoveDirectoryA(g_fixture_dir);
	g_fixture_dir[0] = '\0';
}

#define PROBE_PIPE "\\\\.\\pipe\\fundamental_filehandle_probe"

TestCaseOutcome test_platform_unknown_size_read(const char *scratch_path)
{
	(void)scratch_path;
	HANDLE server = CreateNamedPipeA(PROBE_PIPE, PIPE_ACCESS_DUPLEX,
									 PIPE_TYPE_BYTE | PIPE_WAIT,
									 PIPE_UNLIMITED_INSTANCES, 64, 64, 0, NULL);
	if (server == INVALID_HANDLE_VALUE)
		return TEST_CASE_SKIP;

	FileHandle handle = { 0 };
	bool opened = fun_error_is_ok(fun_async_await_result(
		fun_file_open(&handle, PROBE_PIPE,
					  (FunFileFlags)(FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS),
					  FILE_MODE_RING_BASED),
		-1));

	/*
	 * Ordering precondition: the read below is submitted only after the
	 * 4-byte write completed. The pipe is PIPE_TYPE_BYTE | PIPE_WAIT with a
	 * 64-byte buffer, so WriteFile returns once the bytes are buffered and
	 * written == 4 means they are there. Do not move the read ahead of this
	 * gate: it would then race the producer and the completion would not be
	 * the fixture's bytes.
	 */
	DWORD written = 0;
	bool wrote = opened && WriteFile(server, "data", 4, &written, NULL) &&
				 written == 4;

	char buffer[16] = { 0 };
	size_t got = 0;
	bool ok =
		wrote &&
		fun_error_is_ok(fun_async_await_result(
			fun_file_read_at(&handle, 0, buffer, sizeof buffer, &got), -1)) &&
		got == 4 && memcmp(buffer, "data", 4) == 0;
	if (opened)
		(void)fun_async_await_result(fun_file_close(&handle), -1);
	CloseHandle(server);
	return ok ? TEST_CASE_PASS : TEST_CASE_FAIL;
}

TestCaseOutcome test_platform_write_non_regular(const char *scratch_path)
{
	(void)scratch_path;
	HANDLE server = CreateNamedPipeA(PROBE_PIPE, PIPE_ACCESS_DUPLEX,
									 PIPE_TYPE_BYTE | PIPE_WAIT,
									 PIPE_UNLIMITED_INSTANCES, 64, 64, 0, NULL);
	if (server == INVALID_HANDLE_VALUE)
		return TEST_CASE_SKIP;

	FileHandle handle = { 0 };
	bool opened = fun_error_is_ok(fun_async_await_result(
		fun_file_open(&handle, PROBE_PIPE,
					  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_FOLLOW_LINKS),
					  FILE_MODE_AUTO),
		-1));
	ErrorResult error =
		fun_async_await_result(fun_file_write_at(&handle, 0, "data", 4), -1);
	if (opened)
		(void)fun_async_await_result(fun_file_close(&handle), -1);
	CloseHandle(server);
	return (opened && error.code == ERROR_CODE_FILE_IO_FAILED) ?
			   TEST_CASE_PASS :
			   TEST_CASE_FAIL;
}

TestCaseOutcome test_platform_open_permission_denied(const char *scratch_path)
{
	(void)scratch_path;
	return TEST_CASE_SKIP; /* not portable to arrange without ACL setup */
}

/*
 * The cancellation case needs a transfer that is genuinely pending: a named
 * pipe with no data. The cancelled read leaves its record registered until a
 * later ring read drains it, so close must refuse first and succeed after.
 */
#define CANCEL_PIPE "\\\\.\\pipe\\fundamental_filehandle_cancel"

TestCaseOutcome test_platform_cancelled_ring_close(const char *scratch_path)
{
	HANDLE server = CreateNamedPipeA(CANCEL_PIPE, PIPE_ACCESS_DUPLEX,
									 PIPE_TYPE_BYTE | PIPE_WAIT,
									 PIPE_UNLIMITED_INSTANCES, 64, 64, 0, NULL);
	if (server == INVALID_HANDLE_VALUE)
		return TEST_CASE_SKIP;

	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, CANCEL_PIPE,
						  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_RING_BASED),
			-1))) {
		CloseHandle(server);
		return TEST_CASE_SKIP;
	}

	/* Deliberately leaked: the cancelled transfer may still write into it. */
	MemoryResult buffer = fun_memory_allocate(64);
	if (fun_error_is_error(buffer.error)) {
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		CloseHandle(server);
		return TEST_CASE_SKIP;
	}
	size_t got = 0;
	AsyncResult pending = fun_file_read_at(&handle, 0, buffer.value, 64, &got);
	bool timed_out = fun_async_await_result(pending, 0).code ==
					 ERROR_CODE_ASYNC_TIMEOUT;

	/* The record has not landed yet, so close must refuse rather than release
	   a handle the ring may still use. */
	ErrorResult refused = fun_async_await_result(fun_file_close(&handle), -1);
	bool refused_while_registered = refused.code == ERROR_CODE_FILE_IO_FAILED;

	/* Let the cancelled transfer complete, then a ring read of the same kind
	   drains and reaps its record. */
	DWORD released = 0;
	if (timed_out)
		(void)WriteFile(server, "data", 4, &released, NULL);
	Sleep(50);

	bool drained = false;
	FileHandle drain_handle = { 0 };
	if (fun_error_is_ok(fun_async_await_result(
			fun_file_open(&drain_handle, scratch_path,
						  (FunFileFlags)(FUN_FILE_WRITE | FUN_FILE_TRUNCATE),
						  FILE_MODE_RING_BASED),
			-1))) {
		char payload[8] = "drain";
		size_t drain_got = 0;
		char output[8] = { 0 };
		drained = fun_error_is_ok(fun_async_await_result(
			fun_file_write_at(&drain_handle, 0, payload, 5), -1));
		(void)fun_async_await_result(fun_file_close(&drain_handle), -1);
		if (drained) {
			FileHandle reader = { 0 };
			drained =
				fun_error_is_ok(fun_async_await_result(
					fun_file_open(&reader, scratch_path, FUN_FILE_READ,
								  FILE_MODE_RING_BASED),
					-1)) &&
				fun_error_is_ok(fun_async_await_result(
					fun_file_read_at(&reader, 0, output, 5, &drain_got), -1)) &&
				drain_got == 5;
			(void)fun_async_await_result(fun_file_close(&reader), -1);
		}
	}

	ErrorResult retried = fun_async_await_result(fun_file_close(&handle), -1);
	bool closed_after_drain = fun_error_is_ok(retried);

	CloseHandle(server);
	return (timed_out && refused_while_registered && drained &&
			closed_after_drain) ?
			   TEST_CASE_PASS :
			   TEST_CASE_FAIL;
}
