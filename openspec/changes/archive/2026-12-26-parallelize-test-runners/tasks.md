# Tasks

## 1. Windows parallel runner

- [x] 1.1 Convert `run-tests-windows-amd64.bat` to a thin wrapper that pushes
  into the repo root and invokes `powershell -NoProfile -File
  run-tests-windows-amd64.ps1`, propagating its exit code; verify `cmd /c
  run-tests-windows-amd64.bat` still drives the full suite.
- [x] 1.2 Create `run-tests-windows-amd64.ps1` that enumerates `tests/*`,
  derives the concurrency cap from the logical processor count, and compiles
  each buildable suite with `ForEach-Object -Parallel -ThrottleLimit N`,
  deleting each suite's stale `test.exe` inside that suite's directory before
  its build; verify every suite with a `build-windows-amd64.bat` compiles with
  no cross-suite output races and each compile streams its failed-stage
  diagnostic the moment its build completes (not deferred to the summary).
- [x] 1.3 Add the serial run phase (invoke `test.bat` when present, else
  `test.exe`), the two skip messages, and the per-suite failed-stage
  diagnostics, each streamed the moment its stage fails and collected as
  label+stage for the sorted summary; verify a mixed pass/fail/skip run
  classifies every suite the same as the serial script.
- [x] 1.4 Implement the aggregate summary (`passed=<n> failed=<n> skipped=<n>`,
  an alphabetically-ordered `Failed suites:` list, `All tests completed
  successfully`, `No test suite was run`) and the exit code; verify the
  summary line, `Failed suites:` format, skip messages, success/failure lines,
  and exit code match the serial runner.
- [x] 1.5 Wrap the compile fan-out in `try`/`finally` with job cleanup so a
  mid-run cancellation leaves no orphaned compile; verify Ctrl+C terminates all
  child jobs.

## 2. Linux parallel runner

- [x] 2.1 Edit `run-tests-linux-amd64.sh` to fan out the compile phase with a
  bounded job loop (`xargs -P"$(nproc)"`, or `&` + `wait -n`); each worker
  streams its per-suite diagnostic to stdout the moment its build completes
  and writes that suite's label and failed stage to its own file under a
  `mktemp -d` directory (not deferred to the aggregation step), deleting its
  suite's stale `test` binary inside that suite's directory before building;
  verify every suite with a `build-linux-amd64.sh` compiles and a failing
  compile is streamed immediately while still landing in the sorted summary.
- [x] 2.2 Add the serial run phase (`./test`), the two skip messages, and the
  per-suite failed-stage diagnostics, each streamed the moment its stage fails
  and recorded as label+stage for the aggregate; verify a mixed pass/fail/skip
  run matches the serial baseline.
- [x] 2.3 Implement the aggregate summary with an alphabetically-ordered
  `Failed suites:` list and the success/no-suite lines; verify format and exit
  code match a serial run.
- [x] 2.4 Add a `trap` on `INT`/`TERM`/`EXIT` that kills background jobs and
  removes the temp dir; verify cancellation leaves no orphaned compile or temp
  files.

## 3. Verification and measurement

- [x] 3.1 Run `run-tests-windows-amd64.bat` and `run-tests-linux-amd64.sh`
  end to end; verify the passed/failed/skipped counts and exit codes match a
  serial baseline and the "one red suite never hides another" behavior holds.
- [x] 3.2 Time the full parallel runner on Windows and Linux and record
  AFTER_WINDOWS and AFTER_LINUX in the Measurement table in design.md; compare
  them against the orchestrator's BEFORE baseline measured on the serial runner
  before implementation.

## Workflow follow-up

- The orchestrator backfills the real BEFORE/AFTER numbers into design.md's
  Measurement table (measured pre-implementation on the serial runner for
  BEFORE, post-implementation on the parallel runner for AFTER) before archive.
- Archive the change after implementation and review.