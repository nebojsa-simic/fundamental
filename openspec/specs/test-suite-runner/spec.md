# test-suite-runner Specification

## Purpose

Defines how the repository-wide test runners discover test suites, build and
run them, report per-suite and aggregate results, and signal failure through
their exit status, so one red suite can never hide the state of the others.

## Requirements

### Requirement: Runners execute every discovered suite

The platform test runner SHALL build every directory under `tests/` that
provides a build script for that platform, and SHALL run every suite whose
build produces a test entry point, provided the test source policy gate
passes. The outcome of one suite SHALL NOT stop the runner from building or
running any other suite. When the gate fails, the runner SHALL skip all suite
builds and handle the failure as a run-level policy failure.

#### Scenario: A build failure does not stop later suites

- **WHEN** a suite fails to build
- **THEN** every other suite that has a build script SHALL still be built, and
  its outcome SHALL be reported

#### Scenario: A test failure does not stop later suites

- **WHEN** a suite builds successfully but its test entry point exits non-zero
- **THEN** every other suite SHALL still be run, and its outcome SHALL be
  reported

#### Scenario: Gate failure skips all suite builds

- **WHEN** the test source policy gate reports a violation
- **THEN** no suite build script is launched and no suite test entry point is executed
- **AND** the run fails with the gate diagnostics under the test runner policy gate requirement

### Requirement: Each failing suite is named as it fails

The runner SHALL print a diagnostic the moment a suite's build or test fails,
naming the suite directory and the stage that failed, and SHALL distinguish a
build failure from a test failure. When suites fail during the concurrent
compile phase, each failing suite SHALL still be named the moment its build
fails, though the relative order of those diagnostics across suites is
non-deterministic.

#### Scenario: Compilation failure is reported immediately

- **WHEN** a suite's build script exits non-zero
- **THEN** the runner SHALL print a line naming that suite directory and
  stating that compilation failed
- **AND** the runner SHALL continue building or running the other suites

#### Scenario: Test failure is reported immediately

- **WHEN** a suite's test entry point exits non-zero
- **THEN** the runner SHALL print a line naming that suite directory and
  stating that its tests failed

### Requirement: Runs report an aggregate summary

Every run that executes at least one suite SHALL print an aggregate summary
after the last suite, using the fixed format `passed=<n> failed=<n>
skipped=<n>`. When any suite failed, the runner SHALL print a `Failed suites:`
list in the fixed `  - <label>[<stage>]` form, ordered alphabetically by
label, where `<label>` is `tests/<suite>` and `<stage>` is `build` or `test`.
When no suite failed, the runner SHALL print the repository's established
success line after the summary.

#### Scenario: Summary on a failing run

- **WHEN** at least one suite failed
- **THEN** the summary SHALL list every failed suite with its failed stage
- **AND** the failed suites SHALL be ordered alphabetically by label (which,
  given the constant `tests/` prefix, is alphabetical by suite name)
- **AND** it SHALL report how many suites passed, failed and were skipped

#### Scenario: Summary on a clean run

- **WHEN** every run suite passed
- **THEN** the summary SHALL report zero failures and the number of suites
  that passed
- **AND** the run SHALL end with the success line

### Requirement: Exit status reflects the whole run

The runner SHALL exit with status 0 only when no suite failed to build or
failed its tests, and with a non-zero status when any suite did.

#### Scenario: Non-zero exit when a suite fails

- **WHEN** any suite fails to build or its test entry point exits non-zero
- **THEN** the runner SHALL exit non-zero

#### Scenario: Zero exit when all suites pass

- **WHEN** every run suite builds and passes
- **THEN** the runner SHALL exit 0

### Requirement: Suites without a platform build script are skipped

A suite that has no build script for the current platform SHALL be named as
skipped, counted separately in the summary, and SHALL NOT by itself affect the
exit status.

#### Scenario: Windows-only suite on the Linux runner

- **WHEN** a test directory has `build-windows-amd64.bat` but no
  `build-linux-amd64.sh`
- **THEN** the Linux runner SHALL report that suite as skipped
- **AND** the skip SHALL NOT make the run fail

#### Scenario: Linux-only suite on the Windows runner

- **WHEN** a test directory has `build-linux-amd64.sh` but no
  `build-windows-amd64.bat`
- **THEN** the Windows runner SHALL report that suite as skipped
- **AND** the skip SHALL NOT make the run fail

### Requirement: Suites that build no test entry point are skipped

When a build script for the current platform exits successfully but leaves no
test entry point, the runner SHALL report the suite as skipped, count it in the
summary, and SHALL NOT treat it as a failure. A test entry point is the `test`
binary on Linux, or `test.exe` / `test.bat` on Windows. Build scripts that
deliberately no-op on a platform rely on this rule.

#### Scenario: Stub build script on Windows

- **WHEN** a suite's Windows build script succeeds but leaves no `test.exe`
  and no `test.bat`
- **THEN** the runner SHALL report that suite as skipped
- **AND** the run SHALL still pass

### Requirement: Runners use the platform test entry point

