# Design

## Context

See `proposal.md` and `specs/file/spec.md` for the motivation and the contract.
Only the implementation constraints that shape the approach are repeated here.

- Today every operation is self-contained: `arch/file/<platform>/fileReadMmap.c`
  and `fileReadRing.c` open their own descriptor, `fileWriteMmap.c`,
  `fileWriteRing.c` and `fileAppend.c` do the same, and each closes it on
  completion. `MMapState`, `RingReadState`, `MMapWriteState`, `RingWriteState`,
  `MMapAppendState` and `RingAppendState` embed a `Read` / `Write` / `Append`
  struct, so a path is the only way to name a target.
- The strategies are measured and stay: mmap, io_uring/IoRing, the
  `FILE_MODE_AUTO` EMA with `FILE_IOPS_DB_THRESHOLD = 50`, and the no-fallback
  rule (AGENTS.md). This change must not add a third mechanism.
- Implementation lives in `arch/file/<platform>/`, not `src/file`; every test
  and demo build script lists file sources explicitly.
- Windows ring completion routing already exists (`ring_shared.h`): one
  process-wide ring per operation kind, a registry keyed by request id, and a
  drain that only completes the owning request.

## Goals / Non-Goals

**Goals:**

- One caller-owned handle type whose lifetime is independent of the transfer,
  with all I/O policy attached to it.
- Reuse the existing per-strategy state machines and completion registry; only
  the source of the descriptor and the range change.
- Keep the three one-shot functions source-compatible and behaviour-compatible
  by making them compositions of the handle API.
- Keep every public type visible and caller-owned; no hidden allocation for a
  `FileHandle`.

**Non-Goals:**

- Stream providers, config loading, startup argv, lazy INI (slices 4b, 5, 7).
- A path -> handle cache (the one-shot API stays the path-based surface).
- A durable/atomic rewrite path for `set_ini` (slice 6).
- Any new read/write mechanism, including `pread`/`pwrite`.
- Unifying the gguf private mapping.

## Decisions

### 1. `FileHandle` is a public struct with a platform handle and policy fields

```c
typedef enum {
	FUN_FILE_READ = 1 << 0,
	FUN_FILE_WRITE = 1 << 1,
	FUN_FILE_FOLLOW_LINKS = 1 << 2,
	FUN_FILE_REQUIRE_EXISTING = 1 << 3,
	FUN_FILE_TRUNCATE = 1 << 4,
	FUN_FILE_APPEND = 1 << 5,
} FunFileFlags;

typedef struct FileHandle {
	intptr_t native_handle;   /* fd (Linux) or HANDLE (Windows) */
	bool is_open;
	FunFileFlags flags;
	FileMode mode;
	FileAdaptiveState adaptive;
} FileHandle;
```

`is_open` is explicit rather than a sentinel, because a zero-initialised
`FileHandle` must read as closed on both platforms and fd `0` is not a portable
"closed" value. `intptr_t` carries a POSIX fd and a `HANDLE` in one portable
field; callers treat it as opaque. `adaptive` is zeroed by `fun_file_open`, so
the handle owns the EMA and `read_at` / `write_at` take no mode or state.

`FileAdaptiveState` gains `_Atomic` fields. The spec requires concurrent
positioned operations on one handle, and every `FILE_MODE_AUTO` operation reads
and updates this state; plain `float` fields would be a data race. With atomic
fields a concurrent update is last-writer-wins instead of undefined, and the
strategy choice stays valid. A lock was rejected: it would put a synchronisation
primitive in a public struct and in every operation, while the EMA is advisory
(a stale sample can only pick the other measured strategy).

Alternative considered: a platform struct behind `void *` in the public header
(pimpl). Rejected: the handle must be caller-allocatable without a create/free
pair, and the issue fixes "no pimpl".

### 2. One new translation unit per platform, and dispatch stays per operation

`arch/file/<platform>/fileHandle.c` implements the descriptor lifecycle:
`fun_file_open`, `fun_file_size_of`, `fun_file_close`, `fun_file_flush`, plus
the internal `file_open_handle`, `file_size_of_handle`, `file_close_handle`,
`file_flush_handle`, `file_poll_terminal` and result builders declared in
`fileHandle.h`.

