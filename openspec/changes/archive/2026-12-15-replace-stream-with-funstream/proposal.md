# Proposal

## Why

The current `FileStream`-based stream module wraps platform-specific open/read/write internals and owns the file handle, duplicating concern between the stream and the already-landed `FileHandle` API. Callers that only want a simple pull-based abstraction over a handle or a memory buffer must carry the full `FileStream` machinery. Replacing it with a vtable-driven `FunStream` keeps the pull-based read contract while delegating file I/O to `fun_file_read_at` and memory streaming to `fun_memory_copy`, eliminating the arch layer and the write side.

## What Changes

- Replace the `FileStream` / `StreamMode` / `STREAM_MODE_*` types and all `fun_stream_*` functions with a pull-based `FunStream` vtable API: `FunStreamVTable`, `FunStream`, `FunFileStreamState`, `FunMemoryStreamState`, `fun_stream_from_file`, `fun_stream_from_memory`, and `fun_stream_read`. **BREAKING**.
- Remove the write path: `fun_stream_write`, `fun_stream_can_write`, `STREAM_MODE_WRITE`, `STREAM_MODE_APPEND` are deleted. Writing goes through `fun_file_write_at`. **BREAKING**.
- Remove the `arch/stream/` layer entirely. File reads dispatch to `fun_file_read_at`; memory streaming is a synchronous `fun_memory_copy`. No new arch units are needed.
- Delete `src/stream/streamFile.c`, `streamFlow.c`, `streamLifecycle.c`, `streamLifecycle_linux.c`. Add `src/stream/streamFromFile.c`, `streamFromMemory.c`, `streamRead.c`.
- Rewrite `tests/stream/` for the new API. Retire the old test sources.
- Migrate demo call sites (`demos/log-analyzer`, `demos/gpt-demo`, `demos/gltf-parser`) from the old `fun_stream_create_file_read` + status-check loop to `fun_stream_from_file` + `fun_stream_read` loop.
- Migrate `tests/error/` stream error tests to the new API.
- Update every build script that references stream sources to list the three new source files and drop the old four-plus-arch units.

## Capabilities

### New Capabilities

- `stream`: Complete replacement of the stream module with a pull-based, provider-driven `FunStream` API. Two providers: file (wraps a caller-owned `FileHandle`) and memory (wraps a `const void *` buffer). The module keeps its name and header path.

### Modified Capabilities

- `stream-arch`: **REMOVED**. The arch layer for stream handle ownership is retired; file I/O goes through `fun_file_read_at` (already in the `file` spec) and memory streaming uses `fun_memory_copy` with no platform-specific code.
- `error`: Stream-specific error scenarios are rewritten for the new API. The existing error codes (`ERROR_CODE_NULL_POINTER`, `ERROR_CODE_FILE_NOT_OPEN`, etc.) are reused; no new codes are added.

## Impact

- Public header `include/fundamental/stream/stream.h`: completely rewritten.
- `src/stream/`: four files deleted, three files added (all platform-independent).
- `arch/stream/linux-amd64/` and `arch/stream/windows-amd64/`: deleted.
- `tests/stream/`: test suite rewritten; old test sources and build variants (`-canWrite`, `-streamWrite`) retired.
- `tests/error/test.c`: stream error cases rewritten.
- Demos: `demos/log-analyzer/demo.c`, `demos/gpt-demo/main.c`, `demos/gltf-parser/demo.c` migrated.
- Build scripts: 16 build scripts modified (14 updated with new source lists, 2 variant build scripts deleted).
- Specs: `openspec/specs/stream/spec.md` rewritten on archive; `openspec/specs/stream-arch/spec.md` retired.