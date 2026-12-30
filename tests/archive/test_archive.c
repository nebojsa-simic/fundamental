#include "fundamental/archive/archive.h"
#include "fundamental/console/console.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/memory/memory.h"
#include "fundamental/string/string.h"

#include "test_archive_seam.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

static int g_failures;

static void expect(int condition, const char *name)
{
	if (condition) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
	} else {
		fun_console_write("FAIL: ");
		fun_console_write_line(name);
		g_failures++;
	}
}

typedef struct {
	uint8_t data[32768];
	size_t length;
} TarBuffer;

static void buffer_append(TarBuffer *buffer, const void *data, size_t length)
{
	fun_memory_copy((Memory)data, (Memory)(buffer->data + buffer->length),
					length);
	buffer->length += length;
}

static void buffer_pad(TarBuffer *buffer)
{
	while (buffer->length % 512 != 0)
		buffer->data[buffer->length++] = 0;
}

static void write_octal(uint8_t *field, size_t width, uint64_t value)
{
	for (size_t i = 0; i < width; i++)
		field[i] = 0;
	size_t digits = width - 1;
	for (size_t i = 0; i < digits; i++) {
		field[digits - 1 - i] = (uint8_t)('0' + (value & 7u));
		value >>= 3;
	}
}

static uint32_t header_sum(const uint8_t *header)
{
	uint32_t sum = 0;
	for (size_t i = 0; i < 512; i++) {
		if (i >= 148 && i < 156)
			sum += 32;
		else
			sum += header[i];
	}
	return sum;
}

static void add_header(TarBuffer *buffer, const char *name, const char *prefix,
					   uint8_t type, size_t declared_size)
{
	uint8_t header[512] = { 0 };

	size_t name_length = (size_t)fun_string_length(name);
	if (name_length > 100)
		name_length = 100;
	fun_memory_copy((Memory)name, (Memory)header, name_length);

	write_octal(header + 100, 8, 0644);
	write_octal(header + 108, 8, 0);
	write_octal(header + 116, 8, 0);
	write_octal(header + 124, 12, (uint64_t)declared_size);
	write_octal(header + 136, 12, 0);
	fun_memory_copy((Memory) "        ", (Memory)(header + 148), 8);
	header[156] = type;
	fun_memory_copy((Memory) "ustar", (Memory)(header + 257), 5);
	header[262] = 0;
	header[263] = '0';
	header[264] = '0';

	if (prefix != NULL) {
		size_t prefix_length = (size_t)fun_string_length(prefix);
		if (prefix_length > 155)
			prefix_length = 155;
		fun_memory_copy((Memory)prefix, (Memory)(header + 345), prefix_length);
	}

	write_octal(header + 148, 8, header_sum(header));
	buffer_append(buffer, header, sizeof(header));
}

static void add_file(TarBuffer *buffer, const char *name, const char *prefix,
					 const void *data, size_t size)
{
	add_header(buffer, name, prefix, '0', size);
	if (size > 0)
		buffer_append(buffer, data, size);
	buffer_pad(buffer);
}

static void add_directory(TarBuffer *buffer, const char *name)
{
	add_header(buffer, name, NULL, '5', 0);
	buffer_pad(buffer);
}

static void add_symlink(TarBuffer *buffer, const char *name)
{
	add_header(buffer, name, NULL, '2', 0);
	buffer_pad(buffer);
}

static void add_hardlink(TarBuffer *buffer, const char *name)
{
	add_header(buffer, name, NULL, '1', 0);
	buffer_pad(buffer);
}

static void add_end(TarBuffer *buffer)
{
	uint8_t zeros[1024] = { 0 };
	buffer_append(buffer, zeros, sizeof(zeros));
}

static size_t number_digits(size_t value)
{
	size_t digits = 1;
	while (value >= 10) {
		value /= 10;
		digits++;
	}
	return digits;
}

static size_t pax_record(uint8_t *output, const char *key, const char *value)
{
	size_t key_length = (size_t)fun_string_length(key);
	size_t value_length = (size_t)fun_string_length(value);
	size_t content = key_length + 1 + value_length + 1;
	size_t total = content + 2;
	while (number_digits(total) + 1 + content != total)
		total = number_digits(total) + 1 + content;

	size_t digits = number_digits(total);
	size_t cursor = 0;
	size_t remaining = total;
	for (size_t i = 0; i < digits; i++) {
		output[digits - 1 - i] = (uint8_t)('0' + remaining % 10);
		remaining /= 10;
	}
	cursor = digits;
	output[cursor++] = ' ';
	fun_memory_copy((Memory)key, (Memory)(output + cursor), key_length);
	cursor += key_length;
	output[cursor++] = '=';
	fun_memory_copy((Memory)value, (Memory)(output + cursor), value_length);
	cursor += value_length;
	output[cursor++] = '\n';
	(void)cursor;
	return total;
}

static void add_pax(TarBuffer *buffer, uint8_t type, const char *name,
					const uint8_t *records, size_t records_length)
{
	add_header(buffer, name, NULL, type, records_length);
	buffer_append(buffer, records, records_length);
	buffer_pad(buffer);
}

static void fix_checksum(uint8_t *header)
{
	fun_memory_copy((Memory) "        ", (Memory)(header + 148), 8);
	write_octal(header + 148, 8, header_sum(header));
}

static void test_string_with_length(void)
{
	const char data[5] = { 'a', 'b', 'c', 'X', 'Y' };
	StringWithLength view = { .length = 3, .data = data };
	expect(view.length == 3 && view.data[0] == 'a' && view.data[2] == 'c',
		   "string_with_length");
}

