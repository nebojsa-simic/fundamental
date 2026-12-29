/* Process test seam - Windows AMD64. */
#include "test_process_seam.h"

#include "fundamental/string/string.h"

AsyncResult test_process_spawn_exit_cmd(ProcessResult *proc, int code)
{
	char number[16];
	fun_string_from_int((int64_t)code, 10, number, sizeof(number));
	const char *arguments[] = { "cmd.exe", "/c", "exit", number, NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_echo_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "echo", "Hello", NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_stderr_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "dir", "nonexistent_file",
								NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_sleep_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c", "timeout", "60", NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}

AsyncResult test_process_spawn_many_lines_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "cmd.exe", "/c",
								"for /L %i in (1,1,100) do @echo Line %i",
								NULL };
	return fun_process_spawn("cmd.exe", arguments, NULL, proc);
}
