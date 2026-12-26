# demo-runner Specification

## Purpose

Defines how the repository-wide demo runners discover demos, build them
concurrently, run the self-contained allowlist serially, report a deterministic
summary, and signal failure through their exit status, so one failing demo can
never hide the state of the others.

## Requirements

### Requirement: Runner builds every discovered demo

The demo runner SHALL build every directory under `demos/` that provides a
build script for the current platform. The build outcome of one demo SHALL NOT
stop the runner from building any other demo.

#### Scenario: A build failure does not stop other demos

- **WHEN** a demo fails to build
- **THEN** every other demo that has a build script SHALL still be built
- **AND** each outcome SHALL be reported

### Requirement: Runner runs only the allowlisted demos

After building, the runner SHALL run only the demos in a fixed, documented
allowlist of self-contained demos that need no arguments, fixtures, input,
network, or model. A built demo that is not in the allowlist SHALL be reported
as skipped together with its reason and SHALL NOT be run.

#### Scenario: A demo needing arguments is built but not run

- **WHEN** a demo builds successfully but is not in the run allowlist because
  it requires command-line arguments
- **THEN** the runner SHALL NOT run it
- **AND** it SHALL be counted skipped with its reason

#### Scenario: An allowlisted demo is run after a successful build

- **WHEN** a demo in the run allowlist builds successfully
- **THEN** the runner SHALL run it

### Requirement: Each failing demo is named as it fails

The runner SHALL print a diagnostic the moment a demo's build or run fails,
naming the demo directory and the failed stage (`build` or `run`). During the
concurrent compile phase, the relative order of failing-build diagnostics
across demos is non-deterministic.

#### Scenario: Compilation failure is reported immediately

- **WHEN** a demo's build script exits non-zero
- **THEN** the runner SHALL print a line naming that demo directory and stating
  that compilation failed
- **AND** the runner SHALL continue building the other demos

#### Scenario: Run failure is reported immediately

- **WHEN** an allowlisted demo's run exits non-zero
- **THEN** the runner SHALL print a line naming that demo directory and stating
  that its run failed

### Requirement: Runs report an aggregate demo summary

After all demos, the runner SHALL print `=== Demo summary ===`; when any demo
failed, a `Failed demos:` list in the fixed `  - <label>[<stage>]` form ordered
alphabetically by label, where `<label>` is `demos/<demo>` and `<stage>` is
`build` or `run`; then `passed=<n> failed=<n> skipped=<n>` in every case; and,
on a clean run, `All demos completed successfully`.

#### Scenario: Summary on a failing run

- **WHEN** at least one demo failed
- **THEN** the summary SHALL list every failed demo with its failed stage
- **AND** the failed demos SHALL be ordered alphabetically by label
- **AND** it SHALL report how many demos passed, failed and were skipped

#### Scenario: Summary on a clean run

- **WHEN** every built demo passed and every non-run demo was skipped
- **THEN** the summary SHALL report zero failures and the number of demos that
  passed
- **AND** the run SHALL end with `All demos completed successfully`

### Requirement: Exit status reflects the whole run

The runner SHALL exit 0 only when no demo failed to build or run, and non-zero
when any demo did.

#### Scenario: Non-zero exit when a demo fails

- **WHEN** any demo fails to build or its run exits non-zero
- **THEN** the runner SHALL exit non-zero

#### Scenario: Zero exit when nothing fails

- **WHEN** every buildable demo builds and every allowlisted demo runs and
  passes
- **THEN** the runner SHALL exit 0

### Requirement: Demos without a platform build script are skipped

A demo that has no build script for the current platform SHALL be reported as
skipped, counted separately in the summary, and SHALL NOT by itself affect the
exit status.

#### Scenario: Windows-only demo on the Linux runner

- **WHEN** a demo directory has `build-windows-amd64.bat` but no
  `build-linux-amd64.sh`
- **THEN** the Linux runner SHALL report that demo as skipped
- **AND** the skip SHALL NOT make the run fail

#### Scenario: Linux-only demo on the Windows runner

- **WHEN** a demo directory has `build-linux-amd64.sh` but no
  `build-windows-amd64.bat`
- **THEN** the Windows runner SHALL report that demo as skipped
- **AND** the skip SHALL NOT make the run fail

### Requirement: A failed build is a failure, not a skip

A demo that provides a build script for the current platform but whose build
script exits non-zero SHALL be reported as `failed` with stage `build`, not as
`skipped`. Only a demo with no build script for the platform, or a built demo
excluded from the run allowlist, is reported as skipped.

#### Scenario: A demo with a failing build script is failed

- **WHEN** a demo has a build script for the current platform and that build
  script exits non-zero
- **THEN** the runner SHALL report that demo as `failed` with stage `build`
- **AND** it SHALL NOT report it as skipped

### Requirement: Runner detects a runnable demo's binary

For an allowlisted demo, the runner SHALL prefer the `demo` / `demo.exe`
binary, and otherwise the `<demo-name>` / `<demo-name>.exe` binary. Before
building, the runner SHALL delete the demo's stale existing binary — both the
`demo` / `demo.exe` and the `<demo-name>` / `<demo-name>.exe` candidate names —
inside the demo's own directory.

#### Scenario: A demo whose binary matches its directory name

- **WHEN** an allowlisted demo builds a binary named after the demo directory
  (for example `pem-inspect` or `bignumber-calc` rather than `demo`)
- **THEN** the runner SHALL run that named binary

#### Scenario: A demo with a stale binary re-builds cleanly

- **WHEN** a demo's previous binary already exists from a prior build
- **THEN** the runner SHALL delete that binary before building again

### Requirement: Runner invokes each demo in its own directory

The runner SHALL invoke a demo's build script and its run binary with the demo
directory as the working directory, so a demo can address its checked-in
fixtures by a bare relative path.

#### Scenario: Build and run share the demo directory

- **WHEN** the runner builds and then runs a demo
- **THEN** both the build script and the run binary SHALL run with the demo
  directory as the working directory

### Requirement: Compile phase runs concurrently, run phase runs serially

The runner SHALL build the discovered demos concurrently, never running more
build scripts at once than the platform's logical processor count, and SHALL
run the allowlisted demos serially, one at a time.

#### Scenario: Compile concurrency is bounded by the processor count

- **WHEN** the runner builds the discovered demos
- **THEN** the number of build scripts running at once SHALL NOT exceed the
  platform's logical processor count

#### Scenario: At least two builds run concurrently

- **WHEN** the platform has at least two logical processors and the runner
  builds two or more demos that each have a build script for the platform
- **THEN** at least two build scripts SHALL run at the same time

#### Scenario: Allowlisted demos run one at a time

- **WHEN** the runner runs the allowlisted demos
- **THEN** it SHALL finish one demo's run before starting the next

### Requirement: A run that executes no demo fails

If the runner enumerates demo directories but runs no demo at all (every demo
was skipped), it SHALL print a `No demo was run` diagnostic and exit non-zero
instead of reporting success.

#### Scenario: Every demo skipped

- **WHEN** the runner discovers demo directories but runs no demo
- **THEN** it SHALL print a diagnostic naming that condition
- **AND** it SHALL exit non-zero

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
