# Tasks

## 1. Windows spawn argument handling, handle cleanup and shared failure contract

- [x] 1.1 In `arch/process/windows-amd64/process.c`, implement the
  MSVC CRT / `CommandLineToArgvW` quoting and escaping token builder from
  design D1 for every `args[i]` with `i >= 1`, keeping the executable token
  always enclosed in double quotes as today (preserves paths with spaces;
  no CRT unescape claim for token 0) and leaving `lpApplicationName` NULL.
  Verify by inspection against the D1 rules (empty/space/tab/quote
  triggering, `2n+1` backslashes followed by `"` for `n` backslashes before a
  quote, `2n` backslashes before the closing quote for `n` trailing
  backslashes, verbatim unquoted tokens) and by building the existing
  `tests/process` suite with `build-windows-amd64.bat`.
- [x] 1.2 Replace the raw-length check with the bounded escaped-length
  writer from design D2 (capacity 4096 including NUL): account for quotes,
  escapes and separator spaces, clamp instead of overflowing, and on overflow
  return an `AsyncResult` with `ASYNC_ERROR` status and
  `ERROR_CODE_BUFFER_TOO_SMALL` without calling `CreateProcessA` or
  truncating. Verify by inspection that `fun_string_copy` is no longer the
  command-line argument path and that a raw-fitting but escaped-expanding
  argument list is rejected.
- [x] 1.3 Close all handles on every failure path after pipe creation via
  one cleanup helper per design D3: command-line builder failure,
  `CreateProcessA` failure, and post-spawn handle allocation failure.
  Immediately after a successful `CreateProcessA`, close `stdout_write` and
  `stderr_write` and set both variables to NULL so the same helper skips
  them on the `LocalAlloc` failure path (no double close); on that post-spawn
  failure also terminate the started process and close the process and
  thread handles plus the remaining read ends. Verify by inspecting every
  error return after the second `CreatePipe` and the post-spawn cleanup
  branch (the `LocalAlloc` failure is verified by inspection), then rebuild
  `tests/process` with `build-windows-amd64.bat` and run the freshly built
  `test.exe` on Windows to confirm spawn success, not-found, stdout/stderr
  capture, exit code, terminate and truncation tests still pass.
- [x] 1.4 Correct and extend both the `ProcessResult` struct comment and the
  `fun_process_spawn` comment in `include/fundamental/process/process.h` per
  design D4: change the `ProcessResult` comment's "sets `_handle`
  immediately after spawn" to state `_handle` is set on successful spawn and
  NULL on failure; replace the unconditional `ASYNC_PENDING`/`_handle`-set
  sentence in the `fun_process_spawn` comment with the success/failure
  distinction (success returns immediately `ASYNC_PENDING` with `_handle`
  set before returning; for non-NULL `out`, failures including
  `ERROR_CODE_BUFFER_TOO_SMALL` return `ASYNC_ERROR` synchronously with
  `_handle` NULL and no child started); document the `args` contract
  (NULL-terminated array, `NULL` means no arguments, `args[0]` is the
  program name not delivered as an argument, `argv[1..]` receive `args[1..]`,
  child `argv[0]` is platform-defined, each `args[i]` for `i >= 1` delivered
  as one verbatim argument on all platforms, byte-exact for ASCII and
  characters representable in the active Windows ANSI code page with Windows
  non-ASCII conversion out of scope, Windows over-capacity failure
  `ERROR_CODE_BUFFER_TOO_SMALL`). Verify by inspecting both header comments
  against those clauses and confirming no signature change.
- [x] 1.5 In `src/process/process.c`, set `out->_handle = NULL` at entry of
  `fun_process_spawn` when `out != NULL`, before the NULL checks and before
  delegating to `fun_process_arch_spawn`, per design D2/D4, so every failure
  path on Windows and Linux leaves `_handle` NULL without changing the Linux
  arch implementation. Verify by inspection that the clear precedes the
  `executable == NULL || out == NULL` return and the arch call; the shared
  sentinel test in task 2.3 verifies the observable contract on both
  platforms.

## 2. Process suite tests

- [x] 2.1 Add `tests/process/argv_child.c`, a portable helper child using
  only library primitives (`fun_console_*`, `fun_string_from_int`) that
  prints `argc=<count of args after argv[0]>` and one `arg=<value>` line
  per argument in order (never printing `argv[0]`). Update both
  `tests/process/build-windows-amd64.bat` and
  `tests/process/build-linux-amd64.sh` to compile it beside the test binary
  as `argv_child.exe` / `argv_child`, keeping build-script hygiene (no
  trailing echo/printf/true). Verify both `tests/process` build scripts
  produce the helper and test binary on Windows and on Linux via WSL2
  `fedora` (gcc 14.2.1 confirmed available), and run the helper directly
  with sample arguments including an empty string to confirm the transcript
  format.
