# Proposal: windows-argv-and-exe-dir-utf8

## Why

Two pre-existing Windows arch-layer defects surfaced during the
dependency-commands QA (QA-R1-04 and QA-R1-05, fundamental-cli issues #7/#9
follow-ups):

1. `arch/startup/windows-amd64/windows.c` stores each argv pointer before it
   skips a leading `"`. Quoted arguments keep their opening quote, and an empty
   quoted argument `""` becomes a literal `"`, breaking quoted paths with
   spaces and empty arguments in Windows CLIs.
2. `arch/config/windows-amd64/env.c` `fun_platform_get_executable_dir` uses
   `GetModuleFileNameA` (ANSI code page). When the executable lives in a
   non-ASCII directory, the returned path is mojibake and config cannot find or
   write `{app_name}.ini` beside the executable.

Both defects are in the Windows arch layer and have no effect on Linux, so
Windows needs regression coverage that exercises the real entry point and a
real non-ASCII executable directory.

## What Changes

- Replace the Windows startup command-line parser with quote/backslash parsing
  that follows MSVC CRT command-line rules: strip quotes, parse `""` as an
  empty argument, handle `2n` backslashes before `"` as `n` backslashes plus a
  quote toggle and `2n+1` backslashes before `"` as `n` backslashes plus a
  literal quote, parse argv[0] per Windows program-name rules (a quoted
  program name ends at the next `"` with no escapes), and preserve the
  existing freestanding/no-libc and in-place behavior and static argument
  capacity. Both `fun_startup_run` and `cli_main` receive the parsed argv.
- Replace the ANSI executable-directory lookup in
  `arch/config/windows-amd64/env.c` with `GetModuleFileNameW` plus
  `WideCharToMultiByte(CP_UTF8, ...)`, stripping the filename and last
  separator in UTF-16 as before, returning the directory as UTF-8, and
  returning `-1` without truncating when the UTF-8 result does not fit the
  caller's buffer.
- Add Windows regression tests:
  - a freestanding startup helper child spawned through `fun_process_spawn`
    that reports its parsed argv[0] and arguments, verifying a quoted
    executable path and quoted/empty/backslash argument corpus through the
    real arch startup entry point;
  - a Windows config platform test that copies the test binary into a short
    non-ASCII temporary directory beside a fixture INI, re-executes it in a
    child mode through native Windows process APIs, and verifies
    `fun_config_init`/`fun_config_get_string` load the INI via the UTF-8
    executable directory.
- Update affected test build-script source lists; keep test sources
  compliant with the test source policy (no platform `#ifdef` in shared test
  sources, no banned C stdlib headers or calls).
- As a final workflow/QA expectation (not an implementation task), re-vendor
  the updated library into `../fundamental-cli`, run its Windows and Linux
  smoke tests, and commit/push the vendored files.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `startup-framework`: adds requirements for Windows arch startup
  command-line parsing of argv[0] and quoted/empty/escaped arguments, including
  delivery of the parsed arguments to startup and `cli_main`.
- `config`: adds requirements that the Windows executable directory is
  resolved and returned as UTF-8 (preserving strip/error/buffer behavior) so
  INI files beside a non-ASCII executable directory are found and loaded.

## Impact

- `arch/startup/windows-amd64/windows.c`: in-place MSVC CRT-style command-line
  parser; no libc or dynamic allocation introduced; public/startup API
  unchanged.
- `arch/config/windows-amd64/env.c`: `fun_platform_get_executable_dir` switched
  from ANSI to UTF-16 + UTF-8 conversion; signature and return contract
  unchanged (`0` on success, `-1` on error or buffer too small).
- `tests/process`: Windows startup helper child and shared/seam test coverage;
  `build-windows-amd64.bat` updated for the helper.
- `tests/config`: Windows non-ASCII executable-directory re-exec test and
  hook/build-script updates for the Windows platform unit (with a Linux no-op
  where needed).
- No public API, error code, Linux behavior, host CRT floor, Windows non-ASCII
  argv conversion, other ANSI Windows API or `fun_process_spawn` quoting
  changes. Full test matrix, policy/format gates and vendoring belong to QA.
