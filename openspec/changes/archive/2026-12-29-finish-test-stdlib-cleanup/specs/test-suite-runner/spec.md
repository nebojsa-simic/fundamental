# Spec Delta: test-suite-runner

## ADDED Requirements

### Requirement: Test runners enforce the test source policy gate

The Linux and Windows test runners SHALL run the repository test-source policy
gate before compiling or executing any suite. When the gate passes, the run
SHALL proceed normally. When the gate fails, the runner SHALL report the policy
failure with the gate's violating-file output and exit non-zero without
building or running any suite. A gate failure is a run-level policy failure,
not a suite failure.

#### Scenario: Clean tree proceeds to the suite phase

- **WHEN** the policy gate passes on a tree with compliant test sources
- **THEN** the runner compiles and runs the discovered suites as before
- **AND** prints the aggregate summary on completion

#### Scenario: Linux runner fails before suites on a policy violation

- **WHEN** `run-tests-linux-amd64.sh` runs and the policy gate reports a violation
- **THEN** the runner reports the policy failure including the violating file paths
- **AND** the runner exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Windows runner fails before suites on a policy violation

- **WHEN** `run-tests-windows-amd64.ps1` runs and the policy gate reports a violation
- **THEN** the runner reports the policy failure including the violating file paths
- **AND** the runner exits non-zero
- **AND** no suite build script or test entry point is executed

#### Scenario: Both runners enforce the same policy

- **WHEN** the same suite-built test source violates the policy
- **THEN** the Linux and Windows runners both fail the run and name that file
- **AND** neither runner starts the suite phase

## MODIFIED Requirements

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
