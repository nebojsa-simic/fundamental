#include "fundamental/archive/archive.h"
#include "fundamental/console/console.h"
#include "fundamental/filesystem/filesystem.h"
#include "fundamental/filesystem/path.h"
#include "fundamental/string/string.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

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
	memcpy(buffer->data + buffer->length, data, length);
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
	uint8_t header[512];
	memset(header, 0, sizeof(header));

	size_t name_length = strlen(name);
	if (name_length > 100)
		name_length = 100;
	memcpy(header, name, name_length);

	write_octal(header + 100, 8, 0644);
	write_octal(header + 108, 8, 0);
	write_octal(header + 116, 8, 0);
	write_octal(header + 124, 12, (uint64_t)declared_size);
	write_octal(header + 136, 12, 0);
	memset(header + 148, ' ', 8);
	header[156] = type;
	memcpy(header + 257, "ustar", 5);
	header[262] = 0;
	header[263] = '0';
	header[264] = '0';

	if (prefix != NULL) {
		size_t prefix_length = strlen(prefix);
		if (prefix_length > 155)
			prefix_length = 155;
		memcpy(header + 345, prefix, prefix_length);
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
	uint8_t zeros[1024];
	memset(zeros, 0, sizeof(zeros));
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
	size_t content = strlen(key) + 1 + strlen(value) + 1;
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
	memcpy(output + cursor, key, strlen(key));
	cursor += strlen(key);
	output[cursor++] = '=';
	memcpy(output + cursor, value, strlen(value));
	cursor += strlen(value);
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
	memset(header + 148, ' ', 8);
	write_octal(header + 148, 8, header_sum(header));
}

static void remove_tree(const char *path)
{
	char pattern[MAX_PATH];
	snprintf(pattern, sizeof(pattern), "%s\\*", path);

	WIN32_FIND_DATAA found;
	HANDLE handle = FindFirstFileA(pattern, &found);
	if (handle != INVALID_HANDLE_VALUE) {
		do {
			if (strcmp(found.cFileName, ".") == 0 ||
				strcmp(found.cFileName, "..") == 0)
				continue;
			char child[MAX_PATH];
			snprintf(child, sizeof(child), "%s\\%s", path, found.cFileName);
			if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				remove_tree(child);
			else
				DeleteFileA(child);
		} while (FindNextFileA(handle, &found));
		FindClose(handle);
	}
	RemoveDirectoryA(path);
}

static int read_all(const char *path, char *output, size_t capacity,
					size_t *length)
{
	FILE *file = fopen(path, "rb");
	if (file == NULL)
		return 0;
	size_t read = fread(output, 1, capacity, file);
	fclose(file);
	if (length != NULL)
		*length = read;
	return 1;
}

static int file_exists(const char *path)
{
	DWORD attributes = GetFileAttributesA(path);
	return attributes != INVALID_FILE_ATTRIBUTES;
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
	expect(next.value && entry.type == FUN_ARCHIVE_ENTRY_FILE &&
			   entry.name.length == 9 &&
			   memcmp(entry.name.data, "hello.txt", 9) == 0 &&
			   entry.size == 2 && memcmp(entry.data, "hi", 2) == 0,
		   "tar_file_entry");

	next = fun_archive_tar_next(&reader, &entry);
	expect(next.value && entry.type == FUN_ARCHIVE_ENTRY_DIRECTORY &&
			   entry.name.length == 4 &&
			   memcmp(entry.name.data, "dir/", 4) == 0,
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
			   memcmp(entry.name.data, "some/prefix/file.txt", 20) == 0,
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
			   memcmp(entry.name.data, "short.txt", 9) == 0,
		   "pax_header_name");
	expect(entry.alternate_name.data != NULL &&
			   entry.alternate_name.length == 22 &&
			   memcmp(entry.alternate_name.data, "deep/dir/long-name.txt",
					  22) == 0,
		   "pax_alternate_name");
	expect(entry.size == 5 && memcmp(entry.data, "world", 5) == 0,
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
	memcpy(octal_header + 124, bad_size, 10);
	fix_checksum(octal_header);
	fun_archive_tar_init(&reader, octal.data, octal.length);
	next = fun_archive_tar_next(&reader, &entry);
	expect(fun_error_is_error(next.error) &&
			   next.error.code == ERROR_CODE_ARCHIVE_TAR_INVALID,
		   "tar_invalid_octal");

	TarBuffer magic = { 0 };
	add_file(&magic, "a.txt", NULL, "data", 4);
	memcpy(magic.data + 257, "xxxxx", 5);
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
	uint8_t tail[10];
	memset(tail, 1, sizeof(tail));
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

static void test_extract_basic(void)
{
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	char content[64];
	size_t length = 0;

	expect(fun_error_is_ok(error), "extract_basic_ok");
	expect(stats.files == 3 && stats.directories == 1 &&
			   stats.entries_skipped == 1 && stats.bytes_written == 16,
		   "extract_stats");
	expect(read_all("_tmp\\out\\a.txt", content, sizeof(content), &length) &&
			   length == 5 && memcmp(content, "hello", 5) == 0,
		   "extract_file_content");
	expect(read_all("_tmp\\out\\sub\\b.txt", content, sizeof(content),
					&length) &&
			   length == 11 && memcmp(content, "hello world", 11) == 0,
		   "extract_nested_file");
	expect(read_all("_tmp\\out\\empty.txt", content, sizeof(content),
					&length) &&
			   length == 0,
		   "extract_empty_file");
	expect(!file_exists("_tmp\\out\\link"), "extract_skip_symlink");
}

static void test_extract_overwrite(void)
{
	remove_tree("_tmp");
	int prepared = CreateDirectoryA("_tmp", NULL) != 0 &&
				   CreateDirectoryA("_tmp\\out", NULL) != 0;
	int wrote = 0;
	if (prepared) {
		FILE *file = fopen("_tmp\\out\\a.txt", "wb");
		if (file != NULL) {
			fputs("this is much longer than hello", file);
			fclose(file);
			wrote = 1;
		}
	}
	expect(prepared && wrote, "extract_overwrite_setup");

	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);
	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);

	char content[64];
	size_t length = 0;
	expect(fun_error_is_ok(error), "extract_overwrite_ok");
	expect(read_all("_tmp\\out\\a.txt", content, sizeof(content), &length) &&
			   length == 5 && memcmp(content, "hello", 5) == 0,
		   "extract_overwrite_truncates");
}