static void test_tar_iteration(void)
{
	TarBuffer buffer = { 0 };
	add_file(&buffer, "hello.txt", NULL, "hi", 2);
	add_directory(&buffer, "dir/");
	add_end(&buffer);

	FunArchiveTarReader reader;
	FunArchiveEntry entry;

	expect(fun_error_is_ok(
			   fun_archive_tar_init(&reader, buffer.data, buffer.length)),
		   "tar_init");

	boolResult next = fun_archive_tar_next(&reader, &entry);
	expect(
		next.value && entry.type == FUN_ARCHIVE_ENTRY_FILE &&
			entry.name.length == 9 &&
			fun_memory_compare((Memory)(entry.name.data), (Memory)("hello.txt"),
							   9)
					.value == 0 &&
			entry.size == 2 &&
			fun_memory_compare((Memory)(entry.data), (Memory)("hi"), 2).value ==
				0,
		"tar_file_entry");

	next = fun_archive_tar_next(&reader, &entry);
	expect(next.value && entry.type == FUN_ARCHIVE_ENTRY_DIRECTORY &&
			   entry.name.length == 4 &&
			   fun_memory_compare((Memory)(entry.name.data), (Memory)("dir/"),
								  4)
					   .value == 0,
		   "tar_directory_entry");

	next = fun_archive_tar_next(&reader, &entry);
	expect(!next.value && fun_error_is_ok(next.error), "tar_end");
}

