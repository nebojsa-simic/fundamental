/* Filesystem test seam - Windows AMD64. */
#include "test_filesystem_seam.h"

#include "fundamental/string/string.h"
#include "path_test_hooks.h"

#include <windows.h>

#define SEAM_CAPACITY 1024

typedef struct {
	bool has_drive;
	char drive[4];
	char letter[2];
	char local[SEAM_CAPACITY];
	char unc[SEAM_CAPACITY];
	char unc_root[SEAM_CAPACITY];
} SeamTempInfo;

static unsigned long g_fixture_counter;
static int g_fixture_probe[7] = { -1, -1, -1, -1, -1, -1, -1 };
static int g_root_probe[7] = { -1, -1, -1, -1, -1, -1, -1 };

bool test_filesystem_seam_windows_grammar(void)
{
	return true;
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
	wchar_t wide[SEAM_CAPACITY];
	DWORD length =
		GetCurrentDirectoryW((DWORD)(sizeof(wide) / sizeof(wide[0])), wide);
	if (length == 0 || length >= (DWORD)(sizeof(wide) / sizeof(wide[0])))
		return;
	char cwd[SEAM_CAPACITY];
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

	wchar_t wide[SEAM_CAPACITY];
	DWORD length = GetTempPathW((DWORD)(sizeof(wide) / sizeof(wide[0])), wide);
	if (length == 0 || length >= (DWORD)(sizeof(wide) / sizeof(wide[0])))
		return false;
	char raw[SEAM_CAPACITY];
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
			char part[SEAM_CAPACITY];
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

static bool seam_unique_component(char *out, size_t out_size)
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
		!seam_join("fun_fs_", pid_text, part, sizeof(part)) ||
		!seam_join(part, "_", part, sizeof(part)) ||
		!seam_join(part, counter_text, out, out_size))
		return false;
	return true;
}

