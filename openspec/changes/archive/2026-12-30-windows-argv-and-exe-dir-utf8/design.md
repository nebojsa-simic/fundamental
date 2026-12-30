# Design: windows-argv-and-exe-dir-utf8

## Context

See `proposal.md` - Why and the delta specs under `specs/` for the behavior
contract. Settled explore findings:

- `arch/startup/windows-amd64/windows.c` is a freestanding (`-nostdlib`) entry
  point: `mainCRTStartup` calls `GetCommandLineA`, fills `static char
  *g_argv[64]` (existing cap: at most 63 argv entries, then NULL), invokes
  `fun_startup_run` through a weak symbol, then `cli_main`, and exits with
  `ExitProcess`. It currently stores each `g_argv[g_argc++] = p` before
  skipping a leading `"`, so quoted tokens retain the quote and `""` becomes
  a literal `"`. Reproduced with a freestanding probe: `argc=4`,
  `["C:\...\probe_argv.exe]`, `["hello world]`, `["]`, `[plain]`.
- `arch/config/windows-amd64/env.c` `fun_platform_get_executable_dir` uses
  `GetModuleFileNameA(NULL, out_dir, buf_size - 1)` and strips the filename at
  the last `\` or `/`; if no separator exists it writes `.`; it returns `-1`
  for NULL/`buf_size < 2`, empty query or `len >= buf_size - 1`. Reproduced in
  a `café-日本` directory: `init_err=0 key_err=19
  ini_path=[C:\...\caf?-??\probe.ini]` (ANSI mojibake, INI not loaded).
- Spikes outside the checkout already validated the approaches:
  - an in-place parser matched a 9-argument corpus (spaces, empty, embedded
    quotes, `a\"b`, `a\\\"b`, trailing backslash, tab, plain) including a
    quoted executable path in `dir with space`, preserving in-place safety
    (`write <= read`) and keeping later arguments alive by advancing past the
    delimiter before writing the NUL;
  - a `GetModuleFileNameW` probe with `wchar_t wide[32768]`, UTF-16 strip,
    `WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL)` size
    query and conversion printed `key_err=0 val=[hello]` for the same
    non-ASCII directory.
- Test constraints: test source policy bans C stdlib headers/calls in all
  `tests/` sources and bans platform conditionals/OS headers in shared test
  sources; Windows-only scaffolding belongs in `*_windows-amd64.c` seam units.
  `tests/config` has `CONFIG_PATH_MAX = 512` and the config module skips INI
  loading when the raw full INI path reaches 260 bytes, so the non-ASCII
  fixture directory must stay short. `tests/process` already has a helper
  child (`argv_child.c`) built by both platforms and a Windows seam used for
  Windows-only checks.

## Goals / Non-Goals

**Goals:**

- Correct Windows startup argv parsing per MSVC CRT rules, including
  `argv[0]` program-name rules, empty quoted arguments and backslash escapes,
  while staying freestanding and in-place.
- Correct `fun_platform_get_executable_dir` to return UTF-8 on Windows while
  preserving its strip, `.` fallback, error and no-truncation buffer contract.
- Add Windows regression tests that exercise the real arch startup entry point
  through a freestanding helper child and the real config INI lookup from a
  copied executable in a non-ASCII directory.
- Keep tests source-policy clean and build scripts hygiene compliant.

**Non-Goals:**

- No Windows non-ASCII `argv` support: `GetCommandLineA` stays ANSI, and only
  quote/backslash parsing changes.
- No changes to other ANSI Windows APIs, host CRT/main behavior, the existing
  64-entry static array capacity, or `fun_process_spawn`'s quoting emitter
  (already correct and covered by its own suite).
- No full platform matrix, demo runners, format/policy gate sweeps or
  vendored smoke tests in implementation tasks; those are QA/workflow
  expectations.
- No library API, signature, error-code or Linux behavior changes.

## Decisions

### D1. Windows startup parser (in-place, freestanding)

Rewrite the command-line parsing in `arch/startup/windows-amd64/windows.c`
without libc calls, dynamic allocation or large stack buffers:

1. Skip leading spaces/tabs (existing behavior followed whitespace between
   tokens; also tolerate leading whitespace before `argv[0]`).
