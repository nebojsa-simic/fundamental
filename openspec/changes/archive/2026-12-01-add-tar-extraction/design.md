# Design

## Context

See proposal.md — Why. Change 1 added gzip decompression; this change reads the
tar container and writes entries to disk. Existing modules use caller-allocated
buffers, `CanReturnError` result types, error codes in `error.h`, and platform
code only under `arch/`.

Spike (execution): `git archive --format=tar HEAD` produces a global PAX header
(`typeflag 'g'`, name `pax_global_header`) followed by regular (`'0'`) and
directory (`'5'`) entries; no per-file (`'x'`) header appears when names fit.
GitHub release downloads add a top-level `<repo>-<sha>/` directory, which a
caller path mapper can strip.

## Goals / Non-Goals

**Goals:**
- Parse ustar headers and iterate entries from a memory buffer.
- Handle PAX global (`g`) and per-file (`x`) headers, including `path=` and
  `size=` overrides; expose the header name and PAX path separately.
- Extract files/directories with a path mapper, filter, and statistics.
- Format-agnostic reader interface for future archive formats.
- Prevent path traversal on Windows path syntax.

**Non-Goals:**
- Creating tar archives.
- Base-256 numeric fields, GNU long-name/long-link entries, sparse files.
- Preserving permissions, ownership, timestamps.
- Creating symlinks or hardlinks.
- Streaming from disk; the whole tar is in memory.
- Linux build/test and Linux `file_create` arch (Windows only for this change).

## Decisions

### Tar parsing, bounds, and StringWithLength
A tar header is 512 bytes: `name[100]`, `size[12]`, `chksum[8]`, `typeflag[1]`,
`magic[6]`, `prefix[155]`, and other fixed fields. An entry's data begins after
its header and occupies `round_up(size, 512)` bytes; the next header follows
that padding. A header is rejected with `ERROR_CODE_ARCHIVE_TAR_INVALID` when
its unsigned checksum (with `chksum` read as spaces) is wrong, a parsed
numeric field (checksum, mode, size) is not octal or uses the base-256
high-bit form, the magic is not `ustar`, the
data plus padding crosses the buffer end, or fewer than 512 bytes remain and
they are not an all-zero block. A zero header block or exact end-of-buffer ends
iteration.

Parsed paths are materialized into reader-owned scratch buffers and exposed as
`StringWithLength { length, data }` (length first, pointer second). The scratch
holds at most 512 bytes; overflow returns `ERROR_CODE_BUFFER_TOO_SMALL`.
Alternative (returning pointers into the fixed header fields) cannot represent
prefix+name joins or NUL-terminate safely.

### PAX handling stays explicit
The reader skips global (`g`) headers (not counted as entries) and, for a
per-file (`x`) header, parses `length key=value\n` records into a separate
scratch buffer. It stores `path=` and `size=`. The next real entry exposes
`name` (ustar name+prefix) and `alternate_name` (PAX path) separately; the
extraction path mapper receives both. A `size=` override replaces the entry's
size for data and next-header location. Multiple consecutive `x` headers
override earlier values. Malformed records return `_TAR_INVALID`. Alternative
(merging PAX into `name`) loses the explicit distinction the caller asked for.

### Generic reader interface
A `FunArchiveReader` holds a vtable with a `next` operation and an opaque state
pointer. Tar provides an adapter that drives `fun_archive_tar_next`. Extraction
consumes only the generic reader; tests also drive extraction with a fake
non-tar reader to prove the abstraction.

### Extraction pipeline and precedence
For each entry, in order: select the alternate name if present else the header
name; run the optional mapper (receiving both) into a NUL-terminated buffer;
skip if the mapped path is empty; apply the optional filter (skip if false);
skip symlink/hardlink/unknown types. Only then, for regular files and
directories, validate the mapped path for safety and abort with
`ERROR_CODE_ARCHIVE_PATH_UNSAFE` when unsafe. This ordering means unsafe paths
on filtered-out or non-regular entries never cause an abort because nothing is
written for them.

Path safety checks the raw mapped bytes with both separators: reject a leading
`/` or `\`, a path whose second byte is `:` (drive letter or drive-relative),
any UNC form (covered by a leading `\`), and any component equal to `..` when
split on `/` or `\`. `.` components are allowed.

For a directory entry, create the directory (parents included); implicit
parents are not counted. For a regular file, create parent directories, then
truncate/create the file with `fun_filesystem_create_file` and, when size is
non-zero, write the data with `fun_write_memory_to_file` + `fun_async_await(&r,
-1)`. Truncating first gives overwrite semantics regardless of the write path's
append/extend behavior. File I/O failures are returned as
`ERROR_CODE_ARCHIVE_WRITE_FAILED`.

### Path construction
The mapped path is NUL-terminated by copying exactly `length` bytes (the
`StringWithLength` contract does not guarantee termination). Full paths are
built with `fun_string_join` (target + separator, then + mapped), which has no
255-byte parameter limit; `fun_string_template` is not used because its `$`
parameters pass through a 256-byte buffer. A 512-byte buffer bounds the full
path; overflow returns `ERROR_CODE_BUFFER_TOO_SMALL`. Note
`fun_filesystem_create_directory` has its own 512-byte internal limit.

### Empty-file creation
`fun_filesystem_create_file(Path)` creates or truncates a zero-length file and
returns an `ErrorResult`. The Windows implementation uses
`CreateFileW(..., CREATE_ALWAYS, ...)` and closes the handle; a platform failure
returns `ERROR_CODE_PERMISSION_DENIED` with a message. It does not create parent
directories (the extractor does). Linux is out of scope; only the Windows arch
file is added, and a Linux follow-up is noted.

### Statistics
`FunArchiveStats` counts regular files written (including zero-byte files),
explicit directory entries created, and skipped entries (filtered out, empty
mapped path, symlink/hardlink/unknown). PAX structural headers are not counted.
`bytes_written` sums regular-file sizes. On abort, fields reflect completed
work.

### Error codes
`ERROR_CODE_ARCHIVE_TAR_INVALID` (310), `_PATH_UNSAFE` (311), `_WRITE_FAILED`
(312) with `ERROR_RESULT_*` statics (304-309 are taken by compression; 310-312
are free).

## Risks / Trade-offs

- **512-byte path buffers** → long PAX paths or deep target directories return
  `BUFFER_TOO_SMALL`; documented.
- **Whole-tar-in-memory** → required by the non-goal of streams.
- **GitHub root directory** → not stripped implicitly; callers use the mapper.
  The demo extracts as-is.
- **ustar+PAX only** → base-256 and GNU long-name/long-link are rejected.
- **No Linux QA/arch** → platform-neutral library code; Windows-only scripts
  and QA as requested.
- **Absolute target with a non-current drive** → the existing `Path` type and
  `fun_path_to_string` drop a drive letter, so extraction to an absolute target
  on a different drive is not reliable. Follow-up: make `Path` drive-aware or
  add string-based filesystem creation. The intended `fun init` use is a
  relative target.
- **Windows `MAX_PATH` (260)** → `CreateFileW` conversions in the file and
  filesystem arch code use `MAX_PATH`, so paths longer than 259 characters
  fail even though `FUN_ARCHIVE_PATH_CAPACITY` is 512. Follow-up: use long-path
  APIs.