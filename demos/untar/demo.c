#include "fundamental/archive/archive.h"
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

static int path_for(const char *text, char *buffer, size_t buffer_size,
					Path *path)
{
	ErrorResult result = fun_path_from_cstr(text, buffer, buffer_size, path);
	if (fun_error_is_error(result)) {
		fun_console_error_line("Invalid path");
		return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fun_console_write_line("Usage: untar <input.tar> [dest-dir]");
		return 1;
	}

	const char *input_path = argv[1];
	const char *target = argc > 2 ? argv[2] : ".";

	char path_buffer[512];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path path = { .components = components,
				  .count = 0,
				  .is_absolute = false,
				  .capacity = FUN_PATH_MAX_COMPONENTS };

	if (!path_for(input_path, path_buffer, sizeof(path_buffer), &path))
		return 1;

	uint64_t file_size = 0;
	voidResult size_result = fun_file_size(path, &file_size);
	if (fun_error_is_error(size_result.error) || file_size == 0) {
		fun_console_error_line("Failed to read input size");
		return 1;
	}

	MemoryResult input_alloc = fun_memory_allocate((size_t)file_size);
	if (fun_error_is_error(input_alloc.error)) {
		fun_console_error_line("Out of memory");
		return 1;
	}

	AsyncResult read_result = fun_read_file_in_memory((Read){
		.file_path = input_path,
		.output = input_alloc.value,
		.bytes_to_read = file_size,
		.offset = 0,
	});
	fun_async_await(&read_result, -1);

	if (fun_error_is_error(read_result.error)) {
		fun_console_error_line("Failed to read input file");
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	FunArchiveTarReader tar;
	ErrorResult init_result = fun_archive_tar_init(
		&tar, (const uint8_t *)input_alloc.value, (size_t)file_size);
	if (fun_error_is_error(init_result)) {
		fun_console_error_line("Failed to initialise tar reader");
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	FunArchiveReader reader = fun_archive_tar_reader(&tar);
	FunArchiveExtractOptions options = { .target_directory = target };
	FunArchiveStats stats;

	ErrorResult extract_result = fun_archive_extract(&reader, &options, &stats);
	if (fun_error_is_error(extract_result)) {
		fun_console_error_line(extract_result.message ? extract_result.message :
														"Extraction failed");
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	char line[512];
	line[0] = '\0';
	StringTemplateParam params[] = {
		{ "input", { .stringValue = input_path } },
		{ "target", { .stringValue = target } },
		{ "files", { .intValue = (int64_t)stats.files } },
		{ "dirs", { .intValue = (int64_t)stats.directories } },
		{ "skipped", { .intValue = (int64_t)stats.entries_skipped } },
		{ "bytes", { .intValue = (int64_t)stats.bytes_written } },
	};
	voidResult formatted = fun_string_template(
		"${input} -> ${target}: #{files} files, #{dirs} dirs, "
		"#{skipped} skipped, #{bytes} bytes",
		params, 6, line, sizeof(line));
	if (fun_error_is_ok(formatted.error))
		fun_console_write_line(line);

	fun_memory_free(&input_alloc.value);
	fun_console_flush();
	return 0;
}