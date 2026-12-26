# Tasks

## 1. Windows parallel runner

- [x] 1.1 Create `run-demos-windows-amd64.ps1` that enumerates `demos/*`,
  derives the concurrency cap from the logical processor count, and compiles
  each demo that has `build-windows-amd64.bat` with
  `ForEach-Object -Parallel -ThrottleLimit N`, deleting each demo's stale
  binary inside that demo's directory before its build; verify every demo with
  a `build-windows-amd64.bat` compiles with no cross-demo output races and each
  compile streams its failed-stage diagnostic the moment its build completes.
- [x] 1.2 Add the hard-coded, commented run allowlist (the seven self-contained
  demos and their binary-name exceptions) plus the serial run phase that
  prefers `demo.exe`, else `<demo-name>.exe`; verify the seven allowlisted
  demos run to exit 0 and the other eleven are counted skipped with a reason,
  not run. Built demo binaries are gitignored, so the runner leaves the tree
  clean without any post-run delete.
- [x] 1.3 Implement the aggregate summary (`=== Demo summary ===`, an
  alphabetically-ordered `Failed demos:` list of `  - demos/<demo>[<stage>]`,
  `passed=<n> failed=<n> skipped=<n>`, `All demos completed successfully`,
  `No demo was run`) and the exit code; verify a mixed pass/fail/skip run
  classifies every demo correctly and exits non-zero only when something
  failed.
- [x] 1.4 Wrap the compile fan-out in `try`/`finally` with job cleanup and a
  `Console.CancelKeyPress` guard (Add-Type) that tree-kills tracked children;
  verify Ctrl+C terminates all child compiles and leaves no orphaned `gcc`.
- [x] 1.5 Create `run-demos-windows-amd64.bat` as a thin `cmd /c` wrapper that
  revisits the repo root, invokes `pwsh -NoProfile -File
  run-demos-windows-amd64.ps1` (falling back to `powershell` 5.1 when `pwsh` is
  missing), and propagates the exit code, with CRLF line endings; verify `cmd
  /c run-demos-windows-amd64.bat` drives the full build+run from a different
  working directory.

## 2. Linux parallel runner

- [x] 2.1 Create `run-demos-linux-amd64.sh` that enumerates `demos/*`, fans the
  compile phase out with a bounded `&` + `wait -n` job loop capped at `nproc`
  (serial fallback below bash 4.3), each worker streaming its per-demo
  failed-stage diagnostic the moment its build completes and writing the demo's
  label and stage to its own file under a `mktemp -d` directory; verify every
  demo with `build-linux-amd64.sh` compiles and a failing compile is streamed
  immediately while still landing in the sorted summary.
- [x] 2.2 Add the same commented run allowlist and the serial run phase that
  prefers `./demo`, else `./<demo-name>`; verify the seven allowlisted demos run
  to exit 0 and the seven built-but-not-run demos are counted skipped with a
  reason. Built demo binaries are gitignored, so the runner leaves the tree
  clean without any post-run delete.
- [x] 2.3 Implement the aggregate summary with the alphabetically-ordered
  `Failed demos:` list, the `passed=<n> failed=<n> skipped=<n>` line, and the
  `All demos completed successfully` / `No demo was run` lines; verify format
  and exit code match the Windows runner.
- [x] 2.4 Add a `trap` on `INT`/`TERM`/`EXIT` that `setsid`-group-kills
  in-flight workers (with a no-`setsid` descendant-tree kill via `ps`) and
  removes the temp dir; verify cancellation leaves no orphaned compile or temp
  files. The file must be LF.

## 3. Verification and measurement

- [x] 3.1 Run `run-demos-windows-amd64.bat` and
  `run-demos-linux-amd64.sh` end to end; verify Windows builds all 18 demos and
  Linux builds the 14 that have a Linux build script, both run the seven
  allowlisted demos to `passed=7 failed=0 skipped=11` (Windows skipped: 11
  built-not-run; Linux skipped: 7 built-not-run + 4 no-build-script), exit 0,
  and a deliberately-broken demo build is reported `failed` (not `skipped`)
  without hiding the others.

- [x] 3.2 Record the AFTER_WINDOWS / AFTER_LINUX wall-clock of the full
  parallel build on both platforms and backfill them into the Measurement table
  in design.md; compare against the orchestrator's BEFORE_WINDOWS /
  BEFORE_LINUX baseline captured on a serial build of every demo with the
  platform build script (18 on Windows, 14 on Linux).

## Workflow follow-up

- The orchestrator backfills the real BEFORE/AFTER numbers into design.md's
  Measurement table (BEFORE measured pre-implementation on a serial build of
  every demo with the platform build script — 18 on Windows, 14 on Linux;
  AFTER measured post-implementation on the parallel runner) before archive.
- Confirm `check-build-scripts.sh` and `check-format.sh` stay green (no build
  script or tracked-source change is expected).
- Archive the change after implementation and review.