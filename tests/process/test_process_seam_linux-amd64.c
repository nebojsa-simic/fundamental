/* Process test seam - Linux AMD64. */
/* readlink() is POSIX; the suite build script passes no feature macro. */
#define _POSIX_C_SOURCE 200809L

#include "test_process_seam.h"

#include "fundamental/string/string.h"

#include <unistd.h>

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

int test_process_argv_child_path(char *out, size_t capacity)
{
	if (out == NULL || capacity == 0)
		return 0;

	ssize_t length = readlink("/proc/self/exe", out, capacity - 1);
	if (length > 0) {
		out[length] = '\0';
		StringPosition last_separator = -1;
		StringPosition at = fun_string_index_of(out, "/", 0);
		while (at >= 0) {
			last_separator = at;
			at = fun_string_index_of(out, "/", at + 1);
		}
		if (last_separator >= 0) {
			size_t offset = (size_t)last_separator + 1;
			if (fun_error_is_ok(fun_string_copy("argv_child", out + offset,
												capacity - offset)
									.error))
				return 1;
			return 0;
		}
	}

	return fun_error_is_ok(
			   fun_string_copy("./argv_child", out, capacity).error) ?
			   1 :
			   0;
}

int test_process_command_line_limit_applies(void)
{
	return 0;
}

int test_process_spawn_failure_handle_check(void)
{
	return 1;
}

int test_process_spawn_failed_branch_check(void)
{
	return 1;
}

int test_process_command_line_boundary_check(void)
{
	return 1;
}

int test_process_argv_executable_space_check(void)
{
	return 1;
}

int test_process_startup_argv_applies(void)
{
	return 0;
}

int test_process_startup_argv_check(void)
{
	return 1;
}
