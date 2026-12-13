# Design

## Context

See `proposal.md` - Why. Six facts constrain the implementation.

- The runners are plain shell scripts (`bash` / `cmd.exe` batch) with no test
  framework behind them. They are the only entry point for the full suite, so
  the documented invocation and the final `All tests completed successfully`
  line must keep working.
- The Windows runner is batch, which has no arrays, no `set -e`, and fragile
  `errorlevel` handling inside parenthesized blocks. The design must stay
  within constructs `cmd.exe` actually supports.
- Discovery is already `tests/*/` (Linux) and `tests\*` (Windows). Nested files
  such as `tests/network_peer.h` and `tests/test_peer_*.c` are not directories
  and are already excluded by those globs.
- The repository expresses "not applicable on this platform" in two different
  ways: `tests/archive` and `tests/compression` have no Linux build script,
  while `tests/file_concurrent`, `tests/file_durability`,
  `tests/file_notification`, `tests/file_overflow` and `tests/file_page_size`
  keep a Windows build script that no-ops with
  `<suite> tests are Linux-only.` and `exit /b 0`. A runner must handle both
  without inventing per-directory knowledge.
- A baseline run of `run-tests-windows-amd64.bat` on `main` prints
  `'.\test.exe' is not recognized as an internal or external command` five
  times, never checks the status, and still ends with
  `All tests completed successfully` and exit 0. Those five suites have never
  run on Windows.
- `tests/path_type` provides a `test.bat` that runs three binaries and is the
  documented runner entry point for that suite; falling back to `test.exe`
  would silently skip two of them.

### Spike findings (run during exploration, before writing this design)

Two throwaway probes were built outside the repository and executed on the
native shells; a timing run measured the current suite. All three produced the
answers the design depends on, so the constructs below are verified rather than
assumed.

- **Batch aggregation probe** (`cmd.exe`, four fixture suites: build-fail,
  test-fail, pass, and one directory with no build script): a `for /D` block
  with `setlocal enabledelayedexpansion`, `call` for the nested build/test
  scripts, `if !errorlevel! neq 0` inside nested `if`/`else`,
  `set "FAILED=!FAILED! name[stage]"` accumulation and
  `for %%f in (!FAILED!) do echo   - %%f` re-listing all worked. With two
  simultaneous failures both were recorded and re-listed, which is the behavior
  the summary requirement needs. Exit status propagated as `exit /b 1`. Two
  details the probe proved necessary: a `)` echoed from inside a block must be
  escaped as `^)`, and the summary token must use brackets (`name[build]`)
  because `for` treats parentheses inside its token list as syntax.
- **Linux aggregation probe** (`bash`, same fixture shape, with the failing
  build script deliberately doing `cd /tmp` before `exit 1`): the
  `if ! ( cd "$d" && bash ./build.sh ); then` form kept the runner's working
  directory intact, the failing suite was recorded, and the later passing suite
  still ran and was counted. Two simultaneous failures were both recorded and
  re-listed.
- **Runtime measurement**: `./run-tests-linux-amd64.sh` on the development host
  takes about 80 seconds (50 suites, including the loopback `http`, `network`
  and `tls` suites). Aggregation therefore costs at most a full run on a red
  tree.

## Goals / Non-Goals

**Goals:**

- One failing suite, at any position, leaves the remaining suites running.
- The user learns which suite failed, at which stage, and how many others
  passed or were skipped.
- A suite that cannot run on the current platform is visibly skipped rather
  than silently attempted or silently passed.
- Exit status remains a reliable pass/fail signal for the developer and for any
  wrapper that gates on it.

**Non-Goals:**

- Parallel execution, per-suite timeouts, retries, or per-suite output capture.
  All are useful, none are needed to close the silent-skip defect, and all add
  substantial complexity to a batch script.
- Restructuring any per-suite `build-*` script beyond the failed-build
  propagation fixes in D9, or changing which suites exist. The five Windows
  no-op stubs stay as they are; the runner learns to read their outcome.
- Extending the failed-build propagation fixes to `demos/`. Seven demo build
  scripts have the same masking pattern (three under `demos/gpt-demo`, two
  under `demos/trace`, plus `demos/gltf-parser` and `demos/object-pool`);
  demos are built by hand through `validate-demo` rather than by these
  runners, so they are out of scope here.
- Making the runners a supported library API.

## Decisions

### D1. Aggregate instead of fail-fast

The runner runs all suites and exits non-zero at the end.

Alternative: keep fail-fast but make the diagnostic accurate (drop `set -e`,
print `Compilation failed in <dir>`, exit). Cheaper, but the issue's complaint
is precisely that later suites are silently skipped; fail-fast would only stop
it being *silent*, not stop the skipping.

Trade-off: a red run now costs up to a full suite duration, measured at about
80 seconds on Linux, instead of stopping early. That is acceptable for an
interactive developer loop.

### D2. Linux: each stage runs in its own subshell

```bash
if ! ( cd "$test_dir" && rm -f ./test && bash ./build-linux-amd64.sh ); then
    # build failure
elif ! ( cd "$test_dir" && ./test ); then
    # test failure
fi
```

