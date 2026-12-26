# Design

## Context

`demos/` has 18 demos and no repository-wide build/run runner today:
`demos/validate-demo.{sh,bat}` only validates source references in a single
directory. See `proposal.md` for the motivation. This change adds a demo
runner that mirrors the two-phase architecture of the just-landed test-suite
runners (`run-tests-windows-amd64.ps1`, `run-tests-linux-amd64.sh`), applied to
`demos/` instead of `tests/`.

Verified facts that shape the approach (spike results, not open questions):

1. The 18 demos are: `batch-renamer`, `bignumber-calc`, `console`,
   `gguf-probe`, `github-fetch`, `gltf-parser`, `gpt-demo`, `gzip-decompress`,
   `ini-config`, `log-analyzer`, `logging`, `meta-probe`, `network-server`,
   `object-pool`, `pem-inspect`, `shutdown`, `trace`, `untar`. All 18 have
   `build-windows-amd64.bat`; 14 also have `build-linux-amd64.sh`. The four
   with no Linux build script are `gguf-probe`, `gzip-decompress`,
   `meta-probe`, `untar`.
2. No demo build script writes outside its own directory (verified by grepping
   every `demos/*/build-*.{bat,sh}`): all `-o` outputs are
   `%SCRIPT_DIR%...`/`$SCRIPT_DIR/...` or cwd-relative, and every `../` path is
   an input (`../../src|arch`, `-I ../../include`). Parallel compile therefore
   has no shared outputs.
3. The run allowlist was verified empirically by building and running on
   Windows. Seven demos build (exit 0) AND run (exit 0) with no arguments,
   fixtures, input, network, or model: `console`, `logging`, `ini-config`
   (loads its checked-in `ini-config.ini`), `gltf-parser` (reads the checked-in
   `Sponza.gltf`), `pem-inspect` (defaults to the checked-in `sample.pem`),
   `trace` (freestanding; prints a span table and exits 0), and
   `bignumber-calc` (self-contained; `int main(void)`, runs with no arguments).
   Binary names are `demo`/`demo.exe` EXCEPT `pem-inspect` and `bignumber-calc`,
   which produce `pem-inspect`/`pem-inspect.exe` and
   `bignumber-calc`/`bignumber-calc.exe`.
4. The remaining 11 demos are built but NOT run, grouped by reason: blocking
   server — `network-server`, `object-pool`; waits for Ctrl+C — `shutdown`;
   needs command-line arguments — `batch-renamer`, `log-analyzer`,
   `gzip-decompress`, `untar`; needs network — `github-fetch`; needs model
   files — `gguf-probe`, `meta-probe`, `gpt-demo` (gpt-demo's fixture-free
   invocation prints usage and exits non-zero).
5. Dev box: `nproc` = 4 on both Windows and WSL fedora. MinGW gcc on Windows,
   gcc 14.2.1 in WSL fedora.

## Goals / Non-Goals

**Goals:**

- Build every demo under `demos/` in one command, with the compile phase
  bounded by the logical processor count.
- Run the fixed allowlist of self-contained demos serially and
  deterministically.
- Report a deterministic `=== Demo summary ===` block (failed list, counts,
  success/failure lines) and reflect the whole run in the exit status.
- Leave no orphaned background compile on mid-run cancellation.

**Non-Goals:**

- Editing `demos/validate-demo.*` — it is a single-dir validator and out of
  scope.
- Running demos that need args/network/model/server — they are built only.
- Incremental / change-detection compilation.
- Any change to per-demo build scripts, gcc flags, source lists, or compiler
  choice (always gcc, never cl/MSVC).
- Parallelizing the run phase.
- The fundamental-cli smoke tests.

## Decisions

### Two-phase model: parallel compile, then serial run

The runner first compiles every demo that has the platform build script
concurrently (bounded by the processor count), then runs the allowlist
serially. Build time dominates and build order has no observable effect, so
the compile phase can be parallelized freely; the run phase stays serial for
byte-stable output and because the run set is tiny.

**Alternatives:** a fully parallel run phase (rejected — a non-deterministic
summary stream for no measurable win); a parallel-both-phases-with-locking
design (rejected — more machinery than the seven-demo run phase justifies).

