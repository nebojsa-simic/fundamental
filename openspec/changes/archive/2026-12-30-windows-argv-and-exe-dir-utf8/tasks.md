# Tasks

## 1. Windows startup argv parsing

- [x] 1.1 In `arch/startup/windows-amd64/windows.c`, replace the command-line
  parser with the in-place, freestanding MSVC CRT parser from design D1:
  skip leading whitespace; parse `argv[0]` with program-name rules (quoted
  name stripped and ended by the next `"` with literal backslashes; unquoted
  name ended by space/tab); parse subsequent arguments with quote toggling,
  `2n` backslashes before `"` -> `n` backslashes + quote toggle, `2n+1` ->
  `n` backslashes + literal `"`, literal backslashes otherwise, and empty
  `""` yielding an empty argument; compact in place with `write <= read` and
  advance past the source delimiter before writing the argument NUL; preserve
  the existing 63-entry cap and pass the same `argc`/`argv` to
  `fun_startup_run` and `cli_main`. Use no libc calls, allocation or platform
  headers. Verify by building and running the existing freestanding Windows
  suites that link `arch/startup/windows-amd64/windows.c`
  (`tests/freestanding` and `tests/stackprobe` `build-windows-amd64.bat` and
  their test executables) and by inspecting the parser against the D1 rules.

## 2. Windows executable directory in UTF-8

