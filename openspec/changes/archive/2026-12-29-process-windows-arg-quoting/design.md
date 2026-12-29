# Design: process-windows-arg-quoting

## Context

See `proposal.md` - Why and `specs/process/spec.md` for the requirements.
Current state that shapes the design:

- `src/process/process.c` delegates `fun_process_spawn` to
  `fun_process_arch_spawn` after an `executable == NULL || out == NULL` check;
  it never clears `out->_handle`. The Linux implementation
  (`arch/process/linux-amd64/process.c`) calls `execve(exec_path, args, envp)`
  directly, so every `args[i]` reaches the child verbatim (when `args` is
  non-NULL; otherwise it passes `{ exec_path, NULL }`). Child `argv[0]` is
  therefore `args[0]` on Linux. Linux arch spawn leaves `out->_handle`
  untouched on its error paths.
- The Windows implementation (`arch/process/windows-amd64/process.c`) creates
  stdout/stderr pipes (four handles: read and write ends), clears inheritance
  on the read ends, then builds a 4096-byte stack buffer `cmd_line`. It always
  wraps `executable` in `"` (no escaping) and then, for `args[1..]`, appends a
  single space plus `args[i]` via `fun_string_copy` with no quoting or
  escaping. `args[0]` is never inspected, so child `argv[0]` is the executable
  token. The only size check is `cur_len + 2 >= sizeof(cmd_line)` before each
  raw copy; a failed `fun_string_copy` or overflow returns immediately without
  closing any of the four pipe handles. `CreateProcessA` is called with
  `lpApplicationName = NULL` and the command line.
- `include/fundamental/process/process.h` currently documents `args` only as
  "NULL-terminated array; args[0] is typically the executable name". The
  `ProcessResult` struct comment says the library "sets `_handle` immediately
  after spawn", and the `fun_process_spawn` comment promises "Returns an
  AsyncResult in ASYNC_PENDING state immediately. out->_handle is set before
  returning" without stating that failures (the existing not-found path and
  the new buffer-too-small path) return `ASYNC_ERROR` synchronously with
  `_handle` NULL.
- `tests/process` has a shared `test_process.c` and one seam unit per
  platform (`test_process_seam_windows-amd64.c`,
  `test_process_seam_linux-amd64.c`) selected by the build scripts. The
  test-source policy bans C stdlib headers/calls in all suite-built sources,
  including seams, so test code uses `fun_console_*`, `fun_memory_*` and
  `fun_string_*`. The runners execute each suite with the suite directory as
  the working directory, so a helper executable can be resolved next to the
  test binary.