`fun_file_read_at` / `fun_file_read_whole` stay in `fileRead.c`, the dispatcher
next to `poll_mmap` (`fileReadMmap.c`) and `create_ring_read` (`fileReadRing.c`);
`fun_file_write_at` stays in `fileWrite.c` next to `poll_mmap_write` /
`create_ring_write`. Append is a write: an `FUN_FILE_APPEND` handle makes
`fun_file_write_at` use the end of the file (mmap strategy) or offset `-1` (ring
strategy), so `fileAppend.c` shrinks to the one-shot wrapper. This keeps each
strategy file owning its own state struct and avoids a second dispatch layer.

One-shot wrappers live in `fileRead.c`, `fileWrite.c` and `fileAppend.c`. Their
terminal error results also carry `file_poll_terminal`, because
`fun_async_await(&r, 0)` calls `result->poll(result)` unconditionally
(`src/async/async.c:43-44`) and today's early-validation results would crash an
await with a zero timeout.

### 3. Open and close are single-step async results

`fun_file_open`, `fun_file_size_of`, `fun_file_flush` and `fun_file_close` do
their work synchronously and return a terminal `AsyncResult` whose `poll` is
`file_poll_terminal` (it returns the stored status). `fun_async_await(&r, 0)`
calls `result->poll(result)` unconditionally (`src/async/async.c:43-44`), so a
terminal result with a null poll crashes that call; `fun_async_await_all()` is
unaffected because it only polls results that are still pending. The
pre-existing terminal results in `fileRead.c` / `fileWrite.c` / `fileAppend.c`
return a null poll, which is why the wrappers adopt `file_poll_terminal` too.
Blocking in the call is already the module's contract ("file operations may
block inside a poll"); a one-syscall open is not made artificially pending.

### 4. Access flags map to the platform's open flags

| Request | Linux | Windows |
|---|---|---|
| `READ` | `O_RDONLY`, no `O_CREAT` | `GENERIC_READ`, `OPEN_EXISTING` |
| `WRITE` | `O_RDWR` | `GENERIC_READ \| GENERIC_WRITE` |
| `APPEND` | `O_RDWR \| O_APPEND` | add `FILE_APPEND_DATA` |
| create (write/append only) | `O_CREAT`, mode `0644` | `OPEN_ALWAYS` |
| `REQUIRE_EXISTING` | drop `O_CREAT` | `OPEN_EXISTING` |
| `TRUNCATE` | add `O_TRUNC` | truncate through the handle after classification |
| always | `O_NONBLOCK` | `FILE_FLAG_OVERLAPPED`; share `READ \| WRITE \| DELETE` |

A read-only open always uses `OPEN_EXISTING` / no `O_CREAT`: only a write or
append open creates a missing target. Without that rule `fun_read_file_in_memory`
would turn a missing file into an empty one and report `FILE_EOF` instead of
`FILE_NOT_FOUND`, contradicting the existing file spec. `WRITE | TRUNCATE` plus
creation therefore creates an empty target on both platforms.

Windows never uses a truncating disposition (`CREATE_ALWAYS` /
`TRUNCATE_EXISTING`): the disposition runs inside `CreateFileW`, before the
reparse/directory classification in section 5, so a refused symlink open would
already have emptied or replaced the link. The handle is opened with
`OPEN_ALWAYS`/`OPEN_EXISTING`, classified, and only then truncated with
`SetFilePointerEx(0)` + `SetEndOfFile` - the same mechanism section 7 uses for
extension. This also matches Linux, where `O_NOFOLLOW` fails before `O_TRUNC`
can act. Spike: the link classifies as a reparse point and its target survives,
and a truncate through the handle leaves a zero-byte file.

`O_RDWR` and `GENERIC_READ | GENERIC_WRITE` are required even for a write-only
handle because the mmap strategy needs a writable mapping, which those access
rights admit and a write-only descriptor does not. `O_NONBLOCK` keeps a FIFO
open from blocking; it has no effect on regular files.

The Windows share mode is widened from today's `FILE_SHARE_READ` (mmap read,
mmap/append write, ring read) and `0` (ring write, fully exclusive) to
`READ | WRITE | DELETE`. Handles now outlive one call, so the old modes would
block another process's write or atomic replace for the handle's lifetime.
Spike: with the widened mode a second `CreateFileW(GENERIC_WRITE)` and a
`MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)` both succeed while the handle is
open.

### 5. Link and non-regular refusal is decided on the opened object