- [x] 2.1 In `arch/config/windows-amd64/env.c`, replace the
  `GetModuleFileNameA` implementation of `fun_platform_get_executable_dir`
  with the wide-path implementation from design D2: keep `-1` for a NULL
  `out_dir`, `buf_size < 2`, or `buf_size > (size_t)0x7FFFFFFF` (guard the
  oversized value before any `(int)buf_size` cast); query with
  `GetModuleFileNameW` into a wide buffer (e.g. `wchar_t wide[32768]`) and
  reject query failure/truncation; strip the filename at the last `\` or `/`
  in UTF-16 (excluding the separator), preserving the `.` no-separator
  fallback and the drive-root strip `C:\app.exe` -> `C:` as documented in
  D2; query the required UTF-8 byte count with
  `WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL)`; return
  `-1` without writing to `out_dir` when the count including NUL exceeds
  `buf_size`; convert with `WideCharToMultiByte(CP_UTF8, ...)` after the
  `0x7FFFFFFF` bound and return 0 on success or `-1` on conversion failure.
  Verify by building `tests\config\build-windows-amd64.bat` and running the
  existing `tests\config\test.exe` (suite remains green) and by inspecting the
  `0x7FFFFFFF` guard, strip, size-query and error branches against D2.

## 3. Windows startup argv regression tests

- [x] 3.1 Add `tests/process/startup_argv_child_windows-amd64.c` defining
  `int cli_main(int argc, const char **argv)` and a strong
  `void fun_startup_run(int argc, const char **argv)`. `fun_startup_run`
  SHALL resolve the weak reference from `arch/startup/windows-amd64/windows.c`,
  record the received argc and argv into a fixed static snapshot (no
  allocation), and `cli_main` SHALL verify its own argc/argv match that
  snapshot (count, every string and `argv[argc] == NULL`), exiting nonzero on
  any mismatch before printing success. On match `cli_main` SHALL print a
  deterministic transcript (`argc=<argc>`, `argv0=<argv[0]>`, and one
  `arg=<argv[i]>` line per `i >= 1`) using only library primitives and no
  banned stdlib; update `tests/process/build-windows-amd64.bat` to build it as
  `startup_argv_child.exe` with `-nostdlib -ffreestanding
  -Wl,--subsystem,console`, arch startup `windows.c`, memory, console and
  string sources plus `-lkernel32`, keeping build-script hygiene. Verify the
  Windows build script produces both `argv_child.exe` and
  `startup_argv_child.exe`, and run the startup helper directly with sample
  quoted/empty arguments to confirm the transcript format, the
  `fun_startup_run`/`cli_main` agreement and the freestanding link.
- [x] 3.2 Extend `tests/process/test_process_seam.h` and
  `tests/process/test_process_seam_windows-amd64.c` with the D3 hook that
  resolves the sibling startup helper, spawns it through `fun_process_spawn`
  with the quoted/empty/backslash corpus (including `hello world`, empty,
  `say "hi"`, `a\"b`, `a\\\"b`, `a\\b c`, `a\\\\b c`,
  `C:\dir with space\` covering the even backslash run before the closing
  quote, tab and metacharacters), compares stdout byte-for-byte with the
  expected transcript including quote-free `argv0`, and requires exit code 0
  (covering the linked `fun_startup_run` delivery). Add:
  - a copied-helper case in a short ASCII temp directory with a space that
    verifies the quoted executable path/argv0 and cleans up on every exit
    path;
  - an unquoted `argv[0]` case using native `CreateProcessW`: copy the helper
    into a short temp directory (directory path may contain spaces/non-ASCII),
    set `lpApplicationName` to the wide absolute copied helper path, and pass
    a mutable wide `lpCommandLine` starting with the short unquoted
    whitespace-free ASCII token `startup_argv_child.exe` followed by arguments
    (e.g. a quoted `hello world` and an empty `""`); capture stdout via an
    inheritable pipe (`CreatePipe` + `SetHandleInformation` on the read end,
    `STARTF_USESTDHANDLES` with `hStdOutput`/`hStdError`, `CreateProcessW` with
    `bInheritHandles = TRUE`, close the write end in the parent, `ReadFile`
    until EOF, `WaitForSingleObject`/`GetExitCodeProcess`), compare the
    captured transcript byte-for-byte (expected `argv0` is exactly
    `startup_argv_child.exe`, decoded arguments, `fun_startup_run` agreement),
    close all handles on every path, and clean up the copied helper/temp
    directory on every exit path;
  - an argument-cap case spawning the helper with more than 62 arguments
    after the program name (e.g. 70 arguments within the Windows
    command-line length limit), verifying exit code 0 and a transcript with
    `argc=63`, `argv[1..62]` equal to the first 62 arguments and no 63rd
    argument line (helper verifies `argv[63]` is NULL and exits nonzero
    otherwise).

  Make the Linux seam return not-applicable/yield pass. Add the shared test
  entry in `tests/process/test_process.c` and report pass on Linux when not
  applicable. Verify by building and running `tests/process` on Windows
  (`build-windows-amd64.bat`, `test.exe`; new startup tests pass and temp
  fixtures are cleaned up) and rebuilding/running `tests/process` on Linux
  (hook not applicable, existing tests stay green); inspect that shared
  sources contain no platform includes/conditionals or banned stdlib calls.

## 4. Windows non-ASCII executable-directory config test

- [x] 4.1 Add the config platform hook `fun_test_executable_dir_run(int argc,
  char **argv, int *passed, int *failed)` to `tests/config/platform_tests.h`
  and call it from `main()` **before** `fun_test_env_fallback_run` and before
  the suite banner, updating the comment in `platform_tests.h` to state this
  ordering and the stale "Runs first" comment above
  `fun_test_env_fallback_run(argc, argv, ...)` in `tests/config/test_config.c`
  so a re-exec'd child exits before the env-fallback hook runs or prints.
  Implement the Windows unit per design D4 (new
  `tests/config/test_exe_dir_windows-amd64.c` and a no-op Linux counterpart,
  adding new sources to the respective build scripts only if needed):
  - child mode is selected only when `argc >= 2` and `argv[1]` is
    `--exe-dir-child`; any other invocation runs parent mode (covering the
    non-child path and preventing recursion). In child mode, with an empty
    mock environment, check that `fun_config_init` +
    `fun_config_get_string(config, "greeting")` return `hello` from
    `uapp.ini`; assert `config.ini_path_valid` is true and
    `config.ini_path_buf` contains the UTF-8 directory path and `uapp.ini`;
    compare `fun_platform_get_executable_dir` output against an independent
    `GetModuleFileNameW` + UTF-16 last-separator strip +
    `WideCharToMultiByte(CP_UTF8)` oracle (filename stripped at last
    separator, exact UTF-8 bytes); check a pre-filled canary buffer with
    `buf_size` equal to the UTF-8 path length excluding the NUL returns `-1`
    with canary bytes unchanged (and a buffer of the required size succeeds);
    check invalid arguments return `-1` for NULL buffer, `buf_size` 0,
    `buf_size` 1 and `buf_size` greater than `0x7FFFFFFF`; flush and exit
    with the failure count (the `.` no-separator fallback and drive-root
    `C:\app.exe` -> `C:` strip are preserved inspection-only details in D2);
  - parent mode checks the parent test executable's own directory: compare
    `fun_platform_get_executable_dir` output against the independent wide
    oracle (`GetModuleFileNameW` + UTF-16 last-separator strip +
    `WideCharToMultiByte(CP_UTF8)`), covering the normal/ASCII strip
    (`C:\dir\sub\app.exe` -> `C:\dir\sub` semantics) in addition to the
    non-ASCII child case; then creates a short non-ASCII temp directory (e.g.
    `café-日本` plus PID) whose raw `{dir}\uapp.ini` path fits below the
    260-byte config path limit and `CONFIG_PATH_MAX`, copies the test exe
    there (`CopyFileW`), writes `uapp.ini` with `greeting = hello`, launches
    the copy via `CreateProcessW` with `lpApplicationName` set to the wide
    copied exe path and a mutable wide `lpCommandLine` containing the quoted
    copied exe path followed by ` --exe-dir-child` (child `argc == 2`),
    waits, requires exit code 0, reports counted results with
    `fun_test_platform_report`, and removes the copied exe, INI and directory
    on every exit path (tolerating absent paths); if the path cannot fit,
    reports failure explicitly rather than skipping. Keep Win32 APIs in the
    Windows seam, use no banned stdlib, and no shared-source platform
    conditionals. Verify by building/running `tests/config` on Windows
    (`build-windows-amd64.bat`, `test.exe`; the non-ASCII executable-directory
    cases pass and no fixture directory remains) and building/running
    `tests/config` on Linux (no-op hook, suite remains green).

## 5. Integration verification

- [x] 5.1 Run `openspec validate "windows-argv-and-exe-dir-utf8" --strict`
  and verify it exits clean with no errors or warnings.

## QA gate expectations

- Run the full platform test matrix (`run-tests-windows-amd64.ps1` and
  `./run-tests-linux-amd64.sh`) on the final tree and confirm every suite
  passes, including the new Windows startup argv and non-ASCII
  executable-directory config cases.
- Run `./check-format.sh` / `check-format.bat`,
  `./check-build-scripts.sh`, and the test-stdlib policy gates
  (`./check-test-stdlib.sh` / `check-test-stdlib.ps1`) and confirm they pass,
  including all new helper/seam sources.
- Follow the AGENTS.md pre-push checklist for `../fundamental-cli`: re-vendor
  the updated tree into `../fundamental-cli` (removing stale vendored files),
  run `smoke-test-windows-amd64.bat` / `./smoke-test-linux-amd64.sh`, and
  commit/push the updated vendored files. Result for this change: Windows
  smoke PASS 19/0; Linux smoke in the workspace consumer at HEAD `9bebc35`
  failed before the vendored library was used, due to unrelated consumer-side
  dependency-commands code; the same vendored library passes Linux smoke 21/0
  on consumer pre-dependency commit `5c2b577`. See "Pre-push gate evidence
  (consumer re-vendor)" below; consumer-side repair is tracked in
  fundamental-cli issues #9/#7, not in this change.
- Re-run `openspec validate "windows-argv-and-exe-dir-utf8" --strict` on the
  final tree.

## Workflow follow-up

- Archive the change with `openspec archive windows-argv-and-exe-dir-utf8`
  after review, QA and security gates are satisfied.
- Verify the archived specs and commit/push the completed change.

## Pre-push gate evidence (consumer re-vendor)

Pre-push gate limitation for this change: the workspace consumer
`C:\Users\nsimi\workspaces-win\fundamental-cli` is on branch `main` at HEAD
`9bebc35` ("Add dependency commands (#7)"), whose committed
dependency-commands code fails the Linux smoke test at `fun init` before the
newly vendored library is exercised. The vendored library itself is verified
by the Windows workspace smoke run and by a clean pre-dependency consumer copy
on Linux; no consumer repair was made in this change.

Evidence:

- Consumer: `C:\Users\nsimi\workspaces-win\fundamental-cli`, branch `main`,
  HEAD `9bebc35` ("Add dependency commands (#7)").
- Vendoring: `vendor-fundamental.bat` exited 0. The vendored files
  `vendor/fundamental/arch/startup/windows-amd64/windows.c` and
  `vendor/fundamental/arch/config/windows-amd64/env.c` have SHA-256 hashes
  matching the fundamental working copies. Changed symbols are present in the
  vendored copy: `windows.c` has the new parser using `GetCommandLineA` with
  the 63-entry cap; `env.c` uses `GetModuleFileNameW`.
- Smoke tests:
  - Windows: `smoke-test-windows-amd64.bat` in the workspace consumer -> PASS
    19/0.
  - Linux: `smoke-test-linux-amd64.sh` in the workspace consumer -> FAILED at
    `[INIT] Run: fun init` with
    `Error: fundamental: GitHub dependency file operation failed`. This is the
    consumer-side committed dependency-commands code in `9bebc35`, not this
    change; the failure occurs before the smoke test uses the vendored
    library.
- Base-commit comparison proving the failure is consumer-side:
  - clean `git archive HEAD` (`9bebc35`) consumer copy in a temp directory
    outside the workspace, run through the Linux smoke test -> same failure
    at `fun init`;
  - clean `git archive 5c2b577` consumer copy (commit before dependency
    commands) with this change's re-vendored fundamental copied into
    `vendor/fundamental` -> Linux smoke PASS 21/0;
  - Windows workspace consumer with this change's vendored library -> PASS
    19/0.
- Consumer issue references:
  - https://github.com/nebojsa-simic/fundamental-cli/issues/9 (Acceptance
    testing: dependency manifest coverage, open; includes both smoke tests
    after init/generator changes).
  - https://github.com/nebojsa-simic/fundamental-cli/issues/7 (Dependency
    commands; closed; introduced `9bebc35`).
  - No consumer repair was made in this change.
- Outcome: this change's pre-push verification passed on Windows (19/0); the
  Linux vendored library passes on the clean consumer pre-dependency commit
  `5c2b577` (21/0); the workspace consumer HEAD `9bebc35` Linux smoke failure
  is an unrelated consumer-side regression to be resolved in
  `fundamental-cli` (#9/#7).
