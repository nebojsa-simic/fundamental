# Proposal

## Why

`arch/memory` on both platforms and `arch/file`'s change-notification path still
store raw platform failure numbers or bare literals in `ErrorResult.code`. That
field is the public `ERROR_CODE_*` namespace, so the raw values collide with
unrelated library codes: Linux `ENOMEM` (12) reads as
`ERROR_CODE_INDEX_OUT_OF_BOUNDS` and `EINVAL` (22) is out of the core range;
Windows `ERROR_NOT_ENOUGH_MEMORY` (8) reads as `ERROR_CODE_NOT_DIRECTORY` and
`ERROR_INVALID_PARAMETER` (87) is undocumented; a missing notification parent
directory reports 2 on Linux (`ERROR_CODE_PROCESS_SPAWN_FAILED`) and on Windows
reports either 2 (`ERROR_FILE_NOT_FOUND`, `ERROR_CODE_PROCESS_SPAWN_FAILED`) or
3 (`ERROR_PATH_NOT_FOUND`, `ERROR_CODE_PROCESS_NOT_FOUND`).
The previous taxonomy slice closed the file read/write/append/lock and stream
paths and recorded these remaining sites as follow-up work. Windows
`fun_memory_reallocate(NULL, n)` also returns an error code derived from
`GetLastError()`, so it can report code 0 with a non-NULL error message instead
of the documented "NULL, no error" result.

## What Changes

- Add documented library codes and matching `ERROR_RESULT_*` statics with
  non-NULL messages: `ERROR_CODE_MEMORY_ALLOCATION_FAILED` (260),
  `ERROR_CODE_MEMORY_OPERATION_FAILED` (261) and
  `ERROR_CODE_INVALID_ARGUMENT` (262).
- Add one header-only platform mapper, `arch/memory/<platform>/memory_error.h`
  (no new `.c` file, no library build-script source entries), mapping
  `ENOMEM`/`ERROR_NOT_ENOUGH_MEMORY`/`ERROR_OUTOFMEMORY` to allocation failed,
  `EINVAL`/`ERROR_INVALID_PARAMETER` to invalid argument,
  `EOVERFLOW`/`ERROR_ARITHMETIC_OVERFLOW` to integer overflow, and every other
  failure to memory operation failed.
- Rewire both `arch/memory` implementations: NULL arguments to fill, copy or
  size report `ERROR_CODE_NULL_POINTER`; Windows `HeapValidate`/`HeapSize`
  invalid-block failures report `ERROR_CODE_INVALID_ARGUMENT`; Linux
  `fun_memory_reallocate` gains the same oversized-size precheck as allocate;
  Windows `fun_memory_reallocate(NULL, n)` returns NULL with
  `ERROR_RESULT_NO_ERROR` (code 0 and NULL message, replacing code 0 with the
  "Failed to reallocate memory" message); every syscall or `GetLastError()`
  failure route uses the mapper.
- Rewire both `fileNotification` implementations to the existing
  `arch/file/<platform>/file_error.h` tables: Linux `inotify_add_watch` uses the
  path table and `inotify_init` the operation table; Windows notification setup
  failures (event, path conversion, directory open, thread creation) capture
  the error immediately and map through the platform helper, defaulting to
  `ERROR_CODE_FILE_IO_FAILED`.
- Fold in a security fix for a pre-existing stack buffer overflow in both
  `fileNotification.c` files: reject a notification path of 512 bytes or more
  with `ERROR_CODE_PATH_TOO_LONG` before allocation, copying or OS calls, and
  make `get_parent_dir` bounded to its destination capacity as defense in
  depth.
- Extend `tests/error` on both platforms with mapper rows for
  `memory_error.h` and public-API cases: oversized allocation and reallocation,
  a syscall/heap-backed huge allocation failure, NULL memory arguments, NULL
  reallocation returning no error with a NULL message, notification
  registration for a path whose parent directory does not exist, and a 600-byte
  notification path rejected with `ERROR_CODE_PATH_TOO_LONG`. Link the
  notification and path sources into the `tests/error` build scripts.
- Update the `error`, `memory` and `file` specifications.
- **BREAKING:** callers that compared `ErrorResult.code` against the raw
  platform numbers previously returned by these paths must compare against the
  documented `ERROR_CODE_*` values instead. On Windows, a `HeapSize` failure on
  an invalid block changes from the documented literal 1
  (`ERROR_CODE_NULL_POINTER`) to `ERROR_CODE_INVALID_ARGUMENT` (262). Successful
  operations are unchanged apart from the Windows NULL-reallocation message
  noted above.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `error`: new memory error codes and statics, the memory platform error
  mapping, and platform-failure translation extended to change-notification
  operations.
- `memory`: memory operations report documented failure codes for allocation,
  NULL arguments, invalid arguments/blocks and unclassified platform failures.
- `file`: change-notification registration reports documented file error codes
  for a missing parent directory and unclassified platform setup failures, and
  rejects paths of 512 bytes or more with `ERROR_CODE_PATH_TOO_LONG` without
  overflowing its path buffer.

## Impact

- `include/fundamental/error/error.h`: three new codes and three statics.
- New `arch/memory/linux-amd64/memory_error.h` and
  `arch/memory/windows-amd64/memory_error.h` (header-only).
- `arch/memory/{linux,windows}-amd64/memory.c`.
- `arch/file/{linux,windows}-amd64/fileNotification.c`: error mapping plus the
  public-API path length guard and bounded `get_parent_dir`; a notification path
  of 512 bytes or more now returns `ERROR_CODE_PATH_TOO_LONG` instead of
  overrunning the fixed stack buffer.
- `tests/error/test.c`, `tests/error/test_map_linux-amd64.c`,
  `tests/error/test_map_windows-amd64.c`, and both `tests/error` build scripts.
- No public API removal and no change to the notification or I/O design. The
  only success-result change is that Windows `fun_memory_reallocate(NULL, n)`
  returns `ERROR_RESULT_NO_ERROR` (code 0, NULL message) instead of code 0 with
  the "Failed to reallocate memory" message; successful allocation content and
  return values are unchanged. Other modules' raw error codes remain out of
  scope.
