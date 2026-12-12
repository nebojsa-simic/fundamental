# Spec Delta

## ADDED Requirements

### Requirement: Freestanding Linux thread-local storage is arch-owned

In a freestanding Linux-amd64 build, the arch layer SHALL own the thread-local
storage block instead of relying on compiler TLS. The startup unit SHALL
install the main thread's block before entering application code, and the
thread pool SHALL give every worker its own zero-initialized block. Hosted
builds SHALL keep using the C runtime's thread-local storage and SHALL NOT
have their `%fs` register repointed by library code.

#### Scenario: Main thread slot starts empty

- **WHEN** a freestanding Linux process reads its thread-local value before
  writing it
- **THEN** the value SHALL be 0

#### Scenario: Worker values are isolated

- **WHEN** the main thread has stored a value in its slot and thread-pool
  workers read the slot before writing
- **THEN** each worker SHALL observe 0, not the main thread's value
- **AND** each worker SHALL read back the value it stored

#### Scenario: Main thread value survives worker activity

- **WHEN** a freestanding process stores a value in its slot, runs work on the
  thread pool, and reads the slot afterwards
- **THEN** the main thread SHALL still observe its own value

#### Scenario: Hosted thread pool is unaffected

- **WHEN** a hosted Linux build runs work through the thread pool
- **THEN** the library SHALL NOT change the workers' `%fs` register
- **AND** thread-local access SHALL continue to resolve through the C runtime

### Requirement: Freestanding Linux page size does not require libc

`get_page_size()` SHALL query `sysconf(_SC_PAGESIZE)` only when the build is
hosted. In a freestanding build it SHALL return the 4 KiB base page size
assumed by the Linux memory allocator, without calling libc.

#### Scenario: Freestanding file units link without libc

- **WHEN** a Linux-amd64 binary is linked with `-nostdlib` and any file unit
  that uses `get_page_size()`
- **THEN** the link SHALL succeed with no undefined reference to `sysconf`

### Requirement: Freestanding runtime regression coverage

The repository SHALL contain a freestanding regression test that exercises the
clock and arch-owned thread-local storage from a `-nostdlib -ffreestanding`
binary on Linux and Windows, and that test SHALL be run by the platform test
runners.

#### Scenario: Linux regression test passes

- **WHEN** `tests/freestanding/build-linux-amd64.sh` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0

#### Scenario: Windows regression test passes

- **WHEN** `tests/freestanding/build-windows-amd64.bat` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0