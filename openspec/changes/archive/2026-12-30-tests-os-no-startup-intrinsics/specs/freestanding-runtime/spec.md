# Spec Delta: freestanding-runtime

## ADDED Requirements

### Requirement: Freestanding startup defines no memory intrinsics

The Windows and Linux arch startup units SHALL NOT define `memcpy`, `memset`,
`memmove` or `memcmp`. A `-nostdlib -ffreestanding` link that needs one of
those symbols SHALL fail without libc or libgcc rather than resolve it from the
startup object.

#### Scenario: Windows startup object defines no memory intrinsics

- **WHEN** `arch/startup/windows-amd64/windows.c` is compiled with
  `-ffreestanding` and inspected with `nm`
- **THEN** none of `memcpy`, `memset`, `memmove` or `memcmp` SHALL be defined
  by the startup object

#### Scenario: Linux startup object defines no memory intrinsics

- **WHEN** `arch/startup/linux-amd64/linux.c` is compiled with
  `-ffreestanding` and inspected with `nm`
- **THEN** none of `memcpy`, `memset`, `memmove` or `memcmp` SHALL be defined
  by the startup object

#### Scenario: Link needing a memory intrinsic fails

- **WHEN** a freestanding binary that references one of the four memory
  intrinsic symbols is linked with `-nostdlib` and the arch startup unit
- **THEN** the link SHALL fail with an undefined reference to that symbol
- **AND** no libgcc or libc fallback SHALL resolve it

### Requirement: Freestanding runtime regression covers clock TLS and thread pool

The repository SHALL contain a freestanding regression test that exercises the
clock, arch-owned thread-local storage and thread pool from a
`-nostdlib -ffreestanding` binary on Linux and Windows, and that test SHALL be
run by the platform test runners without startup memory intrinsics.

#### Scenario: Linux regression test passes

- **WHEN** `tests/freestanding/build-linux-amd64.sh` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0

#### Scenario: Windows regression test passes

- **WHEN** `tests/freestanding/build-windows-amd64.bat` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0

#### Scenario: Startup memory wrappers are absent from the regression

- **WHEN** `tests/freestanding/test.c` is inspected
- **THEN** it SHALL contain no asm-label wrappers or checks for startup
  `memcpy`, `memset`, `memmove` or `memcmp`
- **AND** the clock, TLS isolation and thread-pool checks SHALL still run and
  the binary SHALL link without libc or libgcc

## REMOVED Requirements

### Requirement: Freestanding startup provides compiler-emitted memory intrinsics

**Reason**: Tests now compile at `-Os` and resolve any compiler-emitted memory
operation in test code with `fun_memory_*` primitives instead of relying on
startup-provided runtime definitions.

**Migration**: Remove the `memcpy`, `memset`, `memmove` and `memcmp`
definitions from both arch startup units and the wrapper/regression checks from
`tests/freestanding/test.c`; if a test at `-Os` still reports an undefined
memory intrinsic reference, rewrite that test source to use `fun_memory_copy`,
`fun_memory_fill` or `fun_memory_compare`.

### Requirement: Freestanding runtime regression coverage

**Reason**: The requirement included a memory-intrinsic regression scenario
that exercised startup-provided `memcpy`, `memset`, `memmove` and `memcmp`;
those startup definitions are removed and the regression now covers only clock,
arch-owned TLS and thread pool.

**Migration**: Keep the existing Linux/Windows regression scenarios and the
clock, TLS isolation and thread-pool checks in `tests/freestanding/test.c`,
and drop the asm-label startup memory wrappers and checks; the replacement
requirement is "Freestanding runtime regression covers clock TLS and thread
pool".
