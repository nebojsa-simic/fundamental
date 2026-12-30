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

static char g_fixture_dir[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];

static void fixture_remove_directory(const char *path)
{
	if (!path || path[0] == '\0')
		return;
	char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	bool removed = false;
	if (test_seam_path_from_cstr(path, &dir_path, scratch, sizeof scratch,
								 components)) {
		removed = fun_error_is_ok(fun_filesystem_remove_directory(dir_path));
	}
	if (!removed) {
		wchar_t wide[MAX_PATH];
		if (test_seam_utf8_to_wide(path, wide, MAX_PATH))
			(void)RemoveDirectoryW(wide);
	}
}

/* True when a rendered path preserves a drive or UNC root prefix. */
static bool fixture_path_root_preserved(const char *path)
{
	size_t len = (size_t)fun_string_length(path);
	if (len < 3)
		return false;
	if (path[1] == ':' && path[2] == '\\')
		return true;
	if (path[0] == '\\' && path[1] == '\\' && path[2] != '\\' &&
		path[2] != '\0')
		return true;
	return false;
}

/*
 * Fixture leaf names keep the 11-character length of the legacy
 * GetTempFileNameW name ("fhd" + 4 lowercase hex digits + ".tmp") so the path
 * budgets and PROBE_FIXTURE_SAMPLE remain exact. Each attempt mixes the
 * process id with the attempt counter; CreateDirectoryW is the atomic
 * uniqueness check, and a name collision retries with a fresh attempt.
 */
#define FIXTURE_LEAF_LENGTH 11
#define FIXTURE_CREATE_ATTEMPTS 256

static bool fixture_format_leaf(wchar_t *leaf, uint32_t value)
{
	char digits[8];
	if (fun_error_is_error(fun_string_from_int((int64_t)(value & 0xFFFFu), 16,
											   digits, sizeof digits)
							   .error))
		return false;
	size_t digit_count = (size_t)fun_string_length(digits);
	if (digit_count > 4)
		return false;
	size_t padding = 4 - digit_count;
	leaf[0] = L'f';
	leaf[1] = L'h';
	leaf[2] = L'd';
	for (size_t i = 0; i < padding; i++)
		leaf[3 + i] = L'0';
	for (size_t i = 0; i < digit_count; i++)
		leaf[3 + padding + i] = (wchar_t)digits[i];
	leaf[7] = L'.';
	leaf[8] = L't';
	leaf[9] = L'm';
	leaf[10] = L'p';
	leaf[FIXTURE_LEAF_LENGTH] = L'\0';
	return true;
}

static bool fixture_join_leaf(const wchar_t *root_wide, const wchar_t *leaf,
							  wchar_t *out)
{
	size_t position = 0;
	for (size_t i = 0; root_wide[i] != L'\0'; i++) {
		if (position + 1 >= MAX_PATH)
			return false;
		out[position++] = root_wide[i];
	}
	if (position > 0 && out[position - 1] != L'\\') {
		if (position + 1 >= MAX_PATH)
			return false;
		out[position++] = L'\\';
	}
	for (size_t i = 0; leaf[i] != L'\0'; i++) {
		if (position + 1 >= MAX_PATH)
			return false;
		out[position++] = leaf[i];
	}
	out[position] = L'\0';
	return true;
}

/*
 * Shared fixture-child helper for test_platform_fixture_dir and the probe:
 * atomically create one unique fhdXXXX.tmp directory under root_wide, reject
 * before creating it when its UTF-8 path does not fit capacity, round-trip it
 * through the library Path primitives and copy the rendered path into
 * path_out. unique_wide_out (optional, MAX_PATH units) receives the created
 * wide path.
 */
