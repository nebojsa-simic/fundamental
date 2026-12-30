#include "fundamental/compression/compression.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"

#include "../../src/compression/compression_internal.h"
#include "fixtures.h"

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

static int bytes_equal(const uint8_t *a, const uint8_t *b, size_t length)
{
	for (size_t i = 0; i < length; i++) {
		if (a[i] != b[i])
			return 0;
	}
	return 1;
}

static void check_ok(const char *name, FunCompressionFormat format,
					 const uint8_t *input, size_t input_length,
					 const uint8_t *expected, size_t expected_length)
{
	uint8_t output[8192];
	size_tResult result = fun_compression_decompress(
		format, input, input_length, output, sizeof(output));

	int ok = fun_error_is_ok(result.error) && result.value == expected_length;
	if (ok && expected_length > 0)
		ok = bytes_equal(output, expected, expected_length);

	expect(ok, name);
}

static void check_error(const char *name, FunCompressionFormat format,
						const uint8_t *input, size_t input_length,
						uint16_t expected_code)
{
	uint8_t output[8192];
	size_tResult result = fun_compression_decompress(
		format, input, input_length, output, sizeof(output));

	expect(fun_error_is_error(result.error) &&
			   result.error.code == expected_code && result.value == 0,
		   name);
}

static void test_checksums(void)
{
	const uint8_t check[] = "123456789";
	expect(fun_compression_crc32(check, 9) == 0xCBF43926u, "crc32_check_value");

	const uint8_t wiki[] = "Wikipedia";
	expect(fun_compression_adler32(wiki, 9) == 0x11E60398u,
		   "adler32_check_value");
}

