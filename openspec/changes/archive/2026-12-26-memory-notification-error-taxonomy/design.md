# Design

## Context

See `proposal.md` - Why. Constraints that shape the approach:

- `arch/memory/linux-amd64/memory.c` and `arch/file/linux-amd64` are zero-libc:
  failures are negative syscall return values, and there is no `errno` global.
- `arch/memory/windows-amd64/memory.c` uses raw Win32 heap APIs and stores
  `GetLastError()` directly; `HeapValidate` does not set a last error (a probe on
  a freed block returned stale 126), and `HeapSize` returns `(size_t)-1` on an
  invalid block.
- Existing `arch/file/<platform>/file_error.h` already holds the file error
  tables. `fileNotification.c` lives beside it and needs no new translation
  table.
- Every module is compiled from explicit `.c` lists in build scripts and is
  vendored by copying whole `arch/`, `src/` and `include/` trees. A header-only
  helper therefore needs no build entry and is vendored automatically.
- `tests/error` is the existing cross-platform taxonomy suite. It compiles one
  shared source plus one platform map test, and already links the file, stream,
  async, memory and console sources.

## Goals / Non-Goals

**Goals:**

- Every failure path in `arch/memory` and in the file change-notification
  operations reports a documented `ERROR_CODE_*` value with a non-NULL message.
- One header-only memory mapper per platform; notification reuses the existing
  file mapper, with no notification-specific error codes.
- Reject notification paths of 512 bytes or more before any copy into fixed
  buffers, and make parent-directory extraction capacity-bounded.
- Windows `fun_memory_reallocate(NULL, n)` conforms to the documented
  "NULL pointer, no error" contract without depending on `GetLastError()`.
- Cover the strategy with mapper-row tests and portable public-API tests on
  both platforms, explicitly documenting review-only branches.

**Non-Goals:**

- Changing successful allocation/notification results or the notification and
  io_uring designs (the Windows NULL-reallocation error message now comes from
  `ERROR_RESULT_NO_ERROR`).
- Translating raw error numbers in other modules.
- Changing `fun_memory_free()`'s NULL semantics (Linux treats `*memory == NULL`
  as success; Windows behaviour beyond error translation is unchanged).
- Adding a new public memory API or a new `.c` file.

## Decisions

### 1. New codes occupy the free 260-262 block

`ERROR_CODE_MEMORY_ALLOCATION_FAILED` = 260,
`ERROR_CODE_MEMORY_OPERATION_FAILED` = 261 and `ERROR_CODE_INVALID_ARGUMENT`
= 262 are appended to the module-code area between the thread-pool block
(250-252) and the JSON block (270-280). The values are free of existing library
codes, above all common Linux x86_64 errno values (1-133) and Windows system
error values in that range (the surrounding Win32 codes are 259 then 266), and
inside the full 16-bit range preserved by `fun_error_result()`. Code values are
public and appended, never renumbered.

Matching statics carry short non-NULL messages:
`ERROR_RESULT_MEMORY_ALLOCATION_FAILED` ("Memory allocation failed"),
`ERROR_RESULT_MEMORY_OPERATION_FAILED` ("Memory operation failed") and
`ERROR_RESULT_INVALID_ARGUMENT` ("Invalid argument"). `ERROR_CODE_INVALID_ARGUMENT`
(262) is the generic non-file platform memory argument code;
`ERROR_CODE_FILE_INVALID_ARGUMENT` (21) remains the file handle misuse code and
is not reused here because it is file-specific.

### 2. Header-only memory mapper per platform, included relatively

New headers:

```c
/* arch/memory/linux-amd64/memory_error.h */
static inline ErrorResult memory_error_from_errno(long error_number,
                                                  const char *message);

/* arch/memory/windows-amd64/memory_error.h */
static inline ErrorResult memory_error_from_win32(DWORD code,
                                                  const char *message);
```

Linux defines distinct local constants `ARCH_MEM_ERRNO_ENOMEM` (12),
`ARCH_MEM_ERRNO_EINVAL` (22) and `ARCH_MEM_ERRNO_EOVERFLOW` (75) instead of bare
errno macros, because the header is also compiled into hosted test translation
units that include `<errno.h>` through standard headers. Distinct names avoid
any macro collision with `file_error.h`'s unconditional `ARCH_ERRNO_*` macros,
so include order between the two platform headers does not matter. The Windows
header includes `<windows.h>` itself before `"fundamental/error/error.h"`, making
it self-contained like `file_error.h`; the Linux header includes
`"fundamental/error/error.h"`.