static void test_tar_prefix(void)
{
	TarBuffer buffer = { 0 };
	add_file(&buffer, "file.txt", "some/prefix", "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveEntry entry;
	fun_archive_tar_next(&reader, &entry);

	expect(entry.name.length == 20 &&
			   fun_memory_compare((Memory)(entry.name.data),
								  (Memory)("some/prefix/file.txt"), 20)
					   .value == 0,
		   "tar_prefix");
}

static void test_tar_pax(void)
{
	uint8_t records[256];
	size_t length = pax_record(records, "path", "deep/dir/long-name.txt");
	size_t size_record = pax_record(records + length, "size", "5");

	TarBuffer buffer = { 0 };
	add_pax(&buffer, 'g', "pax_global_header", records, 0);
	uint8_t global[64];
	size_t global_length = pax_record(global, "comment", "abc123");
	add_pax(&buffer, 'g', "pax_global_header", global, global_length);
	uint8_t wrong[128];
	size_t wrong_length = pax_record(wrong, "path", "wrong.txt");
	add_pax(&buffer, 'x', "PaxHeaders/x1", wrong, wrong_length);
	add_pax(&buffer, 'x', "PaxHeaders/x", records, length + size_record);
	add_header(&buffer, "short.txt", NULL, '0', 0);
	const char content[] = "world";
	buffer_append(&buffer, content, 5);
	buffer_pad(&buffer);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveEntry entry;
	boolResult next = fun_archive_tar_next(&reader, &entry);

	expect(next.value && entry.name.length == 9 &&
			   fun_memory_compare((Memory)(entry.name.data),
								  (Memory)("short.txt"), 9)
					   .value == 0,
		   "pax_header_name");
	expect(entry.alternate_name.data != NULL &&
			   entry.alternate_name.length == 22 &&
			   fun_memory_compare((Memory)(entry.alternate_name.data),
								  (Memory)("deep/dir/long-name.txt"), 22)
					   .value == 0,
		   "pax_alternate_name");
	expect(entry.size == 5 &&
			   fun_memory_compare((Memory)(entry.data), (Memory)("world"), 5)
					   .value == 0,
		   "pax_size_override");
}

static void test_tar_errors(void)
{
	TarBuffer buffer = { 0 };
	add_file(&buffer, "a.txt", NULL, "data", 4);
	add_end(&buffer);

	uint8_t *header = buffer.data;
	header[0] ^= 0xFF;
	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveEntry entry;
	boolResult next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_bad_checksum");

	TarBuffer octal = { 0 };
	add_file(&octal, "a.txt", NULL, "data", 4);
	uint8_t *octal_header = octal.data;
	const char bad_size[] = "0000009abc";
	fun_memory_copy((Memory)bad_size, (Memory)(octal_header + 124), 10);
	fix_checksum(octal_header);
	fun_archive_tar_init(&reader, octal.data, octal.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_invalid_octal");

	TarBuffer magic = { 0 };
	add_file(&magic, "a.txt", NULL, "data", 4);
	fun_memory_copy((Memory) "xxxxx", (Memory)(magic.data + 257), 5);
	fix_checksum(magic.data);
	fun_archive_tar_init(&reader, magic.data, magic.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_bad_magic");

	TarBuffer base256 = { 0 };
	add_file(&base256, "a.txt", NULL, "data", 4);
	base256.data[124] = 0x80;
	fix_checksum(base256.data);
	fun_archive_tar_init(&reader, base256.data, base256.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_base256");

	TarBuffer truncated = { 0 };
	add_header(&truncated, "big.bin", NULL, '0', 100);
	uint8_t partial[10] = { 0 };
	buffer_append(&truncated, partial, sizeof(partial));
	fun_archive_tar_init(&reader, truncated.data, truncated.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_truncated");

	TarBuffer partial_header = { 0 };
	add_file(&partial_header, "a.txt", NULL, "data", 4);
	uint8_t tail[10] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
	buffer_append(&partial_header, tail, sizeof(tail));
	fun_archive_tar_init(&reader, partial_header.data, partial_header.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(next.value && fun_error_is_ok(next.error), "tar_partial_first");
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_partial_trailing_header");

	TarBuffer longname = { 0 };
	add_header(&longname, "long", NULL, 'L', 0);
	buffer_pad(&longname);
	fun_archive_tar_init(&reader, longname.data, longname.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_gnu_longname");
}

static void build_extract_fixture(TarBuffer *buffer)
{
	add_directory(buffer, "out/");
	add_file(buffer, "out/a.txt", NULL, "hello", 5);
	add_file(buffer, "out/sub/b.txt", NULL, "hello world", 11);
	add_file(buffer, "out/empty.txt", NULL, NULL, 0);
	add_symlink(buffer, "out/link");
	add_end(buffer);
}

static int archive_make_target(char *target, size_t target_size)
{
	if (target_size > 0)
		target[0] = '\0';
	return test_archive_seam_unique_relative_dir("fun_ar_tmp_", target,
												 target_size);
}

static int archive_require_dir(const char *prefix, char *target,
							   size_t target_size, const char *name)
{
	if (target_size > 0)
		target[0] = '\0';
	int ok = test_archive_seam_unique_relative_dir(prefix, target, target_size);
	expect(ok, name);
	return ok;
}

static int archive_require_target(char *target, size_t target_size,
								  const char *name)
{
	if (target_size > 0)
		target[0] = '\0';
	int ok = archive_make_target(target, target_size);
	expect(ok, name);
	return ok;
}

static int archive_target_path(const char *target, const char *suffix,
							   char *out, size_t out_size)
{
	if (out_size > 0)
		out[0] = '\0';
	return test_archive_seam_append(target, suffix, out, out_size);
}

static void test_extract_basic(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_basic_fixture"))
		return;
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = target };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	char content[64];
	size_t length = 0;
	char path[512];

	expect(fun_error_is_ok(error), "extract_basic_ok");
	expect(stats.files == 3 && stats.directories == 1 &&
			   stats.entries_skipped == 1 && stats.bytes_written == 16,
		   "extract_stats");
	expect(
		archive_target_path(target, "out\\a.txt", path, sizeof(path)) &&
			test_archive_read_file(path, content, sizeof(content), &length) &&
			length == 5 &&
			fun_memory_compare((Memory)(content), (Memory)("hello"), 5).value ==
				0,
		"extract_file_content");
	expect(
		archive_target_path(target, "out\\sub\\b.txt", path, sizeof(path)) &&
			test_archive_read_file(path, content, sizeof(content), &length) &&
			length == 11 &&
			fun_memory_compare((Memory)(content), (Memory)("hello world"), 11)
					.value == 0,
		"extract_nested_file");
	expect(archive_target_path(target, "out\\empty.txt", path, sizeof(path)) &&
			   test_archive_read_file(path, content, sizeof(content),
									  &length) &&
			   length == 0,
		   "extract_empty_file");
	expect(archive_target_path(target, "out\\link", path, sizeof(path)) &&
			   !test_archive_file_exists(path),
		   "extract_skip_symlink");
	test_archive_remove_tree(target);
}

static void test_extract_overwrite(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_overwrite_fixture"))
		return;
	char path[512];
	char out_dir[512];
	int prepared = test_archive_create_directory(target);
	if (prepared) {
		prepared =
			archive_target_path(target, "out", out_dir, sizeof(out_dir)) &&
			test_archive_create_directory(out_dir);
	}
	int wrote = 0;
	if (prepared) {
		const char *long_content = "this is much longer than hello";
		wrote =
			archive_target_path(target, "out\\a.txt", path, sizeof(path)) &&
			test_archive_write_fixture(path, long_content,
									   (size_t)fun_string_length(long_content));
	}
	expect(prepared && wrote, "extract_overwrite_setup");

	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);
	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = target };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);

	char content[64];
	size_t length = 0;
	expect(fun_error_is_ok(error), "extract_overwrite_ok");
	expect(
		archive_target_path(target, "out\\a.txt", path, sizeof(path)) &&
			test_archive_read_file(path, content, sizeof(content), &length) &&
			length == 5 &&
			fun_memory_compare((Memory)(content), (Memory)("hello"), 5).value ==
				0,
		"extract_overwrite_truncates");
	test_archive_remove_tree(target);
}

static bool filter_sub(StringWithLength path, void *context)
{
	(void)context;
	const char *prefix = "out/sub";
	size_t prefix_length = (size_t)fun_string_length(prefix);
	if (path.length < prefix_length)
		return false;
	return fun_memory_compare((Memory)(path.data), (Memory)(prefix),
							  prefix_length)
			   .value == 0;
}

static void test_extract_filter(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_filter_fixture"))
		return;
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = target,
										 .filter = filter_sub };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	char path[512];
	expect(fun_error_is_ok(error), "extract_filter_ok");
	expect(stats.files == 1 && stats.directories == 0 &&
			   stats.entries_skipped == 4 && stats.bytes_written == 11,
		   "extract_filter_stats");
	expect(archive_target_path(target, "out\\a.txt", path, sizeof(path)) &&
			   !test_archive_file_exists(path),
		   "extract_filter_excludes");
	expect(archive_target_path(target, "out\\sub\\b.txt", path, sizeof(path)) &&
			   test_archive_file_exists(path),
		   "extract_filter_includes");
	test_archive_remove_tree(target);
}

static ErrorResult map_strip(StringWithLength alternate, StringWithLength name,
							 OutputString output, size_t output_size,
							 void *context)
{
	(void)context;
	StringWithLength view =
		(alternate.data != NULL && alternate.length > 0) ? alternate : name;

	size_t start = 0;
	while (start < view.length && view.data[start] != '/' &&
		   view.data[start] != '\\')
		start++;
	if (start < view.length)
		start++;

	size_t length = view.length - start;
	if (length >= output_size)
		return ERROR_RESULT_BUFFER_TOO_SMALL;
	for (size_t i = 0; i < length; i++)
		output[i] = view.data[start + i];
	output[length] = '\0';
	return ERROR_RESULT_NO_ERROR;
}

static void test_extract_mapper(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_mapper_fixture"))
		return;
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = target,
										 .map_path = map_strip };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	char path[512];
	expect(fun_error_is_ok(error), "extract_mapper_ok");
	expect(stats.files == 3 && stats.directories == 0 &&
			   stats.entries_skipped == 2 && stats.bytes_written == 16,
		   "extract_mapper_stats");
	expect(archive_target_path(target, "a.txt", path, sizeof(path)) &&
			   test_archive_file_exists(path),
		   "extract_mapper_file");
	expect(archive_target_path(target, "sub\\b.txt", path, sizeof(path)) &&
			   test_archive_file_exists(path),
		   "extract_mapper_nested");
	expect(archive_target_path(target, "empty.txt", path, sizeof(path)) &&
			   test_archive_file_exists(path),
		   "extract_mapper_empty");
	test_archive_remove_tree(target);
}

static ErrorResult fail_map(StringWithLength alternate, StringWithLength name,
							OutputString output, size_t output_size,
							void *context)
{
	(void)alternate;
	(void)name;
	(void)output;
	(void)output_size;
	(void)context;
	return fun_error_result(ERROR_CODE_BUFFER_TOO_SMALL, "map failed");
}

static void test_extract_map_error(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_map_error_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_file(&buffer, "a.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target,
										 .map_path = fail_map };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);
	expect(fun_error_is_error(error) &&
			   error.code == ERROR_CODE_BUFFER_TOO_SMALL,
		   "extract_map_error");
	test_archive_remove_tree(target);
}

