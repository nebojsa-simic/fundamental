#include "fundamental/archive/archive.h"
#include "fundamental/async/async.h"
#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

int main(int argc, char **argv)
{
	if (argc < 2) {
		fun_console_write_line("Usage: untar <input.tar> [dest-dir]");
		return 1;
	}

	const char *input_path = argv[1];
	const char *target = argc > 2 ? argv[2] : ".";

	FileHandle handle = { 0 };
	if (fun_error_is_error(fun_async_await_result(
			fun_file_open(&handle, input_path,
						  FUN_FILE_READ | FUN_FILE_FOLLOW_LINKS, FILE_MODE_AUTO),
			-1))) {
		fun_console_error_line("Failed to read input file");
		return 1;
	}

	uint64_t file_size = 0;
	if (fun_error_is_error(fun_async_await_result(
			fun_file_size_of(&handle, &file_size), -1)) ||
		file_size == 0) {
		fun_console_error_line("Failed to read input size");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		return 1;
	}

	MemoryResult input_alloc = fun_memory_allocate((size_t)file_size);
	if (fun_error_is_error(input_alloc.error)) {
		fun_console_error_line("Out of memory");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		return 1;
	}

	size_t read_total = 0;
	if (fun_error_is_error(fun_async_await_result(
			fun_file_read_whole(&handle, input_alloc.value, &read_total),
			-1)) ||
		(uint64_t)read_total != file_size) {
		fun_console_error_line("Failed to read input file");
		(void)fun_async_await_result(fun_file_close(&handle), -1);
		fun_memory_free(&input_alloc.value);
		return 1;
	}
	(void)fun_async_await_result(fun_file_close(&handle), -1);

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