2. Parse `argv[0]` per Windows program-name rules:
   - If it starts with `"`, strip/skip that opening quote and scan in place
     until the next `"`; backslashes are literal and are not escapes.
   - Otherwise scan until NUL, space or tab.
   - Terminate the token (`*p = '\0'`) at the delimiter, advance past the
     delimiter, then record the quote-free pointer as `argv[0]`.
3. For each subsequent argument (up to the existing `g_argc < 63` cap: at
   most 63 argv entries total, i.e. `argv[0]` plus 62 arguments; `g_argv[63]`
   is set to NULL and any remaining command-line tokens are ignored):
   - Skip leading spaces/tabs; stop at NUL.
   - Compact in place with `write` and `read` pointers where `write` never
     passes `read`. Track quote state:
     - Toggle quote state on an unescaped `"` and do not copy the delimiter.
     - Count `n` consecutive backslashes before a `"`: emit `n` backslashes
       for `2n` (even) and toggle quote, or emit `n` backslashes plus a literal
       `"` for `2n+1` (odd); consume the `"`.
     - Backslashes not followed by `"` are copied literally.
   - Toggle quote state on quotes in the middle of a token too, so adjacent
     quoted segments behave per CRT rules; an empty `""` yields an empty
     string (NUL terminator), not a literal quote.
   - Record the output start before compaction; advance past the source
     delimiter *before* writing the NUL that ends the argument, so the next
     argument's source bytes are not overwritten (in-place safety observed in
     the spike).
4. Set the argv NULL terminator and pass the same `g_argc`/`g_argv` to
   `fun_startup_run` (weak reference unchanged) and `cli_main`.

Alternatives considered: copying into a second buffer (adds stack/heap and
risks freestanding stack probing; not needed because compaction is safe);
using `CommandLineToArgvW` (libc/ole32 dependency, breaks `-nostdlib`); fixing
only the leading-quote skip (leaves embedded quotes, escaped quotes and
backslashes wrong). Existing argv[0] unquoted termination at space/tab is
preserved.

### D2. Windows executable directory in UTF-8

In `arch/config/windows-amd64/env.c`, replace the `GetModuleFileNameA` body of
`fun_platform_get_executable_dir` with a wide-path implementation:

1. Keep the existing invalid-argument contract: return `-1` when `out_dir` is
   NULL, `buf_size < 2`, or `buf_size > (size_t)0x7FFFFFFF` (so the later
   `(int)buf_size` cast cannot become negative or overflow and defeat the
   no-truncation contract; `config` callers pass `CONFIG_PATH_MAX = 512`).
2. Query `GetModuleFileNameW(NULL, wide, capacity)` into a local wide buffer
   (for example `wchar_t wide[32768]`). Return `-1` if the query returns 0 or
   reports truncation (length at/over the wide capacity).
