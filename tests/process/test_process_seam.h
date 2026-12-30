#ifndef TESTS_PROCESS_SEAM_H
#define TESTS_PROCESS_SEAM_H

#include <stddef.h>

#include "fundamental/async/async.h"
#include "fundamental/process/process.h"

/* Platform-specific shell commands for the process suite. */
AsyncResult test_process_spawn_exit_cmd(ProcessResult *proc, int code);
AsyncResult test_process_spawn_echo_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_stderr_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_sleep_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_many_lines_cmd(ProcessResult *proc);

/* Shared transcript buffer helper. */
int test_process_append_text(char *buffer, size_t capacity, const char *text);

/* Platform-specific argument quoting and capacity checks. */
int test_process_argv_child_path(char *out, size_t capacity);
int test_process_command_line_limit_applies(void);
int test_process_spawn_failure_handle_check(void);
int test_process_spawn_failed_branch_check(void);
int test_process_command_line_boundary_check(void);
int test_process_argv_executable_space_check(void);

/* Windows arch startup argv parsing checks (not applicable off Windows). */
int test_process_startup_argv_applies(void);
int test_process_startup_argv_check(void);

#endif /* TESTS_PROCESS_SEAM_H */
