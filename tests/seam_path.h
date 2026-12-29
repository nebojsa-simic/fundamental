#ifndef LIBRARY_TEST_SEAM_PATH_H
#define LIBRARY_TEST_SEAM_PATH_H

#include "fundamental/filesystem/path.h"
#include <stddef.h>

/* Build a Path from text by copying into the caller scratch buffer and
 * delegating to fun_path_from_cstr(). Caller supplies scratch storage and
 * components the same way as fun_path_from_cstr; drive, UNC, extended/device
 * and rooted Windows prefixes are handled by the library parser. */
int test_seam_path_from_cstr(const char *text, Path *path, char *scratch,
							 size_t scratch_size, const char **components);

/* UTF-8/UTF-16 conversion helpers for Windows test seams. */
int test_seam_utf8_to_wide(const char *utf8, wchar_t *out, size_t capacity);
int test_seam_wide_to_utf8(const wchar_t *wide, char *out, size_t out_size);

/* Wide-backed native path helpers accepting/returning UTF-8 paths. */
int test_seam_get_temp_path_utf8(char *out, size_t out_size);
int test_seam_delete_file_utf8(const char *path);
int test_seam_move_file_utf8(const char *from, const char *to);

#endif /* LIBRARY_TEST_SEAM_PATH_H */