3. Strip the filename in UTF-16: find the last `\` or `/` in the wide path.
   If none exists, the directory is `.` (a preserved fallback kept for
   parity; a real running executable path always has a separator, so this
   branch is documented for inspection rather than claimed as a spec
   scenario). Otherwise terminate the wide string at that separator
   (excluding the separator). Intended preserved root behaviour: a drive-root
   path such as `C:\app.exe` becomes `C:` (matching the prior
   last-separator strip; no new normalization is added).
4. Query the required UTF-8 byte count with
   `WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL)`.
   Return `-1` on query failure or when the required count (including NUL)
   exceeds `buf_size`, *before* writing to `out_dir`, so the caller buffer is
   not partially written/truncated and canary bytes stay unchanged.
5. Convert with `WideCharToMultiByte(CP_UTF8, 0, wide, -1, out_dir,
   (int)buf_size, NULL, NULL)` after the `0x7FFFFFFF` bound above, and return
   `-1` on a zero/error result, otherwise `0`.

Alternatives considered: `GetModuleFileNameA` with `CP_UTF8` (not available;
always ANSI code page); `GetModuleFileNameW` then `WideCharToMultiByte` with
`CP_ACP` (still mojibake for non-ASCII); converting dynamically (no need with
the fixed wide buffer, and config's `CONFIG_PATH_MAX = 512` caps callers).

### D3. Windows startup regression test in `tests/process`

Add a Windows-only freestanding helper child and tests that run the real arch
startup parser:

- New helper source (for example `tests/process/startup_argv_child_windows-amd64.c`)
  defines both `int cli_main(int argc, const char **argv)` and a strong
  `void fun_startup_run(int argc, const char **argv)`:
  - `fun_startup_run` records the received argc and argv (copied into a fixed
    static snapshot; no allocation) so the weak reference in
    `arch/startup/windows-amd64/windows.c` resolves to it instead of staying
    NULL;
  - `cli_main` verifies its own argc/argv match the recorded
    `fun_startup_run` snapshot (count, every string, and `argv[argc] == NULL`),
    exits nonzero on any mismatch, and otherwise prints the deterministic
    transcript using only library primitives (`fun_console_*`,
    `fun_string_from_int`; no banned stdlib): `argc=<argc>`, `argv0=<argv[0]>`
    and one `arg=<argv[i]>` line per `i >= 1` (`arg=` distinguishes an empty
    argument). `cli_main` returns 0 on success.
- `tests/process/build-windows-amd64.bat` builds it beside `argv_child.exe` as
  `startup_argv_child.exe` with `-nostdlib -ffreestanding
  -Wl,--subsystem,console`, arch startup `windows.c`, memory, console,
  stringOperations/stringConversion (same freestanding pattern as
  `tests/freestanding`/`tests/stackprobe`) and `-lkernel32`. Keep build-script
  hygiene. The Linux build script needs no new helper because the startup
  parser is Windows-only.
- Extend `tests/process/test_process_seam.h` and the Windows seam with a hook
  that (a) resolves the sibling `startup_argv_child.exe` path and (b) runs
  the Windows startup checks, returning 1/0; the Linux seam returns 1/not
  applicable (or exposes an applicability predicate so the shared test reports
  pass on Linux without needing the helper).
- The Windows seam spawns the helper through `fun_process_spawn` (which always
  wraps the executable token in quotes, exercising quoted `argv[0]`) with the
  shared corpus: `hello world`, empty `""`, `say "hi"`, `a\"b`, `a\\\"b`,
  `a\\b c`, `a\\\\b c`, `C:\dir with space\` (emitted as an even backslash
  run before the closing quote and decoded back to one trailing backslash),
  `tab\there`, plain and metacharacters; compares stdout byte-for-byte with
  the expected transcript, including `argv0` equal to the helper path with no
  opening quote, and requires exit code 0 (so the `fun_startup_run` /
  `cli_main` comparison also passed).
- Add a quoted executable path-with-space case: copy the helper into a short
  ASCII temp directory whose name contains a space (reusing the existing
  temp-dir/copy/cleanup mechanism style from
  `test_process_argv_executable_space_check`), spawn it through
  `fun_process_spawn` with the corpus, verify `argv0` is the copied path
  without quotes and all arguments match, and clean up on every exit path.
  Non-ASCII argv is out of scope, so the temp path uses ASCII plus a space
  only.
- Add an unquoted `argv[0]` case through native `CreateProcessW` from the
  Windows seam, independent of whether the temp root contains spaces or
  non-ASCII:
  - copy the helper into a short temp directory (directory path need not be
    whitespace-free because it is not placed in the unquoted command-line
    token);
  - set `lpApplicationName` to the wide absolute copied helper path, and pass
    a mutable wide `lpCommandLine` that starts with a short, unquoted,
    whitespace-free ASCII token `startup_argv_child.exe` followed by arguments
    (for example `hello world` as a quoted argument and an empty `""`
    argument). Windows uses `lpApplicationName` to launch the copied helper,
    while the child's `GetCommandLineA` parses the unquoted token as
    `argv[0]`, so the expected `argv0` is exactly `startup_argv_child.exe`
    regardless of the host temp path;
  - capture stdout with an inheritable pipe: create the pipe with
    `CreatePipe` and make the read end non-inheritable with
    `SetHandleInformation`; set `STARTUPINFO.hStdOutput`/`hStdError` to the
    pipe write end and `STARTF_USESTDHANDLES`; call `CreateProcessW` with
    `bInheritHandles = TRUE`; close the write end in the parent right after
    spawn; loop `ReadFile` until EOF/`ERROR_BROKEN_PIPE`; wait with
    `WaitForSingleObject` and `GetExitCodeProcess`; compare the captured
    transcript byte-for-byte with the expected transcript (`argc`, `argv0`
    equal to `startup_argv_child.exe`, decoded arguments, and `fun_startup_run`
    agreement via `cli_main`'s nonzero-on-mismatch exit); close all pipe,
    process and thread handles on every exit path;
  - clean up the copied helper and temp directory on every exit path.
- Add an argument-cap case: spawn the helper with more than 62 arguments after
  the program name (for example 70 arguments, within the Windows command-line
  length limit) and verify exit code 0 and a transcript with `argc=63`,
  `argv[1..62]` equal to the first 62 arguments, and no 63rd argument line
  (helper also verifies `argv[63]` is NULL and fails if not), confirming
  remaining input is ignored.
- Shared `tests/process/test_process.c` adds a test entry that invokes the
  hook (reporting pass when not applicable on Linux), keeping existing tests
  unchanged. All Windows APIs stay in the Windows seam; the helper/shared test
  use only allowed fundamental headers.

### D4. Windows non-ASCII executable-directory test in `tests/config`

Add a Windows platform unit and child mode that executes the copied test
binary itself, mirroring the Linux env-fallback re-exec approach:

- Declare a platform hook in `tests/config/platform_tests.h` (for example
  `void fun_test_executable_dir_run(int argc, char **argv, int *passed, int
  *failed)`) and call it from `main()` **before** `fun_test_env_fallback_run`
  and before the suite banner, so a re-exec'd child exits before the
  env-fallback hook runs or prints anything. Update the comment in
  `platform_tests.h` to state this ordering, and update the stale "Runs
  first" comment above `fun_test_env_fallback_run(argc, argv, ...)` in
  `tests/config/test_config.c` so it no longer claims to run before the new
  hook. Implement the hook in a new
  Windows platform unit (for example `tests/config/test_exe_dir_windows-amd64.c`)
  and a no-op Linux implementation (new unit or existing Linux seam), updating
  both config build-script source lists only if a new source is added. A no-op
  Linux hook reports nothing.
- Child mode is selected only when `argc >= 2` and `argv[1]` is
  `--exe-dir-child`; any other invocation runs parent mode (covering the
  non-child path and preventing accidental recursion):
  - set an empty mock environment (`fun_arch_set_envp` with `{NULL}`) so only
    the INI can supply values;
  - call `fun_config_init` with an explicit short app name (for example
    `uapp`) and `fun_config_get_string(config, "greeting")`, expecting
    `hello` from `uapp.ini`;
  - assert `config.ini_path_valid` is true and `config.ini_path_buf` contains
    the UTF-8 directory path and `uapp.ini`;
  - compare `fun_platform_get_executable_dir` output against an independent
    `GetModuleFileNameW` + UTF-16 last-separator strip +
    `WideCharToMultiByte(CP_UTF8)` oracle in the child, covering filename
    stripped at last separator and exact UTF-8 directory bytes;
  - check buffer-too-small behavior: with a pre-filled canary buffer and
    `buf_size` equal to the UTF-8 directory path length excluding the NUL
    (and/or one less than the required size including NUL), require `-1` and
    that the canary bytes in `out_dir` are unchanged (no truncation); also
    check a buffer of the required size succeeds;
  - check invalid arguments return `-1`: NULL buffer, `buf_size` 0, `buf_size`
    1, and `buf_size` greater than `0x7FFFFFFF`;
  - the no-separator `.` fallback and drive-root `C:\app.exe` -> `C:` strip
    are preserved implementation details documented in D2 (not reachable as
    distinct real-executable test cases here, verified by source inspection);
  - print advisory per-check lines, flush and exit with the child failure
    count via native `ExitProcess` (or equivalent) so the parent sees a
    non-zero exit code on failure.
- Parent mode (Windows only, reported as counted result(s) via
  `fun_test_platform_report`):
  - resolve its own executable path with `GetModuleFileNameW`;
  - run a parent-mode executable-directory oracle check: call
    `fun_platform_get_executable_dir` on the parent test executable's own
    directory and compare the returned bytes against the independent wide
    oracle (`GetModuleFileNameW` + UTF-16 last-separator strip +
    `WideCharToMultiByte(CP_UTF8)`), verifying the normal/ASCII executable
    path strip (`C:\dir\sub\app.exe` -> `C:\dir\sub` semantics) in addition to
    the non-ASCII child case;
  - create a short non-ASCII temp directory under the system temp root, with a
    short name such as `café-日本` plus PID, keeping the full raw INI path
    `{dir}\uapp.ini` below the config module's 260-byte portable path limit
    and `CONFIG_PATH_MAX = 512`; if the resulting path cannot fit (e.g. a
    very long `TEMP`), report failure explicitly rather than silently
    skipping;
  - copy the running test executable into that directory (e.g. `cfgtest.exe`)
    and write `uapp.ini` containing `greeting = hello`; use library
    primitives where available and native wide file APIs (`CopyFileW`,
    `CreateDirectoryW`, `CreateFileW`/`WriteFile` or equivalent) in the
    Windows seam; no banned stdlib calls;
  - launch the copied executable with `CreateProcessW` with
    `lpApplicationName` set to the wide copied executable path and a mutable
    wide `lpCommandLine` containing the **quoted copied executable path
    followed by ` --exe-dir-child`** (so the child's CRT sees `argc == 2`
    with `argv[1] == "--exe-dir-child"` and enters child mode rather than
    recursing into parent mode), wait for termination and require exit code
    0;
  - remove the copied exe, INI and directory on every exit path, tolerating
    already-absent paths; leave no fixture behind if the child fails.
- No environment mutation, no cwd change, no shared-source platform
  conditionals; all Win32 headers stay in the `*_windows-amd64.c` unit.

### D5. Source policy and build-script hygiene

- Shared test sources (`tests/process/test_process.c`, `tests/config/test_config.c`,
  `platform_tests.h`, seam headers) stay platform-neutral; new Windows-only
  files use `*_windows-amd64.c` basenames and are the only places using
  `windows.h`/Win32 APIs.
- No banned C stdlib headers/calls in any new or edited test/helper source;
  use `fun_console_*`, `fun_memory_*`, `fun_string_*` and allowed system
  headers. `tests/process/startup_argv_child_windows-amd64.c` defines both
  `cli_main` and a strong `fun_startup_run` and links freestanding with arch
  startup.
- Build script edits (process Windows helper, any new config platform unit)
  follow existing compile conventions and `check-build-scripts.sh` hygiene
  (no trailing echo/printf/true or bare exit; explicit success/failure tails).

## Risks / Trade-offs

- [In-place compaction could corrupt the next argument] -> Advance past the
  delimiter before writing the argument NUL and keep `write <= read`; the
  probe corpus including a quoted executable path already matched all 9
  arguments; tests spawn the real helper with the full corpus.
- [Freestanding Windows startup must not pull in libc] -> Parser uses only
  pointer walking, no library calls, no allocation; helper built with
  `-nostdlib -ffreestanding` and arch startup; existing freestanding suites
  remain the link regression guard.
- [Non-ASCII fixture path exceeds config's 260-byte raw path limit or
  `CONFIG_PATH_MAX`] -> Use a short non-ASCII directory name, assert the raw
  INI path fits before creating the fixture, and report explicit failure if a
  long `TEMP` prevents it (never skip or use the drive root).
- [Child re-exec could recurse into the full suite] -> `CreateProcessW` gets
  a full `lpCommandLine` with the quoted exe path plus `--exe-dir-child` so
  the child's CRT yields `argc == 2`; child mode requires `argc >= 2` plus
  the flag, runs before `fun_test_env_fallback_run` and the banner, exits
  explicitly after checks, and only the parent reports the counted result;
  mirror the Linux env-fallback child pattern.
- [Test source policy rejects platform includes/conditionals] -> Keep all
  Windows APIs in `*_windows-amd64.c` units, helper/shared sources portable,
  no banned stdlib; QA runs the policy gate.
- [Config test copies the large test binary] -> Copying is cheap relative to
  suite runtime and exercises the real executable directory lookup, which an
  in-process injection cannot do; cleanup is unconditional/tolerant.

## Migration Plan

- No data or API migration; the changes are internal Windows arch fixes and
  tests. Rollback is reverting the two library files, test additions, build
  script edits and spec deltas; Linux is unaffected.
- QA/workflow expectations (not implementation tasks): full platform test
  matrix (`run-tests-windows-amd64.ps1` and `./run-tests-linux-amd64.sh`),
  format/build-script/test-source-policy gates, and the AGENTS.md pre-push
  checklist: re-vendor the updated tree into `../fundamental-cli` (removing
  stale vendored files), run `smoke-test-windows-amd64.bat` and
  `./smoke-test-linux-amd64.sh`, and commit/push the vendored files.
- Archive with `openspec archive windows-argv-and-exe-dir-utf8` after review,
  QA and security gates are satisfied; verify archived specs and commit/push
  the completed change.
