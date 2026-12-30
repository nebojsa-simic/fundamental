#include "fundamental/console/console.h"
#include "fundamental/string/string.h"

int cli_main(int argc, const char **argv)
{
	int argument_count = argc > 0 ? argc - 1 : 0;
	char count[16];
	fun_string_from_int((int64_t)argument_count, 10, count, sizeof(count));

	fun_console_write("argc=");
	fun_console_write_line(count);

	for (int i = 1; i < argc; i++) {
		fun_console_write("arg=");
		fun_console_write_line(argv[i]);
	}

	fun_console_flush();
	return 0;
}
