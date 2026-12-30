# Spec Delta: build-script-hygiene

## ADDED Requirements

### Requirement: Test build scripts build freestanding binaries

Every test build script with a compiler invocation SHALL stay within the policy
gate's bounded build-script grammar and build freestanding binaries according
to the canonical rules in the scenarios below; scripts with no compiler
invocation and no unsupported assignment/construct are no-op placeholders.

#### Scenario: Windows build scripts link freestanding

- **WHEN** a Windows test build script links any executable, including helpers
  and math variants
- **THEN** each compiler invocation includes `-ffreestanding` and each linking
  invocation includes `-nostdlib`, `-Wl,--subsystem,console` and
  `arch/startup/windows-amd64/windows.c`
- **AND** its `-l*` flags are limited to the allowed OS import libraries:
  `kernel32`, `advapi32`, `ws2_32` and `mswsock`

#### Scenario: Linux build scripts link freestanding

- **WHEN** a Linux test build script links any executable, including helpers
  and math variants
- **THEN** each compiler invocation includes `-ffreestanding` and each linking
  invocation includes `-nostdlib`, `arch/startup/linux-amd64/linux.c` and
  `arch/config/linux-amd64/env.c`
- **AND** it contains no `-pthread` and no `-l*` library flags

#### Scenario: Forbidden flags and unlisted import libraries are excluded

- **WHEN** a compiler invocation contains any of `-pthread`,
  `-static-libgcc`, `-shared-libgcc`, `-mwindows`, `-Wl,--subsystem,windows`,
  any Linux `-l*` flag, or a Windows `-l*` library outside `kernel32`,
  `advapi32`, `ws2_32`, `mswsock` (for example `-lmsvcrt` or `-luser32`)
- **THEN** the invocation violates the canonical test build-script rules

#### Scenario: Helper invocations are freestanding

- **WHEN** a suite script builds helper executables such as the process argv
  children or the three `path_type` executables
- **THEN** every helper compiler/link invocation carries the same freestanding
  flags, startup source, env source on Linux and allowed linkage as the suite
  binary

#### Scenario: Object-only compiles are freestanding

- **WHEN** a math variant script compiles a vector object with `-c`
- **THEN** the object compiler invocation includes `-ffreestanding`
- **AND** its suite link is freestanding with the platform startup source

#### Scenario: No-op placeholder stays permitted

- **WHEN** a Windows build script for a Linux-only suite contains no compiler
  invocation and no unsupported assignment/construct, such as
  `tests/file_concurrent/build-windows-amd64.bat`
- **THEN** the script is a valid no-op placeholder and the runner skips that
  suite

#### Scenario: Build-script gate rejects hosted linkage

- **WHEN** a build script leaves the canonical rules or bounded grammar, or
  omits a required freestanding flag/source
- **THEN** the policy gate reports the normalized script path and its
  build-script rule and exits non-zero
