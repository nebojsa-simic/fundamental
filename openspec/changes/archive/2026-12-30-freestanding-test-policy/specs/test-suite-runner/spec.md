# Spec Delta: test-suite-runner

## MODIFIED Requirements

### Requirement: Test runners enforce the test source policy gate

The Linux and Windows test runners SHALL run the repository test policy gate
(test source rules, bounded build-script grammar and build-script freestanding
linkage rules) before compiling or executing any suite. When the gate passes,
the run SHALL proceed normally. When the gate fails, the runner SHALL report
the policy failure with the gate's violating-path output and exit non-zero
without building or running any suite. A gate failure is a run-level policy
failure, not a suite failure.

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

## ADDED Requirements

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
