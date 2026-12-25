#include "fundamental/async/async.h"
#include "fundamental/compression/compression.h"
#include "fundamental/console/console.h"
#include "fundamental/file/file.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

int main(int argc, char **argv)
{
	if (argc < 3) {
		fun_console_write_line(
			"Usage: gzip-decompress <input.tar.gz> <output.tar>");
		return 1;
	}

	const char *input_path = argv[1];
	const char *output_path = argv[2];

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