Two separate subshells, not one, because the stage has to be attributed: a
single `( cd ... && build && test )` cannot tell a build failure from a test
failure, and the spec requires the two to be distinguished. The subshells also
guarantee the runner's working directory is restored even when a build script
fails part-way or changes directory itself, which a `cd` / `cd "$SCRIPT_DIR"`
pair does not.

### D3. Linux: `set -u`, not `set -e`

`set -e` is what turns the current `if [ $? -ne 0 ]` guard into dead code, so
the runner drops it and checks each command's status explicitly. `set -u` is
kept as a cheap typo guard with every variable initialized, and the initial
`cd "$SCRIPT_DIR"` is guarded so a missing repository root exits non-zero with
a diagnostic instead of running suites from the wrong directory. If the
enumeration finds no suite to run at all, the runner exits non-zero rather than
reporting `passed=0 failed=0 skipped=0` as success.

### D4. Windows: `pushd`/`popd` plus a delimited failure list

`pushd "%%d"` / `popd` replace the current `cd "%%d"` / `cd ..\..`, which
assumes exactly two levels of depth and is skipped entirely when the build
fails. Both `pushd` calls are checked: a failed anchor `pushd "%~dp0"` exits
non-zero with a diagnostic, and a failed suite `pushd "%%d"` records a build
failure without a matching `popd`, so the directory stack cannot desynchronize
and every later suite still builds in its own directory. The stale `test.exe`
is deleted before the `pushd`, by a path relative to the anchored repository
root, so a failed `pushd` cannot delete a file in the wrong suite. Failures
accumulate in a single string of `tests/<suite>[build]` tokens
Because batch has no arrays the failures accumulate in a single string of
`tests/<suite>[build]` tokens; `for %%f in (!FAILED!)` re-lists them. The probe
proved that brackets are required for the token (parentheses are `for`
syntax) and that a literal `)` echoed inside a block must be escaped as `^)`.
A run in which no suite executed at all exits non-zero, matching Linux, rather
than printing `passed=0` as success.

### D5. Canonical suite names and preserved anchors

Suite names are printed canonically as `tests/<suite>` on both platforms, so
Linux no longer prints a trailing slash and Windows no longer prints a
backslash. The cross-platform divergence between `tests/x/` and `tests\x`
means there was never a shared anchor to preserve, and one canonical form makes
the summary greppable.

Preserved verbatim: `Compiling tests in <suite>` and the final
`All tests completed successfully` line. Replaced: the unreachable
`Compilation failed in <dir>` (now `FAILED (build) <suite>`) and
`Skipping <dir> - no build-linux-amd64.sh found` (now a skip line that also
states the reason).

### D6. Two distinct skip reasons

A suite is skipped, never failed, when either:

1. it has no build script for the current platform, or
2. its build script succeeds but leaves no test entry point behind (`test` on
   Linux, `test.exe` or `test.bat` on Windows).

The second case exists precisely because five Windows suites express
"Linux-only" as a no-op build script rather than as a missing script. Reading
"build succeeded, nothing to run" as skipped is the only interpretation that
matches the repository's own stated intent without editing those five files.
It is also the behavior that turns today's silent skip into a visible one:
the suite now appears in the summary's skipped count.

This inference is only sound if a successful exit really means the build
worked, so it depends on the build-script invariant in D9. Six scripts broke
that invariant and are fixed as part of this change: `tests/json` and
`tests/stream` on Windows ended in an `echo` after `gcc`, and
`tests/math/build-linux-amd64.sh` plus its `-avx2` and `-sse` variants, and
`tests/stream` on Linux, ended in an `echo` or in an `if` with no `else`, so a
failed compile still exited 0. Without those fixes, a broken `stream` build
would have been reported as "skipped" and the run would have passed - the exact
defect this change removes.

Scripts that end on a `strip`, a compiler invocation, or an `exit /b 0` guarded
by an `errorlevel` check are already correct: `strip` fails when the compiler
produced no binary, and a bare compiler invocation propagates its own status.

Alternative rejected: deleting the five stub `.bat` files so the missing-script
rule covers them. That loses the `Linux-only` rationale they document, makes
the two platform idioms asymmetric in the other direction, and is a wider
change than the runner contract needs.

### D7. Platform test entry point

Linux runs `./test`. Windows runs `test.bat` when present, otherwise
`test.exe`. This is not cosmetic: `tests/path_type/test.bat` runs three
binaries, so ignoring it silently drops two suites' worth of coverage.

### D8. Verification by injected failure and skip

The behavior is only proven by making suites fail and skip on purpose, using
throwaway directories that must never be committed:

- `tests/aaa_runner_probe` - build failure (sorts first on Linux).
- `tests/aab_runner_probe` - test failure, coexisting with the build failure so
  the summary's list is proven to hold more than one entry.
- `tests/zzz_runner_probe` - passes, proving the run continued past failures.
- `tests/zzz_skip_probe` - holds only `build-linux-amd64.sh`, whose test binary
  exits 0. On Linux it therefore runs and passes; on Windows there is no build
  script, so it must be skipped.
