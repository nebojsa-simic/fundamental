# Spec Delta

## ADDED Requirements

### Requirement: Test build scripts propagate a failed build

Every `build-*-amd64*.sh` and `build-*-amd64*.bat` under `tests/` SHALL exit
non-zero when a compiler or linker invocation fails. A script SHALL NOT end
with a command that rewrites a failed status as success: a trailing `echo`, or,
in `sh`/`bash`, an `if` with no `else`. A Windows script SHALL NOT terminate
the calling runner, so it SHALL NOT use a bare `exit`.

#### Scenario: Compiler failure fails the build

- **WHEN** a compiler or linker invocation inside a test build script exits
  non-zero
- **THEN** the build script SHALL exit non-zero
- **AND** the test runner SHALL report the suite as a build failure rather than
  as a suite with nothing to run

#### Scenario: A success message cannot mask a failure

- **WHEN** a POSIX test build script has no `set -e` and its compiler
  invocation fails
- **THEN** the script SHALL NOT end on a bare `echo` or on an `if` with no
  `else`, which would return success

#### Scenario: Windows build script returns control

- **WHEN** a Windows test build script finishes, successfully or not
- **THEN** it SHALL return through `exit /b` or by reaching the end of the
  script
- **AND** it SHALL NOT use a bare `exit`, which would terminate the test runner
  before its summary is printed