static bool fixture_create_child(const wchar_t *root_wide,
								 wchar_t *unique_wide_out, char *path_out,
								 size_t capacity)
{
	if (capacity > 0 && path_out)
		path_out[0] = '\0';
	for (unsigned attempt = 0; attempt < FIXTURE_CREATE_ATTEMPTS; attempt++) {
		wchar_t leaf[FIXTURE_LEAF_LENGTH + 1];
		uint32_t value = ((uint32_t)GetCurrentProcessId() + attempt) & 0xFFFFu;
		if (!fixture_format_leaf(leaf, value))
			return false;
		wchar_t unique_wide[MAX_PATH];
		if (!fixture_join_leaf(root_wide, leaf, unique_wide))
			return false;
		char unique[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (!test_seam_wide_to_utf8(unique_wide, unique, sizeof unique))
			return false;
		if (fun_string_length(unique) >= capacity)
			return false;

		char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		const char *components[FUN_PATH_MAX_COMPONENTS];
		Path dir_path;
		if (!test_seam_path_from_cstr(unique, &dir_path, scratch,
									  sizeof scratch, components))
			return false;
		if (!CreateDirectoryW(unique_wide, NULL)) {
			DWORD error = GetLastError();
			if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS)
				continue;
			return false;
		}
		char rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (fun_error_is_error(
				fun_path_to_string(dir_path, rendered, sizeof rendered)) ||
			!fixture_path_root_preserved(rendered) ||
			fun_string_compare(rendered, unique) != 0) {
			(void)fun_filesystem_remove_directory(dir_path);
			return false;
		}
		if (fun_error_is_error(
				fun_string_copy(rendered, path_out, capacity).error)) {
			(void)fun_filesystem_remove_directory(dir_path);
			if (capacity > 0 && path_out)
				path_out[0] = '\0';
			return false;
		}
		if (unique_wide_out != NULL) {
			size_t i = 0;
			for (; i + 1 < MAX_PATH && unique_wide[i] != L'\0'; i++)
				unique_wide_out[i] = unique_wide[i];
			unique_wide_out[i] = L'\0';
		}
		return true;
	}
	return false;
}

void test_platform_fixture_dir(char *path_out, size_t capacity)
{
	if (capacity == 0)
		return;
	path_out[0] = '\0';
	g_fixture_dir[0] = '\0';

	/* A per-run directory under %TEMP% keeps concurrent runs apart and keeps
	   fixtures out of the source tree. */
	wchar_t temp_wide[MAX_PATH];
	DWORD length = GetTempPathW(MAX_PATH, temp_wide);
	if (length == 0 || length >= MAX_PATH)
		return;
	wchar_t unique_wide[MAX_PATH];
	if (!fixture_create_child(temp_wide, unique_wide, path_out, capacity))
		return;
	if (fun_error_is_error(
			fun_string_copy(path_out, g_fixture_dir, sizeof g_fixture_dir)
				.error)) {
		fixture_remove_directory(path_out);
		path_out[0] = '\0';
		g_fixture_dir[0] = '\0';
		return;
	}
	if (!SetCurrentDirectoryW(unique_wide)) {
		fixture_remove_directory(path_out);
		path_out[0] = '\0';
		g_fixture_dir[0] = '\0';
		return;
	}
}

bool test_platform_fixture_path_drive_preserved(void)
{
	if (g_fixture_dir[0] == '\0')
		return false;
	char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	if (!test_seam_path_from_cstr(g_fixture_dir, &dir_path, scratch,
								  sizeof scratch, components))
		return false;
	char rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	if (fun_error_is_error(
			fun_path_to_string(dir_path, rendered, sizeof rendered)))
		return false;
	return fun_string_compare(rendered, g_fixture_dir) == 0 &&
		   fixture_path_root_preserved(rendered);
}