Mapping rows:

- Linux: `ENOMEM` -> `ERROR_CODE_MEMORY_ALLOCATION_FAILED`; `EINVAL` ->
  `ERROR_CODE_INVALID_ARGUMENT`; `EOVERFLOW` -> `ERROR_CODE_INTEGER_OVERFLOW`;
  anything else -> `ERROR_CODE_MEMORY_OPERATION_FAILED`.
- Windows: `ERROR_NOT_ENOUGH_MEMORY` and `ERROR_OUTOFMEMORY` ->
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED`; `ERROR_INVALID_PARAMETER` ->
  `ERROR_CODE_INVALID_ARGUMENT`; `ERROR_ARITHMETIC_OVERFLOW` ->
  `ERROR_CODE_INTEGER_OVERFLOW`; anything else ->
  `ERROR_CODE_MEMORY_OPERATION_FAILED`.

The Linux map test also asserts the numeric constant values
`ARCH_MEM_ERRNO_ENOMEM == 12`, `ARCH_MEM_ERRNO_EINVAL == 22` and
`ARCH_MEM_ERRNO_EOVERFLOW == 75` alongside the mapping rows.

`arch/memory/<platform>/memory.c` includes `"memory_error.h"` from its own
directory: on Linux after `"fundamental/memory/memory.h"`, and on Windows after
`#define WIN32_LEAN_AND_MEAN` and `<windows.h>` so the lean-and-mean setting is
still active. Platform test files include it with the same relative path already
used for `file_error.h`, after `file_error.h` in the existing map tests. No new
`.c` file or library build-script entry is needed. Rejected alternatives:
putting memory rows in `file_error.h` (couples two modules and names the helper
for the wrong domain), a shared `arch/error` module (would require include-path
changes in every build script), and duplicating switch statements in each
source.

### 3. NULL checks, invalid blocks and platform failures are classified at the site

- **NULL arguments:** Linux `fun_memory_fill`, `fun_memory_size` and
  `fun_memory_copy` and the equivalent Windows functions return
  `ERROR_CODE_NULL_POINTER` (with their existing descriptive message) instead
  of literal 22 or `ERROR_INVALID_PARAMETER`. `fun_memory_size(NULL)` still
  returns `value == 0`.
- **Invalid blocks (Windows, review-verified):** `HeapValidate` failure in
  `fun_memory_fill` returns `ERROR_CODE_INVALID_ARGUMENT` directly, and `HeapSize`
  returning `(size_t)-1` in `fun_memory_size` likewise returns
  `ERROR_CODE_INVALID_ARGUMENT` directly. Do not call `GetLastError()` for either
  branch. Explore-spike evidence: the old code read `GetLastError()` after
  `HeapValidate` failed on a freed block, and because `HeapValidate` does not
  set a last error, the result carried stale 126. A probe showed `HeapSize` on a
  freed or stack pointer can crash with heap corruption. Both branches are
  review-verified only and are not public-API tested (the freed-pointer test was
  dropped for use-after-free risk); the `ERROR_INVALID_PARAMETER` mapper row
  covers `ERROR_CODE_INVALID_ARGUMENT`.
- **NULL reallocation:** Windows `fun_memory_reallocate(NULL, n)` returns
  `value = NULL` with `ERROR_RESULT_NO_ERROR` before calling the heap, matching
  Linux and the memory specification, instead of relying on `GetLastError() ==
  0`. Because the static carries a NULL message, the old code-0/non-NULL
  "Failed to reallocate memory" message is removed deliberately.