static bool seam_append_normalized(const char *base, const char *suffix,
								   char *out, size_t out_size, char sep)
{
	char normalized[SEAM_CAPACITY];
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
	char combined[SEAM_CAPACITY];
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

static bool seam_to_extended_unc(const char *unc, char *out, size_t out_size)
{
	size_t len = (size_t)fun_string_length(unc);
	if (len < 3 || unc[0] != '\\' || unc[1] != '\\')
		return false;
	char inner[SEAM_CAPACITY];
	if (fun_error_is_error(
			fun_string_substring(unc, 2, len - 2, inner, sizeof(inner)).error))
		return false;
	return seam_join("\\\\?\\UNC\\", inner, out, out_size);
}

static bool seam_build_fixture(TestFilesystemFixtureKind kind,
							   const char *suffix, char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	out[0] = '\0';
	if (kind == TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH)
		return false;

	SeamTempInfo info;
	if (!seam_parse_temp_info(&info))
		return false;
	char component[128];
	if (!seam_unique_component(component, sizeof(component)))
		return false;

	char base[SEAM_CAPACITY];
	base[0] = '\0';

	switch (kind) {
	case TEST_FS_FIXTURE_UNC: {
		if (info.unc[0] == '\0' ||
			!seam_append_normalized(info.unc, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_UNC_ROOT: {
		if (info.unc_root[0] == '\0' ||
			!seam_append_normalized(info.unc_root, component, base,
									sizeof(base), '\\'))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_EXTENDED_UNC: {
		if (info.unc[0] == '\0')
			return false;
		char unc_path[SEAM_CAPACITY];
		if (!seam_append_normalized(info.unc, component, unc_path,
									sizeof(unc_path), '\\') ||
			!seam_to_extended_unc(unc_path, base, sizeof(base)))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_EXTENDED: {
		if (info.local[0] == '\0')
			return false;
		char extended_root[SEAM_CAPACITY];
		if (!seam_join("\\\\?\\", info.local, extended_root,
					   sizeof(extended_root)) ||
			!seam_append_normalized(extended_root, component, base,
									sizeof(base), '\\'))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_DEVICE: {
		if (info.local[0] == '\0')
			return false;
		char device_root[SEAM_CAPACITY];
		if (!seam_join("\\\\.\\", info.local, device_root,
					   sizeof(device_root)) ||
			!seam_append_normalized(device_root, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_DRIVE_ROOT: {
		if (!info.has_drive)
			return false;
		char drive_root[SEAM_CAPACITY];
		if (!seam_join(info.drive, "\\", drive_root, sizeof(drive_root)) ||
			!seam_append_normalized(drive_root, component, base, sizeof(base),
									'\\'))
			return false;
		break;
	}
	default:
		return false;
	}

	return seam_append_normalized(base, suffix, out, out_size, '\\');
}

bool test_filesystem_seam_fixture_path(TestFilesystemFixtureKind kind,
									   const char *suffix, char *out,
									   size_t out_size)
{
	return seam_build_fixture(kind, suffix, out, out_size);
}

bool test_filesystem_seam_root_fixture_path(TestFilesystemFixtureKind kind,
											const char *suffix, char *out,
											size_t out_size)
{
	if (kind != TEST_FS_FIXTURE_DRIVE_ROOT && kind != TEST_FS_FIXTURE_UNC_ROOT)
		return false;
	return seam_build_fixture(kind, suffix, out, out_size);
}

bool test_filesystem_seam_append(const char *base, const char *suffix,
								 char *out, size_t out_size)
{
	return seam_append_normalized(base, suffix, out, out_size, '\\');
}

bool test_filesystem_seam_expected_root(TestFilesystemFixtureKind kind,
										char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	out[0] = '\0';
	SeamTempInfo info;
	if (!seam_parse_temp_info(&info))
		return false;

	switch (kind) {
	case TEST_FS_FIXTURE_UNC:
	case TEST_FS_FIXTURE_UNC_ROOT:
		return seam_copy(info.unc_root, out, out_size);
	case TEST_FS_FIXTURE_EXTENDED_UNC:
		if (info.unc_root[0] == '\0')
			return false;
		return seam_to_extended_unc(info.unc_root, out, out_size);
	case TEST_FS_FIXTURE_EXTENDED: {
		if (!info.has_drive)
			return false;
		char root[SEAM_CAPACITY];
		if (!seam_join("\\\\?\\", info.drive, root, sizeof(root)))
			return false;
		return seam_copy(root, out, out_size);
	}
	case TEST_FS_FIXTURE_DEVICE: {
		if (!info.has_drive)
			return false;
		char root[SEAM_CAPACITY];
		if (!seam_join("\\\\.\\", info.drive, root, sizeof(root)))
			return false;
		return seam_copy(root, out, out_size);
	}
	case TEST_FS_FIXTURE_DRIVE_ROOT:
		if (!info.has_drive)
			return false;
		return seam_copy(info.drive, out, out_size);
	default:
		return false;
	}
}

bool test_filesystem_seam_root_with_separator(TestFilesystemFixtureKind kind,
											  char *out, size_t out_size)
{
	char root[SEAM_CAPACITY];
	if (!test_filesystem_seam_expected_root(kind, root, sizeof(root)))
		return false;
	return seam_join(root, "\\", out, out_size);
}

bool test_filesystem_write_fixture(const char *path, const char *data,
								   size_t size)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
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

void test_filesystem_remove_fixture(const char *path)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
		return;
	(void)DeleteFileW(wide);
}

bool test_filesystem_seam_native_exists(const char *path)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
		return false;
	return GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES;
}

bool test_filesystem_seam_native_remove_dir(const char *path)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
		return false;
	return RemoveDirectoryW(wide) != 0;
}

/* Native create/verify/open-list/optional in-dir file create/delete/remove. */
static bool seam_native_dir_probe(const char *path, bool with_file)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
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
		char pattern[SEAM_CAPACITY];
		if (seam_append_normalized(path, "*", pattern, sizeof(pattern), '\\')) {
			wchar_t wide_pattern[SEAM_CAPACITY];
			if (seam_utf8_to_wide(pattern, wide_pattern, SEAM_CAPACITY)) {
				WIN32_FIND_DATAW find_data;
				HANDLE find = FindFirstFileW(wide_pattern, &find_data);
				if (find != INVALID_HANDLE_VALUE) {
					ok = true;
					FindClose(find);
				}
			}
		}
	}

	char probe_file[SEAM_CAPACITY];
	probe_file[0] = '\0';
	bool file_created = false;
	if (ok && with_file) {
		ok = false;
		if (seam_append_normalized(path, "probe.txt", probe_file,
								   sizeof(probe_file), '\\')) {
			wchar_t wide_file[SEAM_CAPACITY];
			if (seam_utf8_to_wide(probe_file, wide_file, SEAM_CAPACITY)) {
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
		wchar_t wide_file[SEAM_CAPACITY];
		if (seam_utf8_to_wide(probe_file, wide_file, SEAM_CAPACITY))
			(void)DeleteFileW(wide_file);
	}
	if (created || ok) {
		bool removed = RemoveDirectoryW(wide) != 0;
		if (!removed) {
			DWORD error = GetLastError();
			if (error == ERROR_DIR_NOT_EMPTY && file_created) {
				wchar_t wide_file[SEAM_CAPACITY];
				if (seam_utf8_to_wide(probe_file, wide_file, SEAM_CAPACITY))
					(void)DeleteFileW(wide_file);
				removed = RemoveDirectoryW(wide) != 0;
			}
		}
		if (!removed)
			ok = false;
	}
	return ok;
}

bool test_filesystem_seam_fixture_available(TestFilesystemFixtureKind kind)
{
	if (kind < TEST_FS_FIXTURE_UNC || kind > TEST_FS_FIXTURE_EXTENDED_UNC)
		return false;
	if (g_fixture_probe[kind] >= 0)
		return g_fixture_probe[kind] != 0;
	if (kind != TEST_FS_FIXTURE_UNC && kind != TEST_FS_FIXTURE_EXTENDED &&
		kind != TEST_FS_FIXTURE_DEVICE &&
		kind != TEST_FS_FIXTURE_EXTENDED_UNC) {
		g_fixture_probe[kind] = 0;
		return false;
	}
	char path[SEAM_CAPACITY];
	bool ok = seam_build_fixture(kind, "", path, sizeof(path)) &&
			  seam_native_dir_probe(path, false);
	g_fixture_probe[kind] = ok ? 1 : 0;
	return ok;
}

static bool seam_build_root_probe(TestFilesystemFixtureKind kind, char *out,
								  size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	SeamTempInfo info;
	if (!seam_parse_temp_info(&info))
		return false;
	char component[128];
	if (!seam_unique_component(component, sizeof(component)))
		return false;

	char root[SEAM_CAPACITY];
	root[0] = '\0';
	switch (kind) {
	case TEST_FS_FIXTURE_DRIVE_ROOT:
		if (!info.has_drive || !seam_join(info.drive, "\\", root, sizeof(root)))
			return false;
		break;
	case TEST_FS_FIXTURE_UNC_ROOT:
		if (info.unc_root[0] == '\0' ||
			!seam_join(info.unc_root, "\\", root, sizeof(root)))
			return false;
		break;
	case TEST_FS_FIXTURE_EXTENDED: {
		if (!info.has_drive)
			return false;
		char prefix[SEAM_CAPACITY];
		if (!seam_join("\\\\?\\", info.drive, prefix, sizeof(prefix)) ||
			!seam_join(prefix, "\\", root, sizeof(root)))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_DEVICE: {
		if (!info.has_drive)
			return false;
		char prefix[SEAM_CAPACITY];
		if (!seam_join("\\\\.\\", info.drive, prefix, sizeof(prefix)) ||
			!seam_join(prefix, "\\", root, sizeof(root)))
			return false;
		break;
	}
	case TEST_FS_FIXTURE_EXTENDED_UNC: {
		if (info.unc_root[0] == '\0')
			return false;
		char prefix[SEAM_CAPACITY];
		if (!seam_to_extended_unc(info.unc_root, prefix, sizeof(prefix)) ||
			!seam_join(prefix, "\\", root, sizeof(root)))
			return false;
		break;
	}
	default:
		return false;
	}
	return seam_append_normalized(root, component, out, out_size, '\\');
}

bool test_filesystem_seam_root_available(TestFilesystemFixtureKind kind)
{
	if (kind < TEST_FS_FIXTURE_UNC || kind > TEST_FS_FIXTURE_EXTENDED_UNC)
		return false;
	if (g_root_probe[kind] >= 0)
		return g_root_probe[kind] != 0;
	if (kind != TEST_FS_FIXTURE_DRIVE_ROOT &&
		kind != TEST_FS_FIXTURE_UNC_ROOT && kind != TEST_FS_FIXTURE_EXTENDED &&
		kind != TEST_FS_FIXTURE_DEVICE &&
		kind != TEST_FS_FIXTURE_EXTENDED_UNC) {
		g_root_probe[kind] = 0;
		return false;
	}
	char path[SEAM_CAPACITY];
	bool ok = seam_build_root_probe(kind, path, sizeof(path)) &&
			  seam_native_dir_probe(path, true);
	g_root_probe[kind] = ok ? 1 : 0;
	return ok;
}

bool test_filesystem_seam_file_mode_supported(void)
{
	return false;
}

bool test_filesystem_seam_set_umask(unsigned int mask, unsigned int *previous)
{
	(void)mask;
	(void)previous;
	return false;
}

bool test_filesystem_seam_file_mode(const char *path, unsigned int *mode)
{
	(void)path;
	if (mode != NULL)
		*mode = 0;
	return false;
}

bool test_filesystem_seam_platform_file_create_null_supported(void)
{
	return false;
}

bool test_filesystem_seam_platform_file_create_null_rejected(void)
{
	return false;
}

bool test_filesystem_seam_platform_file_create_close_failure_supported(void)
{
	return false;
}

bool test_filesystem_seam_set_platform_file_create_close_failure(bool enabled)
{
	(void)enabled;
	return false;
}

bool test_filesystem_seam_cwd_supported(void)
{
	return true;
}

bool test_filesystem_seam_get_cwd(char *out, size_t out_size)
{
	if (out == NULL || out_size == 0)
		return false;
	wchar_t wide[SEAM_CAPACITY];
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

bool test_filesystem_seam_set_cwd(const char *path)
{
	wchar_t wide[SEAM_CAPACITY];
	if (!seam_utf8_to_wide(path, wide, SEAM_CAPACITY))
		return false;
	return SetCurrentDirectoryW(wide) != 0;
}

bool test_filesystem_seam_restore_cwd(const char *saved)
{
	return test_filesystem_seam_set_cwd(saved);
}

bool test_filesystem_seam_hooks_supported(void)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	return true;
#else
	return false;
#endif
}

void test_filesystem_seam_set_current_root(const char *root)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	fun_test_path_set_current_root(root);
#else
	(void)root;
#endif
}

void test_filesystem_seam_set_current_root_failure(bool enabled)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	fun_test_path_set_current_root_failure(enabled ? 1 : 0);
#else
	(void)enabled;
#endif
}

void test_filesystem_seam_reset_hooks(void)
{
#ifdef FUNDAMENTAL_TEST_PATH_HOOKS
	fun_test_path_reset_hooks();
#endif
}