- Linux: open with `O_NOFOLLOW` unless `FUN_FILE_FOLLOW_LINKS`; a symlink fails
  with `ELOOP` (mapped to `ERROR_CODE_PATH_INVALID`). Without
  `FUN_FILE_FOLLOW_LINKS`, `fstat` the fresh descriptor and reject anything that
  is not `S_ISREG` with `ERROR_CODE_FILE_NOT_REGULAR`.
- Windows: without `FUN_FILE_FOLLOW_LINKS`, open with
  `FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS` and query
  `FileAttributeTagInfo` on the returned handle: a reparse point is refused
  (`PATH_INVALID`) and a directory/non-disk object is refused
  (`FILE_NOT_REGULAR`). With `FUN_FILE_FOLLOW_LINKS`, open normally (the object
  manager resolves the link). Spike: a symlink handle reports
  `FILE_ATTRIBUTE_REPARSE_POINT` with tag `0xa000000c`, while the normal open
  reports the target's attributes.

Deciding on the opened handle avoids a path TOCTOU; a path-level
`GetFileAttributesW` pre-check was rejected for that reason. The existing
path-level probe in `file_error.h` (`file_open_error_win32_code`, which maps a
denied directory open to `FILE_NOT_REGULAR`) stays: it only refines an open that
already failed, so it cannot race the successful path this policy classifies,
and both report the same code for a directory.

`FUN_FILE_FOLLOW_LINKS` deliberately also skips the non-regular refusal. That is
what keeps the one-shot wrappers behaviour-compatible: they follow symlinks
today, and today they can be pointed at a named pipe (`tests/fileRead`'s ring
cancellation probe reads a pipe) which has no size. The stricter refusal is for
new callers such as `config`, which will pass no flags.

### 6. Size, EOF and the read clamp

`fun_file_read_at` computes the readable range once, in the constructor, before
choosing a strategy:

1. Null, closed-handle and read-direction checks first, then `capacity == 0` ->
   terminal `ASYNC_COMPLETED`, `*got = 0`, handle untouched.
2. Ask the handle for its size. For a POSIX stream or a Windows pipe the size is
   unknown; then request `capacity` (the strategy reports what it gets).
3. `offset >= size` -> terminal `ASYNC_COMPLETED`, `*got = 0`.
4. Otherwise request `min(capacity, size - offset)`.

For a known-size target, a short transfer inside the clamped range is still an
error (`ERROR_CODE_FILE_EOF` for mmap bounds, the existing ring rules);
`got < capacity` only follows from the clamp hitting the end of the file. For an
unknown-size target the short transfer is a normal completion, as below. `*got`
is written only on success, so an error leaves the caller's count untouched.

Windows size probing uses `GetFileType() == FILE_TYPE_DISK` followed by
`GetFileSizeEx`. Spike: `GetFileSizeEx` on a named pipe returns success without
writing the value and `FileAttributeTagInfo` fails, so the file type is the only
reliable discriminator.

When the size is unknown the read requests `capacity` unchanged and reports the
transferred count. Spike: a ring read of 8 bytes from a named pipe with 4 bytes
available completes successfully with `Information == 4`, so a short transfer is
a normal completion with `got < capacity`, not `ERROR_HANDLE_EOF`. The
`ERROR_CODE_FILE_EOF` contract remains the one-shot wrapper's exact-length rule,
which maps `got < bytes_to_read` to `FILE_EOF` exactly as today.

Because mmap cannot map a target it cannot size, an unknown-size target must be
read with a strategy that can serve it: `FILE_MODE_RING_BASED` (or an `AUTO`
handle whose adaptive state has crossed the ring threshold). A strategy that
cannot serve it keeps reporting `FILE_NOT_REGULAR`, which preserves the
one-shot functions' current taxonomy (a `FILE_MODE_AUTO` FIFO read still fails
with `FILE_NOT_REGULAR`). The strategy states carry a `bool exact` recording
whether the request was clamped: only a clamped request turns a short completion
into `FILE_EOF`; an unknown-size request completes with `got` carrying what was
transferred. On Linux a short CQE for an unknown-size target is therefore not
resubmitted (that would block waiting for bytes the caller never sent).

### 7. Windows append semantics constrain the write path

With `FILE_APPEND_DATA` and `GENERIC_WRITE` both present, a positioned
`WriteFile`/OVERLAPPED write does **not** append; only `BuildIoRingWriteFile`
with `fileOffset = (UINT64)-1` appends at EOF. Spike results:

