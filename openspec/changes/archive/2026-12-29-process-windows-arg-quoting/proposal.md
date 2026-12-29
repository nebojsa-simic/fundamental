# Proposal: process-windows-arg-quoting

## Why

Issue #39: Windows `fun_process_spawn` copies each argument into the command
line unquoted and unescaped, so a child that parses its command line with the
MSVC CRT / `CommandLineToArgvW` rules does not receive the arguments the
caller supplied. A probe showed spaces splitting arguments, embedded `"` being
consumed as delimiters, an empty argument disappearing, and a path containing
a space being split with its trailing backslash left on a separate fragment;
once quoting is added, a trailing backslash before the closing quote must be
escaped so it still round-trips. Linux `execve` delivers the same `args`
array verbatim, so Windows behaviour diverges from the documented
cross-platform contract. Early command-line construction failure paths also
leak all four pipe handles created by spawn.

## What Changes

- Replace the Windows command-line builder in
  `arch/process/windows-amd64/process.c` with a quote/escape builder that
  follows MSVC CRT / `CommandLineToArgvW` rules, applied to every argument so
  each `args[i]` (`i >= 1`) reaches the child as exactly one verbatim argv
  entry. The executable token remains always enclosed in double quotes (as
  today, so paths with spaces work). Empty arguments are quoted; spaces, tabs
  and quotes trigger quoting; embedded quotes are escaped with `2n+1`
  backslashes followed by `"` for `n` backslashes immediately before a quote
  (`2n` backslashes plus `\"`); trailing backslashes inside quotes are
  emitted as `2n` backslashes before the closing quote for `n` trailing
  backslashes; arguments without whitespace or quotes are left unchanged.
- Check the size of the escaped output before accepting the command line;
  return `ERROR_CODE_BUFFER_TOO_SMALL` on overflow instead of truncating.
- Close all four pipe handles on every failure path after pipe creation,
  including command-line construction failures, executable-not-found and
  post-spawn handle-allocation failure (the post-spawn path also terminates
  the started process and closes process/thread handles).
- Clear `out->_handle` at the start of the shared `fun_process_spawn` wrapper
  in `src/process/process.c` (when `out` is non-NULL) before NULL checks and
  arch delegation, so every failure path on Windows and Linux leaves
  `_handle` NULL.
- Document the `args` and result-state contract in
  `include/fundamental/process/process.h` (including the `ProcessResult`
  struct comment): NULL-terminated array (`NULL` means no arguments),
  `args[0]` is the program name and is not delivered as an argument
  (`argv[1..]` receive `args[1..]`; child `argv[0]` is platform-defined),
  each `args[i]` (`i >= 1`) is delivered as one verbatim argument on all
  platforms (byte-exact for ASCII and characters representable in the
  Windows ANSI code page used by `CreateProcessA`; Windows non-ASCII
  conversion is out of scope), success is `ASYNC_PENDING` with `_handle`
  set, and failure results return `ASYNC_ERROR` synchronously with `_handle`
  NULL.
- Add tests in `tests/process`: a helper child executable built by both test
  build scripts that prints its received arguments, a shared ASCII argument
  corpus run on Windows and Linux (POSIX parity), a shared failed-spawn
  `_handle`-clearing test, and Windows checks for the exact 4096-byte
  boundary (including separator spaces), over-long command lines
  (`ERROR_CODE_BUFFER_TOO_SMALL`), no child started, and absence of handle
  leaks for builder and executable-not-found failures. Existing process tests
  remain in place.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `process`: adds requirements for verbatim per-argument delivery across
  platforms, Windows CRT quoting/escaping (including the executable token and
  escaped-length overflow handling), closing all pipe handles on spawn
  failure paths, clearing `out->_handle` on failed spawns, and the documented
  `args`/failure contract in `process.h`.

## Impact

- `arch/process/windows-amd64/process.c`: command-line builder, escaped-size
  check, pipe-handle cleanup on failure paths.
- `src/process/process.c`: clear `out->_handle` at shared wrapper entry before
  NULL checks and arch delegation (no success-path behavior change).
- `include/fundamental/process/process.h`: `ProcessResult` struct comment and
  `fun_process_spawn` contract documentation; no signature change.
- `tests/process/test_process.c`, `tests/process/test_process_seam.h`,
  `tests/process/test_process_seam_windows-amd64.c`,
  `tests/process/test_process_seam_linux-amd64.c`: shared quoting/parity and
  failed-spawn `_handle` tests, helper path resolution and Windows
  overflow/no-child/handle-leak checks.
- New `tests/process/argv_child.c` helper and both
  `tests/process/build-windows-amd64.bat` / `build-linux-amd64.sh` updated to
  build it alongside the test binary.
- No public ABI change, no `ProcessSpawnOptions` environment change, no
  Linux arch process implementation change, no changes to other modules.
