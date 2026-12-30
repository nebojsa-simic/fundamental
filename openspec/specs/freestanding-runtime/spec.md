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
clock, arch-owned thread-local storage and startup memory intrinsics from a
`-nostdlib -ffreestanding` binary on Linux and Windows, and that test SHALL be
run by the platform test runners.

#### Scenario: Linux regression test passes

- **WHEN** `tests/freestanding/build-linux-amd64.sh` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0

#### Scenario: Windows regression test passes

- **WHEN** `tests/freestanding/build-windows-amd64.bat` builds the test and the
  binary runs
- **THEN** every check SHALL pass and the process SHALL exit 0

#### Scenario: Memory intrinsic regression passes

- **WHEN** the freestanding regression test invokes all four startup-provided
  symbols through asm-label wrappers and checks fill, copy, overlap move and
  compare results
- **THEN** every check SHALL pass and the binary links without libc or libgcc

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

### Requirement: Freestanding startup provides compiler-emitted memory intrinsics

On both platforms the arch startup object SHALL define `memcpy`, `memset`,
`memmove` and `memcmp` with standard semantics so compiler-emitted or direct
calls in any `-nostdlib -ffreestanding` binary linking it resolve without
libgcc/libc. `memmove` SHALL handle overlapping ranges; all four SHALL have
standard semantics and SHALL NOT self-call; the freestanding regression SHALL
call each symbol directly and verify behavior.

#### Scenario: Windows test link resolves memory intrinsics

- **WHEN** a Windows freestanding test or demo links the startup object without
  libc or libgcc and compiled code emits or calls `memcpy`/`memset`
- **THEN** the link resolves the symbols from the startup object and succeeds

#### Scenario: Linux test link resolves memory intrinsics

- **WHEN** a Linux freestanding test or demo links the startup object without
  libc or libgcc and compiled code emits or calls `memcpy`, `memset`,
  `memmove` or `memcmp`
- **THEN** the link resolves the symbols from the startup object and succeeds

#### Scenario: Direct symbol-reference regression proves all four symbols

- **WHEN** the freestanding regression test declares
  `test_startup_memcpy`/`test_startup_memset`/`test_startup_memmove`/
  `test_startup_memcmp` with GCC asm labels `memcpy`/`memset`/`memmove`/
  `memcmp` and calls all four
- **THEN** each call resolves to the startup-provided symbol and missing any
  symbol fails the link
- **AND** the test fails if any implementation returns wrong bytes or compare
  order

#### Scenario: Memory intrinsic semantics are correct

- **WHEN** a freestanding binary zero-fills, copies, moves overlapping ranges
  forward or backward, and compares equal or differing byte ranges
- **THEN** the filled bytes are all zero, the moved overlap preserves the
  overlap semantics, and comparison returns the correct sign/zero relation

#### Scenario: Startup intrinsic implementations do not self-call

- **WHEN** the startup units are compiled with `-ffreestanding` at `-Os` and
  `-O0` and inspected with `nm`/`objdump -dr`
- **THEN** all four symbols are defined and no relocation in their bodies
  targets themselves or libc/libgcc

### Requirement: Linux freestanding test links capture startup environment

Every Linux freestanding test link SHALL include
`arch/config/linux-amd64/env.c`. The Linux startup unit SHALL keep its strong
reference to `fun_arch_set_envp` and pass `argv + argc + 1` so environment
lookups observe the process environment block; a link that omits `env.c` SHALL
fail with an undefined reference to `fun_arch_set_envp`.

#### Scenario: Linux link with env unit resolves startup environment

- **WHEN** a Linux freestanding test binary links
  `arch/startup/linux-amd64/linux.c` with
  `arch/config/linux-amd64/env.c`
- **THEN** the link succeeds with no undefined `fun_arch_set_envp`
- **AND** an environment lookup observes the process environment

#### Scenario: Linux link without env unit fails

- **WHEN** a Linux freestanding test binary links the startup unit without
  `arch/config/linux-amd64/env.c`
- **THEN** the link fails with an undefined reference to `fun_arch_set_envp`
- **AND** the build-script gate reports the distinct
  `build-missing-env-source` rule mapped from its own table key

### Requirement: Test-only Linux raw-syscall support unit

Linux test seams that need POSIX scaffolding SHALL link the test-only seam unit
`tests/test_sys_linux-amd64.c`, which supplies the closed POSIX symbol surface
(files, process, threads, directories, sockets and errno) with raw x86-64
syscalls and no banned C stdlib headers/calls. It SHALL live under `tests/`,
compile under the standards/feature flags its consumer scripts use, be
classified as a seam, and SHALL NOT be vendored or linked into hosted builds.

#### Scenario: Raw-syscall unit supports file and process seams

- **WHEN** a Linux seam uses open/read/write/close/unlink/stat/lstat/chmod/
  access/mkdir/rmdir/rename/chdir/readlink/symlink/mkfifo/mkdtemp or
  fork/execve/waitpid/_exit
- **THEN** the test links and performs the operation through raw syscalls
- **AND** `errno` reports the failed syscall error

#### Scenario: Raw-syscall unit supports threads and directories

- **WHEN** a Linux seam creates/joins/detaches a pthread or opens/reads/lists/
  closes a directory
- **THEN** thread execution uses clone/futex with a per-thread TLS block and
  directory iteration uses `getdents64`
- **AND** the suite runs without libc or libpthread

#### Scenario: Raw-syscall unit supports sockets and sleep

- **WHEN** a Linux network peer, network-server, sync or thread-pool seam uses
  sockets, `select`, `usleep` or byte-order helpers
- **THEN** the calls execute through raw syscalls and pass the suite

#### Scenario: Raw-syscall unit compiles under per-script standards

- **WHEN** `tests/test_sys_linux-amd64.c` is compiled with each standard and
  feature-define combination used by its 18 consumer build scripts (including
  `--std=c17`, default gnu17, gnu11 and
  `-D_POSIX_C_SOURCE=199309L`/`200809L` where used)
- **THEN** every combination compiles cleanly with `-ffreestanding`

#### Scenario: Raw-syscall unit passes the source policy

- **WHEN** the policy gate scans `tests/test_sys_linux-amd64.c`
- **THEN** it is classified as a seam unit and contains no banned C stdlib
  header, call, macro or object
- **AND** it is not included in any hosted or vendored build

#### Scenario: Test-only support unit is not vendored

- **WHEN** the sibling `fundamental-cli` vendor step copies library trees
  (`arch`, `src`, `include`, `.opencode/skills`) into its vendor directory
- **THEN** `vendor/fundamental` contains no `tests/test_sys_linux-amd64.c`,
  no `tests/` scaffolding and no test-only build scripts