void test_platform_cleanup_fixtures(void)
{
	if (g_fixture_dir[0] == '\0')
		return;

	/* Enumerate and delete fixture entries relative to cwd inside the fixture
	   directory: relative names stay short even when the full fixture path
	   exceeds legacy MAX_PATH or hits the 258-wide-unit architecture listing
	   and emptiness guards. */
	wchar_t dir_wide[MAX_PATH];
	bool have_dir_wide =
		test_seam_utf8_to_wide(g_fixture_dir, dir_wide, MAX_PATH);
	if (have_dir_wide && SetCurrentDirectoryW(dir_wide)) {
		WIN32_FIND_DATAW find_data;
		HANDLE find = FindFirstFileW(L"*", &find_data);
		if (find != INVALID_HANDLE_VALUE) {
			do {
				const wchar_t *name = find_data.cFileName;
				if (name[0] == L'.' &&
					(name[1] == L'\0' || (name[1] == L'.' && name[2] == L'\0')))
					continue;
				if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) !=
					0)
					(void)RemoveDirectoryW(name);
				else
					(void)DeleteFileW(name);
			} while (FindNextFileW(find, &find_data));
			(void)FindClose(find);
		}
		wchar_t temp_wide[MAX_PATH];
		DWORD temp_length = GetTempPathW(MAX_PATH, temp_wide);
		if (temp_length != 0 && temp_length < MAX_PATH)
			(void)SetCurrentDirectoryW(temp_wide);
		else
			(void)SetCurrentDirectoryW(L"..");
	}
	char scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path dir_path;
	bool removed = false;
	if (test_seam_path_from_cstr(g_fixture_dir, &dir_path, scratch,
								 sizeof scratch, components))
		removed = fun_error_is_ok(fun_filesystem_remove_directory(dir_path));
	if (!removed && have_dir_wide)
		(void)RemoveDirectoryW(dir_wide);
	g_fixture_dir[0] = '\0';
}

/* U+3042 HIRAGANA LETTER A: 1 UTF-16 code unit, 3 UTF-8 bytes. */
static const char PROBE_CHAR_UTF8[] = "\xE3\x81\x82";
/* fixture_create_child appends an 11-character fhdXXXX.tmp leaf name. */
#define PROBE_FIXTURE_SAMPLE "fhdXXXX.tmp"