- `BuildIoRingWriteFile(-1)` on the append handle appended at EOF
  (4096 -> 4098) and the ring read on the same handle worked.
- `WriteFile` on an `FILE_FLAG_OVERLAPPED` handle with a null `OVERLAPPED`
  fails with `ERROR_INVALID_PARAMETER`; with `GENERIC_WRITE` present a
  positioned write is not append.

Therefore: the ring's `fileOffset = (UINT64)-1` is the only offset-based append,
and no plain `WriteFile`/`ReadFile` is introduced. The mmap strategy keeps the
append it has today: read the handle size, extend with `SetFilePointerEx` +
`SetEndOfFile`, and map the tail (`fileWriteMmap.c`/`fileAppend.c`), which is
not atomic and was never atomic. Non-zero offsets on an append handle are
rejected before any strategy runs.

### 8. Re-keyed state, ownership and cancellation

Each strategy state replaces the embedded parameter block with the handle, the
range descriptor (`offset`, buffer, `length`, `got`) and - where the operation
can outlive a poll - the captured native plus an ownership flag. The field types
follow the platform (an `int` descriptor on Linux, a `HANDLE` on Windows; Linux
rings are private to their operation and need no ownership flag, Windows ring
requests do).

No strategy closes or frees a caller-owned `native`; only a state with
`owns_native` does, and on the Windows ring that happens in the request's
release callback, captured at submit time, so a cancelled request never
dereferences a freed `FileHandle`. A one-shot wrapper's handle is closed by the
wrapper's CLOSE step on success; on cancellation, and on a submit failure whose
record stays registered, `owns_native` is handed to the state so the release
closes it - otherwise a refused close would leave the wrapper with no way to
release the native. The submit-failure path is deliberately careful about
ownership: the record may be released by its own drain inside `create_ring_*`,
so that path registers without ownership, drains, and only then - if the request
is still registered, and therefore still alive - hands the native to the release
and sets the handle's `ring_owns_native`. `fun_file_close` honours that flag by
resetting the handle without closing, because any later drain (including the
close's own settle) may have already let the release close the native.

`ring_shared.h` gains a `handle_tag` on `RingRequest` and a
`ring_shared_references()` walk. The two remaining ring registries (read and
write; append is a write with offset `-1`) move out of the strategy TUs and into
`fileHandle.c`, declared in `ring_shared.h` as
`file_ring_read_context` and `file_ring_write_context`. That is the seam
`fun_file_close` needs: it drains each registry that already has a ring, then
asks it whether a registered request still carries this handle's tag. A registry
whose `HIORING` is still `NULL` (the suite links one strategy, not both) is
skipped: a non-empty registry always implies a created ring, so skipping cannot
hide a live request. If a request does reference the handle, the close fails
with `ERROR_CODE_FILE_IO_FAILED` and the handle stays open instead of releasing
a handle the ring may still use. Linux needs no registry: its ring is private to
the operation. A cancelled Linux ring operation therefore has to tear its own
ring down, and it does - both Linux ring polls release the ring fd, its mappings
and the state on the await-timeout marker instead of returning `PENDING` from a
state the wrapper has already detached.

Putting the registries in `fileHandle.c` rather than exporting accessors from
the strategy TUs keeps the link graph as planned: once task 7.1 adds
`fileHandle.c` everywhere it is needed, read-only and write-only suites link
their own strategy plus the registry owner, exactly as they do today, without a
new cross-strategy dependency. `tests/fileAppendRing` is the one script whose
required-TU set grows, because append becomes a write operation. The strategy
TUs take the context from `fileHandle.h` instead of owning a static.

The drain and the reference walk run under the same ring lock the poll path
takes, so close cannot observe a half-updated registry; a concurrent poll either
completes its request before the walk or is still registered and makes close
refuse. Close is still documented as "must not race an in-flight operation":
the drain covers cancelled registrations, not an operation another thread is
actively polling.

Adaptive updates use the atomic fields from section 1, so two `FILE_MODE_AUTO`
operations completing at once produce a valid state instead of a race. The
strategy picked for one transfer never depends on another transfer's outcome for
correctness, only for performance.

### 9. Durability becomes an explicit handle operation

`fun_file_flush(h, mode)`:

- `ASYNC` -> terminal `ASYNC_COMPLETED`, no syscall.
- `SYNC` / `FULL` -> `fsync(fd)` (Linux) or `FlushFileBuffers(handle)`
  (Windows), mapped through the I/O error table.
- read-only handle with a synchronous mode -> `FILE_INVALID_ARGUMENT`.

Windows keeps `FlushViewOfFile` in the write strategy, before unmapping, on
every write: that hand-off from the view to the file's cached data is the step
`FlushFileBuffers` cannot replace once the view is gone. What the change removes
is the unconditional `FlushFileBuffers` on every write (today's code calls it
even for `ASYNC`); the durable step now happens only when the caller asks for
it. Spike: a mapped 4096-byte write followed by `FlushViewOfFile`, unmap and
`FlushFileBuffers` is readable through a `FILE_FLAG_WRITE_THROUGH` handle, and
`FlushFileBuffers` succeeds on the handle after the view is gone.

`msync` is not needed on Linux for the same reason: the view is unmapped by the
strategy, and `fsync` is the stronger guarantee the two modes promise.
`FILE_DURABILITY_SYNC` and `FULL` are identical on the handle path (as they
already are for append).

One-shot wrappers call `fun_file_flush` with `.durability_mode` after the write.
Data still reaches the system cache before the call returns, so read-back is
unaffected.

### 10. One-shot wrappers are a four-step poll machine

```c
typedef struct {
	Read parameters;      /* or Write / Append */
	FileHandle handle;
	AsyncResult inner;
	size_t got;
	int step;             /* OPEN -> TRANSFER -> FLUSH -> CLOSE */
} OneShotState;
```

The wrapper's poll opens the handle (flags `READ`/`WRITE` | `FOLLOW_LINKS`, plus
`APPEND` for append), starts the inner operation once, forwards each poll, maps
a short transfer to `ERROR_CODE_FILE_EOF`, flushes when the request was not
`ASYNC`, and closes. `.adaptive` is copied into `handle.adaptive` at open and
back into the caller's struct before close, on both success and failure. The
write and append wrappers keep their existing zero-length fast path; the read
wrapper still opens the target first, as today, so a zero-byte read of a missing
file still reports `FILE_NOT_FOUND`. The existing early validation (null
path/output, buffer too small) keeps its error codes and messages, and its
terminal results also carry `file_poll_terminal`, so `fun_async_await(&r, 0)` is
safe on them.

