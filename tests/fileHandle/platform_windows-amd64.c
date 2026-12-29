#include "test_platform.h"

#include "fundamental/async/async.h"
#include "fundamental/error/error.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "../seam_path.h"
#include <windows.h>

bool test_platform_create_symlink(const char *target_path,
								  const char *link_path)
{
	wchar_t wide_target[MAX_PATH];
	wchar_t wide_link[MAX_PATH];
	if (!test_seam_utf8_to_wide(target_path, wide_target, MAX_PATH) ||
		!test_seam_utf8_to_wide(link_path, wide_link, MAX_PATH))
		return false;
	(void)DeleteFileW(wide_link);
	return CreateSymbolicLinkW(wide_link, wide_target,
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
	wchar_t wide_path[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide_path, MAX_PATH))
		return false;
	HANDLE writer =
		CreateFileW(wide_path, GENERIC_WRITE,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
					NULL, OPEN_EXISTING, 0, NULL);
	if (writer == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(writer);
	return true;
}

bool test_platform_rename_while_open(const char *path, const char *renamed_path)
{
	wchar_t wide_path[MAX_PATH];
	wchar_t wide_renamed[MAX_PATH];
	if (!test_seam_utf8_to_wide(path, wide_path, MAX_PATH) ||
		!test_seam_utf8_to_wide(renamed_path, wide_renamed, MAX_PATH))
		return false;
	return MoveFileExW(wide_path, wide_renamed, MOVEFILE_REPLACE_EXISTING) != 0;
}

static char g_fixture_dir[MAX_PATH * 3 + 1];

void test_platform_fixture_dir(char *path_out, size_t capacity)
{
	if (capacity == 0)
		return;
	path_out[0] = '\0';
	g_fixture_dir[0] = '\0';

	/* A per-run directory under %TEMP% keeps concurrent runs apart and keeps
	   fixtures out of the source tree. GetTempFileNameW picks an unused name
	   atomically; the file it creates is replaced by our directory. */
	wchar_t temp_wide[MAX_PATH];
	DWORD length = GetTempPathW(MAX_PATH, temp_wide);
	if (length == 0 || length >= MAX_PATH)
		return;
	wchar_t unique_wide[MAX_PATH];
	if (GetTempFileNameW(temp_wide, L"fhd", 0, unique_wide) == 0)
		return;
	(void)DeleteFileW(unique_wide);
	char unique[MAX_PATH * 3 + 1];
	if (!test_seam_wide_to_utf8(unique_wide, unique, sizeof unique) ||
		fun_string_length(unique) >= capacity)
		return;

	char scratch[MAX_PATH * 3 + 1];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	if (!test_seam_path_from_cstr(unique, &dir_path, scratch, sizeof scratch,
								  components) ||
		fun_error_is_error(fun_filesystem_create_directory(dir_path)))
		return;
	char rendered[MAX_PATH * 3 + 1];
	if (fun_error_is_error(
			fun_path_to_string(dir_path, rendered, sizeof rendered)) ||
		fun_string_length(rendered) < 3 || rendered[0] != unique[0] ||
		rendered[1] != ':' || rendered[2] != '\\' ||
		fun_string_compare(rendered, unique) != 0) {
		(void)fun_filesystem_remove_directory(dir_path);
		return;
	}
	if (!SetCurrentDirectoryW(unique_wide)) {
		(void)fun_filesystem_remove_directory(dir_path);
		return;
	}
	fun_string_copy(unique, g_fixture_dir, sizeof g_fixture_dir);
	fun_string_copy(g_fixture_dir, path_out, capacity);
}

bool test_platform_fixture_path_drive_preserved(void)
{
	if (g_fixture_dir[0] == '\0')
		return false;
	char scratch[MAX_PATH * 3 + 1];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	if (!test_seam_path_from_cstr(g_fixture_dir, &dir_path, scratch,
								  sizeof scratch, components))
		return false;
	char rendered[MAX_PATH * 3 + 1];
	if (fun_error_is_error(
			fun_path_to_string(dir_path, rendered, sizeof rendered)))
		return false;
	return fun_string_compare(rendered, g_fixture_dir) == 0 &&
		   fun_string_length(rendered) >= 3 && rendered[1] == ':' &&
		   rendered[2] == '\\';
}

void test_platform_cleanup_fixtures(void)
{
	if (g_fixture_dir[0] == '\0')
		return;

	wchar_t temp_wide[MAX_PATH];
	if (GetTempPathW(MAX_PATH, temp_wide) != 0)
		(void)SetCurrentDirectoryW(temp_wide);

	char scratch[MAX_PATH * 3 + 1];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	if (test_seam_path_from_cstr(g_fixture_dir, &dir_path, scratch,
								 sizeof scratch, components)) {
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
				char line[1024];
				if (line_length > 0 &&
					fun_error_is_ok(fun_string_substring(listing, (size_t)pos,
														 (size_t)line_length,
														 line, sizeof line)
										.error)) {
					StringPosition tab = fun_string_index_of(line, "\t", 0);
					if (tab >= 0) {
						char file[MAX_PATH * 3 + 1];
						StringTemplateParam params[] = {
							{ "dir", { .stringValue = g_fixture_dir } },
							{ "name", { .stringValue = line + tab + 1 } }
						};
						wchar_t wide_file[MAX_PATH * 2];
						if (fun_error_is_ok(
								fun_string_template("${dir}\\${name}", params,
													2, file, sizeof file)
									.error) &&
							test_seam_utf8_to_wide(file, wide_file,
												   sizeof wide_file /
													   sizeof wide_file[0]))
							(void)DeleteFileW(wide_file);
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
		got == 4 &&
		fun_memory_compare((Memory)(buffer), (Memory)("data"), 4).value == 0;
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