- **Allocation-limit prechecks (Linux):** the precheck in
  `fun_memory_allocate` that rejects an overflowing size returns
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED`. `fun_memory_reallocate` gains the same
  precheck after its `memory == NULL` early return:
  `newSize > (size_t)-1 - sizeof(MemoryBlockHeader) - PAGE_SIZE` returns
  `value = NULL` with `ERROR_CODE_MEMORY_ALLOCATION_FAILED` before computing
  `newTotal`/`newPages`. Without it, `newSize = (size_t)-1` wraps `newTotal` and
  computes `newPages == 4096`: when the existing block is one page
  (`oldPages == 4096`) the `oldPages == newPages` branch returns the original
  pointer with `hdr->size = (size_t)-1`, and for a larger block `mremap` shrinks
  it to 4096 bytes and likewise leaves `hdr->size = (size_t)-1`.
- **Huge reallocation (both platforms):** Windows spike results on the current
  tree: `fun_memory_allocate((size_t)-1)` returns `value = NULL`, code 8
  (`ERROR_NOT_ENOUGH_MEMORY`), message "Failed to allocate memory";
  `fun_memory_reallocate(existing, (size_t)-1)` returns `value = NULL`, code 8,
  message "Failed to reallocate memory" while the original pointer remains
  valid and freeable; direct `HeapReAlloc(hHeap, 0, ptr, (size_t)-1)` sets
  `GetLastError() == 8`; and a successful `HeapAlloc` leaves `GetLastError()`
  untouched (sentinel survived). Therefore both Windows allocation paths route
  through `memory_error_from_win32()` to `ERROR_CODE_MEMORY_ALLOCATION_FAILED`
  with no extra Windows guard, and successful allocations are unaffected. Linux
  uses the new reallocation overflow precheck. A shared public test reallocates
  an existing block to `(size_t)-1` and expects NULL with
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED` and the original block still freeable.
- **Platform failures:** every `mmap`/`mremap`/`munmap` negative return and
  every failed Windows heap call (capturing `GetLastError()` immediately)
  passes through `memory_error_from_errno()` /
  `memory_error_from_win32()`, preserving the operation message. Existing
  success results and free-NULL semantics are otherwise untouched.

### 4. Notification reuses the existing file error tables

No new error codes or notification-specific mapper are introduced.

- **Linux `fileNotification.c`:** includes `"file_error.h"` from the same
  directory. `inotify_init()` failure maps through
  `file_io_error_from_errno(-inotify_fd, "Failed to init inotify")`;
  `inotify_add_watch()` failure maps through
  `file_error_from_errno(-watch_fd, "Failed to add inotify watch")`. A missing
  parent directory is `ENOENT` -> `ERROR_CODE_FILE_NOT_FOUND`; other setup
  failures map per the existing tables and default to
  `ERROR_CODE_FILE_IO_FAILED`, preserving the operation message. The
  `inotify_init` failure branch is review-verified and compile-covered, not
  forced in tests; the missing-directory public case exercises
  `inotify_add_watch`.
- **Windows `fileNotification.c`:** includes `"file_error.h"`. Capture
  `GetLastError()` immediately when `CreateEvent`, `MultiByteToWideChar`,
  `CreateFileW` (directory open) or `CreateThread` fails, before any cleanup
  call that could overwrite it. Each captured value maps through
  `file_error_from_win32()`; `CreateFileW` uses the path table so a missing
  parent gives `ERROR_FILE_NOT_FOUND`/`ERROR_PATH_NOT_FOUND` ->
  `ERROR_CODE_FILE_NOT_FOUND`, and unmapped setup failures become
  `ERROR_CODE_FILE_IO_FAILED`, preserving the operation message. Existing
  cleanup of the event, directory handle, state allocation and thread is
  preserved. The `CreateEvent`, `MultiByteToWideChar` and `CreateThread`
  failure branches are review-verified and compile-covered mapping sites that
  route through `file_error_from_win32()`, not forced in tests; the
  missing-parent public case is the executable directory-open case, and no
  fault injection is required. The file mapper rows in `tests/error` cover
  their error codes.

### 5. Extend `tests/error`; rely on it for notification coverage

`tests/error/test.c` (shared) gains:

- assertions that the three new `ERROR_RESULT_*` statics carry their codes and
  non-NULL messages;
- `fun_memory_allocate((size_t)-1)` -> NULL value and
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED`, exercising the allocator overflow
  precheck on Linux and allocation failure on Windows;
- `fun_memory_allocate((size_t)-1 - sizeof(size_t) - 4096)` -> NULL value and
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED`. This size equals the Linux allocate
  precheck boundary (the check is `>`), so it passes the precheck and fails in
  `mmap` with `ENOMEM`; on Windows it fails `HeapAlloc` with
  `ERROR_NOT_ENOUGH_MEMORY`. The Linux spike verified `value = NULL`, code 260
  and message "Failed to allocate memory", so the mapper is exercised
  non-circularly on both platforms;