static void test_empty_mapped_path(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"extract_empty_mapped_path_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_file(&buffer, "a.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target,
										 .map_path = map_strip };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.files == 0 &&
			   stats.entries_skipped == 1,
		   "extract_empty_mapped_path");
	test_archive_remove_tree(target);
}

static void check_unsafe(const char *name, const char *path, const char *data,
						 size_t size)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target), "unsafe_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_file(&buffer, path, NULL, data, size);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);
	expect(fun_error_is_error(error) &&
			   error.code == ERROR_CODE_ARCHIVE_PATH_UNSAFE,
		   name);
	test_archive_remove_tree(target);
}

static void test_unsafe_paths(void)
{
	check_unsafe("unsafe_parent", "../evil.txt", "x", 1);
	check_unsafe("unsafe_backslash", "foo\\..\\bar.txt", "x", 1);
	check_unsafe("unsafe_absolute", "/abs.txt", "x", 1);
	check_unsafe("unsafe_rooted", "\\rooted.txt", "x", 1);
	check_unsafe("unsafe_drive", "C:\\evil.txt", "x", 1);
	check_unsafe("unsafe_unc", "\\\\server\\share\\evil.txt", "x", 1);

	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"unsafe_symlink_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_symlink(&buffer, "../evil-link");
	add_end(&buffer);
	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.entries_skipped == 1,
		   "unsafe_symlink_skipped");
	test_archive_remove_tree(target);
}

typedef struct {
	int index;
} FakeReaderState;

static boolResult fake_next(void *state, FunArchiveEntry *entry)
{
	FakeReaderState *fake = (FakeReaderState *)state;
	if (fake->index == 0) {
		entry->name = (StringWithLength){ 5, "a.txt" };
		entry->alternate_name = (StringWithLength){ 0, NULL };
		entry->type = FUN_ARCHIVE_ENTRY_FILE;
		entry->data = (const uint8_t *)"x";
		entry->size = 1;
		fake->index++;
		return (boolResult){ .value = true, .error = ERROR_RESULT_NO_ERROR };
	}
	if (fake->index == 1) {
		entry->name = (StringWithLength){ 5, "b.txt" };
		entry->alternate_name = (StringWithLength){ 0, NULL };
		entry->type = FUN_ARCHIVE_ENTRY_FILE;
		entry->data = (const uint8_t *)"yy";
		entry->size = 2;
		fake->index++;
		return (boolResult){ .value = true, .error = ERROR_RESULT_NO_ERROR };
	}
	return (boolResult){ .value = false, .error = ERROR_RESULT_NO_ERROR };
}

static void test_generic_reader(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"generic_reader_fixture"))
		return;
	static const FunArchiveReaderVTable vtable = { .next = fake_next };
	FakeReaderState state = { 0 };
	FunArchiveReader reader = { .vtable = &vtable, .state = &state };

	FunArchiveExtractOptions options = { .target_directory = target };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&reader, &options, &stats);

	char content[8];
	size_t length = 0;
	char path[512];
	expect(fun_error_is_ok(error), "generic_reader_ok");
	expect(stats.files == 2 && stats.bytes_written == 3,
		   "generic_reader_stats");
	expect(archive_target_path(target, "a.txt", path, sizeof(path)) &&
			   test_archive_read_file(path, content, sizeof(content),
									  &length) &&
			   length == 1 && content[0] == 'x',
		   "generic_reader_first");
	expect(
		archive_target_path(target, "b.txt", path, sizeof(path)) &&
			test_archive_read_file(path, content, sizeof(content), &length) &&
			length == 2 &&
			fun_memory_compare((Memory)(content), (Memory)("yy"), 2).value == 0,
		"generic_reader_second");
	test_archive_remove_tree(target);
}

