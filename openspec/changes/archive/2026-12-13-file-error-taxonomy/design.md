# Design

## Context

See `proposal.md` - Why. Constraints that shape the approach:

- `arch/file/linux-amd64` is zero-libc: syscalls are issued through inline
  assembly and the failure is the negative return value. There is no `errno`
  global to read and no `S_ISREG`; flag values live in `syscall_nums.h` and
  each file that needs a `struct stat` declares its own copy.
- `arch/file/windows-amd64` uses raw Win32 (`CreateFileW`, `ReadFile`,
  `CreateFileMappingW`) and the IoRing API, which returns `HRESULT`.
- `arch/file` and `arch/stream` are separate modules with separate platform
  directories, but both need the same translation and both are compiled into
  every consumer build script. Adding an include directory would touch every
  test, demo and the vendored copy in `fundamental-cli`; adding a source file
  would additionally need a build entry.
- The default read strategy is mmap (`file_adaptive_choose()` returns
  `FILE_MODE_MMAP` when no adaptive state is supplied), so mmap is the path the
  suites exercise; IoRing is opt-in.

## Goals / Non-Goals

**Goals:**

- One translation implementation per platform, shared by file and stream
  sources, with no duplicated switch statements and no build-script changes.
- Preserve the existing async/poll shape and all success-path behaviour.
- Make every failure code in the covered `arch/file` and `arch/stream`
  operations a member of the documented `ERROR_CODE_*` namespace.

**Non-Goals:**

- Changing which operations fail, other than refusing non-regular streams at
  open (below). Size/policy APIs belong to slice 4.
