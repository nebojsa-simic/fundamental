# Tasks

## 1. Linux runner

- [x] 1.1 Rewrite the control flow of `run-tests-linux-amd64.sh`: replace
  `set -e` with `set -u`, guard the initial `cd "$SCRIPT_DIR"` with a
  diagnostic and non-zero exit, iterate `tests/*/`, print suite names
  canonically as `tests/<suite>` (no trailing slash), and build each suite in
  its own subshell
  (`if ! ( cd "$test_dir" && rm -f ./test && bash ./build-linux-amd64.sh ); then`).
  Verify the script parses (`wsl -e bash -n run-tests-linux-amd64.sh` exits 0)
- [x] 1.2 Finish the per-suite flow in `run-tests-linux-amd64.sh`: run the test
  stage in a second subshell so a build failure and a test failure are
  attributed separately (`FAILED (build) tests/<suite>` vs
  `FAILED (test) tests/<suite>`), skip and count a directory with no
  `build-linux-amd64.sh`, skip and count a suite whose build succeeded but left
  no `./test`, and continue instead of exiting. Verify a green run prints
  `Compiling tests in tests/<suite>` for every suite it builds (that is, every
  suite with a build script) and that `tests/path_type` still runs all three of
  its binaries
- [x] 1.3 Add the aggregate summary and exit status to
  `run-tests-linux-amd64.sh`: after the last suite print the failure list
  (every entry, not just the last), a `passed=<n> failed=<n> skipped=<n>` line,
  then `All tests completed successfully` only when the failure count is zero,
  and exit 1 when any suite failed. Verify a green run exits 0 with the success
  line last and the summary immediately above it, and that the probe run in
  task 1.4 exits 1 with the failure list printed before the counts
- [x] 1.4 Prove aggregation in WSL with throwaway probes, then delete them:
  `tests/aaa_runner_probe` (build script exits 1),
  `tests/aab_runner_probe` (builds a `test` that exits 1) and
  `tests/zzz_runner_probe` (builds a `test` that exits 0). Run
  `./run-tests-linux-amd64.sh` and verify it reports one build failure and one
  test failure **both listed in the summary**, reports `zzz_runner_probe` as
  passed, exits 1, and does not stop early. Verify `git status --short tests/`
  lists only the probe directories before deleting them, and is empty afterwards
- [x] 1.5 Prove the second skip reason on Linux: add `tests/aac_stub_probe`
  whose `build-linux-amd64.sh` exits 0 and produces no `test`, run the suite,
  and verify it is reported as skipped and counted, that the run still exits 0,
  and that the skipped total is 3 (archive, compression, probe). Delete the
  probe afterwards
- [x] 1.6 Prove the missing-script skip reason in the same green run as task
  5.1: verify `tests/archive` and `tests/compression` are reported as skipped,
  that `Compiling tests in tests/archive` does not appear in the output, that
  the skipped total is exactly 2, and that the exit status is 0

## 2. Windows runner

- [x] 2.1 Rewrite `run-tests-windows-amd64.bat` to mirror the Linux runner:
  anchor the runner with a checked `pushd "%~dp0"`, keep `setlocal
  enabledelayedexpansion`, skip and count a directory without
  `build-windows-amd64.bat`, replace `cd "%%d"` / `cd ..\..` with checked
  `pushd` / `popd` so the working directory is restored on every path, delete
  `test.exe` by absolute path before entering the suite so a failed `pushd`
  cannot touch the wrong directory, and record a build failure in the failure
  list instead of exiting. Verify the final summary is reached and that
  `git ls-files --eol run-tests-windows-amd64.bat` reports `i/lf` and `w/crlf`
- [x] 2.2 Finish `run-tests-windows-amd64.bat`: run `test.bat` when present and
  otherwise `test.exe`, skip and count a suite that has neither, record a test
  failure without exiting, then print the failure list (every entry via
  `for %%f in (!FAILED!) do`), a `passed=<n> failed=<n> skipped=<n>` line,
  `All tests completed successfully` and `exit /b 0` when clean, or `exit /b 1`
  when any suite failed. Verify a green run exits 0 with the success line last
  and the summary immediately above it, and that the probe run in task 2.3
  exits 1 with the failure list printed before the counts
- [x] 2.3 Prove aggregation and skipping on Windows with throwaway probes, then
  delete them: `tests\aaa_runner_probe` (build script exits 1),
  `tests\aab_runner_probe` (builds a `test.exe` that exits 1),
  `tests\zzz_skip_probe` (contains only `build-linux-amd64.sh`, so Windows must
  skip it) and `tests\zzz_testbat_probe` (builds a failing `test.exe` plus a
  passing `test.bat`, so the run must pass it through `test.bat`). Verify both
  failures are named and listed in the summary, the `test.bat` probe counts as
  passed, the exit status is non-zero, and the run reaches the summary. In that
  run the five Linux-only stubs and `zzz_skip_probe` are counted, so the
  skipped total SHALL be exactly 6. Batch enumerates in filesystem order, so
  assert what was reported, not the order. Verify `git status --short tests/`
  lists only the probe directories before deleting them, and is empty afterwards