static void test_create_file(void)
{
	char target[256];
	char path_text[512];
	if (!archive_require_dir("fun_ar_cf_", target, sizeof(target),
							 "create_file_fixture"))
		return;
	test_archive_create_directory(target);
	if (!archive_target_path(target, "file.txt", path_text,
							 sizeof(path_text))) {
		expect(0, "create_file_fixture_path");
		test_archive_remove_tree(target);
		return;
	}

	char buffer[256];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path path = { .components = components,
				  .count = 0,
				  .is_absolute = false,
				  .capacity = FUN_PATH_MAX_COMPONENTS,
				  .root = NULL };

	ErrorResult converted =
		fun_path_from_cstr(path_text, buffer, sizeof(buffer), &path);
	expect(fun_error_is_ok(converted), "create_file_path");

	test_archive_write_fixture(path_text, "content", 7);

	ErrorResult created = fun_filesystem_create_file(path);
	char content[16];
	size_t length = 0;
	expect(fun_error_is_ok(created), "create_file_truncates");
	expect(test_archive_read_file(path_text, content, sizeof(content),
								  &length) &&
			   length == 0,
		   "create_file_empty");

	char missing_target[256];
	char missing_text[512];
	if (!archive_require_dir("fun_ar_cfmiss_", missing_target,
							 sizeof(missing_target),
							 "create_file_missing_fixture")) {
		test_archive_remove_tree(target);
		return;
	}
	if (!archive_target_path(missing_target, "file.txt", missing_text,
							 sizeof(missing_text))) {
		expect(0, "create_file_missing_fixture_path");
		test_archive_remove_tree(target);
		return;
	}
	Path missing = { .components = components,
					 .count = 0,
					 .is_absolute = false,
					 .capacity = FUN_PATH_MAX_COMPONENTS,
					 .root = NULL };
	ErrorResult missing_converted =
		fun_path_from_cstr(missing_text, buffer, sizeof(buffer), &missing);
	ErrorResult missing_result = fun_filesystem_create_file(missing);
	expect(fun_error_is_ok(missing_converted) &&
			   fun_error_is_error(missing_result),
		   "create_file_missing_parent");

	test_archive_remove_tree(target);
}

static void test_pax_malformed(void)
{
	TarBuffer buffer = { 0 };
	const char bad[] = "badrecord\n";
	add_pax(&buffer, 'x', "PaxHeaders/x", (const uint8_t *)bad,
			sizeof(bad) - 1);
	add_file(&buffer, "a.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveEntry entry;
	boolResult next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "pax_malformed");
}

static void test_hardlink_skipped(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target), "hardlink_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_hardlink(&buffer, "link.txt");
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	char path[512];
	expect(fun_error_is_ok(error) && stats.files == 0 &&
			   stats.entries_skipped == 1 &&
			   archive_target_path(target, "link.txt", path, sizeof(path)) &&
			   !test_archive_file_exists(path),
		   "hardlink_skipped");
	test_archive_remove_tree(target);
}

static void test_default_alternate(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"default_alternate_fixture"))
		return;
	uint8_t record[128];
	size_t record_length = pax_record(record, "path", "pax/name.txt");

	TarBuffer buffer = { 0 };
	add_pax(&buffer, 'x', "PaxHeaders/x", record, record_length);
	add_file(&buffer, "short.txt", NULL, "data", 4);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);

	char path[512];
	expect(fun_error_is_ok(error), "default_alternate_ok");
	expect(archive_target_path(target, "pax\\name.txt", path, sizeof(path)) &&
			   test_archive_file_exists(path),
		   "default_alternate_used");
	expect(archive_target_path(target, "short.txt", path, sizeof(path)) &&
			   !test_archive_file_exists(path),
		   "default_alternate_header_ignored");
	test_archive_remove_tree(target);
}

static bool reject_all(StringWithLength path, void *context)
{
	(void)path;
	(void)context;
	return false;
}

static void test_unsafe_filtered(void)
{
	char target[256];
	if (!archive_require_target(target, sizeof(target),
								"unsafe_filtered_fixture"))
		return;
	TarBuffer buffer = { 0 };
	add_file(&buffer, "../evil.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = target,
										 .filter = reject_all };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.entries_skipped == 1,
		   "unsafe_filtered_skipped");
	test_archive_remove_tree(target);
}

static int archive_make_path(const char *text, char *scratch,
							 size_t scratch_size, const char **slots,
							 size_t capacity, Path *out)
{
	if (fun_error_is_error(fun_string_copy(text, scratch, scratch_size).error))
		return 0;
	*out = (Path){ .components = slots,
				   .count = 0,
				   .is_absolute = false,
				   .capacity = capacity,
				   .root = NULL };
	return fun_error_is_ok(fun_path_from_string(scratch, out));
}