The constructor opens the target and creates the inner operation (a submitted
IoRing request on Windows, a per-operation ring state on Linux, or an mmap state)
before returning, then the transfer is driven by polls. That preserves two
behaviours existing callers and tests rely on: a named pipe is connected when the
call returns, and a Windows ring submit is already in flight before the first
await. Only the transfer itself is deferred, so `fun_async_await(&r, 0)` still
has a request it can cancel. Two assertions in `tests/fileRead` pinned the old
internal shape (a null `poll` on completion, and eager submit at construction);
they now accept a terminal poll and arm the submit fault until the result is
terminal. Error codes and messages are unchanged.

Native ownership has exactly one owner at any time. The wrapper owns it: its
inner state starts with `owns_native = false`, and the CLOSE step closes the
native and clears `is_open`. The cancel path is the hand-off: the wrapper sets
the inner state's `owns_native = true` (the raw native value was captured at
submit) and only then cancels, so the ring release closes it when the record is
drained; the wrapper then frees its state without touching the native again.
That is how today's `fileAppend`/`fileWriteRing` cancellation already behaves,
where the deferred state owns the handle.

### 11. New error code for misuse

`ERROR_CODE_FILE_INVALID_ARGUMENT` (21) and
`ERROR_RESULT_FILE_INVALID_ARGUMENT`:

- append handle with a non-zero offset;
- `APPEND`/`TRUNCATE` without `WRITE`, neither direction requested;
- opening an already-open handle;
- writing through a read-only handle, reading through a write-only handle, or a
  synchronous flush on a read-only one.

Closed-handle operations use the existing `ERROR_CODE_FILE_NOT_OPEN`; null
arguments use `ERROR_CODE_NULL_POINTER`.

### 12. Build-script fan-out

`fileHandle.c` is added to every Windows batch and Linux shell build script that
compiles `fileRead.c`, `fileWrite.c` or `fileAppend.c` - 37 scripts in this
repository today (tests and demos). Scripts that compile only `fileLock.c` or
`fileNotification.c` are left alone: they link no handle API, and adding
`fileHandle.c` there would only add a dependency. `tests/fileAppendRing` also
gains the write and handle sources, because append is now a write operation.