- an allocated block reallocated to `(size_t)-1` -> NULL value and
  `ERROR_CODE_MEMORY_ALLOCATION_FAILED` (original block remains owned and is
  freed by the test);
- `fun_memory_fill(NULL, ...)`, `fun_memory_copy` with either NULL pointer and
  `fun_memory_size(NULL)` -> `ERROR_CODE_NULL_POINTER`, with size value 0;
- `fun_memory_reallocate(NULL, 64)` -> NULL value, `ERROR_CODE_NO_ERROR` and
  `.message == NULL`, pinning the Windows regression where code 0 carried a
  non-NULL "Failed to reallocate memory" message;
- `fun_register_file_change_notification` on a missing parent directory built
  with `fun_path_separator()` (no hard-coded separator) -> `ASYNC_ERROR` with
  `ERROR_CODE_FILE_NOT_FOUND` and non-NULL message;
- `fun_register_file_change_notification` with a 600-byte path built with
  `fun_path_separator()` -> `ASYNC_ERROR` with `ERROR_CODE_PATH_TOO_LONG`, no
  notification state or thread started;
- `#include "fundamental/filesystem/filesystem.h"` so the shared test can call
  `fun_path_separator()`.

Acceptance has two layers. Mapper-level acceptance is in the platform map tests,
which include `memory_error.h` after `file_error.h` and assert every mapping
row and message preservation (passing `"m"` and asserting `.message == "m"`);
Windows covers both allocation codes and the overflow row, and Linux covers
rows no public API can produce such as `EINVAL` and `EOVERFLOW` and checks the
numeric `ARCH_MEM_ERRNO_*` values. That also verifies the invalid-platform-
parameter mapping (`EINVAL`/`ERROR_INVALID_PARAMETER` ->
`ERROR_CODE_INVALID_ARGUMENT`). Public-API acceptance covers oversized allocation
and reallocation, the syscall/heap-backed allocation failure above, NULL
arguments, NULL reallocation with NULL message, missing-parent notification and
the over-long notification path on both platforms. The Windows heap invalid-
block branches (`HeapValidate`/`HeapSize`) are review-verified only, not
public-API tested.

The test build scripts add `arch/file/<platform>/fileNotification.c` plus
`src/filesystem/path.c` and `arch/filesystem/<platform>/path.c` so the shared
test can call `fun_path_separator()` and the Windows notification
implementation resolves it. Existing `tests/file_notification` stays
Linux-scoped and unchanged (its Windows build script is a no-op skip);
`tests/error` covers missing-directory registration and over-long path
rejection on both platforms, and the Linux notification suite remains a
success-path regression check.

### 6. Notification path length guard and bounded parent extraction

Security review reproduced a pre-existing stack buffer overflow in the exact
`fileNotification.c` files this change touches: passing a 599-byte path to
`fun_register_file_change_notification` crashes both platforms at HEAD
(Windows `STATUS_STACK_BUFFER_OVERRUN`, Linux `stack smashing detected`). Both
`get_parent_dir()` helpers copy `filePath` into a fixed 512-byte stack buffer
with no bound (`dir_path[512]` via `strcpy_local()` on Linux;
`dir_path_utf8[512]` via the manual copy loop on Windows).

Minimal fix, applied identically on both platforms:

- **Public-API path guard:** after the existing NULL path/callback check and
  before allocating the notification state, copying the path or touching the
  OS, measure the path length (local loop; the Linux unit stays zero-libc). A
  path of 512 bytes or more returns `ASYNC_ERROR` with the existing
  `ERROR_RESULT_PATH_TOO_LONG` / `ERROR_CODE_PATH_TOO_LONG`; no state, event,
  watch, directory handle or monitoring thread is created.
- **Bounded `get_parent_dir()`:** pass the destination capacity (512) and have
  the helper reject a source or extracted parent that does not fit; copying is
  limited to at most `capacity - 1` bytes plus the NUL terminator. Existing
  parent extraction for valid paths is preserved, including separator handling
  and the `.` fallback when the path has no parent separator. This is defense in
  depth if a caller ever passes a smaller destination buffer.
- **Buffer sizing for accepted paths:** an accepted path is at most 511 bytes
  plus NUL, fitting the 512-byte `dir_path` / `dir_path_utf8` stack buffers; the
  extracted parent is no longer than that. For the Windows wide conversion,
  at most 511 UTF-8 bytes decode to at most 511 UTF-16 code units (each 4-byte
  UTF-8 sequence yields 2 UTF-16 units, no more than its byte count, and shorter
  sequences yield at most 1 unit per byte), plus NUL, so
  `wchar_t dir_path[512]` is sufficient.