- [x] 2.2 Extend `tests/process/test_process_seam.h` and both platform seams
  with the hooks from design D5: `test_process_argv_child_path` (sibling
  helper resolution next to the test binary),
  `test_process_command_line_limit_applies` (1 on Windows, 0 on Linux),
  `test_process_spawn_failure_handle_check` (Windows: one warm-up per
  failure class, then 64 raw-overlong overflow attempts + 64
  escaped-expansion overflow attempts + 64 executable-not-found attempts =
  192 failure attempts total; exact `GetProcessHandleCount` equality to
  that class's recorded baseline after every attempt, asserting the expected
  error code/`ASYNC_ERROR`, `proc._handle == NULL` and
  `proc.stdout_length == 0`; Linux returns 1),
  `test_process_command_line_boundary_check` (Windows: exact-fit 4096-byte
  command line succeeds and starts the child, one byte more fails with
  `ERROR_CODE_BUFFER_TOO_SMALL`, and 64-argument separator-space overflow
  fails with `ERROR_CODE_BUFFER_TOO_SMALL`; Linux returns 1), and
  `test_process_argv_executable_space_check` (Windows copies the helper
  into a runtime-created temp directory whose name contains a space using
  the mechanism probed in design Context, spawns and verifies it, and
  removes file and directory on every exit path; Linux returns 1). Verify by
  building `tests/process` on Windows and on Linux via WSL and by inspection
  that Windows/POSIX APIs stay in their respective seams and no banned
  stdlib calls are added.
- [x] 2.3 Extend shared `tests/process/test_process.c` with an exact
  stdout-comparison corpus test using the helper (spaces, tabs, embedded
  quotes, backslash runs before quotes `a\"b` and `a\\\"b`, multi-backslash
  runs before an ordinary character in a quoted argument `a\\b c` and
  `a\\\\b c`, trailing backslashes `C:\dir with space\`, empty string,
  no-whitespace metacharacters `a@b=c&d;e(f)g`, argument count and `args[0]`
  exclusion, without comparing `argv[0]`), explicit empty-argument,
  metacharacter and `args == NULL` (`argc=0`, no `arg=` lines) cases, a
  failed-spawn `_handle` clearing test (set `proc._handle` to a non-NULL
  sentinel; call `fun_process_spawn` with NULL executable and with a
  nonexistent executable; expect the corresponding error code and
  `_handle == NULL` on both platforms), the Windows
  overflow/no-child/handle-leak hook call, the Windows capacity-boundary
  hook call (exact-fit success, one-over failure, separator-space overflow),
  and the executable-path-with-spaces hook call, retaining all existing
  tests. Verify by running `tests/process/test.exe` on Windows (all cases
  pass, including existing `cmd.exe` cases; overflow reports
  `ERROR_CODE_BUFFER_TOO_SMALL`, `_handle` stays NULL, handle count equals
  baseline every attempt, boundary cases match, and the executable-space
  temp fixture is cleaned up) and `tests/process/test` on Linux via WSL
  (same corpus/parity, `args == NULL` and failed-spawn `_handle` cases
  pass).

## 3. Integration Verification

- [x] 3.1 Run `openspec validate "process-windows-arg-quoting" --strict`
  and verify it exits clean with no errors or warnings.

## QA gate expectations

- Run the full platform test matrix (`run-tests-windows-amd64.ps1` and
  `./run-tests-linux-amd64.sh`, using the available WSL2 `fedora`
  environment for Linux) on the final tree and confirm every suite passes,
  including `tests/process` with the new quoting/parity corpus, failed-spawn
  `_handle` clearing, Windows overflow/no-child/handle-leak cases, and
  existing `cmd.exe` seam tests.
- Confirm on Windows that `tests/process` round-trips the full ASCII
  argument corpus through the CRT helper child, accepts the exact 4096-byte
  command line while rejecting one byte more and separator-space overflow,
  rejects raw-overlong and escaped-expansion command lines with
  `ERROR_CODE_BUFFER_TOO_SMALL` without starting a child or leaking pipe
  handles, leaves handle count unchanged across repeated executable-not-found
  failures, and launches and cleans up the executable-path-with-spaces
  fixture.
- Run `./check-format.sh` / `check-format.bat`, `./check-build-scripts.sh`
  and the test-stdlib policy gate (`./check-test-stdlib.sh` /
  `check-test-stdlib.ps1`) and confirm they pass, including no banned
  stdlib headers/calls in `tests/process/argv_child.c` and the modified
  suite sources.
- Vendor the tree into `../fundamental-cli` (`vendor-fundamental.bat` /
  `./vendor-fundamental.sh`, removing stale vendored files) and run
  `smoke-test-windows-amd64.bat` / `smoke-test-linux-amd64.sh` per the
  AGENTS.md pre-push checklist.
- Run `openspec validate "process-windows-arg-quoting" --strict` on the
  final tree.

## Workflow follow-up

- Archive the change with `openspec archive process-windows-arg-quoting`
  after review, QA and security gates are satisfied.
- Verify the archived specs and commit/push the completed change.
