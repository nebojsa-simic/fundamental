# freestanding-runtime Specification

## Purpose

Runtime support needed to link and run `-nostdlib` freestanding binaries without
`libgcc` or a C standard library, including the Windows stack-probe helper.

## Requirements

### Requirement: Freestanding Windows stack-probe support

A Windows x86-64 freestanding build that links the library's startup object
SHALL resolve the compiler-generated `___chkstk_ms` stack-probe helper from the
library, so stack probing can stay enabled without linking `libgcc`.

#### Scenario: Large frame links without libgcc
- **WHEN** a Windows x86-64 freestanding binary is linked with `-nostdlib`,
  without `-mno-stack-arg-probe`, and with the library's Windows startup object,
  and a translation unit contains a function whose frame triggers the
  compiler's stack-probe call
- **THEN** the link SHALL succeed without `libgcc`

#### Scenario: Large frame executes safely
- **WHEN** a function whose frame triggers stack probing is called in a
  freestanding Windows binary
- **THEN** the function SHALL complete without an access violation
- **AND** every page of its frame SHALL be readable and writable

### Requirement: Stack-probe helper ABI

`___chkstk_ms` SHALL preserve the caller's requested frame size in `RAX` and
SHALL leave `RCX` and `RBX` unchanged.

#### Scenario: Requested size survives the probe
- **WHEN** the helper is called with any requested size in `RAX` and returns
- **THEN** `RAX` SHALL still contain the requested size

#### Scenario: Registers survive the probe
- **WHEN** the helper is called with sentinel values in `RCX` and `RBX` and
  returns
- **THEN** `RCX` and `RBX` SHALL still contain those sentinels

#### Scenario: Frame within one page
- **WHEN** the requested size is at most one 4 KiB page
- **THEN** the helper SHALL perform a single probe at the requested depth
  (`return-address slot + 8 - size`) and SHALL NOT probe a full page below it
- **AND** it SHALL return with `RAX` unchanged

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

### Requirement: Freestanding filesystem size probe links without libc

`fun_platform_file_size` SHALL obtain a file's size with a direct `stat` syscall
on Linux-amd64, so the filesystem units link into a `-nostdlib -ffreestanding`
demo with no undefined libc symbol. The reported size and the directory refusal
SHALL be unchanged.

#### Scenario: Freestanding demo links the filesystem units

- **WHEN** a Linux-amd64 demo that compiles `arch/filesystem/linux-amd64/file_size.c`
  is linked with `-nostdlib -ffreestanding`
- **THEN** the link SHALL succeed
- **AND** there SHALL be no undefined reference to `stat`

#### Scenario: Size of a regular file

- **WHEN** `fun_file_size` is called for an existing regular file
- **THEN** it SHALL report the file's byte length

#### Scenario: Directory is refused

- **WHEN** `fun_file_size` is called for a directory
- **THEN** it SHALL fail with `ERROR_CODE_PATH_INVALID`