Environment probes recorded during propose (scratch files only under
`C:\Users\nsimi\AppData\Local\Temp\opencode\probe39-r2\`; no repository files
changed):

- **cmd.exe exact seam command-line probe**: `runtime_probe.c` used
  `CreateProcessA(NULL, cmd_line, ...)` with the exact command lines the new
  builder produces (token 0 quoted, short arguments unquoted, the
  space-containing `for /L` argument quoted):
  - `"cmd.exe" /c exit 42` -> exited 42.
  - `"cmd.exe" /c echo Hello` -> exited 0 and printed `Hello`.
  - `"cmd.exe" /c dir nonexistent_file_zz_missing` -> exited 1 with
    "File Not Found".
  - `"cmd.exe" /c timeout 1` and `"cmd.exe" /c timeout 60` -> accepted and
    invoked `timeout`; in the probe's non-console stdin environment
    `timeout` printed `ERROR: Input redirection is not supported, exiting the
    process immediately.` and exited 1 (the existing terminate test only
    requires `fun_process_terminate` to succeed on `"cmd.exe" /c timeout
    60"`).
  - `"cmd.exe" /c "for /L %i in (1,1,5) do @echo Line %i"` -> exited 0 and
    printed `Line 1` through `Line 5`.
  All exact seam command-line shapes are accepted by cmd.exe under the new
  quoting.
- **GetProcessHandleCount baseline-delta probe**: MinGW UCRT declares
  `GetProcessHandleCount` in `processthreadsapi.h` and exports it from
  `libkernel32.a` (`__imp_GetProcessHandleCount`). `handle_probe.c` compiled
  with `gcc --std=c17 -Os -I include` plus the current process/memory/async/
  string/console sources was run on this host:
  - current-code overlong builder failure: `first_error=11`
    (`ERROR_CODE_BUFFER_TOO_SMALL`), warm-up delta `+5` (one-time +4 leaked
    pipes plus one first-call handle), 64 further attempts delta `+256`
    (exactly +4 per failed attempt);
  - current-code executable-not-found (existing inline close path):
    `first_error=3` (`ERROR_CODE_PROCESS_NOT_FOUND`), warm-up delta `0`, 64
    further attempts delta `0`;
  - fixed-style overflow cleanup loop (`CreatePipe` twice,
    `SetHandleInformation` on read ends, close all four handles): 64 attempts
    delta `0`.
  This confirms exact baseline equality after one warm-up is stable and a
  4-handle pipe leak is clearly visible, so the leak hook uses no tolerance
  constant.
- **MinGW CRT helper oracle probe**: `child.c` compiled with gcc to
  `child.exe`; `crt_probe.c` launched it with `CreateProcessA(NULL,
  cmd_line, ...)` and hand-built quoted command lines (capturing stdout to a
  file). Results with the corrected rules:
  - `"a\"b"` -> `argc=1`, `a"b`;
  - `"a\\\"b"` (`n = 1` backslash before embedded quote -> 3 backslashes +
    quote) -> `a\"b` (one backslash + quote);
  - `"a\\\\\"b"` (`n = 2` -> 5 backslashes + quote) -> `a\\"b` (two
    backslashes + quote);
  - `"C:\dir with space\\"` (`n = 1` trailing -> `2n = 2` backslashes before
    closing quote) -> `C:\dir with space\`;
  - `"C:\dir with space\\\\"` (`n = 2` trailing -> `2n = 4` backslashes) ->
    `C:\dir with space\\`;
  - `""` -> one empty argument; `a@b=c&d;e(f)g` -> unchanged;
  - wrong `2n+1` trailing form `"C:\dir with space\\\""` (3 backslashes
    before quote) -> `C:\dir with space\"`: the third backslash escapes the
    quote so the child receives a literal `"` and the final command-line
    quote closes the argument (the argument is closed, not left open).
  The MinGW-built helper CRT (MinGW-W64 x86_64-ucrt-posix-seh GCC 16.2.0)
  matches the corrected MSVC / `CommandLineToArgvW` rules and is a valid
  test oracle.
- **Temp-directory-with-space executable fixture probe**: in the same scratch
  directory, `space_fixture_probe.c` created
  `%TEMP%\fundamental process probe <pid>` with `CreateDirectoryA` (ok),
  copied `child.exe` to `<dir>\argv child probe.exe` with `CopyFileA` (ok),
  launched `"<dir>\argv child probe.exe" "arg with space"` through
  `CreateProcessA(NULL, cmd_line, ...)`: the child printed `argc=1` and
  `arg[1]=<arg with space>` and exited 0; `DeleteFileA` and
  `RemoveDirectoryA` both succeeded. The runtime fixture mechanism used by
  the seam's executable-space check is therefore known to work on this host.
- **Linux/WSL availability**: WSL2 with the `fedora` distribution is
  installed (`uname -s` = `Linux`) and provides `gcc (GCC) 14.2.1 20240912
  (Red Hat 14.2.1-3)`, so both `tests/process/build-linux-amd64.sh` and the
  shared parity tests are feasible and expected to run on Linux, not marked
  "when available".

## Goals / Non-Goals

**Goals:**

- One Windows argument quoting/escaping builder for every `args[i]`
  (`i >= 1`), implementing MSVC CRT / `CommandLineToArgvW` rules, while the
  executable token keeps its existing always-quoted form.
- Exact escaped-length accounting with a clear `ERROR_CODE_BUFFER_TOO_SMALL`
  failure and no truncation, leaving `out->_handle` NULL via the shared
  wrapper.
- No pipe-handle leaks on any failure path after pipe creation, verified
  with an exact handle-count criterion for builder overflow and
  executable-not-found failures.
- A documented `args` and result-state contract in `process.h` (including the
  `ProcessResult` struct comment) and a real CRT child helper that verifies
  received argv on both Windows and Linux.

**Non-Goals:**

- No change to `ProcessSpawnOptions` environment handling or to the Linux
  arch process implementation (`arch/process/linux-amd64/process.c`).
- No `CreateProcessW`/UTF-16 conversion; the module stays on `CreateProcessA`
  byte strings and the active ANSI code page.
- No `cmd.exe`-specific escaping or shell semantics; the contract is for a
  CRT-parsed child argv, matching `execve` for `argv[1..]`.
- No change to the 4096-byte command-line capacity, public API, signatures or
  error code definitions.
- No dynamic allocation of the command line and no changes to other modules.

## Decisions

### D1. Windows quoting/escaping builder

Add an internal Windows helper (for example `win_process_append_quoted`)
that appends one argument token to the command line and is used for every
`args[i]` with `i >= 1`; a single space is emitted between tokens. The
executable token (token 0) keeps its existing form: it is always enclosed in
double quotes (matching current behaviour and preserving paths containing
spaces; no quoting-predicate change for token 0). For a valid Windows
executable path only space quoting is meaningful: an executable path cannot
contain `"` or end in `\`, and with `lpApplicationName = NULL` Windows
extracts the image name from token 0 with its own rules rather than
CRT-unescaping backslash runs. No CRT escape guarantee is claimed or tested
for token 0; the escape rules below are specified and tested for `args[1..]`.

For each argument token:

1. Determine whether quoting is needed: the argument is empty, or contains
   `' '`, `'\t'` or `'"'`.
2. If no quoting is needed, emit the argument bytes verbatim. Arguments
   without whitespace or quotes (including `@ = & ; ( )`) are unchanged.
3. Otherwise emit an opening `"`, then scan the argument:
   - Count a run of `n` consecutive backslashes.
   - If the run is followed by `"`: emit `2n + 1` backslashes followed by
     `"`, and consume the quote. (For `n = 0` this is the literal quoted
     form `\"`: one backslash followed by a quote.)
   - If the run is followed by the terminating NUL: emit `2n` backslashes
     and finish scanning (no backslashes when `n = 0`).
   - Otherwise emit the `n` backslashes and the following character
     verbatim.
   Finally emit the closing `"`.

This gives the standard MSVC CRT / `CommandLineToArgvW` round-trip:
`n` backslashes immediately before a quote are emitted as `2n + 1`
backslashes followed by `"` (the child parses `n` backslashes and a literal
quote), and `n` trailing backslashes inside quotes are emitted as `2n`
backslashes before the closing quote (the child parses `n` backslashes; for
`n = 0` no backslashes are emitted before the closing quote). The original
issue shorthand's trailing-quote `2n+1` was incorrect.

`CreateProcessA` keeps `lpApplicationName = NULL`, with the executable as
the first command-line token. This preserves the current PATH/partial-name
lookup behaviour for existing callers and tests (passing a non-NULL
`lpApplicationName` changes how Windows resolves partial names, and the
command-line token 0 still has to be built correctly). Alternatives
considered: using `lpApplicationName` for the executable (PATH lookup for
partial names changes, and token 0 still needs space quoting); quoting every
argument unconditionally (changes arguments that need no quoting and
contradicts the unchanged-metacharacter expectation); using
`CommandLineToArgvW` (it is a parser, not a quoting API).

### D2. Escaped-length accounting and overflow

Keep the existing fixed internal capacity of 4096 bytes including the NUL
terminator (named by an internal constant, e.g.
`WIN_PROCESS_COMMAND_LINE_CAPACITY`). Replace the raw-copy loop with a
bounded writer that tracks `required`, the logical number of bytes the
command line would occupy (including quotes, escapes, separator spaces and
the executable token). Every emit step increments `required` by the number
of bytes it would append (a byte or a backslash run) and writes bytes only
while the destination index is below the capacity; once `required` reaches
the capacity it clamps at the capacity and stops writing, so the buffer is
never overrun and absurd input cannot wrap the counter. After all tokens are
appended, success requires `required + 1 <= capacity` (room for the NUL);
then the NUL is written and the buffer is passed to `CreateProcessA`.
Otherwise the function returns an `AsyncResult` with `status =
ASYNC_ERROR` and `error = ERROR_CODE_BUFFER_TOO_SMALL` ("Command line too
long"), without starting a process and without truncating.

The shared wrapper `fun_process_spawn` in `src/process/process.c` sets
`out->_handle = NULL` at entry when `out != NULL`, before the NULL checks
and before delegating to `fun_process_arch_spawn`. That makes the failure
contract uniform on Windows and Linux (NULL executable, not found, Windows
buffer-too-small, pipe/fork/spawn/handle allocation failure) without
changing any Linux arch implementation or success behavior. Windows arch
spawn does not need its own entry clear.

Because quoting and escaping can expand an argument (enclosing quotes,
backslash doubling, `\"`), this measures the escaped output, not the raw
argument sum. Alternatives considered: a separate measuring pass calling the
same rules twice (duplicate traversal for no benefit); estimating from raw
lengths (fails the escaped-expansion case); dynamic allocation (would remove
the documented `ERROR_CODE_BUFFER_TOO_SMALL` boundary and add internal
allocation outside the existing handles struct); clearing `_handle` only in
the Windows arch layer (would leave Linux failures and the shared NULL check
inconsistent).

### D3. Pipe-handle cleanup on every failure path

After both `CreatePipe` calls succeed, define one internal cleanup helper
(taking the four local handles, closing each non-NULL handle and setting it
to NULL) and use it on every error return before the handles are stored in
`WinProcHandles`:

- command-line builder failure (including `ERROR_CODE_BUFFER_TOO_SMALL`),
- `CreateProcessA` failure (replacing the existing inline close sequence),
- the `LocalAlloc` failure path after a successful spawn: immediately after
  `CreateProcessA` succeeds, close `stdout_write` and `stderr_write` and set
  both variables to NULL, so the same cleanup helper skips them; on the
  `LocalAlloc` failure path also call `TerminateProcess(pi.hProcess, 1)`,
  close `pi.hProcess` and `pi.hThread`, and close the remaining read ends
  with the helper (all closed/owned handles NULLed so there is no double
  close).

The helper's NULL checks and resetting prevent double closes. Failure
returns still propagate the specific existing error codes
(`ERROR_CODE_BUFFER_TOO_SMALL`, `ERROR_CODE_PROCESS_NOT_FOUND`,
`ERROR_CODE_PROCESS_SPAWN_FAILED`); no error codes are added. The post-spawn
`LocalAlloc` failure cleanup is verified by code inspection (the branch is
not forceable through the public API without hooks).

### D4. Header contract documentation

Correct and extend both the `ProcessResult` struct comment and the
`fun_process_spawn` comment in `include/fundamental/process/process.h`:

- Correct the `ProcessResult` comment (currently "sets `_handle` immediately
  after spawn") to state that `_handle` is set on successful spawn and NULL
  on failure (no process is started).
- Replace the unconditional "Returns an AsyncResult in ASYNC_PENDING state
  immediately. out->_handle is set before returning" sentence with the
  success/failure distinction: on success the function returns immediately
  with `ASYNC_PENDING` and sets `out->_handle` before returning; for
  non-NULL `out`, on failure (NULL executable, executable not found, Windows
  command line too long, pipe/spawn/handle allocation failure) it returns
  `ASYNC_ERROR` synchronously and leaves `out->_handle` NULL (the shared
  wrapper clears `_handle` at entry on both platforms). (`out == NULL` has
  no output struct to update.)
- Document `args` as a NULL-terminated array (`NULL` means no arguments);
  `args[0]` is the program name and is not delivered as an argument
  (`argv[1..]` receive `args[1..]`; child `argv[0]` is platform-defined:
  the executable token on Windows and `args[0]` on Linux); for every
  `i >= 1`, `args[i]` is delivered to the child as exactly one argument
  (`argv[i]`), byte-exact for ASCII and characters representable in the
  Windows ANSI code page used by `CreateProcessA` on Windows (Linux passes
  raw bytes; Windows non-ASCII conversion is out of scope).
- On Windows, a command line that does not fit the spawn command-line
  capacity fails with `ERROR_CODE_BUFFER_TOO_SMALL` rather than truncating.

No signature or type changes; Linux `execve` already satisfies the contract
for `args[1..]` and passes `args[0]` as the child's `argv[0]`.

### D5. Tests: CRT helper child, shared corpus, Windows seam checks

- Add `tests/process/argv_child.c`, a portable shared source compiled by both
  test build scripts (`build-windows-amd64.bat` to `argv_child.exe`,
  `build-linux-amd64.sh` to `argv_child`) alongside the test binary. It
  receives the real CRT-parsed `argc`/`argv` in `main(int argc, char
  **argv)`, uses only library primitives (`fun_console_*`,
  `fun_string_from_int`; no banned C stdlib headers/calls), and prints a
  deterministic transcript: a first line `argc=<argc-1>` counting arguments
  after the program name, then one `arg=<argv[i]>` line per `i >= 1` in
  order. It never prints `argv[0]`; argument counts and transcripts cover
  `argv[1..]`. This distinguishes an empty argument (an empty `arg=` line)
  from a missing argument and allows exact stdout comparison. The MinGW CRT
  oracle probe in Context confirms this helper parses the corrected quoted
  forms.
- Extend `tests/process/test_process_seam.h` and both seams with:
  - `int test_process_argv_child_path(char *out, size_t capacity)`: returns
    the absolute path of the sibling helper next to the running test binary,
    checking capacity. Windows uses `GetModuleFileNameA` and replaces the
    filename with `argv_child.exe`; Linux reads `/proc/self/exe` (fallback
    `./argv_child`) and replaces the filename with `argv_child`.
  - `int test_process_command_line_limit_applies(void)`: returns 1 on
    Windows and 0 on Linux.
  - `int test_process_spawn_failure_handle_check(void)` (Windows; Linux
    returns 1 because the Windows command-line limit and CreateProcess do not
    apply):
    - **Builder overflow**: after one warm-up attempt, record
      `GetProcessHandleCount(GetCurrentProcess(), &baseline)` (raw-overlong
      class), run 64 raw-overlong overflow attempts, then record a fresh
      baseline for the escaped-expansion class and run 64 escaped-expansion
      attempts (raw length below 4096 but trailing backslashes in a quoted
      argument double past the capacity): 128 builder-overflow attempts in
      total. Each attempt must return synchronously with `ASYNC_ERROR`,
      `ERROR_CODE_BUFFER_TOO_SMALL`, `proc._handle == NULL` and
      `proc.stdout_length == 0`; after every attempt the handle count must
      equal that class's baseline exactly (no tolerance; a pipe leak adds 4
      handles per attempt per the probe). "No child process started" is
      observed by the synchronous error before any poll/await,
      `proc._handle == NULL`, zero captured stdout, and the exact
      handle-count check (a started child would retain process/pipe handles);
      implementation review confirms the builder failure returns before
      `CreateProcessA` is called.
    - **Executable-not-found**: run one warm-up not-found spawn, record the
      handle-count baseline, then run 64 remaining not-found attempts (64
      executable-not-found attempts in total): all 192 failure attempts are
      covered across the three classes. Each must return `ASYNC_ERROR`,
      `ERROR_CODE_PROCESS_NOT_FOUND`, `proc._handle == NULL`, and the handle
      count must equal the baseline exactly after every attempt (probe showed
      delta 0 on the existing close path).
  - `int test_process_command_line_boundary_check(void)` (Windows; Linux
    returns 1): using the resolved helper path as the always-quoted
    executable token (quoted length = path length + 2):
    - **Exact fit**: let `N = 4095 - (quoted helper length + 1 separator
      space)` and spawn the helper with one unquoted argument of `N` `'x'`
      characters; the command line content is exactly 4095 bytes plus NUL =
      4096. Expect `ASYNC_COMPLETED`, exit code 0 and a transcript containing
      `argc=1` and the full `N`-character argument.
    - **One over**: spawn the helper with an argument of `N + 1` `'x'`
      characters; expect synchronous `ASYNC_ERROR`,
      `ERROR_CODE_BUFFER_TOO_SMALL`, `_handle == NULL` and no output.
    - **Separator spaces**: compute `L = (4095 - quoted helper length) / 64`
      and pass 64 unquoted arguments of `L` `'y'` characters each; without
      the 64 separator spaces the content fits in 4095 bytes, but with them
      it exceeds 4095. Expect `ERROR_CODE_BUFFER_TOO_SMALL` and no child
      started.
  - `int test_process_argv_executable_space_check(void)`: Windows copies
    `argv_child.exe` into a temporary directory whose name contains a space
    (created at runtime under the system temp root as probed in Context,
    removed with `DeleteFileA`/`RemoveDirectoryA` on every exit path,
    tolerating an already-absent target), spawns it through
    `fun_process_spawn` with a simple argument, and verifies the helper
    transcript; Linux returns 1. If the temporary directory cannot be
    created, the check returns 0 (failure) rather than silently passing.
- Shared `tests/process/test_process.c` adds:
  - an ASCII argument corpus round-trip test that builds
    `{ helper, <corpus...>, NULL }`, spawns it, awaits completion, and
    compares the captured stdout byte-for-byte with the expected transcript
    built from the same corpus (not from the command-line builder): spaces,
    tabs, embedded quotes, backslash runs before quotes (`a\"b`, `a\\\"b`),
    multi-backslash runs before an ordinary character in a quoted argument
    (`a\\b c` with two backslashes; `a\\\\b c` with four), trailing
    backslashes (`C:\dir with space\`), empty string, and metacharacters
    without whitespace (`a@b=c&d;e(f)g`). The expected transcript also
    verifies the argument count and that `args[0]` does not appear in
    `argv[1..]`; `argv[0]` is not compared (platform-defined). Runs on both
    Windows and Linux, providing POSIX parity.
  - an explicit empty-argument test, a no-whitespace metacharacter test and
    a `args == NULL` test (spawn helper with `args == NULL`, expect
    `argc=0` and no `arg=` lines) as distinct test output lines so failures
    point at the relevant behavior.
  - a failed-spawn `_handle` clearing test on both platforms: set
    `proc._handle` to a non-NULL sentinel and call `fun_process_spawn` with
    NULL executable and with a nonexistent executable; expect the
    corresponding error code and `proc._handle == NULL` after each call
    (exercises the shared wrapper clear before NULL checks and arch
    delegation).
  - an overflow/no-child/handle-leak test that calls
    `test_process_command_line_limit_applies()` and, when true, runs
    `test_process_spawn_failure_handle_check()` and
    `test_process_command_line_boundary_check()` and reports their results.
  - an executable-path-with-spaces test using
    `test_process_argv_executable_space_check()`.
  - existing tests retained unchanged.
- Test source policy: `argv_child.c` and shared `test_process.c` stay
  portable (fundamental headers plus allowed `<stddef.h>`/`<stdint.h>`/
  `<stdbool.h>` only); Windows/POSIX headers (`windows.h`, `unistd.h`) stay
  in their respective seam units; no banned stdlib calls/headers are added.
  Build script additions keep existing compile conventions and
  `check-build-scripts.sh` hygiene (no trailing echo/printf/true).

## Risks / Trade-offs

- [`cmd.exe` has its own command-line parser rather than CRT rules] -> The
  exact seam command-line shapes were probed (Context): unquoted short
  arguments (`exit 42`, `echo Hello`, `dir ...`, `timeout ...`) and the
  quoted `for /L` command are accepted with the observed exit codes/output;
  the existing `cmd.exe` seam tests stay in the suite and must keep passing.
  Quoting verification uses a real CRT helper child, and no cmd-specific
  escaping is claimed.
- [Child `argv[0]` differs between platforms when `args[0]` differs from
  `executable`] -> Documented as platform-defined in `process.h` and spec;
  tests compare only `argv[1..]` and the argument count, and the helper does
  not print `argv[0]`.
- [Executable token quoting is not CRT-unescaped by Windows] -> The
  executable token keeps its existing always-quoted form; only space quoting
  of valid executable paths is specified and tested (via the runtime temp
  directory with a space, whose create/copy/spawn/cleanup mechanism was
  probed in Context); no quote/trailing-backslash claim is made for token 0.
- [Escaping expands arguments beyond their raw length] -> The builder counts
  escaped output length in a bounded writer; an explicit escaped-expansion
  overflow test compares raw-fitting but escaped-overflowing input.
- [Handle-count checks can be noisy] -> Probed on this host (Context handle
  probe): after one warm-up, the fixed-style overflow cleanup and
  executable-not-found loops both show delta 0 across 64 attempts, while
  the current leaking builder shows exactly +4 per attempt. D5 pins 64
  raw-overlong + 64 escaped-expansion + 64 executable-not-found attempts
  (192 failure attempts total, one warm-up per class) and requires exact
  equality to that class's baseline after every attempt, with no tolerance
  constant.
- [`CreateProcessA` non-ASCII bytes depend on the active ANSI code page] ->
  Spec R1/D4 and `process.h` scope the byte-exact contract to ASCII and
  characters representable in the active Windows ANSI code page; Linux
  passes raw bytes and Windows non-ASCII conversion is out of scope. Tests
  use the ASCII corpus; no UTF-8/UTF-16 conversion is added.
- [Linux verification environment] -> WSL2 `fedora` with GCC 14.2.1 is
  available and was probed; the shared corpus/parity tests, failed-spawn
  `_handle` test and Linux seam build are expected to run in WSL during
  implementation and QA.

## Migration Plan

None: no API, ABI or data migration. Callers on Windows now get the
verbatim per-argument behaviour the shared contract describes; Linux is
unchanged except `out->_handle` is cleared on failed spawn entry as
documented.
