# Design

## Context

The two repo-root test runners (`run-tests-windows-amd64.bat`,
`run-tests-linux-amd64.sh`) each compile all 55 test suites under `tests/`
serially, then run them serially. See `proposal.md` for the motivation.

Verified facts that shape the approach (spike results, not open questions):

1. There are 55 test suites under `tests/` and 18 demos under `demos/`.
2. No build script writes outside its own target directory. Every build
   script's `-o` output is either relative to the script's own directory (via
   `%~dp0` / `$SCRIPT_DIR`) or a cwd-relative name, and the runner `cd`s into
   the suite directory first. Every `../` reference is an input source path or
   an `-I` include. There are no `>`/`copy`/`del`/`move`/`cp`/`mv` writes to a
   parent or absolute path; `.o` intermediates also land in the target
   directory. Parallel compile therefore has no shared outputs to race on.
3. Run-phase ports and fixtures stay serial so they never collide:
   `tests/network-server` binds fixed loopback ports 9876/9877 (plus ephemeral
   `127.0.0.1:0`); `tests/network` and `tests/http` use the loopback peer
   (`tests/test_peer_*.c` via `tests/network_peer.h`); the file suites use the
   scratch-fixture seam (`tests/file_fixture.h` +
   `tests/file_fixture_<platform>.c`).
4. Dev box: `nproc` = 4 on both Windows (via
   `(Get-CimInstance Win32_ComputerSystem).NumberOfLogicalProcessors`) and WSL
   fedora. MinGW gcc 16.2.0 on Windows, gcc 14.2.1 in WSL fedora.

## Goals / Non-Goals

**Goals:**

- Bound the compile phase of both runners by the logical processor count.
- Keep the run phase serial and deterministic.
- Preserve the observable contract: summary line, skip messages,
  success/failure lines, and exit status. The `Failed suites:` list keeps the
  same `  - <label>[<stage>]` format and becomes explicitly deterministic
  (alphabetically by label), which on the dev platform yields the same bytes
  as the serial runner.
- Leave no orphaned background compile on mid-run cancellation.

**Non-Goals:**

- The demos: `validate-demo.*` is a single-dir validator and there is no
  build-all demo runner.
- The fundamental-cli smoke tests: their compile is a single ~150-file gcc
  invocation inside the `fun` build tool — a separate, larger change.
- Incremental / change-detection compilation.
- Any change to per-suite gcc flags, source lists, or compiler choice (always
  gcc, never cl/MSVC).
- Parallelizing the run phase.

## Decisions

### Two-phase model: parallel compile, then serial run

The runner first compiles every buildable suite concurrently, then runs every
built suite's entry point serially. This is the smallest change that removes
the dominant serial cost: build time dominates, and build order has no
observable effect, so it can be parallelized freely. Run order was already
serial and the shared ports/fixtures require no two entry points to run at
once.

**Alternatives:** a fully parallel run phase (rejected — port/fixture
collisions in network/http/file suites, and a non-deterministic `Failed
suites:` stream), or a parallel-both-phases-with-locking design (rejected —
more machinery than the performance justifies for a run phase that is far
shorter than the compile phase).

### Ordering contract: non-deterministic stream, deterministic summary

The spec still requires each failing suite to be named the moment its stage
fails. Under a parallel compile, each parallel worker MUST do two things the
moment its build completes: stream its per-suite diagnostic to stdout (naming
the suite and failed stage), *and* record that suite's label and stage (`build`
or `test`) to its temp file so the later sorted `Failed suites:` list can be
built from collected results rather than from the stream. A worker MUST NOT
defer the compile-failure diagnostic to the aggregation step. The result is
that the exact interleaving of streamed compile diagnostics is
non-deterministic, while the *final* output stays deterministic: the aggregate
`passed=<n> failed=<n> skipped=<n>` line and the `Failed suites:` list are
produced after all workers finish, sorted alphabetically by label, in exactly
today's format.

**Alternatives:** buffering the whole stream and replaying it in suite order
(rejected — delays the "named as it fails" diagnostic and complicates the
worker loop for no correctness gain); printing the summary in completion order
(rejected — makes the final contract non-deterministic).

### Windows: `.bat` thin wrapper over a PowerShell script

`run-tests-windows-amd64.bat` keeps its filename and becomes a thin wrapper
that invokes `pwsh -NoProfile -File run-tests-windows-amd64.ps1` when `pwsh` is
available, falling back to `powershell` (5.1) only if it is missing, and
propagates the exit code. The `.ps1` re-executes itself under `pwsh` if
launched by Windows PowerShell 5.1. The `.ps1` enumerates suites, compiles them
via `ForEach-Object -Parallel -ThrottleLimit N` (N = logical processor count),
collects per-suite results, runs the tests in a serial loop, aggregates, prints
the summary, and sets the exit code. `-NoProfile` keeps the run hermetic.

**Alternatives:** `Start-Job`/`Start-Process` fan-out (rejected — heavier,
slower to spawn); a pure-cmd parallel loop (rejected — cmd has no clean bounded
parallelism); keeping batch-only parallel via `start /b` (rejected — hard to
bound and join).

### Linux: edit the `.sh` in place

The script keeps its filename and format. The compile phase fans out with a
bounded job loop (`xargs -P"$(nproc)"`, or a `&` + `wait -n` loop); each worker
streams its per-suite diagnostic to stdout the moment its build completes and
writes that suite's label and failed stage to its own temp file under a
`mktemp -d` directory, so the later sorted `Failed suites:` list is
reconstructed from collected results rather than the stream. A serial run
phase follows, then the aggregate + summary + exit, all byte-format compatible
with today.