## 3. Build-script failure propagation

- [x] 3.1 Fix the two Windows build scripts that mask a failed compile:
  `tests/json/build-windows-amd64.bat` and
  `tests/stream/build-windows-amd64.bat` must exit non-zero after a failed
  `gcc` (and after `strip` in `stream`) instead of reaching their success
  message, and must end on an explicit `exit /b 0` after it so the lint in task
  3.4 has a reachable zero-match state. Verify by temporarily renaming one
  source file in each suite, running `build-windows-amd64.bat`, and confirming a
  non-zero exit; restore the file and confirm the build succeeds again
- [x] 3.2 Fix the Linux build scripts that mask a failed compile:
  `tests/math/build-linux-amd64.sh`, `tests/math/build-linux-amd64-avx2.sh` and
  `tests/math/build-linux-amd64-sse.sh` (their trailing
  `if [ $? -eq 0 ]; then echo ...; fi` exits 0 when `gcc` failed), and
  `tests/stream/build-linux-amd64.sh` (trailing `echo`s after `gcc`/`strip`).
  Each must propagate the failure and end on an explicit `exit 0`. Verify each
  of the four by temporarily renaming one of its own source files, running that
  script by name (`bash build-linux-amd64.sh`, `bash
  build-linux-amd64-avx2.sh`, `bash build-linux-amd64-sse.sh`), and confirming a
  non-zero exit; restore and confirm all three math build scripts and the
  stream suite build and pass in WSL
- [x] 3.3 Verify the return-control half of the invariant: no test build script
  contains a bare `exit`
  (`grep -rnE --include=build-windows-amd64*.bat "^[[:space:]]*exit([[:space:]]|$)" tests | grep -v "exit /b"`
  prints nothing). This passes today (25 of the 52 `build-windows-amd64.bat`
  scripts use `exit /b`, the rest end on `strip`, `if %ERRORLEVEL%` or a
  compiler invocation, and none uses a bare `exit`) and is now also enforced by
  `check-build-scripts.sh`
- [x] 3.4 Add the lint and run it, with these rules: a POSIX test build script
  without an executed `set -e` fails if its last non-empty line (after
  stripping indentation and CR) is `echo`, `printf`, `true`, `:`, `rm`, `mv`,
  `cp`, `fi`, or `if ... fi`; a Windows test build script fails on the same
  tails and on a bare `exit` (matched case- and whitespace-insensitively). The
  lint is `check-build-scripts.sh`, documented in the `AGENTS.md` *Lint
  Commands* section, and it fails when it audits zero files. Verified: before
  tasks 3.1/3.2 it reports exactly the six scripts named in D9; afterwards it
  reports `Build-script check passed (110 scripts audited)`. Verified against
  adversarial fixtures that an indented `echo`, a multi-line `if ... fi`,
  `printf`, `true`, a `set -e` inside a comment, and a bare `exit` are all
  caught, while a `set -e` script ending in `echo` and a `strip` tail are not

## 4. Documentation

- [x] 4.1 Update `AGENTS.md`: in *Build Commands*, state that both runners
  execute every suite even after a failure, print a passed/failed/skipped
  summary and exit non-zero if any suite failed; in *Test Commands*, replace
  "run all test suites sequentially" with the same aggregate description so the
  two sections cannot disagree. Verify that the `passed=`/`failed=`/`skipped=`
  labels appear in both the Linux and Windows summary output and that the two
  platforms print the same labels

## 5. Integration validation

- [x] 5.1 Run the full Linux suite in WSL (`./run-tests-linux-amd64.sh`) and
  verify the summary reports zero failures and a skipped total of exactly 2,
  that the skipped suites are exactly `tests/archive` and
  `tests/compression`, that the exit status is 0, and that
  `All tests completed successfully` is the last line
- [x] 5.2 Run the full Windows suite (`run-tests-windows-amd64.bat`) and verify
  the summary reports zero failures and a skipped total of exactly 5, that the
  skipped suites are exactly `file_concurrent`, `file_durability`,
  `file_notification`, `file_overflow` and `file_page_size`, that no
  `'.\test.exe' is not recognized` line appears, and that the exit status is 0
- [x] 5.3 Verify `git status --short` reports no build artifacts or probe
  directories, `git ls-files --eol run-tests-windows-amd64.bat` reports
  `i/lf`/`w/crlf`, `git ls-files -s run-tests-linux-amd64.sh` and
  `git ls-files -s check-build-scripts.sh` both report `100755`, and run
  `openspec validate harden-test-runner-reporting --strict`

## Workflow follow-up

- Run the `AGENTS.md` pre-push gate: vendor into `../fundamental-cli`
  (`./vendor-fundamental.sh` on Linux/Git Bash) and run **both**
  `smoke-test-windows-amd64.bat` and `./smoke-test-linux-amd64.sh`, recording
  both results.
- Archive the change with `openspec archive` after review, QA and security
  review are green.
- Commit and push the change, then post the verification evidence on GitHub
  issue #11 and close it.