static bool filter_sub(StringWithLength path, void *context)
{
	(void)context;
	const char *prefix = "out/sub";
	size_t prefix_length = strlen(prefix);
	if (path.length < prefix_length)
		return false;
	return memcmp(path.data, prefix, prefix_length) == 0;
}

static void test_extract_filter(void)
{
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = "_tmp",
										 .filter = filter_sub };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	expect(fun_error_is_ok(error), "extract_filter_ok");
	expect(stats.files == 1 && stats.directories == 0 &&
			   stats.entries_skipped == 4 && stats.bytes_written == 11,
		   "extract_filter_stats");
	expect(!file_exists("_tmp\\out\\a.txt"), "extract_filter_excludes");
	expect(file_exists("_tmp\\out\\sub\\b.txt"), "extract_filter_includes");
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
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	build_extract_fixture(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);

	FunArchiveExtractOptions options = { .target_directory = "_tmp",
										 .map_path = map_strip };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	expect(fun_error_is_ok(error), "extract_mapper_ok");
	expect(stats.files == 3 && stats.directories == 0 &&
			   stats.entries_skipped == 2 && stats.bytes_written == 16,
		   "extract_mapper_stats");
	expect(file_exists("_tmp\\a.txt"), "extract_mapper_file");
	expect(file_exists("_tmp\\sub\\b.txt"), "extract_mapper_nested");
	expect(file_exists("_tmp\\empty.txt"), "extract_mapper_empty");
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
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_file(&buffer, "a.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp",
										 .map_path = fail_map };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);
	expect(fun_error_is_error(error) &&
			   error.code == ERROR_CODE_BUFFER_TOO_SMALL,
		   "extract_map_error");
}

static void test_empty_mapped_path(void)
{
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_file(&buffer, "a.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp",
										 .map_path = map_strip };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.files == 0 &&
			   stats.entries_skipped == 1,
		   "extract_empty_mapped_path");
}

static void check_unsafe(const char *name, const char *path, const char *data,
						 size_t size)
{
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_file(&buffer, path, NULL, data, size);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);
	expect(fun_error_is_error(error) &&
			   error.code == ERROR_CODE_ARCHIVE_PATH_UNSAFE,
		   name);
}