The vendored copy is a second, separate list: `fundamental-cli`'s own
`build-windows-amd64.bat` and `build-linux-amd64.sh` enumerate the vendored
`arch/file` units by name (they already disagree with each other - Windows lists
`fileAppend.c`, Linux does not), so any new unit must be added there as well.
The smoke test links the CLI, so a missing entry fails there rather than in this
repository's suites. Both files are edited in the consumer repository and
committed there.

### 13. Existing prose that the change invalidates is corrected in the same diff

Three statements outside the delta describe behaviour this change alters, and
none of them is a requirement the CLI can merge, so they are edited directly:

- `include/fundamental/file/file.h` durability documentation, all three places
  that say `msync(MS_SYNC)`: the `FileDurabilityMode` enum block, the inline
  enum comment, and the `fun_write_memory_to_file` `@param` block. On the handle
  path the synchronous modes are `fsync` / `FlushFileBuffers`.
- `include/fundamental/file/file.h` deferred-request block: it promised that a
  deferred ring read blocks a later write open. With the widened share mode it
  no longer does.
- `openspec/specs/file/spec.md` Constraints: the concurrency bullet is updated
  (adaptive bookkeeping is atomic and best-effort) and a new bullet records that
  opens no longer hold exclusive sharing.

### 14. Hardening adopted from the review and security gate

- **Linux opens are `O_CLOEXEC`.** A caller-owned descriptor otherwise survives
  `exec` and gives a child access to a file the parent deliberately kept to
  itself. Windows handles are already non-inheritable (`CreateFileW` with a null
  security-attributes pointer).
- **The ring rejects transfers larger than `UINT32_MAX`.** The IoRing/io_uring
  length field is 32-bit; silently submitting the low 32 bits would report a
  partial write as an error. The handle API returns
  `FILE_INVALID_ARGUMENT` for such a request.
- **The Windows mmap write refuses a non-disk handle before sizing it.**
  `GetFileSizeEx` on a pipe succeeds without writing the value, so the write
  path now mirrors the read path's `GetFileType` guard and reports
  `FILE_IO_FAILED`.
- **Residual, documented:** on an elevated Windows process a raw volume
  (`\\.\C:`) also reports `FILE_TYPE_DISK` and no reparse/directory attribute, so
  the strict "regular file" policy does not distinguish it. It requires the
  privileges the caller already holds; a non-elevated open is refused with
  `PERMISSION_DENIED` (spike).
- **Linux `O_TRUNC` on a FIFO is a no-op** (spike: the open succeeds, `fstat`
  still reports a FIFO, and the object is unchanged), so the "a refused open does
  not modify the target" scenario holds for the non-regular case as well as for
  `O_NOFOLLOW` symlinks.

### 15. The freestanding filesystem size probe is fixed here

Verifying the build-script fan-out surfaced a pre-existing break:
`arch/filesystem/linux-amd64/file_size.c` called libc `stat`, while
`demos/batch-renamer` links with `-nostdlib -ffreestanding`, so that demo could
not link (confirmed at HEAD in a clean worktree). The unit now issues the same
raw `stat` syscall (4) the directory unit already uses, with the same `struct
stat` layout. API, error code and directory refusal are unchanged, so no
`filesystem` requirement changes; the `freestanding-runtime` delta records the
link contract and the two behaviours.

## Risks / Trade-offs

- **Build-script fan-out is easy to under-apply.** A missing `fileHandle.c` is a
  link error only in the suite that omits it. Mitigation: update every script
  that lists a file source, then run the full Windows and Linux runners plus
  every demo build in QA.
- **Ring writes no longer truncate.** `fileWriteRing.c` opened with `O_TRUNC`;
  the mmap strategy never did. One handle cannot both truncate and preserve the
  documented "write at offset, extend as needed" behaviour, so the ring path
  follows the documented contract. No existing test depends on truncation; the
  `fileWrite` suite already asserts that a shorter overwrite preserves the tail.
- **Windows `ASYNC` writes stop flushing.** Alignment with the documented
  `.durability_mode` contract; `file_durability` reads back through the same
  process and system cache.
- **A cancelled handle-based Windows ring operation keeps the handle open.** The
  completion may still arrive, so `fun_file_close` refuses rather than closing
  under a live transfer. The handle is reclaimed when a later ring operation
  drains the record, or leaks until process exit if the record never arrives -
  the same rule the module already documents for cancelled transfers. Recovery
  is a later ring operation of the same kind (each kind has its own registry) on
  any target, then a retried close.
