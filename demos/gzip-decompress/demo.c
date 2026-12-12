#include "fundamental/async/async.h"
#include "fundamental/compression/compression.h"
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
	if (argc < 3) {
		fun_console_write_line(
			"Usage: gzip-decompress <input.tar.gz> <output.tar>");
		return 1;
	}

	const char *input_path = argv[1];
	const char *output_path = argv[2];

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

	size_tResult hint = fun_compression_uncompressed_size(
		FUN_COMPRESSION_GZIP, (const uint8_t *)input_alloc.value,
		(size_t)file_size);
	if (fun_error_is_error(hint.error)) {
		fun_console_error_line("Input is not a valid gzip stream");
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	size_t capacity = hint.value;
	size_t allocated = capacity > 0 ? capacity : 1;
	MemoryResult output_alloc = fun_memory_allocate(allocated);
	if (fun_error_is_error(output_alloc.error)) {
		fun_console_error_line("Out of memory");
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	size_tResult decompressed = fun_compression_decompress(
		FUN_COMPRESSION_GZIP, (const uint8_t *)input_alloc.value,
		(size_t)file_size, (uint8_t *)output_alloc.value, allocated);

	if (fun_error_is_error(decompressed.error)) {
		fun_console_error_line(decompressed.error.message ?
								   decompressed.error.message :
								   "Decompression failed");
		fun_memory_free(&output_alloc.value);
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	AsyncResult write_result = fun_write_memory_to_file((Write){
		.file_path = output_path,
		.input = output_alloc.value,
		.bytes_to_write = decompressed.value,
		.offset = 0,
	});
	fun_async_await(&write_result, -1);

	if (fun_error_is_error(write_result.error)) {
		fun_console_error_line("Failed to write output file");
		fun_memory_free(&output_alloc.value);
		fun_memory_free(&input_alloc.value);
		return 1;
	}

	char line[512];
	StringTemplateParam params[] = {
		{ "input", { .stringValue = input_path } },
		{ "output", { .stringValue = output_path } },
		{ "in_size", { .uintValue = file_size } },
		{ "out_size", { .uintValue = decompressed.value } },
	};
	fun_string_template(
		"${input} -> ${output}: #{in_size} -> #{out_size} bytes", params, 4,
		line, sizeof(line));
	fun_console_write_line(line);

	fun_memory_free(&output_alloc.value);
	fun_memory_free(&input_alloc.value);
	fun_console_flush();
	return 0;
}