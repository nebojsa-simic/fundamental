/* Process test seam - Linux AMD64. */
#include "test_process_seam.h"

#include "fundamental/string/string.h"

AsyncResult test_process_spawn_exit_cmd(ProcessResult *proc, int code)
{
	char number[16];
	char command[32];
	fun_string_from_int((int64_t)code, 10, number, sizeof(number));
	fun_string_join("exit ", number, command, sizeof(command));
	const char *arguments[] = { "/bin/sh", "-c", command, NULL };
	return fun_process_spawn("/bin/sh", arguments, NULL, proc);
}

AsyncResult test_process_spawn_echo_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "/bin/sh", "-c", "echo Hello", NULL };
	return fun_process_spawn("/bin/sh", arguments, NULL, proc);
}

AsyncResult test_process_spawn_stderr_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "/bin/sh", "-c", "ls nonexistent_file", NULL };
	return fun_process_spawn("/bin/sh", arguments, NULL, proc);
}

AsyncResult test_process_spawn_sleep_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "/bin/sh", "-c", "sleep 60", NULL };
	return fun_process_spawn("/bin/sh", arguments, NULL, proc);
}

AsyncResult test_process_spawn_many_lines_cmd(ProcessResult *proc)
{
	const char *arguments[] = { "/bin/sh", "-c",
								"for i in $(seq 1 100); do echo Line $i; done",
								NULL };
	return fun_process_spawn("/bin/sh", arguments, NULL, proc);
}
