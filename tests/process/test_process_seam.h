#ifndef TESTS_PROCESS_SEAM_H
#define TESTS_PROCESS_SEAM_H

#include "fundamental/async/async.h"
#include "fundamental/process/process.h"

/* Platform-specific shell commands for the process suite. */
AsyncResult test_process_spawn_exit_cmd(ProcessResult *proc, int code);
AsyncResult test_process_spawn_echo_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_stderr_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_sleep_cmd(ProcessResult *proc);
AsyncResult test_process_spawn_many_lines_cmd(ProcessResult *proc);

#endif /* TESTS_PROCESS_SEAM_H */