static int archive_rooted_from_absolute(const char *absolute, const char *root,
										char *out, size_t out_size)
{
	size_t root_len = (size_t)fun_string_length(root);
	size_t abs_len = (size_t)fun_string_length(absolute);
	if (abs_len <= root_len)
		return 0;
	char prefix[1024];
	if (fun_error_is_error(
			fun_string_substring(absolute, 0, root_len, prefix, sizeof(prefix))
				.error) ||
		fun_string_compare(prefix, root) != 0)
		return 0;
	return fun_error_is_ok(fun_string_substring(absolute, root_len,
												abs_len - root_len, out,
												out_size)
							   .error);
}

static void archive_skip(const char *name)
{
	fun_console_write("- SKIP ");
	fun_console_write_line(name);
}

static void test_create_file_targets(void)
{
	TestArchiveFixtureKind kinds[] = { TEST_ARCHIVE_FIXTURE_ABSOLUTE,
									   TEST_ARCHIVE_FIXTURE_EXTENDED,
									   TEST_ARCHIVE_FIXTURE_DEVICE,
									   TEST_ARCHIVE_FIXTURE_UNC };
	const char *create_names[] = { "create_file_absolute_target",
								   "create_file_extended_target",
								   "create_file_device_target",
								   "create_file_unc_target" };
	const char *truncate_names[] = { "truncate_absolute_target",
									 "truncate_extended_target",
									 "truncate_device_target",
									 "truncate_unc_target" };
	for (int i = 0; i < 4; i++) {
		TestArchiveFixtureKind kind = kinds[i];
		if (!test_archive_seam_fixture_available(kind)) {
			archive_skip(create_names[i]);
			continue;
		}
		char target[1024] = { 0 };
		char root_expected[128] = { 0 };
		char scratch[1024];
		const char *slots[64];
		Path path;
		bool prepared =
			test_archive_seam_fixture_path(kind, "", target, sizeof(target)) &&
			test_archive_seam_expected_root(kind, root_expected,
											sizeof(root_expected)) &&
			archive_make_path(target, scratch, sizeof(scratch), slots, 64,
							  &path);
		if (prepared)
			(void)test_archive_seam_native_delete_file(target);
		int created = 0;
		int truncated = 0;
		uint64_t size = 99;
		if (prepared && path.root != NULL &&
			fun_string_compare(path.root, root_expected) == 0) {
			created = fun_error_is_ok(fun_filesystem_create_file(path)) &&
					  test_archive_seam_native_exists(target) &&
					  test_archive_seam_native_file_size(target, &size) &&
					  size == 0;
			truncated =
				test_archive_seam_native_write_file(target, "content", 7) &&
				test_archive_seam_native_file_size(target, &size) &&
				size == 7 &&
				fun_error_is_ok(fun_filesystem_create_file(path)) &&
				test_archive_seam_native_file_size(target, &size) && size == 0;
		}
		(void)test_archive_seam_native_delete_file(target);
		int cleaned = !test_archive_seam_native_exists(target);
		expect(created && cleaned, create_names[i]);
		expect(truncated && cleaned, truncate_names[i]);
		if (kind == TEST_ARCHIVE_FIXTURE_UNC) {
			expect(!test_archive_seam_native_exists("localhost") &&
					   !test_archive_seam_native_exists("server") &&
					   !test_archive_seam_native_exists("share"),
				   "create_file_unc_no_relative_tree");
		}
	}
}

