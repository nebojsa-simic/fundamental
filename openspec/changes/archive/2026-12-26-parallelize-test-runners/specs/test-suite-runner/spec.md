# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

### Requirement: Runners execute every discovered suite

The platform test runner SHALL build every directory under `tests/` that
provides a build script for that platform, and SHALL run every suite whose
build produces a test entry point. The outcome of one suite SHALL NOT stop the
runner from building or running any other suite.

#### Scenario: A build failure does not stop later suites

- **WHEN** a suite fails to build
- **THEN** every other suite that has a build script SHALL still be built, and
  its outcome SHALL be reported

#### Scenario: A test failure does not stop later suites

- **WHEN** a suite builds successfully but its test entry point exits non-zero
- **THEN** every other suite SHALL still be run, and its outcome SHALL be
  reported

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