- `tests/aac_stub_probe` (Linux only) - holds a `build-linux-amd64.sh` that
  exits 0 without producing `test`, so it exercises the D6 second skip reason
  on Linux rather than leaving that branch defensive and unverified.

Batch enumeration is filesystem order, not contractually alphabetical, so the
probes assert *what* was reported, never the order it appeared in.

### D9. Build scripts must report failure and return control

Aggregation rests on two build-script invariants. This change adds them to
`build-script-hygiene` as one requirement, *Test build scripts propagate a
failed build*, scoped to `tests/` because the runners are the only consumer and
the `demos/` tree has the same defects for a different entry point.

1. **A script must not mask a failed compile.** Measured violators, all six
   exiting 0 after a failed `gcc`:
   - `tests/json/build-windows-amd64.bat` and
     `tests/stream/build-windows-amd64.bat` end in `echo` after `gcc`/`strip`.
   - `tests/math/build-linux-amd64.sh` and its `-avx2` and `-sse` variants end
     in `if [ $? -eq 0 ]; then echo ...; fi`, which returns 0 when the condition
     is false.
   - `tests/stream/build-linux-amd64.sh` ends in two `echo`s after
     `gcc`/`strip`.

   They are fixed here: an `errorlevel` check on Windows and `|| exit 1` on
   Linux.

   Two patterns that look suspicious but are correct, and must not be
   "fixed": ending on `strip --strip-unneeded test` propagates a failed compile
   because `strip` fails when the compiler produced no binary; and ending on
   `if %ERRORLEVEL% EQU 0 echo ...` propagates it because `if` does not modify
   `errorlevel`, so a failed compile still exits non-zero. A POSIX script that
   ends in `echo` but starts with `set -e` is also correct; the masking clause
   is explicitly a POSIX-only failure mode and is stated that way in the
   requirement.
2. **A Windows script must not terminate the runner.** A bare `exit` would kill
   the batch runner with no summary. Measured across the 52
   `build-windows-amd64.bat` scripts: 25 end with `exit /b`, 17 end on
   `strip --strip-unneeded test.exe`, 3 end on
   `if %ERRORLEVEL% EQU 0 echo ...`, and 7 end on a compiler invocation - all
   of which return control. No `tests/` script contains a bare `exit`, and
   `check-build-scripts.sh` now enforces that for future scripts. The wider
   `build-*-amd64*` family adds eight variant scripts (the
   `math`/`stream`/`thread-pool` variants); none masks a failure and none uses
   a bare `exit`, and the lint covers them too.

An earlier draft demanded `exit /b` from every script and claimed all 52 used
it. Both were wrong - falling off the end is fine, and 29 scripts do exactly
that - so the requirement now forbids only a bare `exit`, which is the property
the runner actually depends on.

The enforced lint mirrors this: a POSIX test build script without an executed
`set -e` may not end on a status-discarding command (`echo`, `printf`, `true`,
`:`, `rm`, `mv`, `cp`, or an `if ... fi` / `fi` tail), and a Windows test build
script may not end that way either. The six fixes therefore also give each
script an explicit success tail (`exit 0` / `exit /b 0`) after its success
message, which is what makes the lint's zero-match state reachable. Measured
before the fixes it reports exactly those six and nothing else. It does not
flag the 27 scripts that end on `strip --strip-unneeded test`, the five
`tests/` scripts that end on `if %ERRORLEVEL% EQU 0 echo ...`, or the 18 scripts
that end on a success message but contain `set -e`.

The lint is a shape rule, not a bug detector: it cannot prove that a failure is
guarded earlier in a script, so a trailing `echo` is allowed only after an
explicit `exit 0` / `exit /b 0` tail. It matches the last executed line after
stripping indentation and carriage returns, treats `set -e` as a statement
rather than a substring, and also reports a bare `exit` in a Windows script,
matching it case- and whitespace-insensitively so `EXIT` and `exit  /b` are
handled. It fails when it audits no files at all, so a moved tests tree cannot
produce a silent pass. The mutation checks in tasks 3.1/3.2 are what prove the
guard itself, per script.

## Risks / Trade-offs

- **Batch `errorlevel` inside blocks is easy to get wrong** -> both runners are
  verified with the injected-failure probes on their native platform, not by
  reading the script.
- **"No test entry point" could mask a genuine build that silently produced
  nothing** -> the six scripts that did exactly that are fixed (D9), the
  invariant is now a `build-script-hygiene` requirement with a static check
  task, and the acceptance tasks assert the *exact* expected skip set on each
  platform, so an unexpected skip fails validation instead of passing quietly.
- **Aggregation lengthens a red run** -> measured at about 80 seconds for a
  full Linux pass, which is now the worst case; documented in `AGENTS.md`.
- **A suite that hangs will still hang forever** -> unchanged from today;
  per-suite timeouts are an explicit non-goal.
- **A failed build may leave a stale binary that a later run picks up** -> both
  runners delete `test` / `test.exe` before building.

## Migration Plan

None. Both previous outcomes - green run output and non-zero exit on failure -
are preserved; only the number of suites executed on a red run changes, and
previously silent skips now appear in the summary.