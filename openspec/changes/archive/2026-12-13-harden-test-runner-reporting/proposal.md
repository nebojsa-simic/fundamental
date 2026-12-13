# Proposal

## Why

GitHub issue #11
(https://github.com/nebojsa-simic/fundamental/issues/11) reported that
`tests/collections/build-linux-amd64.sh` compiled `test.c` without the console
module, so the link failed and `./run-tests-linux-amd64.sh` aborted at
`tests/collections`.

The link defect itself is already fixed on `main` by commit `fca61a3`
(change `linux-freestanding-hygiene`, tasks 1.6 and 1.7, which repaired 19
Linux test scripts the same way). It was re-verified during exploration:
`tests/collections` builds and all 14 checks pass, every test build script that
calls `fun_console_*` now links the console sources, and a full
`./run-tests-linux-amd64.sh` run completes in about 80 seconds and ends with
`All tests completed successfully`.

What is **not** fixed is the second half of the issue's evidence, and the same
class of silent skip is still live on both platforms.

- `run-tests-linux-amd64.sh` runs under `set -e`. That makes its own
  `if [ $? -ne 0 ]` compilation guard dead code: a failing build kills the
  script before `Compilation failed in <dir>` can print, and every later suite
  is skipped silently.
- `run-tests-windows-amd64.bat` prints its diagnostic and then `exit /b 1`, so
  it cuts the run off at the first failure too.
- Neither runner checks or reports a skip, so a suite that never ran is
  indistinguishable from one that passed.
- That gap hides a defect today. Five suites - `file_concurrent`,
  `file_durability`, `file_notification`, `file_overflow` and `file_page_size` -
  have Windows build scripts that deliberately do nothing but print
  `<suite> tests are Linux-only.` The runner then tries `.\test.exe`, gets
  `'.\test.exe' is not recognized as an internal or external command`, and
  never checks the status. A baseline run of `run-tests-windows-amd64.bat`
  printed that error five times and still ended with
  `All tests completed successfully` and exit 0.
- The unit of failure is also unreliable. Six test build scripts exit 0 even
  when the compiler fails, because their last command is an `echo` or, on
  Linux, an `if` without an `else`:
  `tests/json/build-windows-amd64.bat`,
  `tests/stream/build-windows-amd64.bat`,
  `tests/math/build-linux-amd64.sh` plus its `-avx2` and `-sse` variants, and
  `tests/stream/build-linux-amd64.sh`. Any runner that reasons about a suite
  without a test entry point - which this change must, to interpret the five
  Linux-only stubs - would read those masked failures as "nothing to run" and
  pass the run.

Issue #11 therefore cannot be closed defensibly until a failing, skipped or
never-run suite can no longer suppress or masquerade as the rest of the run.

## What Changes

- `run-tests-linux-amd64.sh` and `run-tests-windows-amd64.bat` execute every
  discovered suite, recording each outcome (`pass`, `build-fail`, `test-fail`,
  `skipped`) instead of stopping at the first failure. On Linux each stage runs
  in a subshell so a failure cannot leave the runner in the wrong directory; on
  Windows `pushd`/`popd` replaces an assumed `cd ..\..` and `pushd "%~dp0"`
  anchors the runner to its own directory.
- A suite whose build succeeds without producing a test entry point is
  reported as skipped and counted, never silently attempted. This is how the
  five Linux-only Windows stubs finally appear in the output.
- Suites with no build script for the platform are reported as skipped and
  counted; skipped is never a failure.
- Windows runs `test.bat` when a suite provides one, so `tests/path_type`'s
  three binaries are no longer reduced to one.
- Both runners print a per-suite failure line as it happens and an aggregate
  summary (`passed` / `failed` / `skipped`) after the last suite, and exit
  non-zero when any suite failed. A clean run still ends on
  `All tests completed successfully` with exit 0.
- The six test build scripts that mask a failed compile are fixed to propagate
  it (`|| exit 1` on Linux, an `errorlevel` check on Windows), so "no test entry
  point" can only mean "not applicable on this platform". This is the only
  per-suite build-script change in the proposal; the `demos/` tree has the same
  defect and is explicitly out of scope.
- A new `check-build-scripts.sh` lint, documented under *Lint Commands* in
  `AGENTS.md`, keeps both invariants enforced for future build scripts: no
  status-masking tail and no bare `exit`.
- `AGENTS.md` documents the aggregate behavior and the non-zero exit contract
  in both its *Build Commands* and *Test Commands* sections.

## Capabilities

### New Capabilities

- `test-suite-runner`: repository-wide contract for the platform test runners -
  suite discovery, build and test invocation, skip semantics, how failures are
  surfaced, how results aggregate into a summary, and the exit status callers
  may rely on.

### Modified Capabilities

- `build-script-hygiene`: adds the requirement that a test build script
  propagates a failed build (non-zero exit, no trailing command that masks it,
  no bare `exit` on Windows). This is the invariant that makes "no test entry
  point" mean "not applicable" rather than "the compiler failed quietly".

## Impact

- `run-tests-linux-amd64.sh`, `run-tests-windows-amd64.bat`,
  `check-build-scripts.sh` (new), `AGENTS.md`, and six build scripts under
  `tests/`: `tests/json` and `tests/stream` on Windows, `tests/math` (plus its
  `-avx2`/`-sse` variants) and `tests/stream` on Linux.
- No library source, header, or public API changes.
- Developer workflow: a failing suite no longer hides the rest. The exit status
  stays non-zero on any failure, so an existing "fail the build" wrapper keeps
  working. A clean run is unchanged at about 80 seconds; a red run now costs up
  to that full time instead of stopping early.