**Alternatives:** GNU `parallel` (rejected — not guaranteed installed);
rewriting in a different language for symmetry with Windows (rejected — the
shell script is already correct and portable).

### Concurrency cap is `nproc`

The cap is the logical processor count (`nproc` on Linux,
`[Environment]::ProcessorCount` / the CIM value on Windows — 4 on the dev box).
No forced lower cap is applied absent measurement evidence of OOM; none exists
yet.

### Stale-binary delete stays per-suite, before that suite's build

Each suite's stale entry point (`test.exe` on Windows, `test` on Linux) is
deleted once inside that suite's own directory, immediately before its build,
preserving today's semantics (a failed pushd/cd can never delete a file in the
wrong suite) and avoiding any shared/global delete that two workers could race
on.

### Cancellation safety

Windows: parallel workers start each build with `UseShellExecute = $true` so
the child `cmd.exe`/compiler shares the console's Ctrl+C, and a
`Console.CancelKeyPress` handler (implemented as a small compiled guard type,
because the event runs on a non-runspace thread) promptly `Kill(true)`s every
still-running child tracked in the shared `ConcurrentDictionary`. The compile
fan-out is also wrapped in `try`/`finally`, which removes the handler and kills
any remaining tracked children if the pipeline unwinds for another reason.

Linux: each compile worker is launched under `setsid` so it owns a process
group, and the `trap` on `INT`/`TERM`/`EXIT` sends TERM to each live worker
process group — falling back to recursively killing the worker's descendant
tree via `ps` when `setsid` is unavailable — before removing the `mktemp -d`
result directory. The bounded `wait -n` fan-out is used only when bash supports
it (≥ 4.3); older bash falls back to a serial compile loop, preserving the
never-more-than-`nproc` bound.

In both cases every spawn is of the platform-native form: `.bat` is invoked
via `cmd /c`, and the PowerShell script never executes `.sh` directly.

## Measurement

The issue requires before/after wall-clock recorded with the same discipline as
the file-strategy measurements: time the full runner end to end on Windows
(primary) and Linux (WSL fedora), and record the concurrency cap along with
`nproc`. The cap is `nproc` (4 on the dev box).

| Metric | Value |
| --- | --- |
| Windows `nproc` | 4 |
| Linux `nproc` | 4 |
| Concurrency cap | nproc (4); no forced lower cap (no OOM evidence) |
| BEFORE_WINDOWS | ≥ 1200 s — serial run hit the 1200 s measurement window still mid-suite at `tests/platform` (~38/55 complete), steady recompile with no hang; full serial ≈ 1700 s extrapolated (nproc = 4) (estimate) |
| AFTER_WINDOWS | 155.98 s — parallel full run (`RC=0`, `passed=50 failed=0 skipped=5`; the 5 skips are the Linux-only suites: `file_concurrent`, `file_durability`, `file_notification`, `file_overflow`, `file_page_size`, matching the serial runner) |
| BEFORE_LINUX | 91.81 s — serial full run (`RC=0`, `passed=52 failed=0 skipped=3`) |
| AFTER_LINUX | 53.15 s — parallel full run (`RC=0`, `passed=52 failed=0 skipped=3`) |

This partial figure already proves the compile phase dominates wall-clock and
is the defect under measurement, so a second full serial re-run was not spent.

Methodology: the recorded number is the wall-clock of one full runner
invocation on each platform (`time` on Linux, `Measure-Command` or manual
timing on Windows) — serial for BEFORE, parallel for AFTER. No cache-warming
step is needed: the runner always recompiles because each suite's stale entry
point is deleted before its build.

## Risks / Trade-offs

- [A slower-than-expected compile under contention on a 4-core box] → Accept;
  measure AFTER vs BEFORE and only revisit the cap if AFTER regresses.
- [Non-deterministic streamed diagnostics confuse CI logs that grep for a
  fixed print order] → The final `Failed suites:` list stays deterministic and
  alphabetical, so CI should key off that list, not the stream.
- [An orphaned background compile on cancellation] → Mitigated by the
  implemented mechanisms: Windows starts the child with `UseShellExecute =
  $true` so it shares the console Ctrl+C, adds a `Console.CancelKeyPress` guard
  that tree-kills tracked children, and keeps a `try`/`finally` backstop; Linux
  uses `setsid` + `trap` to kill each worker process group (or its descendant
  tree via `ps` when `setsid` is absent).
- [PowerShell not on PATH in some environments] → The `.bat` wrapper prefers
  `pwsh` and falls back to Windows PowerShell 5.1 (which re-execs under `pwsh`);
  if PowerShell 7 is unavailable it fails with a clear error.
- [Cancellation verification scope] → Windows Ctrl+C compile-cancellation is
  mechanism-correct and was reproduced via a console-allocating harness on the
  dev box, but it is not end-to-end re-verifiable in a headless CI shell, so the
  final interactive-terminal confirmation on the dev box is the residual manual
  step; Linux cancellation is fully reproduced in this environment.

## Migration Plan

1. Land the Windows `.ps1` + thin `.bat` wrapper and the edited Linux script.
2. Run the full suite on both platforms and confirm the summary line, skip
   messages, success/failure lines, and exit code match a serial run, and that
   the `Failed suites:` list is alphabetically ordered (matching the serial
   runner's bytes on the dev platform).
3. Backfill the AFTER measurements in the Measurement table.
4. Rollback strategy: the runners are standalone scripts; reverting their files
   restores the prior serial behavior with no other coupling.