#include "fundamental/console/console.h"
#include "test_page_size_seam.h"
#include <stdint.h>

#define GREEN_CHECK "\033[0;32m\342\234\223\033[0m"

static int g_failures = 0;

void print_test_result(const char *test_name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(test_name);
		return;
	}
	fun_console_write("FAIL: ");
	fun_console_write_line(test_name);
	g_failures++;
}

void test_get_page_size_returns_positive(void)
{
	uint64_t page_size = test_page_size_get();
	int passed = page_size > 0 && page_size % 2 == 0;
	print_test_result("get_page_size_returns_positive", passed);
}

void test_get_page_size_matches_sysconf(void)
{
	uint64_t cached = test_page_size_get();
	uint64_t sysconf_size = test_page_size_sysconf();

	int passed = sysconf_size > 0 && cached == sysconf_size;
	print_test_result("get_page_size_matches_sysconf", passed);
}

void test_get_page_size_cached(void)
{
	uint64_t first = test_page_size_get();
	uint64_t second = test_page_size_get();

	int passed = first == second && first > 0;
	print_test_result("get_page_size_cached", passed);
}

void test_get_page_size_power_of_two(void)
{
	uint64_t page_size = test_page_size_get();

	int passed = page_size > 0 && (page_size & (page_size - 1)) == 0;
	print_test_result("get_page_size_power_of_two", passed);
}

void test_get_page_size_reasonable(void)
{
	uint64_t page_size = test_page_size_get();

	int passed = page_size >= 4096 && page_size <= 65536;
	print_test_result("get_page_size_reasonable", passed);
}

void test_page_size_alignment(void)
{
	uint64_t page_size = test_page_size_get();
	uint64_t offsets[] = { 0, 100, 4095, 4096, 5000, 10000 };
	size_t num_offsets = sizeof(offsets) / sizeof(offsets[0]);
	int passed = page_size > 0;

	for (size_t i = 0; i < num_offsets && passed; i++) {
		uint64_t offset = offsets[i];
		uint64_t aligned = offset & ~(page_size - 1);

		if (aligned > offset || (aligned % page_size) != 0 ||
			aligned + page_size <= offset)
			passed = 0;
	}
	print_test_result("page_size_alignment", passed);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	fun_console_write_line("Running file page size tests:");

	test_get_page_size_returns_positive();
	test_get_page_size_matches_sysconf();
	test_get_page_size_cached();
	test_get_page_size_power_of_two();
	test_get_page_size_reasonable();
	test_page_size_alignment();

	if (g_failures == 0)
		fun_console_write_line("All file page size tests passed!");
	else
		fun_console_write_line("Some file page size tests failed!");
	fun_console_flush();
	return g_failures ? 1 : 0;
}