### Ordering contract: streamed diagnostics, deterministic summary

Each demo's diagnostic is streamed the moment its build or run fails, naming
the demo and the failed stage, and each worker records the demo's label and
stage (`build` or `run`) to its own temp file so the later `Failed demos:`
list is built from collected results rather than the stream. The exact
interleaving of streamed compile diagnostics is therefore non-deterministic,
while the final output — the `Failed demos:` list, sorted alphabetically by
label, and the `passed=<n> failed=<n> skipped=<n>` line — is deterministic.

**Alternatives:** buffering the whole stream and replaying it in demo order
(rejected — delays the "named as it fails" diagnostic); printing the summary
in completion order (rejected — makes the final contract non-deterministic).

### The run allowlist is a hard-coded, commented constant

Each runner carries a constant listing the seven runnable demos (with each
demo's binary name), plus the skip reasons for the eleven non-runnable demos
(blocking server, waits for Ctrl+C, needs args, needs network, needs model
file). This makes the
"built but not run" classification explicit and keeps the run phase from
guessing which demos are safe to run. A demo built but not in the allowlist is
counted `skipped`, with its reason, at run time; its build failure would be a
`failed`, not a `skipped`.

**Alternatives:** auto-detecting runnable demos by probing each built binary
(rejected — a blocking server or Ctrl+C wait would hang the runner);
running everything (rejected — 11 of the 18 demos hang, block, or exit
non-zero without their required inputs).

### Binary detection: `demo` first, then `<demo-name>`

For an allowlisted demo the runner prefers the `demo` / `demo.exe` binary and
falls back to `<demo-name>` / `<demo-name>.exe`. This handles `pem-inspect`
and `bignumber-calc` today and any future named-binary demo without a per-demo
special case. A demo's stale binary — both the `demo` / `demo.exe` and the
`<demo-name>` / `<demo-name>.exe` candidates — is deleted once inside that
demo's own directory before its build, so a failed `cd` can never delete a
file in the wrong demo and two workers never race on a shared delete.

**Alternatives:** a single hard-coded binary name per demo (rejected — more
special-casing than the two-name preference); a shared/global delete of `demo`
binaries across demos (rejected — races and fails to scope deletes to the demo
being built).

### Windows: `.bat` thin wrapper over a PowerShell 7 script

`run-demos-windows-amd64.bat` is a thin wrapper that invokes
`pwsh -NoProfile -File run-demos-windows-amd64.ps1` (falling back to
`powershell` 5.1 only when `pwsh` is missing) and propagates the exit code. The
`.ps1` re-executes itself under `pwsh` when launched by Windows PowerShell 5.1,
enumerates `demos/*`, compiles via `ForEach-Object -Parallel -ThrottleLimit N`
(N = logical processor count), collects per-demo results, runs the allowlist in
a serial loop, aggregates, prints the summary, and sets the exit code.
`-NoProfile` keeps the run hermetic. The `.bat`/`.ps1` never execute `.sh`
directly; `.bat` drives the `.ps1` via `cmd /c`.

**Alternatives:** `Start-Job`/`Start-Process` fan-out (rejected — heavier);
a pure-cmd parallel loop (rejected — cmd has no clean bounded parallelism);
`start /b` (rejected — hard to bound and join).

### Linux: a new `.sh` mirroring the test runner

`run-demos-linux-amd64.sh` fans the compile phase out with a bounded job loop
(`&` + `wait -n`), each worker streaming its per-demo diagnostic the moment its
build completes and writing the demo's label and stage to its own file under a
`mktemp -d` directory, followed by a serial run phase of the allowlist and the
same aggregate + summary + exit. The bounded `wait -n` fan-out is used only
when bash supports it (≥ 4.3); older bash falls back to a serial compile loop.

**Alternatives:** GNU `parallel` (rejected — not guaranteed installed);
rewriting in another language for symmetry with Windows (rejected — a shell
script is already correct and portable).

### Concurrency cap is `nproc`

The cap is the logical processor count (`nproc` on Linux, the CIM /
`[Environment]::ProcessorCount` value on Windows — 4 on the dev box). No
forced lower cap is applied absent measurement evidence of OOM; none exists
yet.

### Cancellation safety (identical to the test runners)

Windows: workers start each build with `UseShellExecute = $true` so the child
`cmd.exe`/compiler shares the console's Ctrl+C, and a `Console.CancelKeyPress`
handler (a small compiled guard type, since the event runs on a non-runspace
thread) `Kill(true)`s every still-running child tracked in a shared
`ConcurrentDictionary`; the fan-out is also wrapped in `try`/`finally`, which
removes the handler and kills any remaining tracked children if the pipeline
unwinds for another reason.

Linux: each compile worker is launched under `setsid` so it owns a process
group, and a `trap` on `INT`/`TERM`/`EXIT` sends TERM to each live worker
process group — falling back to a `ps`-based descendant-tree kill when
`setsid` is unavailable, and to a serial compile loop on bash < 4.3 — before
removing the `mktemp -d` result directory.

### Line endings

The new `.bat` is CRLF; the new `.sh` and `.ps1` are LF. This matches the
build-script-hygiene conventions and keeps `check-build-scripts.sh` (which
never sees a build-script change here) green.

## Measurement

The change requires before/after wall-clock for the demo BUILD: a serial build
of every demo that has the platform build script (BEFORE) versus the parallel
build (AFTER), on Windows (primary; all 18 demos) and Linux (WSL fedora; 14
demos — the four without a Linux build script are skipped), with `nproc` and the
cap recorded. The cap is `nproc` (4 on the dev box).

| Metric | Value |
| --- | --- |
| Windows `nproc` | 4 |
| Linux `nproc` | 4 |
| Concurrency cap | nproc (4); no forced lower cap (no OOM evidence) |
| BEFORE_WINDOWS | 132.4 s (serial build, 18 demos) |
| AFTER_WINDOWS | 57.0 s (parallel runner, all 18 demos built + 7 run) |
| BEFORE_LINUX | 26.1 s (serial build, 14 demos) |
| AFTER_LINUX | 8.5 s (parallel runner, 14 built + 7 run) |

Methodology: the recorded number is the wall-clock of one full runner
invocation on each platform (`time` on Linux, `Measure-Command` or manual
timing on Windows) — serial for BEFORE, parallel for AFTER. No cache-warming
step is needed: the runner always recompiles because each demo's stale binary
is deleted before its build.

## Risks / Trade-offs

- [A slower-than-expected compile under contention on a 4-core box] → Accept;
  measure AFTER vs BEFORE and only revisit the cap if AFTER regresses.
- [Non-deterministic streamed diagnostics confuse CI logs that grep for a
  fixed print order] → The final `Failed demos:` list stays deterministic and
  alphabetical, so CI should key off that list, not the stream.
- [An orphaned background compile on cancellation] → Mitigated by the same
  mechanisms the test runners use: Windows `UseShellExecute = $true` +
  `Console.CancelKeyPress` guard + `try`/`finally` backstop; Linux `setsid` +
  `trap` with a `ps`-based descendant-kill fallback and a bash<4.3 serial
  fallback.
- [PowerShell 7 not on PATH in some environments] → The `.bat` wrapper prefers
  `pwsh` and falls back to Windows PowerShell 5.1 (which re-execs under `pwsh`);
  if PowerShell 7 is unavailable it fails with a clear error.
- [The allowlist drifts as new demos are added] → The allowlist is a commented
  constant that names each included demo and each exclusion reason, so a
  reviewer adding a demo sees where to update it.
- [Linux run-to-exit-0 for the seven allowlisted demos was verified during
  implementation and QA] → Resolved: the Linux runner exits 0 with
  `passed=7 failed=0 skipped=11` — matching Windows — and real
  BEFORE_LINUX/AFTER_LINUX numbers are recorded in the Measurement table.

## Migration Plan

1. Land the new Windows `.ps1` + thin `.bat` wrapper and the new Linux `.sh`.
2. Run the runner on both platforms and confirm the summary block, skip
   messages, success/failure lines, and exit code are correct, and that the
   `Failed demos:` list is alphabetically ordered.
3. Backfill the BEFORE/AFTER measurements in the Measurement table.
4. Rollback strategy: the runners are standalone new files; deleting them
   restores the prior state (no demo runner) with no other coupling.