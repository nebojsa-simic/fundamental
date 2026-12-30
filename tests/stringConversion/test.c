#include "fundamental/console/console.h"
#include "fundamental/error/error.h"
#include "fundamental/string/string.h"
#include "fundamental/memory/memory.h"

#define GREEN_CHECK "\033[0;32m\u2713\033[0m"

#define MAX_TEST_STRING_LENGTH 32

char result[MAX_TEST_STRING_LENGTH];
static int g_failures = 0;
static const uint8_t kUntouchedHex[8] = { 0xAA, 0xAA, 0xAA, 0xAA,
										  0xAA, 0xAA, 0xAA, 0xAA };

static void record_failure(const char *message)
{
	g_failures++;
	fun_console_write_line(message);
}

void print_test_result(const char *test_name)
{
	fun_console_write(GREEN_CHECK);
	fun_console_write(" ");
	fun_console_write_line(test_name);
}

void test_fun_string_from_int()
{
	if (fun_string_from_int(12345, 10, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "12345") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_int(-987654321, 10, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "-987654321") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_int(0, 10, result, sizeof(result)).error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_int(255, 16, result, sizeof(result)).error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "ff") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_int(1234567890123456789LL, 10, result, sizeof(result))
			.error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "1234567890123456789") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	print_test_result("fun_string_from_int");
}

void test_fun_string_from_double()
{
	if (fun_string_from_double(123.456, 0, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "123") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(123.456, 3, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "123.456") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(-78.9, 1, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "-78.9") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(0.0, 2, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0.00") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(1234567890.123456, 6, result, sizeof(result))
			.error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "1234567890.123456") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(0.000001, 6, result, sizeof(result)).error.code !=
		0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0.000001") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	if (fun_string_from_double(1.23456789, 2, result, sizeof(result))
			.error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "1.23") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	print_test_result("fun_string_from_double");
}

void test_fun_string_from_pointer()
{
	if (fun_string_from_pointer(NULL, result, sizeof(result)).error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0x0000000000000000") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	void *ptr = (void *)0x12345678;
	if (fun_string_from_pointer(ptr, result, sizeof(result)).error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0x0000000012345678") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	ptr = (void *)0xffffffffffffffff;
	if (fun_string_from_pointer(ptr, result, sizeof(result)).error.code != 0) {
		record_failure("FAIL: check");
		return;
	}
	if (!(fun_string_compare(result, "0xffffffffffffffff") == 0)) {
		record_failure("FAIL: check");
		return;
	}

	print_test_result("fun_string_from_pointer");
}

void test_fun_string_from_hex()
{
	bool failed = false;
	uint8_t buffer[8];
	uint8_t expected[5] = { 0x48, 0x65, 0x6c, 0x6c, 0x6f };
	size_tResult result;

	/* valid mixed-case decode */
	result = fun_string_from_hex("48656c6C6f", buffer, sizeof(buffer));
	if (fun_error_is_error(result.error) || result.value != 5 ||
		fun_memory_compare(buffer, expected, 5).value != 0) {
		record_failure("FAIL: fun_string_from_hex decode");
		failed = true;
	}

	/* empty input succeeds without touching the buffer */
	fun_memory_copy((Memory)kUntouchedHex, (Memory)buffer, sizeof(buffer));
	result = fun_string_from_hex("", buffer, sizeof(buffer));
	if (fun_error_is_error(result.error) || result.value != 0 ||
		fun_memory_compare((Memory)buffer, (Memory)kUntouchedHex,
						   sizeof(buffer))
				.value != 0) {
		record_failure("FAIL: fun_string_from_hex empty");
		failed = true;
	}

	/* validation failures leave the buffer untouched */
	const char *invalid[] = { "abc", "gg", "48 65", "48:65", "0x12", "00ffzz" };
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		fun_memory_copy((Memory)kUntouchedHex, (Memory)buffer, sizeof(buffer));
		result = fun_string_from_hex(invalid[i], buffer, sizeof(buffer));
		if (result.error.code != ERROR_CODE_INVALID_ARGUMENT ||
			result.value != 0 ||
			fun_memory_compare((Memory)buffer, (Memory)kUntouchedHex,
							   sizeof(buffer))
					.value != 0) {
			record_failure("FAIL: fun_string_from_hex invalid");
			failed = true;
		}
	}

	/* insufficient buffer leaves the buffer untouched */
	fun_memory_copy((Memory)kUntouchedHex, (Memory)buffer, sizeof(buffer));
	result = fun_string_from_hex("00112233", buffer, 3);
	if (result.error.code != ERROR_CODE_BUFFER_TOO_SMALL || result.value != 0 ||
		fun_memory_compare((Memory)buffer, (Memory)kUntouchedHex,
						   sizeof(buffer))
				.value != 0) {
		record_failure("FAIL: fun_string_from_hex buffer too small");
		failed = true;
	}

	/* NULL input or output */
	result = fun_string_from_hex(NULL, buffer, sizeof(buffer));
	if (result.error.code != ERROR_CODE_INVALID_ARGUMENT || result.value != 0) {
		record_failure("FAIL: fun_string_from_hex null input");
		failed = true;
	}
	result = fun_string_from_hex("00", NULL, 0);
	if (result.error.code != ERROR_CODE_INVALID_ARGUMENT || result.value != 0) {
		record_failure("FAIL: fun_string_from_hex null output");
		failed = true;
	}

	if (!failed)
		print_test_result("fun_string_from_hex");
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running stringConversion module tests:");
	test_fun_string_from_int();
	test_fun_string_from_double();
	test_fun_string_from_pointer();
	test_fun_string_from_hex();
	if (g_failures == 0) {
		fun_console_write_line("All tests passed!");
		return 0;
	}
	fun_console_write_line("Some tests failed!");
	return 1;
}
