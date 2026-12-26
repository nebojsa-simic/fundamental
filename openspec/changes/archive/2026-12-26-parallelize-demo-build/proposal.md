# Proposal

## Why

`demos/` has 18 self-contained demos and no repository-wide build/run runner:
the only `demos/validate-demo.{sh,bat}` scripts validate source references in a
single directory and never build anything. There is no way to compile every
demo in one command, and building all 18 serially by hand is slow. A runner
that compiles every demo concurrently (bounded by the logical processor count)
and then runs the self-contained subset serially removes that serial wall-clock
cost without touching any per-demo build flags, source lists, or compiler.

## What Changes

- Add `run-demos-windows-amd64.ps1` — a PowerShell 7 runner that enumerates
  `demos/*`, compiles every demo that has the platform build script
  concurrently (bounded by the logical processor count), then runs a fixed,
  documented allowlist of self-contained demos serially, and reports a
  deterministic summary.
- Add `run-demos-windows-amd64.bat` — a thin `cmd /c` wrapper that invokes
  `pwsh -NoProfile -File run-demos-windows-amd64.ps1` (falling back to
  `powershell` 5.1 when `pwsh` is missing) and propagates its exit code.
- Add `run-demos-linux-amd64.sh` — the Linux equivalent of the same two-phase
  runner (parallel compile bounded by `nproc`, serial run, deterministic
  summary).
- The run allowlist is a hard-coded, commented constant in each runner naming
  the seven demos that run with no arguments, fixtures, input, network, or
  model (`console`, `logging`, `ini-config`, `gltf-parser`, `pem-inspect`,
  `trace`, `bignumber-calc`; binary names are `demo`/`demo.exe` except
  `pem-inspect` and `bignumber-calc`, which produce their own named binaries).
  Every other demo that has a build script for the platform is built but not
  run, and is counted skipped with a reason.
- Cancellation safety identical to the test-suite runners, so a mid-run Ctrl+C
  leaves no orphaned compile and no temporary result directory behind.

## Capabilities

### New Capabilities

- `demo-runner`: how the repository-wide demo runners discover demos, build
  them concurrently, run the self-contained allowlist serially, report a
  deterministic summary, and signal failure through their exit status.

### Modified Capabilities

None.

## Impact

- Affected code: `run-demos-windows-amd64.bat` (new, thin wrapper),
  `run-demos-windows-amd64.ps1` (new), `run-demos-linux-amd64.sh` (new).
- No change to any per-demo build script, gcc flag, source list, or compiler
  selection (always gcc, never cl/MSVC).
- `demos/validate-demo.{sh,bat}` is untouched.
- The `.bat` is CRLF; the `.sh` and `.ps1` are LF. `check-build-scripts.sh` is
  unaffected and stays green.
- Out of scope: running demos that need args/network/model/server, incremental
  compilation, parallelizing the run phase, and the fundamental-cli smoke
  tests.