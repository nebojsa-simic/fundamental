# Design

## Context

The `FileHandle` API landed in Slice 4a (`add-file-handle-api`): `fun_file_open`, `fun_file_read_at`, `fun_file_write_at`, `fun_file_read_whole`, `fun_file_flush`, `fun_file_close`, and `fun_file_size_of`. Positioned reads on one handle do not interfere, and the handle does not own an internal buffer. This makes the old `FileStream` — which owns the file handle, an internal buffer, and platform-specific arch-layer read/write logic — redundant. The stream module can become a thin vtable dispatch over the handle API for file reads and over `fun_memory_copy` for memory buffers.

The old stream module's write side (`fun_stream_write`, `STREAM_MODE_WRITE`, `STREAM_MODE_APPEND`) is replaced by direct `fun_file_write_at` calls; there is no vtable-based write in this slice. The arch layer (`arch/stream/`) exists only to close the platform handle and to implement the old read/write state machines; both disappear when the stream delegates reads to `fun_file_read_at`.

See `proposal.md` for motivation and scope.

## Goals / Non-Goals

**Goals:**

- Replace the old `FileStream` / `StreamMode` API with `FunStream` / `FunStreamVTable`.
- Two providers: file (wraps `FileHandle`, calls `fun_file_read_at`) and memory (wraps a `const void *`, uses `fun_memory_copy`).
- Pull-based: the caller provides the destination buffer and capacity on every `fun_stream_read` call.
- No new arch units; all three new source files are platform-independent.
- Migrate every call site and build script in the repository.

**Non-Goals:**

- A streaming writer provider (Slice 6, deferred).
- A `size_hint` or remaining-byte query on the stream.
- A path cache or stream registry.
- Any change to the `file` module or the one-shot file functions.

## Decisions

### 1. VTable design: read with error out-parameter, close slot for future providers

```c
typedef struct {
    AsyncStatus (*read)(void *state, void *dest, size_t capacity, size_t *got,
                        ErrorResult *error);
    AsyncStatus (*close)(void *state);
} FunStreamVTable;
typedef struct {
    const FunStreamVTable *vtable;
    void *state;
} FunStream;
```

`read` receives the provider state, the caller buffer, an output `ErrorResult`, and returns an `AsyncStatus`. The provider sets `*error` when returning `ASYNC_ERROR`. The returned `AsyncStatus` is always terminal for the file and memory providers: the file provider calls `fun_file_read_at` and `fun_async_await`s the inner result internally (blocking until terminal), then returns `ASYNC_COMPLETED` or `ASYNC_ERROR` with the translated error in `*error`. The memory provider is synchronous and likewise always returns terminal. Future providers may return `ASYNC_PENDING`.

`close` is present on the vtable but the file provider's close is a no-op (the handle is caller-owned). The memory provider's close is also a no-op. The vtable slot exists so future providers (network, composite) can plug a real close.

**Alternative considered:** Making `close` return `AsyncResult` through the same dispatch as `read`. Rejected: the explore summary settled the vtable shape; adding an intermediate `AsyncResult` wrapper would add allocation or a copy-out step the design deliberately avoids.

### 2. File stream: non-owning, offset in caller state

```c
typedef struct {
    FileHandle *handle;
    uint64_t offset;
} FunFileStreamState;
```

`fun_stream_from_file` zeroes `state->offset`. The caller may set a non-zero offset before the first read to resume. On each read the file provider calls `fun_file_read_at(state->handle, state->offset, dest, capacity, got)`, awaits the inner result internally, and on success advances `state->offset += *got`. The provider's `read` vtable function always returns a terminal status — `FunFileStreamState` stores no inner `AsyncResult`.

`*got == 0` from `fun_file_read_at` means `offset >= file_size` (EOF) or `capacity == 0`. Both are valid completions; the stream propagates them as `ASYNC_COMPLETED` with `*got == 0`.

The file provider does not open, close, flush, or size the handle. Those are the caller's responsibility. This means two streams over one handle at different offsets do not interfere: each reads a positioned range through `fun_file_read_at`, which the `file` spec guarantees is safe concurrently.

**Alternative considered:** Making the file stream own the handle and close it when the stream is destroyed. Rejected by the explore summary: the design is explicitly non-owning so callers can share a handle across streams and use the handle directly after the stream is done.

### 3. Memory stream: synchronous fun_memory_copy

```c
typedef struct {
    const void *data;
    size_t length;
    size_t offset;
} FunMemoryStreamState;
```

The memory provider's `read` computes `remaining = state->length - state->offset`, copies `min(capacity, remaining)` bytes, advances `offset`, and returns `ASYNC_COMPLETED`. It never returns `ASYNC_PENDING`. Since the vtable `read` always returns terminal for this provider, `fun_stream_read` wraps it in a terminal `AsyncResult` directly — no poll function is needed.

