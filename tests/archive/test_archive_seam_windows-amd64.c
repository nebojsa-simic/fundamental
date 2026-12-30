/* Archive test seam - Windows AMD64. */
#include "test_archive_seam.h"

#include "fundamental/async/async.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"
#include "path_test_hooks.h"

#include <windows.h>

#define SEAM_PATH_CAPACITY 1024
#define SEAM_MAX_DIRS 64
#define SEAM_MAX_COMPONENTS 64

typedef struct {
	bool has_drive;
	char drive[4];
	char letter[2];
	char local[SEAM_PATH_CAPACITY];
	char unc[SEAM_PATH_CAPACITY];
	char unc_root[SEAM_PATH_CAPACITY];
} SeamTempInfo;

static char g_dirs[SEAM_MAX_DIRS][SEAM_PATH_CAPACITY];
static unsigned long g_fixture_counter;
static int g_fixture_probe[6] = { -1, -1, -1, -1, -1, -1 };
static int g_root_probe[6] = { -1, -1, -1, -1, -1, -1 };

static bool seam_copy(const char *source, char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	if (source == NULL) {
		out[0] = '\0';
		return true;
	}
	return fun_error_is_ok(fun_string_copy(source, out, out_size).error);
}

static bool seam_join(const char *left, const char *right, char *out,
					  size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	return fun_error_is_ok(fun_string_join(left, right, out, out_size).error);
}

static bool seam_utf8_to_wide(const char *utf8, wchar_t *out, int capacity)
{
	if (utf8 == NULL || out == NULL || capacity <= 0)
		return false;
	return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, capacity) != 0;
}

static bool seam_wide_to_utf8(const wchar_t *wide, char *out, size_t out_size)
{
	if (wide == NULL || out == NULL || out_size == 0)
		return false;
	if (out_size > (size_t)2147483647)
		return false;
	int converted = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out,
										(int)out_size, NULL, NULL);
	if (converted == 0) {
		if (out_size > 0)
			out[0] = '\0';
		return false;
	}
	return true;
}

static void seam_trim_trailing_separators(char *text)
{
	size_t len = (size_t)fun_string_length(text);
	while (len > 0 && (text[len - 1] == '\\' || text[len - 1] == '/'))
		len--;
	text[len] = '\0';
}

