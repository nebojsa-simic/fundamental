# Spec Delta: freestanding-runtime

## MODIFIED Requirements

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

## ADDED Requirements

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