The runner SHALL invoke the platform's entry point for a suite's tests: the
`test` binary on Linux; on Windows `test.bat` when the suite provides one, and
otherwise `test.exe`.

#### Scenario: Suite with a multiple-binary runner script

- **WHEN** a Windows suite contains `test.bat`
- **THEN** the runner SHALL execute `test.bat` instead of `test.exe`
- **AND** a non-zero status from `test.bat` SHALL be reported as a test failure

### Requirement: A run that executes no suite fails

If the runner enumerates test directories but executes no suite at all - every
one was skipped - it SHALL print a diagnostic and exit non-zero instead of
reporting success.

#### Scenario: Every suite skipped

- **WHEN** the runner discovers test directories but runs no suite
- **THEN** it SHALL print a diagnostic naming that condition
- **AND** it SHALL exit non-zero

### Requirement: Runner invokes each suite in its own directory

The runner SHALL invoke a suite's build script and its test entry point with the
suite directory as the working directory, so a suite can address its fixtures by
a bare relative path and does not depend on where the runner was started.

#### Scenario: Build and run share the suite directory

- **WHEN** the runner builds and then executes a suite
- **THEN** both the build script and the test entry point SHALL run with the
  suite directory as the working directory

#### Scenario: Relative fixture path resolves inside the suite

- **WHEN** a suite creates a fixture from the shared test source under a bare
  relative name while the runner executes it
- **THEN** the fixture SHALL be created inside that suite's directory
- **AND** it SHALL NOT be created in the repository root

### Requirement: Compile phase runs concurrently, run phase runs serially

The runner SHALL build the discovered suites concurrently, never running more
build scripts at once than the platform's logical processor count, and SHALL
run the discovered test entry points serially, one at a time.

#### Scenario: Compile concurrency is bounded by the processor count

- **WHEN** the runner builds the discovered suites
- **THEN** the number of build scripts running at once SHALL NOT exceed the
  platform's logical processor count

#### Scenario: At least two builds run concurrently

- **WHEN** the platform has at least two logical processors and the runner
  builds two or more suites that each have a build script for the platform
- **THEN** at least two build scripts SHALL run at the same time

#### Scenario: Test entry points run one at a time

- **WHEN** the runner runs the discovered suites' test entry points
- **THEN** it SHALL finish one test entry point before starting the next

### Requirement: A cancelled run leaves no orphaned compile

If the runner is interrupted while builds are in flight, it SHALL terminate
every in-flight build and clean up its per-run temporary state, so no orphaned
compile keeps holding an output and no temporary result directory is left
behind.

#### Scenario: Cancellation cleans up on both platforms

- **WHEN** the runner is interrupted while builds are still running
- **THEN** every in-flight build SHALL be terminated
- **AND** no build output SHALL be left held by a still-running compile
- **AND** the runner's temporary result directory SHALL be removed

### Requirement: Test runners enforce the test source policy gate

The Linux and Windows test runners SHALL run the repository test policy gate
(test source, bounded build-script grammar, freestanding linkage and canonical
compile-flag rules) before compiling or executing any suite. When the gate
passes, the run SHALL proceed normally. When the gate fails, the runner SHALL
report the policy failure with the gate's violating-path output and exit
non-zero without building or running any suite. A gate failure is a run-level
policy failure, not a suite failure.

#### Scenario: Clean tree proceeds to the suite phase

- **WHEN** the policy gate passes on a tree with compliant test sources and
  build scripts
- **THEN** the runner compiles and runs the discovered suites as before
- **AND** prints the aggregate summary on completion

#### Scenario: Linux runner fails before suites on a policy violation

- **WHEN** `run-tests-linux-amd64.sh` runs and the policy gate reports a source
  or build-script violation
- **THEN** the runner reports the policy failure including the violating file
  paths
- **AND** the runner exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Windows runner fails before suites on a policy violation

- **WHEN** `run-tests-windows-amd64.ps1` runs and the policy gate reports a
  source or build-script violation
- **THEN** the runner reports the policy failure including the violating file
  paths
- **AND** the runner exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Both runners enforce the same policy

- **WHEN** the same suite-built test source or build script violates the policy
- **THEN** the Linux and Windows runners both fail the run and name that file
- **AND** neither runner starts the suite phase

#### Scenario: Missing or non-canonical optimization flag fails preflight

- **WHEN** a suite build script omits `-Os`, uses another optimization flag,
  or carries more than one optimization flag and either runner starts
- **THEN** the runner's policy gate reports the script path with
  `build-missing-os` and exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Missing codegen flag fails preflight

- **WHEN** a suite build script omits `-fno-builtin` or
  `-fno-tree-loop-distribute-patterns` and either runner starts
- **THEN** the runner's policy gate reports the script path with the
  corresponding `build-missing-no-builtin` or
  `build-missing-no-tree-loop-distribute-patterns` rule and exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Forbidden synthesis-enabling flag fails preflight

- **WHEN** a suite build script carries `-fbuiltin` or
  `-ftree-loop-distribute-patterns` (including alongside the required negative
  flags in any order) and either runner starts