static void test_unsafe_paths(void)
{
	check_unsafe("unsafe_parent", "../evil.txt", "x", 1);
	check_unsafe("unsafe_backslash", "foo\\..\\bar.txt", "x", 1);
	check_unsafe("unsafe_absolute", "/abs.txt", "x", 1);
	check_unsafe("unsafe_rooted", "\\rooted.txt", "x", 1);
	check_unsafe("unsafe_drive", "C:\\evil.txt", "x", 1);
	check_unsafe("unsafe_unc", "\\\\server\\share\\evil.txt", "x", 1);

	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_symlink(&buffer, "../evil-link");
	add_end(&buffer);
	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.entries_skipped == 1,
		   "unsafe_symlink_skipped");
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
	remove_tree("_tmp");
	static const FunArchiveReaderVTable vtable = { .next = fake_next };
	FakeReaderState state = { 0 };
	FunArchiveReader reader = { .vtable = &vtable, .state = &state };

	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&reader, &options, &stats);

	char content[8];
	size_t length = 0;
	expect(fun_error_is_ok(error), "generic_reader_ok");
	expect(stats.files == 2 && stats.bytes_written == 3,
		   "generic_reader_stats");
	expect(read_all("_tmp\\a.txt", content, sizeof(content), &length) &&
			   length == 1 && content[0] == 'x',
		   "generic_reader_first");
	expect(read_all("_tmp\\b.txt", content, sizeof(content), &length) &&
			   length == 2 && memcmp(content, "yy", 2) == 0,
		   "generic_reader_second");
}

static void test_create_file(void)
{
	remove_tree("_tmp_cf");
	CreateDirectoryA("_tmp_cf", NULL);

	char buffer[64];
	const char *components[FUN_PATH_MAX_COMPONENTS];
	Path path = { .components = components,
				  .count = 0,
				  .is_absolute = false,
				  .capacity = FUN_PATH_MAX_COMPONENTS };

	ErrorResult converted =
		fun_path_from_cstr("_tmp_cf\\file.txt", buffer, sizeof(buffer), &path);
	expect(fun_error_is_ok(converted), "create_file_path");

	FILE *file = fopen("_tmp_cf\\file.txt", "wb");
	fputs("content", file);
	fclose(file);

	ErrorResult created = fun_filesystem_create_file(path);
	char content[16];
	size_t length = 0;
	expect(fun_error_is_ok(created), "create_file_truncates");
	expect(read_all("_tmp_cf\\file.txt", content, sizeof(content), &length) &&
			   length == 0,
		   "create_file_empty");

	Path missing = { .components = components,
					 .count = 0,
					 .is_absolute = false,
					 .capacity = FUN_PATH_MAX_COMPONENTS };
	ErrorResult missing_converted = fun_path_from_cstr(
		"_tmp_cf_missing\\file.txt", buffer, sizeof(buffer), &missing);
	ErrorResult missing_result = fun_filesystem_create_file(missing);
	expect(fun_error_is_ok(missing_converted) &&
			   fun_error_is_error(missing_result),
		   "create_file_missing_parent");

	remove_tree("_tmp_cf");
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
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_hardlink(&buffer, "link.txt");
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);

	expect(fun_error_is_ok(error) && stats.files == 0 &&
			   stats.entries_skipped == 1 && !file_exists("_tmp\\link.txt"),
		   "hardlink_skipped");
}

static void test_default_alternate(void)
{
	remove_tree("_tmp");
	uint8_t record[128];
	size_t record_length = pax_record(record, "path", "pax/name.txt");

	TarBuffer buffer = { 0 };
	add_pax(&buffer, 'x', "PaxHeaders/x", record, record_length);
	add_file(&buffer, "short.txt", NULL, "data", 4);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp" };
	ErrorResult error = fun_archive_extract(&generic, &options, NULL);

	expect(fun_error_is_ok(error), "default_alternate_ok");
	expect(file_exists("_tmp\\pax\\name.txt"), "default_alternate_used");
	expect(!file_exists("_tmp\\short.txt"), "default_alternate_header_ignored");
}

static bool reject_all(StringWithLength path, void *context)
{
	(void)path;
	(void)context;
	return false;
}

static void test_unsafe_filtered(void)
{
	remove_tree("_tmp");
	TarBuffer buffer = { 0 };
	add_file(&buffer, "../evil.txt", NULL, "x", 1);
	add_end(&buffer);

	FunArchiveTarReader reader;
	fun_archive_tar_init(&reader, buffer.data, buffer.length);
	FunArchiveReader generic = fun_archive_tar_reader(&reader);
	FunArchiveExtractOptions options = { .target_directory = "_tmp",
										 .filter = reject_all };
	FunArchiveStats stats;
	ErrorResult error = fun_archive_extract(&generic, &options, &stats);
	expect(fun_error_is_ok(error) && stats.entries_skipped == 1,
		   "unsafe_filtered_skipped");
}

int main(void)
{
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

	remove_tree("_tmp");
	remove_tree("_tmp_cf");
	remove_tree("_tmp_cf_missing");

	fun_console_flush();
	return g_failures ? 1 : 0;
}