- Fixing the Windows IoRing read path, which completes without reading; slice 5
  deletes it (tracked in #27). Its setup errors are still translated.
- Touching `arch/memory` or `fileNotification`, which have the same class of
  defect but are outside #16's enumerated sites (tracked in #25).
- Unifying the four local `struct stat` copies in `arch/file` and
  `arch/stream`; the new header only adds the `S_ISREG` mask they need.

## Decisions

### 1. Header-only mapper per platform, included relatively

`file_error.h` holds only `static inline` functions, so it needs neither a
source file nor a build entry:

```c
/* arch/file/linux-amd64/file_error.h */
static inline ErrorResult file_error_from_errno(long error_number,
                                                const char *message);
static inline ErrorResult file_io_error_from_errno(long error_number,
                                                   const char *message);

/* arch/file/windows-amd64/file_error.h */
static inline ErrorResult file_error_from_win32(DWORD code, const char *message);
static inline ErrorResult file_open_error_win32(const char *utf8_path,
                                                const char *message);
static inline ErrorResult file_error_from_hresult(HRESULT hr,
                                                  const char *message);
```

`arch/stream/<platform>/stream.h` includes its own platform's copy as
`"../../file/linux-amd64/file_error.h"` (and the `windows-amd64` equivalent),
so the three stream sources inherit the helper without `-I` flags.

Verified in explore: `fundamental-cli/vendor-fundamental.sh` copies the whole
`arch/`, `src/` and `include/` trees (`cp -r ../fundamental/arch/. ...`), so a
new header is vendored automatically, and every build script compiles explicit
`.c` lists only. Alternatives rejected: a new `arch/error/<platform>` module
(the include directory would have to be added to every build script), and one
copy per module (the tables drift, which is the defect being fixed).

### 2. Two Linux tables: path opens and operations on an open descriptor

The keys are locally defined numeric constants prefixed `ARCH_ERRNO_*` rather
than bare `ENOENT`, because these headers also compile into hosted test TUs
that may include `<errno.h>` indirectly, where a macro redefinition would
warn.

`file_error_from_errno()` is for opens: `ENOENT`/`ENOTDIR` ->
`FILE_NOT_FOUND`; `EACCES`/`EPERM`/`EROFS` -> `PERMISSION_DENIED`;
`EISDIR`/`ENODEV` -> `FILE_NOT_REGULAR`; `ELOOP` -> `PATH_INVALID`;
`ENAMETOOLONG` -> `PATH_TOO_LONG`; `EOVERFLOW` -> `INTEGER_OVERFLOW`; anything
else -> `FILE_IO_FAILED`.

`file_io_error_from_errno()` is for read/write/seek/ftruncate/msync/fsync and
for `io_uring_setup`/`io_uring_enter`: `EBADF` -> `FILE_NOT_OPEN`;
`EISDIR`/`ENODEV` -> `FILE_NOT_REGULAR`;
`EACCES`/`EPERM`/`EROFS` -> `PERMISSION_DENIED`; `EOVERFLOW` ->
`INTEGER_OVERFLOW`; everything else (including `EINVAL` and `EAGAIN`) ->
`FILE_IO_FAILED`. This is why a failed `io_uring_setup` with `EINVAL` cannot
masquerade as a path error: there is no path.

`ENOTDIR` maps to not-found deliberately - a missing path component reads as
"not found" to every caller in this repository - while `PATH_INVALID` stays for
values that failed validation before reaching the OS and for symlink loops.

Locking is the one control-flow exception: `flock` returning `EAGAIN` is a
retry condition inside `fun_file_lock_with_timeout()`, and when the deadline
passes the result is `ERROR_RESULT_LOCK_TIMEOUT`; `EAGAIN` never reaches the
generic table.

`mmap` returns a pointer, so its failure carries no errno in a freestanding
build; it reports `FILE_IO_FAILED` directly.

### 3. Windows disambiguates a denied open with file attributes

`CreateFileW` fails with `ERROR_ACCESS_DENIED` both for a directory and for a
truly unreadable file. `file_open_error_win32()` captures `GetLastError()`
first, then, for `ERROR_ACCESS_DENIED`/`ERROR_DIRECTORY`, converts the UTF-8
path and consults `GetFileAttributesW()`: `FILE_ATTRIBUTE_DIRECTORY` means
`FILE_NOT_REGULAR`, otherwise `PERMISSION_DENIED`. Conversion failure inside
the helper falls back to the plain code, and the helper never overwrites the
captured error.

Remaining rows: `ERROR_FILE_NOT_FOUND`/`ERROR_PATH_NOT_FOUND` ->
`FILE_NOT_FOUND`; `ERROR_WRITE_PROTECT` -> `PERMISSION_DENIED`;
`ERROR_FILENAME_EXCED_RANGE` -> `PATH_TOO_LONG`; `ERROR_HANDLE_EOF` ->
`FILE_EOF`; `ERROR_INVALID_HANDLE` -> `FILE_NOT_OPEN`; everything else ->
`FILE_IO_FAILED`.

Operations on an already-open handle use a second table,
`file_io_error_from_win32()`, which drops the path rows: `ERROR_INVALID_HANDLE`
-> `FILE_NOT_OPEN`, `ERROR_HANDLE_EOF` -> `FILE_EOF`, `ERROR_DIRECTORY` ->
`FILE_NOT_REGULAR`, `ERROR_ACCESS_DENIED`/`ERROR_WRITE_PROTECT` ->
`PERMISSION_DENIED`, everything else -> `FILE_IO_FAILED`. It mirrors the Linux
split so that an unwrapped IoRing `HRESULT` can never surface as a path code.

`HRESULT`s are unwrapped: `HRESULT_FACILITY(hr) == FACILITY_WIN32` maps
`HRESULT_CODE(hr)` through `file_io_error_from_win32()`, anything else is
`FILE_IO_FAILED`. IoRing setup functions keep the mapped `ErrorResult` in a
local and return it from the `cleanup:` label instead of the literal `1`.

### 4. Non-regular detection happens on the open object, not the path

Linux checks `S_ISREG(st_mode)` on the `fstat` of the already-open descriptor in
the mmap read path and in stream open (stream open currently *succeeds* on a
directory and fails only later, at read time). Windows checks the attributes of
the path it just failed to open. The Linux IoRing read path needs nothing
extra: a read on a directory completes with `-EISDIR`.

When stream open fails after creating the descriptor or handle, it closes it and
resets `file_descriptor = -1` / `file_handle = INVALID_HANDLE_VALUE` (including
the existing Windows size-query failure path), so a later read or write hits
`FILE_NOT_OPEN` instead of issuing I/O on a closed or recycled descriptor. The
Windows size-query path cannot be triggered from a portable test; it is
review-verified and noted in the tasks.

Linux read opens use `O_NONBLOCK`, so a FIFO path cannot park the "async" open
before the `fstat` check runs; the mmap read path and stream open then report
`FILE_NOT_REGULAR`. The IoRing read path has no `fstat` gate: `O_NONBLOCK` still
prevents the hang, and a FIFO read surfaces as `FILE_IO_FAILED` (`-EAGAIN`) or
`FILE_EOF` (zero-byte completion). `O_NONBLOCK` is a no-op for regular files.
Consequence for devices: reading a character device is refused as
`FILE_NOT_REGULAR` on the mmap/stream paths instead of producing a size-mismatch
error. Slice 4 makes the same policy explicit for the new handle API.

### 5. EOF becomes `ERROR_CODE_FILE_EOF` on mmap and on Linux IoRing

The mmap pre-check (`offset + bytes_to_read > st_size`) and the Linux IoRing
zero-byte completion both report `ERROR_CODE_FILE_EOF`. This replaces
`INDEX_OUT_OF_BOUNDS` on mmap and the literal `1` on the ring path, and gives
slice 3 the error it says the mmap short-read check must use.

The Windows IoRing read strategy is exempt because it does not currently report
short reads at all: an explore probe (4-byte file, `bytes_to_read = 16`,
`FILE_MODE_RING_BASED`) returned `ASYNC_COMPLETED` with `code == 0` and no data
check. `fileReadRing.c` never compares `cqe.Information` with `bytes_to_read`,
and the first request id is `0`, which matches a zeroed completion record. The
defect is filed as a follow-up; slice 5 deletes the path. Its setup and
completion failures are still translated here.

### 6. Codes live in the core 16-20 range

The codes are used by file, stream and (later) config, so they are appended to
the core block rather than a module block. 16-20 are free; `ERROR_CODE_*`
values are public and are appended, never renumbered. The header is not sorted
numerically (module blocks start at 101, 201 and 305), so "next to the core
codes" means "after 15", nothing more.

### 7. One new test suite, plus tightened existing assertions

`tests/error/` builds on both platforms from one shared source (the same
MinGW-compatible POSIX headers `tests/file_permission` already uses) and covers
the default (mmap) strategy only. It asserts: missing -> `FILE_NOT_FOUND` for
read/stream/write/append/lock; directory -> `FILE_NOT_REGULAR` for
read/stream/write/append and for stream open in read, write and append mode;
the `FILE_NOT_OPEN` follow-up after a failed stream open; past-EOF ->
`FILE_EOF`; lock contention -> `LOCK_TIMEOUT`; zeroed `FileStream` read/write ->
`FILE_NOT_OPEN`; permission -> `PERMISSION_DENIED` for file read and stream
open (self-skipping where mode bits are not enforced); `fun_error_result()`
preserving 305/600; the five `ERROR_RESULT_FILE_*` statics (code and message). The directory target is `.` on both
platforms: Linux `open(".")` succeeds and the `fstat` check rejects it, Windows
`CreateFileW(".")` fails with `ERROR_ACCESS_DENIED` plus
`FILE_ATTRIBUTE_DIRECTORY`. A fixed `"/tmp"` string does not exist on Windows
(`C:\tmp`) and would produce `FILE_NOT_FOUND` from the open instead.

Each platform also gets a table test that includes `file_error.h` directly and
asserts the rows no portable operation can produce: `ENOENT`, `ENOTDIR`,
`ELOOP`, `ENAMETOOLONG`, `EOVERFLOW`, `EBADF`, `EISDIR`, `EROFS`, ring-style
`EINVAL`, and a real over-long path and FIFO on Linux; `ERROR_HANDLE_EOF`,
`ERROR_INVALID_HANDLE`, `ERROR_DIRECTORY`, `ERROR_FILENAME_EXCED_RANGE`,
`ERROR_WRITE_PROTECT`, a `FACILITY_WIN32`/foreign `HRESULT`, and the Windows
over-long-path `FILE_IO_FAILED` behavior. These files are platform-scoped
(`test_map_linux-amd64.c`, `test_map_windows-amd64.c`), not `#ifdef` blocks in
the shared source.

Permission coverage does not guess from `access()`: the test creates a `0000`
file and attempts the read and a stream open, passing when the result is
`ERROR_CODE_PERMISSION_DENIED` and skipping (with a printed note) only when the
attempt succeeds, which is what a filesystem that ignores mode bits does. Any
other code is a failure.

Ring-specific EOF coverage goes into `tests/fileRead/test_linux.c`, which is
already a Linux-only source (no `#ifdef` in the shared file). It probes the
ring path with an exact-length read first and skips with a printed note when the
probe fails with the `io_uring_setup failed` message (seccomp,
`io_uring_disabled`), so a genuine ring regression still fails the suite.
Existing suites that only asserted "some error" get their expected code pinned.

### 8. Windows gains the documented lock timeout

`fun_file_lock_with_timeout()` is declared in the public header but only Linux
implemented it; Windows had only `fun_lock_file()`, and a contended open failed
immediately with a sharing-violation number. The Windows implementation is now
a retry loop: `CreateFileW` with no sharing, retried every 100 ms on
`ERROR_SHARING_VIOLATION`/`ERROR_LOCK_VIOLATION`, deadline measured with the
monotonic `GetTickCount64()`, `ERROR_RESULT_LOCK_TIMEOUT` on expiry, and the
captured error classified through `file_open_error_win32_code()` for anything
else. `fun_lock_file()` delegates with the same 5 s default as Linux. This is
the only behaviour change outside error codes: a contended Windows lock now
waits instead of failing fast.

## Risks / Trade-offs

- [Linux IoRing mapping is only reachable with `FILE_MODE_RING_BASED`] ->
  covered by `tests/fileRead/test_linux.c` for EOF and by
  `tests/error` for the mmap path; the rest is review-verified.
- [Windows IoRing read completes without reading] -> probe-verified, filed as
  #27, path deleted by slice 5; the past-EOF requirement names the exemption
  rather than pretending otherwise.
- [The Windows IoRing paths share one ring without per-request completion
  routing] -> pre-existing defect, unchanged by this slice (a consumed foreign
  completion still terminates the consuming request, as before, so nothing is
  left pending forever), filed as #26; slice 5 deletes the paths.
- [Changing past-EOF from `INDEX_OUT_OF_BOUNDS` to `FILE_EOF` is observable] ->
  in-repo callers are two code comparisons in `tests/fileRead/test_linux.c`
  plus two "any error" assertions that the tasks pin to the new code; no
  library code branches on it. Documented as breaking in the proposal.
- [Refusing non-regular streams changes behaviour for FIFO/device readers] ->
  no in-repo consumer streams a non-regular file; slice 4 makes the same
  refusal a stated policy.
- [Permission tests are environment-dependent] -> the attempt-and-classify
  approach above skips only when the OS actually allows the read.
- [`ERROR_ACCESS_DENIED` + attributes is a check after the failing call, not an
  atomic decision] -> only the error classification can race; the operation has
  already failed either way.
- [The widened constructor accepts 0-65535 without validation] -> the
  requirement pins the domain and the mapping requirements forbid raw numbers;
  a stray value is a caller bug, not a truncation.
- [The `fundamental-cli` Linux smoke test cannot build that repository] ->
  pre-existing: its own Linux build script omits `cmd_update.c` and other
  sources, and `page_size.h` references `sysconf` under `-nostdlib`; the
  committed (pre-vendor) vendored tree has the same `page_size.h`, so this is
  not caused by the change. The Windows smoke test (19/19) and the re-vendor
  sanity check pass, and both library test suites are green.

## Migration Plan

1. Land the codes and the `fun_error_result()` signature change. Linux callers
   pass values <= 255 (library codes or single errno values), so widening to
   `uint16_t` changes no existing result there; `arch/memory` on Linux passes
   the negated (positive) errno. On Windows, `arch/memory` passes raw
   `GetLastError()` values, which now pass through untruncated instead of
   wrapping into the core range - still out-of-namespace, tracked in #25. A
   negative argument would now yield 65535 instead of 255, and none exist in
   the tree.
2. Land the platform mappers and rewire the covered `arch/file`/`arch/stream`
   sites.
3. Land `tests/error` and tighten existing assertions; run both platform
   suites.

Rollback: revert the commits from these three steps; there is no persisted data
or format change.