static void test_create_file_rootless_cwd(void)
{
	if (!test_archive_seam_cwd_supported())
		return;
	TestArchiveFixtureKind kinds[] = { TEST_ARCHIVE_FIXTURE_ROOT_DRIVE,
									   TEST_ARCHIVE_FIXTURE_ROOT_UNC };
	const char *names[] = { "create_file_rootless_drive_cwd",
							"create_file_rootless_unc_cwd" };
	for (int i = 0; i < 2; i++) {
		TestArchiveFixtureKind kind = kinds[i];
		TestArchiveFixtureKind cwd_kind =
			kind == TEST_ARCHIVE_FIXTURE_ROOT_DRIVE ?
				TEST_ARCHIVE_FIXTURE_ABSOLUTE :
				TEST_ARCHIVE_FIXTURE_UNC;
		if (!test_archive_seam_root_available(kind) ||
			!test_archive_seam_fixture_available(cwd_kind)) {
			archive_skip(names[i]);
			continue;
		}
		int passed = 1;
		char saved_cwd[1024];
		int cwd_changed = 0;
		char root_expected[128] = { 0 };
		char dir[1024] = { 0 };
		char file[1024] = { 0 };
		char rooted_dir[1024] = { 0 };
		char rooted_file[1024] = { 0 };
		char temp_cwd[1024] = { 0 };
		char wrong_path[1024] = { 0 };
		char scratch[1024];
		const char *slots[64];
		Path file_path;
		Path dir_path;
		Path temp_cwd_path;
		if (!test_archive_seam_get_cwd(saved_cwd, sizeof(saved_cwd)) ||
			!test_archive_seam_expected_root(kind, root_expected,
											 sizeof(root_expected)) ||
			!test_archive_seam_root_fixture_paths(kind, dir, sizeof(dir), file,
												  sizeof(file)) ||
			!archive_rooted_from_absolute(dir, root_expected, rooted_dir,
										  sizeof(rooted_dir)) ||
			!archive_rooted_from_absolute(file, root_expected, rooted_file,
										  sizeof(rooted_file)))
			passed = 0;
		if (passed && !test_archive_seam_fixture_path(cwd_kind, "", temp_cwd,
													  sizeof(temp_cwd)))
			passed = 0;
		if (passed && (!archive_make_path(temp_cwd, scratch, sizeof(scratch),
										  slots, 64, &temp_cwd_path) ||
					   fun_error_is_error(
						   fun_filesystem_create_directory(temp_cwd_path))))
			passed = 0;
		if (passed) {
			if (!test_archive_seam_set_cwd(temp_cwd))
				passed = 0;
			else
				cwd_changed = 1;
		}
		if (passed &&
			(!archive_make_path(dir, scratch, sizeof(scratch), slots, 64,
								&dir_path) ||
			 fun_error_is_error(fun_filesystem_create_directory(dir_path))))
			passed = 0;
		if (passed && !archive_make_path(rooted_file, scratch, sizeof(scratch),
										 slots, 64, &file_path))
			passed = 0;
		if (passed && !test_archive_seam_append(temp_cwd, rooted_file + 1,
												wrong_path, sizeof(wrong_path)))
			passed = 0;
		if (passed) {
			char rendered[1024];
			uint64_t size = 99;
			if (!fun_error_is_ok(fun_filesystem_create_file(file_path)) ||
				!test_archive_seam_native_exists(file) ||
				!test_archive_seam_native_file_size(file, &size) || size != 0 ||
				test_archive_seam_native_exists(wrong_path) ||
				fun_error_is_error(fun_path_to_string(file_path, rendered,
													  sizeof(rendered))) ||
				fun_string_compare(rendered, file) != 0)
				passed = 0;
		}
		(void)test_archive_seam_native_delete_file(file);
		(void)test_archive_seam_native_remove_dir(dir);
		if (cwd_changed) {
			if (!test_archive_seam_restore_cwd(saved_cwd))
				passed = 0;
			cwd_changed = 0;
		}
		(void)test_archive_seam_native_remove_dir(temp_cwd);
		if (test_archive_seam_native_exists(file) ||
			test_archive_seam_native_exists(dir) ||
			test_archive_seam_native_exists(temp_cwd))
			passed = 0;
		expect(passed && !test_archive_seam_native_exists(file) &&
				   !test_archive_seam_native_exists(dir) &&
				   !test_archive_seam_native_exists(temp_cwd),
			   names[i]);
	}
}