Zero-length buffer: valid, produces `*got == 0`. NULL data with non-zero length: rejected at construction time.

**Alternative considered:** Making the memory provider async-shaped (returning `ASYNC_PENDING` and completing on the next poll). Rejected: `fun_memory_copy` from a caller-owned buffer in the same address space cannot block; adding a poll cycle would add latency and complexity with no benefit.

### 4. fun_stream_read dispatches through the vtable and wraps the result

```c
AsyncResult fun_stream_read(FunStream *stream, void *dest, size_t capacity, size_t *got)
```

Implementation in `src/stream/streamRead.c`:

1. Validate `stream`, `dest` (unless `capacity == 0`), `got` — return `ASYNC_ERROR` with `ERROR_CODE_NULL_POINTER` on nulls.
2. If `stream->vtable` is NULL return `ASYNC_ERROR` with `ERROR_CODE_FILE_NOT_OPEN`.
3. Call `stream->vtable->read(stream->state, dest, capacity, got, &error)`.
4. The provider always returns a terminal status for the file and memory providers. `fun_stream_read` wraps it in a terminal `AsyncResult`: for `ASYNC_COMPLETED` the result carries no error; for `ASYNC_ERROR` the result carries the error the provider wrote through `*error`. The `AsyncResult` shape is kept so future providers can return `ASYNC_PENDING`.

The file provider's `read` internally calls `fun_file_read_at`, then `fun_async_await`s the inner result (blocking until terminal), stores the error in `*error` on failure, advances `state->offset` on success, and returns `ASYNC_COMPLETED` or `ASYNC_ERROR`. `FunFileStreamState` has no inner `AsyncResult` storage — the await is scoped to the provider's `read` body.

**Zero-capacity read on null stream:** `capacity == 0` with a null stream still fails with `NULL_POINTER`, matching the `file` spec's rule that zero-capacity does not bypass null/closed-handle checks. The check order is: stream null → dest null (when `capacity > 0`) → got null → vtable null (→ `FILE_NOT_OPEN`) → `capacity == 0` short-circuit.

### 5. No arch layer

All three new source files (`streamFromFile.c`, `streamFromMemory.c`, `streamRead.c`) compile without platform `#ifdef`, `windows.h`, or raw syscalls. The file provider calls `fun_file_read_at` through the public header; the memory provider uses `fun_memory_copy` from the Fundamental memory module. The old `arch/stream/` directories are deleted.

This also means the `stream-arch` spec capability is retired. Its one requirement (arch provides handle close) becomes irrelevant when the file handle is caller-owned and the stream never closes it.

### 6. Source file layout

| Old file | Action |
|---|---|
| `src/stream/streamFile.c` | Delete |
| `src/stream/streamFlow.c` | Delete |
| `src/stream/streamLifecycle.c` | Delete |
| `src/stream/streamLifecycle_linux.c` | Delete |
| `arch/stream/linux-amd64/streamOpen.c` | Delete |
| `arch/stream/linux-amd64/streamRead.c` | Delete |
| `arch/stream/linux-amd64/streamWrite.c` | Delete |
| `arch/stream/windows-amd64/streamOpen.c` | Delete |
| `arch/stream/windows-amd64/streamRead.c` | Delete |
| `arch/stream/windows-amd64/streamWrite.c` | Delete |

| New file | Purpose |
|---|---|
| `src/stream/streamFromFile.c` | `fun_stream_from_file` implementation |
| `src/stream/streamFromMemory.c` | `fun_stream_from_memory` implementation |
| `src/stream/streamRead.c` | `fun_stream_read` vtable dispatch |

All three are added to every build script that previously listed stream sources. The file handle sources (`arch/file/<platform>/fileHandle.c`, `fileRead.c`, `fileReadMmap.c`, `fileReadRing.c`) are already in those scripts from the `add-file-handle-api` change.

### 7. Header changes

`include/fundamental/stream/stream.h` is rewritten. Includes:

- `#include "../error/error.h"`, `#include "../async/async.h"`, `#include "../file/file.h"` — `memory/memory.h` is no longer needed (no `Memory` buffer in the stream struct).
- The old `StreamMode` enum, `FileStream` struct, `DEFINE_RESULT_TYPE(FileStream)`, and all old function declarations are removed.
- New declarations: `FunFileStreamState`, `FunMemoryStreamState`, `FunStreamVTable`, `FunStream`, plus `fun_stream_from_file`, `fun_stream_from_memory`, `fun_stream_read`.

### 8. Call site migration pattern

Each demo currently does:
```c
AsyncResult open = fun_stream_create_file_read(path, buffer, CHUNK_SIZE, FILE_MODE_AUTO);
FileStream *stream = (FileStream *)open.state;
while (!fun_stream_is_end_of_stream(stream)) {
    AsyncResult read = fun_stream_read(stream, &bytes_read);
    // process buffer
}
fun_stream_destroy(stream);
```

