#include "seam_path.h"
#include "fundamental/string/string.h"

#include <windows.h>

int test_seam_utf8_to_wide(const char *utf8, wchar_t *out, size_t capacity)
{
	if (!utf8 || !out || capacity == 0)
		return 0;
	return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, (int)capacity) != 0;
}

int test_seam_wide_to_utf8(const wchar_t *wide, char *out, size_t out_size)
{
	if (!wide || !out || out_size == 0)
		return 0;
	return WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)out_size, NULL,
							   NULL) != 0;
}

int test_seam_get_temp_path_utf8(char *out, size_t out_size)
{
	if (!out || out_size == 0)
		return 0;
	wchar_t temp[MAX_PATH];
	DWORD length = GetTempPathW(MAX_PATH, temp);
	if (length == 0 || length >= MAX_PATH)
		return 0;
	return test_seam_wide_to_utf8(temp, out, out_size);
}

int test_seam_delete_file_utf8(const char *path)
{
	wchar_t wide[2048];
	if (!test_seam_utf8_to_wide(path, wide, 2048))
		return 0;
	return DeleteFileW(wide) != 0;
}

int test_seam_move_file_utf8(const char *from, const char *to)
{
	wchar_t wide_from[2048];
	wchar_t wide_to[2048];
	if (!test_seam_utf8_to_wide(from, wide_from, 2048) ||
		!test_seam_utf8_to_wide(to, wide_to, 2048))
		return 0;
	return MoveFileW(wide_from, wide_to) != 0;
}

int test_seam_path_from_cstr(const char *text, Path *path, char *scratch,
							 size_t scratch_size, const char **components)
{
	if (!text || !path || !scratch || scratch_size == 0 || !components)
		return 0;
	*path = (Path){ .components = components,
					.count = 0,
					.is_absolute = false,
					.capacity = FUN_PATH_MAX_COMPONENTS,
					.root = NULL };
	return fun_error_is_ok(
		fun_path_from_cstr(text, scratch, scratch_size, path));
}