- **THEN** the runner's policy gate reports the script path with
  `build-forbidden-flag` and exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Bounded-grammar bypass fails preflight

- **WHEN** a suite build script uses an unquoted inline batch caret escape
  anywhere (including inert lines, `REM` lines or trailing caret with spaces),
  a quote/caret-bearing batch scalar or multi-token batch command word, a
  batch single-line `if` variable/compiler tail, a shell assignment-prefixed
  command or `IFS` assignment, an unquoted shell array expansion or
  array-to-scalar reassignment, a shell unquoted brace expansion, a
  `@`-prefixed response-file token, or any unsupported unquoted
  metacharacter, grouping, redirection, extra `@` or wrapper on any command
  line and either runner starts
- **THEN** the runner's policy gate reports the script path with
  `build-unsupported-construct` and exits non-zero
- **AND** no suite build script or test entry point is executed

### Requirement: Runners audit built test binaries for hosted linkage

Both runners SHALL, for every suite with a platform build script, delete
existing candidate executables and generated entry-point output (`test`/
`test.exe`) before building (never sources, build scripts, checked-in launchers
or fixtures), then after compile audit every fresh suite/helper executable with
PATH-only tools. Violations from available checks fail the policy before any
suite executes; missing individual tools print per-tool skip notices and never
fail a run.

#### Scenario: Hosted Windows binary is rejected

- **WHEN** a freshly built Windows executable imports a DLL outside the allowed
  OS import set (`api-ms-win-crt-*.dll`, `ucrtbase.dll`, `msvcrt.dll`,
  `libgcc*`, `libstdc++*`), or has defined code symbols (`T`/`t`/`W`/`w`)
  containing hosted `main`, `__tmainCRTStartup`, `__libc_start_main` or
  `__mingw_*`
- **THEN** the runner reports the offending executable and reason
- **AND** executes no suite test entry point and exits non-zero

#### Scenario: Hosted Linux binary is rejected

- **WHEN** a freshly built Linux ELF executable has `PT_INTERP` or `DT_NEEDED`
  entries such as `libc.so.6`, or has defined code symbols containing hosted
  `main`, `__libc_start_main` or `__mingw_*`
- **THEN** the runner reports the offending executable and reason
- **AND** executes no suite test entry point and exits non-zero

#### Scenario: Stripped Windows binary relies on import allowlist

- **WHEN** a freshly built Windows freestanding executable was stripped with
  `strip --strip-unneeded` and `nm` reports only import/section symbols
  (`I`/`U`) with no defined code symbols (`T`/`t`/`W`/`w`)
- **THEN** the runner does not require `cli_main`/`mainCRTStartup` symbols
- **AND** the binary passes when its imports are within the allowed OS set

#### Scenario: Unstripped binary symbol checks require freestanding entry symbols

- **WHEN** a freshly built Windows or Linux executable has defined code symbols
  (`T`/`t`/`W`/`w`)
- **THEN** the symbol check requires defined `cli_main` and the platform
  startup symbols and rejects defined exact `main`, `__tmainCRTStartup`,
  `__libc_start_main` and `__mingw_*`
- **AND** `mainCRTStartup` is accepted and never rejected as `main`

#### Scenario: Freestanding binaries pass including helpers

- **WHEN** all fresh suite and helper executables (including `path_type`'s
  three executables and `process`'s `argv_child`/`startup_argv_child` helpers,
  both stripped and unstripped, and Linux stripped static ELF where `nm`
  reports `no symbols` or empty output) are static freestanding binaries with
  only allowed OS imports or no dynamic dependencies
- **THEN** the audit passes and the run proceeds to execute the suites

#### Scenario: Stale artifacts are removed before build

- **WHEN** a pre-existing executable (including a stale hosted artifact) or a
  stale generated entry-point output (`test` shell wrapper or `test.exe`)
  remains in a suite directory before the runner builds that suite
- **THEN** the runner deletes candidate executables and generated entry-point
  output before building, without deleting sources, build scripts, checked-in
  launchers such as `test.bat` or checked-in fixtures
- **AND** the stale artifact is not audited; every executable present after
  the build is fresh and audited, including rewritten helpers with identical
  bytes

#### Scenario: Suite without platform build script is skipped before audit

- **WHEN** a suite has no build script for the current platform (for example
  `tests/archive` on Linux) and contains a stale ELF file
- **THEN** the runner skips that suite before build and does not predelete,
  audit or execute anything in its directory

#### Scenario: Available tool still audits when its sibling is absent

- **WHEN** on Windows `nm` is on PATH but `objdump` is not, or on Linux
  `readelf` is on PATH but `nm` is not (and the reverse cases)
- **THEN** the runner prints the per-tool skip notice for the absent tool
- **AND** the available tool's check still runs and fails the run on a
  violation it detects

#### Scenario: Missing audit tooling does not fail the run

- **WHEN** no audit tool for the platform is on PATH (both `objdump` and `nm`
  absent on Windows; both `readelf` and `nm` absent on Linux)
- **THEN** the runner prints each absent tool's skip notice
- **AND** the suites still run using the source and build-script gate verdicts