After migration:
```c
FileHandle h = {0};
fun_async_await_result(fun_file_open(&h, path, FUN_FILE_READ, FILE_MODE_AUTO), -1);
FunFileStreamState fstate = {0};
FunStream stream;
fun_async_await_result(fun_stream_from_file(&fstate, &h, &stream), -1);
size_t got;
while (fun_error_is_ok(fun_async_await_result(fun_stream_read(&stream, chunk, CHUNK_SIZE, &got), -1)) && got > 0) {
    // process chunk (got bytes)
}
fun_file_close(&h);
```

The caller opens the handle, constructs the stream, reads in a loop until `got == 0`, then closes the handle. No destroy step is needed for the stream itself (it owns no resources).

### 9. Build script fan-out

16 build scripts are affected: 14 get their source lists updated (7 Windows + 7 Linux) and 2 Windows variant scripts are deleted (streamWrite, canWrite). The 14 updated scripts cover 4 test scripts (error×2 platforms + stream×2 platforms) and 10 demo scripts (gpt-demo base×2 + gpt-demo SSE×2 + gpt-demo AVX2×2 + log-analyzer×2 + gltf-parser×2). Each script's source list replaces the old stream and arch/stream entries with the three new `src/stream/streamFromFile.c`, `streamFromMemory.c`, and `streamRead.c`. The file handle sources (`fileHandle.c`, `fileRead.c`, `fileReadMmap.c`, `fileReadRing.c`) are already present.

For Windows batch scripts the change is:
```
# Remove:
../../src/stream/streamFile.c
../../src/stream/streamLifecycle.c
../../src/stream/streamFlow.c
../../arch/stream/windows-amd64/streamOpen.c
../../arch/stream/windows-amd64/streamRead.c
../../arch/stream/windows-amd64/streamWrite.c

# Add:
../../src/stream/streamFromFile.c
../../src/stream/streamFromMemory.c
../../src/stream/streamRead.c
```

For Linux shell scripts the file to remove is `streamLifecycle_linux.c`; for Windows it is `streamLifecycle.c`. Both are listed in tasks §3.1 and deleted from the tree.

### 10. Test suite

The old `tests/stream/` has 6 test files and three build scripts (`build-windows-amd64.bat`, `build-windows-amd64-streamWrite.bat`, `build-windows-amd64-canWrite.bat`, `build-linux-amd64.sh`). All are replaced by a single portable `test.c` and one build script per platform. The `-streamWrite` and `-canWrite` variants are retired (no write side in the new API).

Test cases cover: file stream construction and read (empty file, small file, capacity at chunk boundaries: 1, page-1, page, page+1, larger than remainder), memory stream construction and read, two concurrent streams over one handle at different offsets, zero-capacity read, repeated EOF, null stream and null dest parameters, null-vtable stream (zero-initialized `FunStream`), stream from closed handle, and that the file stream's close is a no-op (handle remains usable).

### 11. Error test migration

`tests/error/test.c` currently tests stream error codes through the old API (missing file, directory, permission denied, unopened stream, append to directory). These tests are rewritten to use the new API: open a handle with `fun_file_open`, construct a stream, and verify `fun_stream_read` propagates the expected error codes. The error codes themselves are unchanged; only the call path changes.

## Risks / Trade-offs

- **16 build scripts to update (14 updated, 2 deleted).** A missed script causes a link error only in that script's suite. Mitigation: run the full test runner and every demo build on both platforms.
- **Demo call sites change significantly.** The old pattern (stream owns handle + buffer, status-check loop) becomes handle + stream + read loop. Mitigation: migrate each demo one at a time, build and run before moving to the next.
- **No write side in the stream.** Callers that were using `fun_stream_write` must switch to `fun_file_write_at`. The three demos being migrated do not use the write side, so this is a documentation concern for this slice.
- **The `fun_stream_read` result wrapping adds an indirection for file reads.** An extra `AsyncResult` wraps the inner `fun_file_read_at` result. The overhead is one struct copy on the stack per read; the inner result is awaited to terminal inside the provider's `read`.

## Migration Plan

1. Write the three new source files and the updated header.
2. Delete the old source files and arch directories.
3. Rewrite `tests/stream/test.c`.
4. Migrate `tests/error/test.c` stream cases.
5. Update all 16 build scripts (14 updated, 2 deleted).
6. Migrate the three demo call sites.
7. Run full test suite on both platforms.
8. Run `check-format` and `check-build-scripts`.
9. Vendor into `fundamental-cli` and run smoke tests.

Rollback: revert the commit. No data or format migration is involved.

## Open Questions

None. All design decisions are settled by issue #18 (Slice 4b).