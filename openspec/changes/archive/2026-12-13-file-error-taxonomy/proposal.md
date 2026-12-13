# Proposal

## Why

`arch/file` and `arch/stream` store raw platform failure numbers, and bare
literals, in `ErrorResult.code` (issue #16). That field is a public
`ERROR_CODE_*` namespace (`include/fundamental/error/error.h`), and callers
branch on it, so the current values are actively misleading: a missing file is
reported as `ERROR_CODE_PROCESS_SPAWN_FAILED` (2) on both platforms, a
directory read as `ERROR_CODE_DIRECTORY_EXISTS` (5) on Windows and
`ERROR_CODE_NULL_POINTER` (1) on Linux, and a write into a missing directory as
`ERROR_CODE_PROCESS_NOT_FOUND` (3) on Windows. Because the arch layer is the
only place that knows the real cause, it is also the only place that can
translate it; everywhere above it the information is already lost.

The same slice closes a truncation defect. `ErrorResult.code` is `uint16_t` but
`fun_error_result()` takes `uint8_t`, so any library code ≥ 256 passed through
the constructor is truncated before a caller sees it; sites that assign the
field directly (compound literals, `HRESULT` values) narrow it independently.
Slice 2 of the file/INI consolidation epic
(issue #18) also needs `ERROR_CODE_FILE_EOF` and `ERROR_CODE_FILE_NOT_REGULAR`
to exist before slice 3 and slice 4 can use them, and it must make
"file not found" distinguishable so slice 5's config loader can map it to
`ERROR_CODE_CONFIG_INI_NOT_FOUND`.

## What Changes

- Add library error codes and matching `ERROR_RESULT_*` statics:
  `ERROR_CODE_FILE_NOT_FOUND` (16), `ERROR_CODE_FILE_NOT_REGULAR` (17),
  `ERROR_CODE_FILE_EOF` (18), `ERROR_CODE_FILE_IO_FAILED` (19) and
  `ERROR_CODE_FILE_NOT_OPEN` (20).
- Change `fun_error_result()` to take `uint16_t`, matching `ErrorResult.code`,
  so codes ≥ 256 pass through unchanged.
- Translate platform failures into those codes at the arch boundary, one
  header-only helper per platform used by both `arch/file` and `arch/stream`:
  - Linux: negative syscall results (zero-libc errno numbers) map to
    `FILE_NOT_FOUND`, `PERMISSION_DENIED`, `FILE_NOT_REGULAR`,
    `PATH_TOO_LONG`, `PATH_INVALID`, `INTEGER_OVERFLOW`; anything else to
    `FILE_IO_FAILED`. Path opens and operations on an already-open descriptor
    use separate tables, so an `EINVAL` from ring setup cannot surface as a
    path error. `mmap` failures carry no usable errno in a freestanding build
    and report `FILE_IO_FAILED`.
  - Windows: `GetLastError()` maps to the same codes, with `ERROR_ACCESS_DENIED`
    disambiguated at open sites by `GetFileAttributesW` (a directory becomes
    `FILE_NOT_REGULAR`, not `PERMISSION_DENIED`); `HRESULT`s from the IoRing
    API unwrap `FACILITY_WIN32` before mapping.
- Replace the bare literals: `1` ("any other failure") becomes
  `FILE_IO_FAILED`, and `3` ("stream not properly opened") becomes
  `FILE_NOT_OPEN`. `HRESULT` values are no longer stored raw.
- Report a non-regular file as such instead of letting it fail later:
  Linux `fstat` + `S_ISREG` in the mmap read path and in stream open, Windows
  attribute check at the open site, and the IoRing completion path maps
  `-EISDIR`.
- **BREAKING:** a read that overruns the end of a file now reports
  `ERROR_CODE_FILE_EOF` instead of `ERROR_CODE_INDEX_OUT_OF_BOUNDS` (mmap
  strategy) or `ERROR_CODE_NULL_POINTER` (Linux IoRing strategy). Reads whose
  `offset + bytes_to_read` equals the file size still succeed; only the code
  for a short read changes. This is the "same short-read error" slice 3
  requires. The Windows IoRing read strategy is exempt: it already completes
  without reading (verified defect, tracked separately) and slice 5 removes it.
- Populate an error on Windows IoRing completion failure, which today returns
  `ASYNC_ERROR` with `code == 0`.
- Implement `fun_file_lock_with_timeout()` on Windows, where the public
  function was declared but missing: retry the exclusive open until the
  deadline and return `ERROR_CODE_LOCK_TIMEOUT`. **Behaviour change:** a
  contended `fun_lock_file()` on Windows now waits up to 5 s instead of
  failing immediately with a sharing-violation number.
- New `tests/error` suite (both platforms) for the mapping; tighten the
  existing tests that only asserted "some error".

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `error`: new file-oriented error codes, `fun_error_result()` preserves the
  full 16-bit code space, and a requirement that arch-layer platform failures
  are translated into documented library codes instead of raw numbers.
- `file`: read/write/append/lock failures report a discriminated library code
  (not-found, not-regular, permission, EOF, I/O failure); reads past the end
  report `ERROR_CODE_FILE_EOF`.
- `stream`: open/read/write failures report the same library codes, including
  `ERROR_CODE_FILE_NOT_FOUND`, `ERROR_CODE_FILE_NOT_REGULAR` and
  `ERROR_CODE_FILE_NOT_OPEN`.

## Impact

- `include/fundamental/error/error.h` - five new codes, five new statics,
  `fun_error_result()` signature.
- New `arch/file/linux-amd64/file_error.h` and
  `arch/file/windows-amd64/file_error.h` (header-only, no build-script change);
  `arch/stream/<platform>/stream.h` includes the matching one.
- `arch/file/{linux,windows}-amd64/`: `fileReadMmap.c`, `fileReadRing.c`,
  `fileWriteMmap.c`, `fileWriteRing.c`, `fileAppend.c`, `fileLock.c`, plus
  `fileReadStandard.h` on Windows (dead code today, kept consistent).
- `arch/stream/{linux,windows}-amd64/`: `streamOpen.c`, `streamRead.c`,
  `streamWrite.c`.
- Tests: new `tests/error/`; assertions tightened in `tests/fileRead`,
  `tests/file_permission` and `tests/stream`.
- No public API removal and no behavioural change for successful operations.
  Callers that compared against the old wrong codes must switch to the new
  ones; within this repository only tests do that.
- Scope boundary: the translation applies to the file read/write/append/lock
  operations and the stream open/read/write operations. `fileNotification` and
  `arch/memory` keep their current raw codes; they are tracked as follow-ups,
  as is the Windows IoRing read defect (it reports success without reading,
  which is why the past-EOF requirement is scoped to mmap and the Linux ring
  strategy).