static void test_create_file_invalid_shapes(void)
{
	char relative_name[128] = { 0 };
	int have_relative = test_archive_seam_relative_fixture_name(
		relative_name, sizeof(relative_name));
	if (!have_relative)
		relative_name[0] = '\0';
	const char *null_component[1] = { NULL };

	// Empty relative Path with non-NULL components.
	const char *empty_slots[4] = { NULL, NULL, NULL, NULL };
	Path empty_relative = { empty_slots, 0, false, 4, NULL };
	expect(fun_filesystem_create_file(empty_relative).code ==
			   ERROR_CODE_PATH_INVALID,
		   "create_file_empty_relative");

	// count 0 with components == NULL leaves input unchanged.
	Path null_components = { NULL, 0, false, 0, NULL };
	ErrorResult result = fun_filesystem_create_file(null_components);
	expect(result.code == ERROR_CODE_NULL_POINTER &&
			   null_components.components == NULL &&
			   null_components.count == 0 && null_components.capacity == 0 &&
			   null_components.root == NULL &&
			   null_components.is_absolute == false,
		   "create_file_null_components");

	Path null_invalid_root = { NULL, 0, true, 4, "C:/" };
	expect(fun_filesystem_create_file(null_invalid_root).code ==
			   ERROR_CODE_NULL_POINTER,
		   "create_file_null_components_invalid_root_first");

	Path null_overcap = { NULL, 5, false, 2, NULL };
	expect(fun_filesystem_create_file(null_overcap).code ==
			   ERROR_CODE_NULL_POINTER,
		   "create_file_null_components_overcap_first");

	const char *comps[] = { relative_name, "b" };
	Path overcap = { comps, 2, false, 1, NULL };
	expect(have_relative && fun_filesystem_create_file(overcap).code ==
								ERROR_CODE_PATH_INVALID,
		   "create_file_overcap");

	// Over-512-byte target Path.
	static char long_segs[20][40];
	static const char *long_comps[20];
	for (int i = 0; i < 20; i++) {
		for (int j = 0; j < 30; j++)
			long_segs[i][j] = (char)('a' + (i % 26));
		long_segs[i][30] = '\0';
		long_comps[i] = long_segs[i];
	}
	Path too_long = { long_comps, 20, false, 20, NULL };
	expect(fun_filesystem_create_file(too_long).code ==
				   ERROR_CODE_PATH_TOO_LONG &&
			   !test_archive_seam_native_exists(long_segs[0]),
		   "create_file_too_long_512");

	// Invalid root invariants rejected without creating a relative file.
	Path invalid_relative_root = { comps, 1, false, 1, "C:" };
	Path invalid_empty_root = { comps, 1, true, 1, "" };
	Path invalid_trailing_root = { comps, 1, true, 1, "C:/" };
	if (have_relative)
		(void)test_archive_seam_native_delete_file(relative_name);
	expect(have_relative && !test_archive_seam_native_exists(relative_name) &&
			   fun_filesystem_create_file(invalid_relative_root).code ==
				   ERROR_CODE_PATH_INVALID &&
			   fun_filesystem_create_file(invalid_empty_root).code ==
				   ERROR_CODE_PATH_INVALID &&
			   fun_filesystem_create_file(invalid_trailing_root).code ==
				   ERROR_CODE_PATH_INVALID &&
			   fun_filesystem_create_file(overcap).code ==
				   ERROR_CODE_PATH_INVALID &&
			   !test_archive_seam_native_exists(relative_name),
		   "create_file_invalid_roots_rejected");

	// The same invalid shapes must not truncate an existing relative canary.
	uint64_t relative_size = 0;
	int canary_ok = have_relative && test_archive_seam_native_write_file(
										 relative_name, "keep", 4);
	if (canary_ok) {
		canary_ok =
			fun_filesystem_create_file(invalid_relative_root).code ==
				ERROR_CODE_PATH_INVALID &&
			fun_filesystem_create_file(invalid_empty_root).code ==
				ERROR_CODE_PATH_INVALID &&
			fun_filesystem_create_file(invalid_trailing_root).code ==
				ERROR_CODE_PATH_INVALID &&
			fun_filesystem_create_file(overcap).code ==
				ERROR_CODE_PATH_INVALID &&
			test_archive_seam_native_file_size(relative_name, &relative_size) &&
			relative_size == 4;
	}
	if (have_relative)
		(void)test_archive_seam_native_delete_file(relative_name);
	expect(canary_ok && have_relative &&
			   !test_archive_seam_native_exists(relative_name),
		   "create_file_invalid_roots_no_truncate_relative");

	char canary[1024] = { 0 };
	if (test_archive_seam_fixture_available(TEST_ARCHIVE_FIXTURE_ABSOLUTE) &&
		test_archive_seam_fixture_path(TEST_ARCHIVE_FIXTURE_ABSOLUTE, "",
									   canary, sizeof(canary))) {
		char scratch[1024];
		const char *slots[64];
		Path canary_path;
		int parsed = archive_make_path(canary, scratch, sizeof(scratch), slots,
									   64, &canary_path);
		uint64_t size = 0;
		int ok = parsed &&
				 test_archive_seam_native_write_file(canary, "data", 4);
		if (ok) {
			size_t len = (size_t)fun_string_length(canary);
			size_t last_sep = 0;
			for (size_t i = 0; i < len; i++) {
				if (canary[i] == '\\')
					last_sep = i;
			}
			char invalid_root[1024];
			if (last_sep == 0 ||
				fun_error_is_error(fun_string_substring(canary, 0, last_sep + 1,
														invalid_root,
														sizeof(invalid_root))
									   .error)) {
				ok = 0;
			} else {
				const char *file_comp[1];
				file_comp[0] = canary_path.components[canary_path.count - 1];
				Path trailing_root = { file_comp, 1, true, 1, invalid_root };
				Path explicit_null_root = { null_component, 1, true, 1,
											canary };
				ok = fun_filesystem_create_file(trailing_root).code ==
						 ERROR_CODE_PATH_INVALID &&
					 fun_filesystem_create_file(explicit_null_root).code ==
						 ERROR_CODE_PATH_INVALID &&
					 test_archive_seam_native_file_size(canary, &size) &&
					 size == 4;
			}
		}
		(void)test_archive_seam_native_delete_file(canary);
		expect(ok && !test_archive_seam_native_exists(canary),
			   "create_file_invalid_root_no_truncate");
	} else {
		archive_skip("create_file_invalid_root_no_truncate");
	}

	char absent_target[1024] = { 0 };
	if (test_archive_seam_fixture_available(TEST_ARCHIVE_FIXTURE_ABSOLUTE) &&
		test_archive_seam_fixture_path(TEST_ARCHIVE_FIXTURE_ABSOLUTE, "",
									   absent_target, sizeof(absent_target))) {
		Path explicit_null_root = { null_component, 1, true, 1, absent_target };
		ErrorResult explicit_result =
			fun_filesystem_create_file(explicit_null_root);
		expect(explicit_result.code == ERROR_CODE_PATH_INVALID &&
				   !test_archive_seam_native_exists(absent_target),
			   "create_file_explicit_root_all_null");
		(void)test_archive_seam_native_delete_file(absent_target);
	} else {
		archive_skip("create_file_explicit_root_all_null");
	}

	if (test_archive_seam_hooks_supported()) {
		char unresolved[128];
		if (!archive_require_dir("fun_ar_unresolved_", unresolved,
								 sizeof(unresolved),
								 "create_file_unresolved_fixture"))
			return;
		const char *rootless_comps[] = { unresolved, "leaf" };
		Path rootless = { rootless_comps, 2, true, 2, NULL };
		test_archive_seam_set_current_root_failure(true);
		ErrorResult failed = fun_filesystem_create_file(rootless);
		test_archive_seam_reset_hooks();
		expect(failed.code == ERROR_CODE_PATH_INVALID &&
				   !test_archive_seam_native_exists(unresolved),
			   "create_file_unresolved_current_root");
	}
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	test_string_with_length();
	test_tar_iteration();
	test_tar_prefix();
	test_tar_pax();
	test_tar_errors();
	test_pax_malformed();
	test_extract_basic();
	test_extract_overwrite();
	test_extract_filter();
	test_extract_mapper();
	test_extract_map_error();
	test_empty_mapped_path();
	test_unsafe_paths();
	test_unsafe_filtered();
	test_hardlink_skipped();
	test_default_alternate();
	test_generic_reader();
	test_create_file();
	test_create_file_targets();
	test_create_file_rootless_cwd();
	test_create_file_invalid_shapes();

	fun_console_flush();
	return g_failures ? 1 : 0;
}