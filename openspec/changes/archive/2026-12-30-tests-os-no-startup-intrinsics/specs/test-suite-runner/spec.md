# Spec Delta: test-suite-runner

## MODIFIED Requirements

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