static void test_raw(void)
{
	check_ok("raw_stored", FUN_COMPRESSION_RAW_DEFLATE, raw_stored,
			 raw_stored_len, payload_hello, payload_hello_len);
	check_ok("raw_fixed", FUN_COMPRESSION_RAW_DEFLATE, raw_fixed, raw_fixed_len,
			 payload_hello, payload_hello_len);
	check_ok("raw_dynamic", FUN_COMPRESSION_RAW_DEFLATE, raw_dynamic,
			 raw_dynamic_len, payload_long, payload_long_len);
	check_ok("raw_empty", FUN_COMPRESSION_RAW_DEFLATE, raw_empty, raw_empty_len,
			 payload_hello, 0);

	check_error("raw_btype3", FUN_COMPRESSION_RAW_DEFLATE, raw_btype3,
				raw_btype3_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("raw_stored_bad_len", FUN_COMPRESSION_RAW_DEFLATE,
				raw_stored_bad_len, raw_stored_bad_len_len,
				ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("raw_distance_far", FUN_COMPRESSION_RAW_DEFLATE,
				raw_distance_far, raw_distance_far_len,
				ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("raw_truncated", FUN_COMPRESSION_RAW_DEFLATE, raw_dynamic,
				raw_dynamic_len / 2, ERROR_CODE_COMPRESSION_TRUNCATED);
}

static void test_zlib(void)
{
	check_ok("zlib_valid", FUN_COMPRESSION_ZLIB, zlib_valid, zlib_valid_len,
			 payload_long, payload_long_len);
	check_error("zlib_bad_header", FUN_COMPRESSION_ZLIB, zlib_bad_header,
				zlib_bad_header_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("zlib_fdict", FUN_COMPRESSION_ZLIB, zlib_fdict, zlib_fdict_len,
				ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("zlib_bad_method", FUN_COMPRESSION_ZLIB, zlib_bad_method,
				zlib_bad_method_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("zlib_bad_cinfo", FUN_COMPRESSION_ZLIB, zlib_bad_cinfo,
				zlib_bad_cinfo_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("zlib_bad_adler", FUN_COMPRESSION_ZLIB, zlib_bad_adler,
				zlib_bad_adler_len, ERROR_CODE_COMPRESSION_CHECKSUM_MISMATCH);
	check_error("zlib_truncated", FUN_COMPRESSION_ZLIB, zlib_valid,
				zlib_valid_len / 2, ERROR_CODE_COMPRESSION_TRUNCATED);
}

static void test_gzip(void)
{
	check_ok("gzip_valid", FUN_COMPRESSION_GZIP, gzip_valid, gzip_valid_len,
			 payload_long, payload_long_len);
	check_ok("gzip_optional_fields", FUN_COMPRESSION_GZIP, gzip_optional,
			 gzip_optional_len, payload_hello, payload_hello_len);
	check_ok("gzip_fhcrc", FUN_COMPRESSION_GZIP, gzip_fhcrc, gzip_fhcrc_len,
			 payload_hello, payload_hello_len);
	check_ok("gzip_empty", FUN_COMPRESSION_GZIP, gzip_empty, gzip_empty_len,
			 payload_hello, 0);

	check_error("gzip_fhcrc_bad", FUN_COMPRESSION_GZIP, gzip_fhcrc_bad,
				gzip_fhcrc_bad_len, ERROR_CODE_COMPRESSION_CHECKSUM_MISMATCH);
	check_error("gzip_bad_crc", FUN_COMPRESSION_GZIP, gzip_bad_crc,
				gzip_bad_crc_len, ERROR_CODE_COMPRESSION_CHECKSUM_MISMATCH);
	check_error("gzip_bad_size", FUN_COMPRESSION_GZIP, gzip_bad_size,
				gzip_bad_size_len, ERROR_CODE_COMPRESSION_SIZE_MISMATCH);
	check_error("gzip_bad_magic", FUN_COMPRESSION_GZIP, gzip_bad_magic,
				gzip_bad_magic_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("gzip_bad_method", FUN_COMPRESSION_GZIP, gzip_bad_method,
				gzip_bad_method_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("gzip_trailing", FUN_COMPRESSION_GZIP, gzip_trailing,
				gzip_trailing_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("gzip_reserved_bits", FUN_COMPRESSION_GZIP, gzip_reserved,
				gzip_reserved_len, ERROR_CODE_COMPRESSION_INVALID_DATA);
	check_error("gzip_truncated", FUN_COMPRESSION_GZIP, gzip_valid,
				gzip_valid_len - 1, ERROR_CODE_COMPRESSION_TRUNCATED);
	check_error("gzip_truncated_before_checksum", FUN_COMPRESSION_GZIP,
				gzip_bad_crc, gzip_bad_crc_len - 2,
				ERROR_CODE_COMPRESSION_TRUNCATED);
}

static void test_output_buffer(void)
{
	uint8_t output[4];
	size_tResult result = fun_compression_decompress(FUN_COMPRESSION_GZIP,
													 gzip_valid, gzip_valid_len,
													 output, sizeof(output));

	expect(fun_error_is_error(result.error) &&
			   result.error.code == ERROR_CODE_BUFFER_TOO_SMALL &&
			   result.value == 0,
		   "buffer_too_small");

	uint8_t full[8192];
	size_tResult full_result = fun_compression_decompress(
		FUN_COMPRESSION_GZIP, gzip_valid, gzip_valid_len, full, sizeof(full));
	expect(fun_error_is_ok(full_result.error) &&
			   full_result.value == payload_long_len,
		   "written_length");

	size_tResult raw_result =
		fun_compression_decompress(FUN_COMPRESSION_RAW_DEFLATE, raw_dynamic,
								   raw_dynamic_len, output, sizeof(output));
	expect(fun_error_is_error(raw_result.error) &&
			   raw_result.error.code == ERROR_CODE_BUFFER_TOO_SMALL,
		   "raw_buffer_too_small");
}

static void test_size_hint(void)
{
	size_tResult hint = fun_compression_uncompressed_size(
		FUN_COMPRESSION_GZIP, gzip_valid, gzip_valid_len);
	expect(fun_error_is_ok(hint.error) && hint.value == payload_long_len,
		   "gzip_size_hint");

	size_tResult short_hint =
		fun_compression_uncompressed_size(FUN_COMPRESSION_GZIP, gzip_valid, 5);
	expect(fun_error_is_error(short_hint.error) &&
			   short_hint.error.code == ERROR_CODE_COMPRESSION_TRUNCATED,
		   "gzip_size_hint_short");

	size_tResult bad_magic_hint = fun_compression_uncompressed_size(
		FUN_COMPRESSION_GZIP, gzip_bad_magic, gzip_bad_magic_len);
	expect(fun_error_is_error(bad_magic_hint.error) &&
			   bad_magic_hint.error.code == ERROR_CODE_COMPRESSION_INVALID_DATA,
		   "gzip_size_hint_bad_magic");

	size_tResult raw_hint = fun_compression_uncompressed_size(
		FUN_COMPRESSION_RAW_DEFLATE, raw_dynamic, raw_dynamic_len);
	expect(fun_error_is_error(raw_hint.error) &&
			   raw_hint.error.code == ERROR_CODE_COMPRESSION_UNSUPPORTED,
		   "raw_size_hint_unsupported");

	size_tResult zlib_hint = fun_compression_uncompressed_size(
		FUN_COMPRESSION_ZLIB, zlib_valid, zlib_valid_len);
	expect(fun_error_is_error(zlib_hint.error) &&
			   zlib_hint.error.code == ERROR_CODE_COMPRESSION_UNSUPPORTED,
		   "zlib_size_hint_unsupported");
}

static void test_dispatch(void)
{
	uint8_t output[8192];
	size_tResult result = fun_compression_decompress((FunCompressionFormat)99,
													 gzip_valid, gzip_valid_len,
													 output, sizeof(output));
	expect(fun_error_is_error(result.error) &&
			   result.error.code == ERROR_CODE_COMPRESSION_UNSUPPORTED,
		   "unsupported_format");

	size_tResult null_result = fun_compression_decompress(
		FUN_COMPRESSION_GZIP, NULL, 0, output, sizeof(output));
	expect(fun_error_is_error(null_result.error) &&
			   null_result.error.code == ERROR_CODE_NULL_POINTER,
		   "null_input");
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	test_checksums();
	test_raw();
	test_zlib();
	test_gzip();
	test_output_buffer();
	test_size_hint();
	test_dispatch();

	fun_console_flush();
	return g_failures ? 1 : 0;
}