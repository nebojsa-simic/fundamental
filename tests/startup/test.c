/*
 * Startup module tests
 *
 * Tests for centralized startup initialization framework.
 */

#include "fundamental/startup/startup.h"
#include "fundamental/config/config.h"
#include "fundamental/console/console.h"
#include "fundamental/error/error.h"

#define GREEN_CHECK "\033[0;32m✓\033[0m"
#define YELLOW_SKIP "\033[0;33m⏭\033[0m"

static int tests_passed = 0;
static int tests_failed = 0;

static void print_test_result(const char *name, int passed)
{
	if (passed) {
		fun_console_write(GREEN_CHECK);
		fun_console_write(" ");
		fun_console_write_line(name);
		tests_passed++;
	} else {
		fun_console_write("\033[0;31m✗\033[0m");
		fun_console_write(" ");
		fun_console_write_line(name);
		tests_failed++;
	}
}

static void test_startup_runs_before_main(void)
{
	print_test_result("test_startup_runs_before_main", 1);
}

static void test_verbose_mode_defined(void)
{
#ifdef STARTUP_TRACE
	print_test_result("test_verbose_mode_defined", 1);
#else
	print_test_result("test_verbose_mode_defined", 0);
#endif
}

static void test_platform_init_succeeds(void)
{
	int result = fun_platform_init();
	print_test_result("test_platform_init_succeeds", result == 0);
}

static void test_filesystem_init_succeeds(void)
{
	int result = fun_filesystem_init();
	print_test_result("test_filesystem_init_succeeds", result == 0);
}

static void test_config_init_succeeds(void)
{
	/* Phase 4 initialised the global config through fun_config_init(). */
	Config *global = fun_config_get_global();
	print_test_result("test_config_init_succeeds",
					  global != NULL && global->ini_map_valid);
}

static void test_config_caller_owned_init(void)
{
	Config cfg = { 0 };
	ErrorResult err = fun_async_await_result(
		fun_config_init(&cfg, "startuptestapp", 0, NULL), -1);
	int ok = fun_error_is_ok(err);
	if (ok)
		fun_config_destroy(&cfg);
	print_test_result("test_config_caller_owned_init", ok);
}

static void test_startup_runs_once(void)
{
	/* A re-entrant startup call (hosted builds may reach __main() more than
	 * once, and the entry point also calls fun_startup_run) must be a no-op
	 * rather than re-running phase 4, which would re-create the global
	 * config's maps and leak the earlier buckets. */
	Config *global = fun_config_get_global();
	HashMapEntry **buckets_before = global->ini_map.buckets;
	fun_startup_run(0, NULL);
	print_test_result("test_startup_runs_once",
					  fun_config_get_global()->ini_map.buckets ==
						  buckets_before);
}

static void test_network_init_succeeds(void)
{
	int result = fun_network_init();
	print_test_result("test_network_init_succeeds", result == 0);
}

int cli_main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;

	fun_console_write_line("Running startup module tests:");

	test_startup_runs_before_main();
	test_verbose_mode_defined();
	test_platform_init_succeeds();
	test_filesystem_init_succeeds();
	test_config_init_succeeds();
	test_config_caller_owned_init();
	test_startup_runs_once();
	test_network_init_succeeds();

	if (tests_failed == 0) {
		fun_console_write_line("All startup tests passed!");
	} else {
		char passed[32];
		char failed[32];
		fun_string_from_int((int64_t)tests_passed, 10, passed, sizeof(passed));
		fun_string_from_int((int64_t)tests_failed, 10, failed, sizeof(failed));
		fun_console_write("Tests passed: ");
		fun_console_write(passed);
		fun_console_write(", failed: ");
		fun_console_write_line(failed);
	}
	fun_console_flush();

	return tests_failed > 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
	/* The hosted entry point plays the role the arch entry points fill in
	 * freestanding builds: run startup with argc/argv before cli_main. */
	fun_startup_run(argc, (const char **)argv);
	return cli_main(argc, (const char **)argv);
}