static bool probe_build_component(char *out, size_t out_size, size_t repeat,
								  const char *pid_text)
{
	size_t char_length = (size_t)fun_string_length(PROBE_CHAR_UTF8);
	size_t pid_length = (size_t)fun_string_length(pid_text);
	if (repeat * char_length + pid_length >= out_size)
		return false;
	size_t position = 0;
	for (size_t i = 0; i < repeat; i++) {
		if (fun_error_is_error(fun_memory_copy((Memory)PROBE_CHAR_UTF8,
											   (Memory)(out + position),
											   char_length)
								   .error))
			return false;
		position += char_length;
	}
	return fun_error_is_ok(
		fun_string_copy(pid_text, out + position, out_size - position).error);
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

static bool probe_render_matches(const char *expected, const Path *path,
								 char *rendered, size_t rendered_size)
{
	if (fun_error_is_error(fun_path_to_string(*path, rendered, rendered_size)))
		return false;
	return fixture_path_root_preserved(rendered) &&
		   fun_string_compare(rendered, expected) == 0;
}

TestCaseOutcome test_platform_fixture_long_path_probe(char *path_out,
													  size_t capacity)
{
	if (capacity > 0)
		path_out[0] = '\0';
	if (capacity < TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY)
		return TEST_CASE_FAIL;

	TestCaseOutcome outcome = TEST_CASE_SKIP;
	char control_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };
	char root_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };
	char fixture_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY] = { 0 };

	char temp_root[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
	if (!test_seam_get_temp_path_utf8(temp_root, sizeof temp_root))
		goto cleanup;
	wchar_t temp_wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(temp_root, temp_wide, MAX_PATH))
		goto cleanup;

	/* Precondition (a): a short-ASCII control directory directly under the
	   temp root proves the root is writable and the path pipeline works. */
	if (!fixture_create_child(temp_wide, NULL, control_path,
							  sizeof control_path))
		goto cleanup;
	{
		char control_scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		const char *control_components[FUN_PATH_MAX_COMPONENTS];
		Path control_dir;
		char rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		if (!test_seam_path_from_cstr(control_path, &control_dir,
									  control_scratch, sizeof control_scratch,
									  control_components) ||
			!probe_render_matches(control_path, &control_dir, rendered,
								  sizeof rendered) ||
			fun_error_is_error(fun_filesystem_remove_directory(control_dir)))
			goto cleanup;
	}

	/* Precondition (b): build the long non-ASCII root directly under the
	   temp root as temp_root\ + repeat U+3042 + process-id text. Choose the
	   smallest repeat whose rendered root reaches 128 UTF-8 bytes while the
	   root content stays within the legacy CreateDirectoryW budget (247
	   wide content units) and the fixture child fits MAX_PATH. */
	{
		char pid_text[32];
		if (fun_error_is_error(
				fun_string_from_int((int64_t)GetCurrentProcessId(), 16,
									pid_text, sizeof pid_text)
					.error)) {
			outcome = TEST_CASE_FAIL;
			goto cleanup;
		}
		bool found = false;
		size_t root_budget = (size_t)(MAX_PATH - 12 - 1);
		for (size_t repeat = 1; repeat <= root_budget; repeat++) {
			char component[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
			char candidate_root[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
			if (!probe_build_component(component, sizeof component, repeat,
									   pid_text) ||
				!probe_join_path(candidate_root, sizeof candidate_root,
								 temp_root, component, '\\')) {
				outcome = TEST_CASE_FAIL;
				goto cleanup;
			}
			wchar_t candidate_root_wide[MAX_PATH];
			if (!test_seam_utf8_to_wide(candidate_root, candidate_root_wide,
										MAX_PATH))
				break;
			size_t root_wide_length = 0;
			while (candidate_root_wide[root_wide_length] != L'\0')
				root_wide_length++;
			if (root_wide_length > root_budget)
				break;
			char candidate_fixture[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
			if (!probe_join_path(candidate_fixture, sizeof candidate_fixture,
								 candidate_root, PROBE_FIXTURE_SAMPLE, '\\')) {
				outcome = TEST_CASE_FAIL;
				goto cleanup;
			}
			wchar_t candidate_fixture_wide[MAX_PATH];
			if (!test_seam_utf8_to_wide(candidate_fixture,
										candidate_fixture_wide, MAX_PATH))
				break;
			size_t fixture_wide_length = 0;
			while (candidate_fixture_wide[fixture_wide_length] != L'\0')
				fixture_wide_length++;
			if (fixture_wide_length > (size_t)(MAX_PATH - 1))
				break;
			if (fun_string_length(candidate_root) >= 128 &&
				fun_string_index_of(candidate_root, PROBE_CHAR_UTF8, 0) >= 0) {
				if (fun_error_is_error(fun_string_copy(candidate_root,
													   root_path,
													   sizeof root_path)
										   .error)) {
					outcome = TEST_CASE_FAIL;
					goto cleanup;
				}
				found = true;
				break;
			}
		}
		if (!found)
			goto cleanup;
	}

	/* The preconditions passed; from here every failure is a regression. */
	outcome = TEST_CASE_FAIL;
	{
		char root_rendered[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		char root_scratch[TEST_PLATFORM_FIXTURE_PATH_CAPACITY];
		const char *root_components[FUN_PATH_MAX_COMPONENTS];
		Path root_dir;
		if (!test_seam_path_from_cstr(root_path, &root_dir, root_scratch,
									  sizeof root_scratch, root_components) ||
			fun_error_is_error(fun_filesystem_create_directory(root_dir)) ||
			!probe_render_matches(root_path, &root_dir, root_rendered,
								  sizeof root_rendered) ||
			fun_string_length(root_rendered) < 128 ||
			fun_string_index_of(root_rendered, PROBE_CHAR_UTF8, 0) < 0)
			goto cleanup;
	}
	wchar_t root_wide[MAX_PATH];
	if (!test_seam_utf8_to_wide(root_path, root_wide, MAX_PATH))
		goto cleanup;
	if (!fixture_create_child(root_wide, NULL, fixture_path,
							  sizeof fixture_path))
		goto cleanup;
	{
		StringLength fixture_length = fun_string_length(fixture_path);
		if (fixture_length < 128 ||
			fun_string_index_of(fixture_path, PROBE_CHAR_UTF8, 0) < 0 ||
			fixture_length >= capacity ||
			fun_error_is_error(
				fun_string_copy(fixture_path, path_out, capacity).error))
			goto cleanup;
	}
	outcome = TEST_CASE_PASS;

cleanup:
	fixture_remove_directory(fixture_path);
	fixture_remove_directory(root_path);
	fixture_remove_directory(control_path);
	return outcome;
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