- **`FILE_FLAG_OVERLAPPED` on every handle.** The mmap strategy must therefore
  never use a null-`OVERLAPPED` `ReadFile`/`WriteFile`. It uses
  `CreateFileMappingW`/`MapViewOfFile` only (verified on an overlapped handle),
  and extension uses `SetFilePointerEx` + `SetEndOfFile`, which are not
  positioned I/O.
- **Durability ends at the platform flush call.** `fsync` and
  `FlushFileBuffers` ask the OS to write the file's buffered data; neither can
  prove the drive wrote it. That is the same guarantee the module offered before
  and the strongest a userspace library has.
- **`fun_memory_size` is the allocated block size.** On Windows it can exceed
  the requested size, so `fun_file_read_whole`'s capacity check is conservative
  there. The copy is still bounded by the file size, so this is a false pass,
  not an overflow; the "buffer too small" test uses a size gap far larger than
  any allocator rounding.
- **Adaptive history is advisory.** Atomic fields prevent a data race, but two
  concurrent `FILE_MODE_AUTO` updates are last-writer-wins, so the EMA may
  under-count. It can only pick between the two measured strategies, and the
  choice does not affect correctness.
- **FIFO refusal cannot be tested on `/mnt/c`.** `mkfifo` fails on DrvFS; the
  suite reports the case as skipped there and runs it on ext4.

## Explore evidence

Run before the artifacts were written; the findings drive the decisions above.

| Spike | Result |
|---|---|
| Windows one overlapped handle, `GENERIC_RW\|FILE_APPEND_DATA`, share `R\|W\|DELETE` | second writer open and `MoveFileExW(REPLACE_EXISTING)` succeed while open; `GetFileSizeEx`, `CreateFileMappingW(PAGE_READWRITE)`, `MapViewOfFile(FILE_MAP_WRITE)`, `FlushFileBuffers`, `SetFilePointerEx`+`SetEndOfFile` all work |
| Windows ring on that handle | `BuildIoRingReadFile` and `BuildIoRingWriteFile(-1)` complete; append lands at EOF (4096 -> 4098) |
| Windows `WriteFile` on an overlapped handle | null `OVERLAPPED` -> `ERROR_INVALID_PARAMETER`; with `GENERIC_WRITE` a positioned write is not append |
| Windows mapped write -> `FlushViewOfFile` -> unmap -> `FlushFileBuffers` | data readable through a `FILE_FLAG_WRITE_THROUGH` handle; `FlushFileBuffers` succeeds after the view is gone |
| Windows short ring read of a pipe (8 requested, 4 available) | success with `Information == 4` |
| Windows symlink reparse detection | `FILE_FLAG_OPEN_REPARSE_POINT` + `FileAttributeTagInfo` reports the link (attrs `0x420`, tag `0xa000000c`); a normal open follows (attrs `0x20`) |
| Windows `OPEN_ALWAYS` on a symlink / `OPEN_EXISTING` on a missing path | follows the link; does not create |
| Windows truncation ordering | a `FILE_FLAG_OPEN_REPARSE_POINT` open of a symlink classifies it before any disposition; the link target survives; `SetFilePointerEx(0)` + `SetEndOfFile` truncates an open handle to zero |
| Windows pipe with the new flags | opens with the widened share mode and `FILE_FLAG_OVERLAPPED`; `GetFileType == FILE_TYPE_PIPE`, `GetFileSizeEx` leaves the value untouched |
| Linux `O_NOFOLLOW` / FIFO / `O_APPEND` handle | symlink -> `ELOOP`; FIFO opens with `O_NONBLOCK` and is non-regular; page-aligned `mmap(MAP_SHARED)` on an `O_RDWR\|O_APPEND` handle works |
| Linux io_uring in WSL | available, so the ring cases run |
| Linux concurrent mmap reads on one fd, two threads | both correct |
| `mkfifo` on `/mnt/c` vs ext4 | fails on DrvFS, works on ext4 |

## Migration Plan

Additive: no existing declaration changes. Existing callers keep using the
one-shot functions. Rollback is reverting the change; no data or format
migration is involved.

## Open Questions

None. The two items the epic required to be settled here (durability on the
handle path, Windows share mode) are decided in sections 9 and 4.