static bool seam_is_ascii_letter(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static void seam_fill_drive_from_cwd(SeamTempInfo *info)
{
	if (info->has_drive)
		return;
	wchar_t wide[SEAM_PATH_CAPACITY];
	DWORD length =
		GetCurrentDirectoryW((DWORD)(sizeof(wide) / sizeof(wide[0])), wide);
	if (length == 0 || length >= (DWORD)(sizeof(wide) / sizeof(wide[0])))
		return;
	char cwd[SEAM_PATH_CAPACITY];
	if (!seam_wide_to_utf8(wide, cwd, sizeof(cwd)))
		return;
	if (cwd[0] != '\0' && cwd[1] == ':' && seam_is_ascii_letter(cwd[0])) {
		info->has_drive = true;
		info->letter[0] = cwd[0];
		info->letter[1] = '\0';
		info->drive[0] = cwd[0];
		info->drive[1] = ':';
		info->drive[2] = '\0';
	}
}

static bool seam_parse_temp_info(SeamTempInfo *info)
{
	if (info == NULL)
		return false;
	info->has_drive = false;
	info->drive[0] = '\0';
	info->letter[0] = '\0';
	info->local[0] = '\0';
	info->unc[0] = '\0';
	info->unc_root[0] = '\0';

	wchar_t wide[SEAM_PATH_CAPACITY];
	DWORD length = GetTempPathW((DWORD)(sizeof(wide) / sizeof(wide[0])), wide);
	if (length == 0 || length >= (DWORD)(sizeof(wide) / sizeof(wide[0])))
		return false;
	char raw[SEAM_PATH_CAPACITY];
	if (!seam_wide_to_utf8(wide, raw, sizeof(raw)))
		return false;
	seam_trim_trailing_separators(raw);
	if (raw[0] == '\0')
		return false;

	if (raw[0] == '\\' && raw[1] == '\\') {
		size_t index = 2;
		size_t server_start = index;
		while (raw[index] != '\0' && raw[index] != '\\' && raw[index] != '/')
			index++;
		if (index == server_start || raw[index] == '\0')
			return false;
		index++;
		size_t share_start = index;
		while (raw[index] != '\0' && raw[index] != '\\' && raw[index] != '/')
			index++;
		size_t share_end = index;
		if (share_end == share_start)
			return false;
		if (!fun_error_is_ok(fun_string_substring(raw, 0, share_end,
												  info->unc_root,
												  sizeof(info->unc_root))
								 .error))
			return false;
		if (!seam_copy(raw, info->unc, sizeof(info->unc)))
			return false;
		if (share_end == share_start + 2 && raw[share_start + 1] == '$' &&
			seam_is_ascii_letter(raw[share_start])) {
			info->has_drive = true;
			info->letter[0] = raw[share_start];
			info->letter[1] = '\0';
			info->drive[0] = info->letter[0];
			info->drive[1] = ':';
			info->drive[2] = '\0';
			char part[SEAM_PATH_CAPACITY];
			if (!seam_join(info->drive, raw + share_end, part, sizeof(part)) ||
				!seam_copy(part, info->local, sizeof(info->local)))
				return false;
		}
		seam_fill_drive_from_cwd(info);
		return true;
	}

	if (raw[0] != '\0' && raw[1] == ':' && seam_is_ascii_letter(raw[0])) {
		info->has_drive = true;
		info->letter[0] = raw[0];
		info->letter[1] = '\0';
		info->drive[0] = raw[0];
		info->drive[1] = ':';
		info->drive[2] = '\0';
		if (!seam_copy(raw, info->local, sizeof(info->local)))
			return false;
		if (!seam_join("\\\\localhost\\", info->letter, info->unc_root,
					   sizeof(info->unc_root)) ||
			!seam_join(info->unc_root, "$", info->unc_root,
					   sizeof(info->unc_root)) ||
			!seam_join(info->unc_root, raw + 2, info->unc, sizeof(info->unc)))
			return false;
		return true;
	}
	return false;
}

static bool seam_unique_component(const char *prefix, char *out,
								  size_t out_size)
{
	g_fixture_counter++;
	char pid_text[32];
	char counter_text[64];
	char part[128];
	if (fun_error_is_error(fun_string_from_int((int64_t)GetCurrentProcessId(),
											   10, pid_text, sizeof(pid_text))
							   .error) ||
		fun_error_is_error(fun_string_from_int((int64_t)g_fixture_counter, 10,
											   counter_text,
											   sizeof(counter_text))
							   .error) ||
		!seam_join(prefix, pid_text, part, sizeof(part)) ||
		!seam_join(part, "_", part, sizeof(part)) ||
		!seam_join(part, counter_text, out, out_size))
		return false;
	return true;
}

static bool seam_append_normalized(const char *base, const char *suffix,
								   char *out, size_t out_size, char sep)
{
	char normalized[SEAM_PATH_CAPACITY];
	normalized[0] = '\0';
	if (suffix != NULL) {
		size_t i = 0;
		while (suffix[i] != '\0') {
			if (i + 1 >= sizeof(normalized))
				return false;
			char c = suffix[i];
			if (c == '/' || c == '\\')
				c = sep;
			normalized[i] = c;
			i++;
		}
		normalized[i] = '\0';
	}
	char combined[SEAM_PATH_CAPACITY];
	if (!seam_copy(base, combined, sizeof(combined)))
		return false;
	if (normalized[0] != '\0') {
		size_t len = (size_t)fun_string_length(combined);
		char sep_text[2] = { sep, '\0' };
		if (len == 0 || combined[len - 1] != sep) {
			if (!seam_join(combined, sep_text, combined, sizeof(combined)))
				return false;
		}
		if (!seam_join(combined, normalized, combined, sizeof(combined)))
			return false;
	}
	return seam_copy(combined, out, out_size);
}

static bool seam_build_fixture(TestArchiveFixtureKind kind, const char *prefix,
							   const char *suffix, char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	out[0] = '\0';

	char component[128];
	if (!seam_unique_component(prefix, component, sizeof(component)))
		return false;

	SeamTempInfo info;
	if (!seam_parse_temp_info(&info))
		return false;

	char base[SEAM_PATH_CAPACITY];
	base[0] = '\0';

	switch (kind) {
	case TEST_ARCHIVE_FIXTURE_ABSOLUTE:
		if (info.local[0] == '\0' ||
			!seam_append_normalized(info.local, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	case TEST_ARCHIVE_FIXTURE_EXTENDED: {
		if (info.local[0] == '\0')
			return false;
		char extended_root[SEAM_PATH_CAPACITY];
		if (!seam_join("\\\\?\\", info.local, extended_root,
					   sizeof(extended_root)) ||
			!seam_append_normalized(extended_root, component, base,
									sizeof(base), '\\'))
			return false;
		break;
	}
	case TEST_ARCHIVE_FIXTURE_DEVICE: {
		if (info.local[0] == '\0')
			return false;
		char device_root[SEAM_PATH_CAPACITY];
		if (!seam_join("\\\\.\\", info.local, device_root,
					   sizeof(device_root)) ||
			!seam_append_normalized(device_root, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	case TEST_ARCHIVE_FIXTURE_UNC: {
		if (info.unc[0] == '\0' ||
			!seam_append_normalized(info.unc, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	case TEST_ARCHIVE_FIXTURE_ROOT_DRIVE: {
		if (!info.has_drive)
			return false;
		char drive_root[SEAM_PATH_CAPACITY];
		if (!seam_join(info.drive, "\\", drive_root, sizeof(drive_root)) ||
			!seam_append_normalized(drive_root, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	case TEST_ARCHIVE_FIXTURE_ROOT_UNC: {
		if (info.unc_root[0] == '\0')
			return false;
		if (!seam_append_normalized(info.unc_root, component, base,
									sizeof(base), '\\'))
			return false;
		break;
	}
	default:
		return false;
	}

	return seam_append_normalized(base, suffix, out, out_size, '\\');
}

bool test_archive_seam_fixture_path(TestArchiveFixtureKind kind,
									const char *suffix, char *out,
									size_t out_size)
{
	return seam_build_fixture(kind, "fun_ar_", suffix, out, out_size);
}

bool test_archive_seam_relative_fixture_name(char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	return seam_unique_component("fun_ar_rel_", out, out_size);
}

bool test_archive_seam_unique_relative_dir(const char *prefix, char *out,
										   size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	if (prefix == NULL || prefix[0] == '\0')
		prefix = "fun_ar_tmp_";
	return seam_unique_component(prefix, out, out_size);
}

bool test_archive_seam_root_fixture_paths(TestArchiveFixtureKind kind,
										  char *dir_out, size_t dir_size,
										  char *file_out, size_t file_size)
{
	if (kind != TEST_ARCHIVE_FIXTURE_ROOT_DRIVE &&
		kind != TEST_ARCHIVE_FIXTURE_ROOT_UNC)
		return false;
	if (dir_out == NULL || file_out == NULL || dir_size == 0 || file_size == 0)
		return false;
	if (!seam_build_fixture(kind, "fun_ar_", "", dir_out, dir_size))
		return false;
	/* Build a unique file name using the next counter. */
	char file_name[128];
	if (!seam_unique_component("leaf_", file_name, sizeof(file_name)))
		return false;
	return seam_append_normalized(dir_out, file_name, file_out, file_size,
								  '\\');
}

bool test_archive_seam_append(const char *base, const char *suffix, char *out,
							  size_t out_size)
{
	return seam_append_normalized(base, suffix, out, out_size, '\\');
}

bool test_archive_seam_expected_root(TestArchiveFixtureKind kind, char *out,
									 size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	out[0] = '\0';
	SeamTempInfo info;
	if (!seam_parse_temp_info(&info))
		return false;

	switch (kind) {
	case TEST_ARCHIVE_FIXTURE_ABSOLUTE:
	case TEST_ARCHIVE_FIXTURE_ROOT_DRIVE:
		if (!info.has_drive)
			return false;
		return seam_copy(info.drive, out, out_size);
	case TEST_ARCHIVE_FIXTURE_EXTENDED: {
		if (!info.has_drive)
			return false;
		char root[SEAM_PATH_CAPACITY];
		if (!seam_join("\\\\?\\", info.drive, root, sizeof(root)))
			return false;
		return seam_copy(root, out, out_size);
	}
	case TEST_ARCHIVE_FIXTURE_DEVICE: {
		if (!info.has_drive)
			return false;
		char root[SEAM_PATH_CAPACITY];
		if (!seam_join("\\\\.\\", info.drive, root, sizeof(root)))
			return false;
		return seam_copy(root, out, out_size);
	}
	case TEST_ARCHIVE_FIXTURE_UNC:
	case TEST_ARCHIVE_FIXTURE_ROOT_UNC:
		return seam_copy(info.unc_root, out, out_size);
	default:
		return false;
	}
}

bool test_archive_seam_root_with_separator(TestArchiveFixtureKind kind,
										   char *out, size_t out_size)
{
	char root[SEAM_PATH_CAPACITY];
	if (!test_archive_seam_expected_root(kind, root, sizeof(root)))
		return false;
	return seam_join(root, "\\", out, out_size);
}

static bool seam_native_write_file_impl(const char *path, const char *data,
										size_t size)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	HANDLE file = CreateFileW(wide, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							  FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	bool ok = size == 0 ||
			  (WriteFile(file, data, (DWORD)size, &written, NULL) &&
			   written == (DWORD)size);
	CloseHandle(file);
	return ok;
}

bool test_archive_seam_native_write_file(const char *path, const char *data,
										 size_t size)
{
	return seam_native_write_file_impl(path, data, size);
}

bool test_archive_seam_native_exists(const char *path)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	return GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES;
}

bool test_archive_seam_native_file_size(const char *path, uint64_t *size)
{
	if (size == NULL)
		return false;
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	HANDLE file = CreateFileW(wide, GENERIC_READ,
							  FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
							  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER file_size;
	bool ok = GetFileSizeEx(file, &file_size) != 0;
	CloseHandle(file);
	if (ok)
		*size = (uint64_t)file_size.QuadPart;
	return ok;
}

bool test_archive_seam_native_delete_file(const char *path)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	return DeleteFileW(wide) != 0;
}

bool test_archive_seam_native_remove_dir(const char *path)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	return RemoveDirectoryW(wide) != 0;
}

static bool seam_native_file_probe(const char *path)
{
	bool ok = false;
	if (!seam_native_write_file_impl(path, "probe", 5))
		return false;
	uint64_t size = 0;
	if (test_archive_seam_native_file_size(path, &size) && size == 5 &&
		seam_native_write_file_impl(path, "", 0) &&
		test_archive_seam_native_file_size(path, &size) && size == 0)
		ok = true;
	if (!test_archive_seam_native_delete_file(path))
		ok = false;
	if (test_archive_seam_native_exists(path))
		ok = false;
	return ok;
}

static bool seam_native_dir_probe(const char *path)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	bool created = CreateDirectoryW(wide, NULL) != 0;
	if (!created) {
		DWORD error = GetLastError();
		if (error != ERROR_ALREADY_EXISTS)
			return false;
	}
	bool ok = false;
	DWORD attrs = GetFileAttributesW(wide);
	if (attrs != INVALID_FILE_ATTRIBUTES &&
		(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
		char pattern[SEAM_PATH_CAPACITY];
		if (seam_append_normalized(path, "*", pattern, sizeof(pattern), '\\')) {
			wchar_t wide_pattern[SEAM_PATH_CAPACITY];
			if (seam_utf8_to_wide(pattern, wide_pattern, SEAM_PATH_CAPACITY)) {
				WIN32_FIND_DATAW find_data;
				HANDLE find = FindFirstFileW(wide_pattern, &find_data);
				if (find != INVALID_HANDLE_VALUE) {
					ok = true;
					FindClose(find);
				}
			}
		}
	}

	char probe_file[SEAM_PATH_CAPACITY];
	probe_file[0] = '\0';
	bool file_created = false;
	if (ok) {
		ok = false;
		if (seam_append_normalized(path, "probe.txt", probe_file,
								   sizeof(probe_file), '\\')) {
			wchar_t wide_file[SEAM_PATH_CAPACITY];
			if (seam_utf8_to_wide(probe_file, wide_file, SEAM_PATH_CAPACITY)) {
				HANDLE file = CreateFileW(wide_file, GENERIC_WRITE, 0, NULL,
										  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
										  NULL);
				if (file != INVALID_HANDLE_VALUE) {
					file_created = true;
					CloseHandle(file);
					DWORD file_attrs = GetFileAttributesW(wide_file);
					ok = file_attrs != INVALID_FILE_ATTRIBUTES &&
						 !(file_attrs & FILE_ATTRIBUTE_DIRECTORY);
				}
			}
		}
	}

	if (file_created) {
		wchar_t wide_file[SEAM_PATH_CAPACITY];
		if (seam_utf8_to_wide(probe_file, wide_file, SEAM_PATH_CAPACITY))
			(void)DeleteFileW(wide_file);
	}
	if (created || ok) {
		bool removed = RemoveDirectoryW(wide) != 0;
		if (!removed && file_created) {
			wchar_t wide_file[SEAM_PATH_CAPACITY];
			if (seam_utf8_to_wide(probe_file, wide_file, SEAM_PATH_CAPACITY))
				(void)DeleteFileW(wide_file);
			removed = RemoveDirectoryW(wide) != 0;
		}
		if (!removed)
			ok = false;
	}
	return ok;
}

bool test_archive_seam_fixture_available(TestArchiveFixtureKind kind)
{
	if (kind < TEST_ARCHIVE_FIXTURE_ABSOLUTE ||
		kind > TEST_ARCHIVE_FIXTURE_ROOT_UNC)
		return false;
	if (g_fixture_probe[kind] >= 0)
		return g_fixture_probe[kind] != 0;
	if (kind != TEST_ARCHIVE_FIXTURE_ABSOLUTE &&
		kind != TEST_ARCHIVE_FIXTURE_EXTENDED &&
		kind != TEST_ARCHIVE_FIXTURE_DEVICE &&
		kind != TEST_ARCHIVE_FIXTURE_UNC) {
		g_fixture_probe[kind] = 0;
		return false;
	}
	char path[SEAM_PATH_CAPACITY];
	bool ok =
		seam_build_fixture(kind, "fun_ar_probe_", "", path, sizeof(path)) &&
		seam_native_file_probe(path);
	if (!ok && path[0] != '\0')
		(void)test_archive_seam_native_delete_file(path);
	g_fixture_probe[kind] = ok ? 1 : 0;
	return ok;
}

bool test_archive_seam_root_available(TestArchiveFixtureKind kind)
{
	if (kind < TEST_ARCHIVE_FIXTURE_ABSOLUTE ||
		kind > TEST_ARCHIVE_FIXTURE_ROOT_UNC)
		return false;
	if (g_root_probe[kind] >= 0)
		return g_root_probe[kind] != 0;
	if (kind != TEST_ARCHIVE_FIXTURE_ROOT_DRIVE &&
		kind != TEST_ARCHIVE_FIXTURE_ROOT_UNC) {
		g_root_probe[kind] = 0;
		return false;
	}
	char path[SEAM_PATH_CAPACITY];
	bool ok =
		seam_build_fixture(kind, "fun_ar_probe_", "", path, sizeof(path)) &&
		seam_native_dir_probe(path);
	if (!ok && path[0] != '\0')
		(void)test_archive_seam_native_remove_dir(path);
	g_root_probe[kind] = ok ? 1 : 0;
	return ok;
}

bool test_archive_seam_cwd_supported(void)
{
	return true;
}

bool test_archive_seam_get_cwd(char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	wchar_t wide[SEAM_PATH_CAPACITY];
	DWORD length =
		GetCurrentDirectoryW((DWORD)(sizeof(wide) / sizeof(wide[0])), wide);
	if (length == 0 || length >= (DWORD)(sizeof(wide) / sizeof(wide[0])))
		return false;
	if (!seam_wide_to_utf8(wide, out, out_size)) {
		out[0] = '\0';
		return false;
	}
	return true;
}

bool test_archive_seam_set_cwd(const char *path)
{
	wchar_t wide[SEAM_PATH_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_PATH_CAPACITY))
		return false;
	return SetCurrentDirectoryW(wide) != 0;
}

bool test_archive_seam_restore_cwd(const char *saved)
{
	return test_archive_seam_set_cwd(saved);
}

bool test_archive_seam_hooks_supported(void)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	return true;
#else
	return false;
#endif
}

void test_archive_seam_set_current_root_failure(bool enabled)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	fun_test_path_set_current_root_failure(enabled ? 1 : 0);
#else
	(void)enabled;
#endif
}

void test_archive_seam_reset_hooks(void)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	fun_test_path_reset_hooks();
#endif
}

static bool parse_path(const char *text, Path *path, char *scratch,
					   size_t scratch_size, const char **components)
{
	*path = (Path){ .components = components,
					.count = 0,
					.is_absolute = false,
					.capacity = SEAM_MAX_COMPONENTS,
					.root = NULL };
	return fun_error_is_ok(
		fun_path_from_cstr(text, scratch, scratch_size, path));
}

bool test_archive_read_file(const char *path, char *output, size_t capacity,
							size_t *length)
{
	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, path, FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS,
						  FILE_MODE_MMAP),
			-1)))
		return false;

	uint64_t size = 0;
	bool ok = fun_error_is_ok(
		fun_async_await_result(fun_file_size_of(&handle, &size), -1));
	size_t got = 0;
	if (ok && size <= (uint64_t)capacity)
		ok = fun_error_is_ok(fun_async_await_result(
				 fun_file_read_at(&handle, 0, output, (size_t)size, &got),
				 -1)) &&
			 got == (size_t)size;
	(void)fun_async_await_result(fun_file_close(&handle), -1);
	if (ok && length != NULL)
		*length = got;
	return ok;
}

bool test_archive_file_exists(const char *path)
{
	char scratch[SEAM_PATH_CAPACITY];
	const char *components[SEAM_MAX_COMPONENTS];
	Path parsed;
	if (!parse_path(path, &parsed, scratch, sizeof(scratch), components))
		return false;
	boolResult result = fun_path_exists(parsed);
	return fun_error_is_ok(result.error) && result.value;
}

bool test_archive_create_directory(const char *path)
{
	char scratch[SEAM_PATH_CAPACITY];
	const char *components[SEAM_MAX_COMPONENTS];
	Path parsed;
	if (!parse_path(path, &parsed, scratch, sizeof(scratch), components))
		return false;
	return fun_error_is_ok(fun_filesystem_create_directory(parsed));
}

bool test_archive_write_fixture(const char *path, const char *data, size_t size)
{
	Write request = { .file_path = path,
					  .input = (Memory)data,
					  .bytes_to_write = size,
					  .mode = FILE_MODE_MMAP };
	AsyncResult result = fun_write_memory_to_file(request);
	fun_async_await(&result, -1);
	return result.status == ASYNC_COMPLETED && fun_error_is_ok(result.error);
}

void test_archive_remove_tree(const char *path)
{
	char root_scratch[SEAM_PATH_CAPACITY];
	const char *root_components[SEAM_MAX_COMPONENTS];
	Path root;
	if (!parse_path(path, &root, root_scratch, sizeof(root_scratch),
					root_components))
		return;

	boolResult exists = fun_directory_exists(root);
	if (!fun_error_is_ok(exists.error) || !exists.value)
		return;

	int dir_count = 0;
	fun_string_copy(path, g_dirs[dir_count], SEAM_PATH_CAPACITY);
	dir_count++;

	MemoryResult work = fun_memory_allocate(fun_filesystem_walk_memory_size());
	if (fun_error_is_error(work.error))
		return;
	FunWalkState state;
	if (fun_error_is_ok(fun_filesystem_walk_init(&state, work.value, root))) {
		FileEntry entry;
		boolResult next;
		while ((next = fun_filesystem_walk_next(&state, &entry, false)).value) {
			char entry_path[SEAM_PATH_CAPACITY];
			if (fun_error_is_error(fun_path_to_string(entry.path, entry_path,
													  sizeof(entry_path))))
				continue;
			if (entry.is_directory) {
				if (dir_count < SEAM_MAX_DIRS) {
					fun_string_copy(entry_path, g_dirs[dir_count],
									SEAM_PATH_CAPACITY);
					dir_count++;
				}
			} else {
				(void)DeleteFileA(entry_path);
			}
		}
		fun_filesystem_walk_close(&state);
	}
	fun_memory_free(&work.value);

	for (int i = dir_count - 1; i >= 0; i--) {
		char scratch[SEAM_PATH_CAPACITY];
		const char *components[SEAM_MAX_COMPONENTS];
		Path dir;
		if (parse_path(g_dirs[i], &dir, scratch, sizeof(scratch), components))
			(void)fun_filesystem_remove_directory(dir);
	}
}
