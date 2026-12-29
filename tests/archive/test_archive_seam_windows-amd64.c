/* Archive test seam - Windows AMD64. */
#include "test_archive_seam.h"

#include "fundamental/async/async.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include <windows.h>

#define SEAM_PATH_CAPACITY 1024
#define SEAM_MAX_DIRS 64
#define SEAM_MAX_COMPONENTS 64

static char g_dirs[SEAM_MAX_DIRS][SEAM_PATH_CAPACITY];

static bool parse_path(const char *text, Path *path, char *scratch,
					   size_t scratch_size, const char **components)
{
	*path = (Path){ .components = components,
					.count = 0,
					.is_absolute = false,
					.capacity = SEAM_MAX_COMPONENTS };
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
