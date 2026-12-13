# Proposal

## Why

The `file` module can only read, write and append a whole buffer per call: every
operation opens its target, computes a size, transfers, and closes again. Callers
that need a sequential read or several ranged accesses on one file either reopen
per call or hand-roll a `stat -> allocate -> read` composition. This change
introduces the caller-owned handle that the rest of the file-engine work builds
on (stream providers, config loading, lazy INI), without replacing the measured
mmap / io_uring / IoRing strategies.

## What Changes

- Add a caller-owned `FileHandle` and `FunFileFlags` to `file.h`, plus
  `fun_file_open`, `fun_file_size_of`, `fun_file_read_at`, `fun_file_write_at`,
  `fun_file_read_whole`, `fun_file_flush` and `fun_file_close`.
- `fun_file_open` carries the I/O policy: `READ`, `WRITE`, `APPEND`, `TRUNCATE`,
  `REQUIRE_EXISTING` and `FOLLOW_LINKS`. Without `FOLLOW_LINKS` an open refuses
  symbolic links and non-regular targets; FIFOs cannot block the open; only a
  write or append open creates a missing target. The chosen `FileMode` is stored
  on the handle, which owns the `FileAdaptiveState`, so `read_at` / `write_at`
  take no mode argument.
- Re-key the existing mmap, io_uring and IoRing state machines from an embedded
  `Read` / `Write` / `Append` parameter block to a handle plus a range descriptor.
  The strategies, the adaptive EMA and the no-fallback rule are unchanged. The
  adaptive fields become atomic so concurrent positioned operations, which the
  file spec requires, do not race.
- Reimplement `fun_read_file_in_memory`, `fun_write_memory_to_file` and
  `fun_append_memory_to_file` as wrappers over open / read / write / flush /
  close. Signatures, structs and error codes are unchanged; `.adaptive` is copied
  into the handle and back out, so "same pointer across calls = one stream" still
  holds. The wrappers pass `FOLLOW_LINKS`, which keeps today's behaviour,
  including reading a non-regular target the platform allows.
- Windows handles always open with `FILE_FLAG_OVERLAPPED` and
  `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE`; append handles add
  `FILE_APPEND_DATA`. A caller-owned handle no longer blocks another process's
  write or an atomic replace for its lifetime; exclusion stays `fun_lock_file`'s
  job.
- Add `ERROR_CODE_FILE_INVALID_ARGUMENT` for handle misuse (an append handle
  written at a non-zero offset, `TRUNCATE` or `APPEND` without `WRITE`, neither
  direction requested, opening an already-open handle, a write through a
  read-only handle, a read through a write-only handle, a synchronous flush on a
  read-only handle).
- Behaviour alignments, recorded as requirements and not hidden: a ring write no
  longer truncates its target (the mmap strategy and the documented offset
  semantics never did), `FILE_DURABILITY_ASYNC` no longer flushes on Windows
  (`FlushViewOfFile` stays, `FlushFileBuffers` moves behind an explicit flush,
  matching the documented contract), and opens no longer hold exclusive sharing.
- Correct the header comments and spec prose that describe the old durability and
  sharing behaviour.
- Fix the pre-existing freestanding build break that the demo verification
  surfaced: `arch/filesystem/linux-amd64/file_size.c` called libc `stat`, so
  `demos/batch-renamer` could not link with `-nostdlib`. It now issues the same
  raw `stat` syscall the directory unit uses; `fun_file_size` behaviour is
  unchanged.
- Add a `tests/fileHandle` suite on both platforms and update every build script
  that lists a `file` source for the new `fileHandle.c` translation unit,
  including `fundamental-cli`'s own vendored-source lists.

## Capabilities

### New Capabilities
- None.

### Modified Capabilities
- `file`: new requirements for the caller-owned handle API (open policy and
  flags, size from the handle, ranged read with byte-count EOF reporting, ranged
  write with extension, append, whole-file read, flush/durability, close,
  concurrency, sharing and misuse codes), and the one-shot functions gained the
  requirement that they are wrappers with unchanged signatures, structs and error
  codes.
- `freestanding-runtime`: the filesystem size probe must link into a
  `-nostdlib` demo, so it issues a raw `stat` syscall instead of the libc call.

## Impact

- Public header `include/fundamental/file/file.h`: `FileHandle`, `FunFileFlags`,
  seven new functions, and corrected durability / deferred-request comments.
- `arch/file/linux-amd64/` and `arch/file/windows-amd64/`: new `fileHandle.c`
  (open/size/close/flush, the ring registries and the terminal-poll helper);
  `fileRead*.c`, `fileWrite*.c` and `fileAppend.c` re-keyed to handle + range,
  with `fun_file_read_at`/`read_whole` staying in `fileRead.c` and
  `fun_file_write_at` in `fileWrite.c`; one-shot wrappers in `fileRead.c`,
  `fileWrite.c` and `fileAppend.c`; `ring_shared.h` tags requests with their
  handle.
- `include/fundamental/error/error.h`: one new code (21) and its
  `ERROR_RESULT_FILE_INVALID_ARGUMENT` value.
- Build scripts: the 37 test/demo scripts in this repository that compile
  `fileRead.c`, `fileWrite.c` or `fileAppend.c` gain `fileHandle.c` for their
  platform; `tests/fileAppendRing` also gains the write sources;
  `fundamental-cli`'s two build scripts gain the vendored unit. Lock- and
  notification-only scripts are untouched.
- Tests: new `tests/fileHandle`; existing `fileRead`, `fileWrite`, `fileAppend`,
  `fileAppendRing`, `file_large`, `file_page_size`, `file_overflow`,
  `file_durability`, `file_permission`, `fileLock`, `file_notification`,
  `archive`, `error` and `stream` suites must pass unchanged.
- Public spec `openspec/specs/file/spec.md`: Constraints gains a sharing bullet
  and an updated concurrency bullet.
- `arch/filesystem/linux-amd64/file_size.c`: raw `stat` syscall instead of libc
  `stat`, so `demos/batch-renamer` links freestanding; API and behaviour
  unchanged.
- Not touched: `stream` (next slice), `config`, startup, `tls_roots`, `gguf`,
  `fileLock`, `fileNotification` implementations.