- **Tests:** the shared `tests/error/test.c` registers a 600-byte path built
  with `fun_path_separator()` and asserts `ASYNC_ERROR` with
  `ERROR_CODE_PATH_TOO_LONG` and no state/thread started; the same test runs on
  both platforms and would crash without the guard.

## Risks / Trade-offs

- [Raw-code changes are observable to callers comparing old values] ->
  documented as breaking in the proposal, including Windows `HeapSize` code 1
  becoming 262 and the Windows NULL-reallocation message becoming NULL; no
  in-repository caller compares these raw values, and the new codes are
  documented library constants.
- [Linux has no public API path that produces `EINVAL` or `EOVERFLOW` from
  memory operations] -> mapper-level acceptance asserts those rows directly in
  `tests/error/test_map_linux-amd64.c`, following the existing file mapper
  tests, while public-API tests cover the reachable cases.
- [Windows heap invalid-block branches cannot be safely public-tested] -> a
  probe observed heap corruption when sizing a freed or stack pointer and
  `HeapValidate` does not set a last error; both branches are classified
  directly as `ERROR_CODE_INVALID_ARGUMENT`, explicitly review-verified only,
  and covered by the `ERROR_INVALID_PARAMETER` mapper row. The freed-pointer
  public test was dropped for use-after-free risk.
- [Windows huge reallocation depends on `HeapReAlloc` setting an allocation
  error] -> spike verified direct `HeapReAlloc(..., (size_t)-1)` sets
  `GetLastError() == 8` (`ERROR_NOT_ENOUGH_MEMORY`), successful `HeapAlloc`
  leaves `GetLastError()` untouched, and the original block survives the failed
  reallocation; the mapper handles code 8 with no extra guard, and the shared
  public huge-reallocation test pins `ERROR_CODE_MEMORY_ALLOCATION_FAILED`.
- [Windows notification setup failures such as `CreateEvent`, path conversion
  or `CreateThread` are hard to force from a portable test] -> these Windows
  branches and Linux `inotify_init` failure are review-verified mapping sites
  that capture before cleanup and route through `file_error_from_win32()` /
  `file_io_error_from_errno()`, compile-checked in `tests/error`; the existing
  file mapper rows cover their error codes and the missing-directory public
  case exercises the directory-open / `inotify_add_watch` branches.
- [Over-long notification paths previously overran fixed stack buffers] ->
  rejected at the public boundary with `ERROR_CODE_PATH_TOO_LONG` before
  allocation or OS calls, and `get_parent_dir()` is capacity-bounded as defense
  in depth; the shared 600-byte-path test runs on both platforms to prevent
  regression.
- [Linux allocation mapper could be covered only by the precheck] -> the
  `fun_memory_allocate((size_t)-1 - sizeof(size_t) - 4096)` public test sits at
  the precheck boundary, passes it and fails in `mmap` with `ENOMEM`, while the
  same size fails `HeapAlloc` on Windows, exercising `memory_error_from_errno()`
  / `memory_error_from_win32()` end to end.
- [New headers might be missed by vendoring] -> `fundamental-cli` vendors whole
  `arch/` trees, and the pre-push vendor/smoke tasks verify it.
- [Adding path sources to `tests/error` could alter link order] ->
  `src/filesystem/path.c` already has no dependencies beyond its own platform
  unit and the headers; both platform build scripts are updated and run.
- [Successful Windows NULL reallocation no longer carries a message] ->
  deliberate: it now returns `ERROR_RESULT_NO_ERROR` (code 0, NULL message) as
  documented by the memory specification; no in-repository caller reads the
  message on code 0.

## Migration Plan

1. Land the three codes and statics in `error.h`.
2. Land `arch/memory/<platform>/memory_error.h` and rewire both `memory.c`
   implementations.
3. Rewire both `fileNotification.c` implementations to `file_error.h`, add the
   512-byte public path guard and make `get_parent_dir()` capacity-bounded.
4. Extend `tests/error` sources and build scripts; run the suite on Windows
   and Linux.
5. Update the specifications and archive the change.

Rollback: revert the commits from these steps; there is no persisted data,
wire format or public API removal.
