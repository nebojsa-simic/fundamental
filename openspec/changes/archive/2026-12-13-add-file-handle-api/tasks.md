# Tasks

## 1. Public surface

- [x] 1.1 Add `FunFileFlags` and `FileHandle` to `include/fundamental/file/file.h` next to `FileAdaptiveState`, documenting that a caller zero-initialises the handle, must not relocate it while an operation is pending, and treats `native_handle` as opaque. Declare `fun_file_open(FileHandle *h, String path, FunFileFlags flags, FileMode mode)`, `fun_file_size_of`, `fun_file_read_at`, `fun_file_write_at`, `fun_file_read_whole`, `fun_file_flush` and `fun_file_close`. Verify `gcc --std=c17 -fsyntax-only` on a stub that includes the header, zero-initialises a `FileHandle` and takes the address of every new function succeeds.
- [x] 1.2 Make the `FileAdaptiveState` fields `_Atomic`, so `FILE_MODE_AUTO` reads and updates from concurrent operations are defined (last-writer-wins), and note that in its comment. Verify the existing `fileRead` ring adaptive case and `tests/fileRead` still compile and pass with a designated-initialiser `FileAdaptiveState`.
- [x] 1.3 Add `ERROR_CODE_FILE_INVALID_ARGUMENT` (21) and `ERROR_RESULT_FILE_INVALID_ARGUMENT` to `include/fundamental/error/error.h` with the misuse list from the design. Verify the header still compiles from a stub and that code 21 is unused elsewhere in the header.

## 2. Linux handle lifecycle and reads

- [x] 2.1 Add `arch/file/linux-amd64/fileHandle.h` / `fileHandle.c` implementing `file_open_handle`, `file_size_of_handle`, `file_close_handle`, `file_flush_handle`, `file_poll_terminal`, and the public `fun_file_open` / `fun_file_size_of` / `fun_file_close` / `fun_file_flush`: flag mapping, `O_NOFOLLOW`/`fstat` policy, `O_NONBLOCK`, read opens never creating, `TRUNCATE`, and the error tables from the design.
- [x] 2.2 Re-key `MMapState` and `RingReadState` to `native` / `handle` / `owns_native` / `offset` / `buffer` / `length` / `got`, reusing `poll_mmap` and `poll_io_ring`; implement `fun_file_read_at` (null / closed / direction checks before the zero-capacity short-circuit, clamp to the reported size, unknown-size pass-through, `got`, strategy selection from the handle mode, adaptive update) and `fun_file_read_whole` in `fileRead.c`.
- [x] 2.3 Create `tests/fileHandle` with a portable `test.c`, a `test_platform.h`, and `platform_linux-amd64.c` (symlink, FIFO, two-thread runner); add `build-linux-amd64.sh`. Cover read/write create and read-never-creates, `REQUIRE_EXISTING`, `TRUNCATE` (existing target, missing target created, `REQUIRE_EXISTING` refused), invalid flag combinations, an already-open handle, a permission-denied open, link refusal vs `FOLLOW_LINKS`, directory/FIFO refusal and FIFO-with-flag non-blocking, `size_of` (regular, FIFO), reads at offset/exact/EOF/empty/zero-capacity (open, closed, null and write-only handle)/page-size boundary, read-through-write-only rejection, `read_whole` (fit, empty, `BUFFER_TOO_SMALL` with an allocator-sized gap), zero-length write, flush (async, sync, read-only), close, double close, closed-handle `FILE_NOT_OPEN`, null-argument `NULL_POINTER`, and `fun_async_await(&r, 0)` on a failed result. Verify `./build-linux-amd64.sh && ./test` passes in WSL and that the FIFO cases report a skip on `/mnt/c`.

## 3. Linux writes, append and one-shot wrappers

- [x] 3.1 Re-key `MMapWriteState` and `RingWriteState` to the handle descriptor; implement `fun_file_write_at` with extension, append (mmap at EOF, ring `off = -1`), the non-zero-offset, read-only and non-regular rejections, and no truncation on the ring path. Verify the existing `tests/fileWrite`, `tests/fileAppend`, `tests/fileAppendRing`, `tests/file_large`, `tests/file_page_size` and `tests/file_overflow` suites still pass unchanged.
- [x] 3.2 Rewrite `fun_read_file_in_memory` / `fun_write_memory_to_file` / `fun_append_memory_to_file` as the four-step poll machine (`OPEN -> TRANSFER -> FLUSH -> CLOSE`) with `.adaptive` copy-in/copy-out, the existing constructor validation and `file_poll_terminal` on every terminal result. Verify `tests/fileRead`, `tests/file_durability`, `tests/error` and `tests/stream` pass unchanged in WSL.
- [x] 3.3 Add the write/append/durability cases to `tests/fileHandle` (overwrite, extend past EOF, append at EOF, non-zero offset on an append handle, read-only write rejection, write to a FIFO expecting `FILE_IO_FAILED`, a short ring completion mapping to `FILE_IO_FAILED` where it can be produced, `SYNC`/`FULL` flush, one-shot write not truncating, one-shot write through a symlink) and verify the suite passes in WSL.

## 4. Windows handle lifecycle and reads

- [x] 4.1 Add `arch/file/windows-amd64/fileHandle.h` / `fileHandle.c` with the Windows flag mapping (`FILE_FLAG_OVERLAPPED`, widened share mode, `FILE_APPEND_DATA`, `OPEN_ALWAYS` only for write/append, `OPEN_EXISTING`, truncation through the handle after classification), reparse/directory refusal on the opened handle, `GetFileType`/`GetFileSizeEx` sizing, `FlushFileBuffers`, and the public lifecycle functions.
- [x] 4.2 Re-key `MMapState` and the Windows `RingReadState` to the handle descriptor; move the read and write `RingShared` registries into `fileHandle.c` (declared in `ring_shared.h`), add `handle_tag` and `ring_shared_references()` to `ring_shared.h`, and implement `fun_file_read_at` / `fun_file_read_whole` and the close-time drain-and-refuse rule over both registries.
- [x] 4.3 Add `tests/fileHandle/build-windows-amd64.bat` and `platform_windows-amd64.c` (symlink via `CreateSymbolicLinkW`, no FIFO, `CreateThread` runner) and verify the suite passes on Windows, including the symlink cases (including a refused `TRUNCATE` open leaving the link target intact), page-size boundary, pipe unknown-size read, concurrent reads, and the close-refusal case: a cancelled ring read on a pipe makes `fun_file_close` return `FILE_IO_FAILED`, a later ring read (same kind) drains it, and the retried close succeeds.

## 5. Windows writes, append and one-shot wrappers

- [x] 5.1 Re-key `MMapWriteState` and `RingWriteState` to the handle descriptor, implement `fun_file_write_at` (mmap extend + map at EOF, ring write with `-1` on append handles, `FlushViewOfFile` before unmap, no `WriteFile` with a null `OVERLAPPED`), and keep `fileAppend.c` to the one-shot wrapper.
- [x] 5.2 Rewrite the three Windows one-shot wrappers as the same four-step poll machine, keeping the existing early validation, error codes and `.adaptive` round-trip. Verify `tests/fileRead`, `tests/fileWrite`, `tests/fileAppend`, `tests/fileAppendRing`, `tests/file_large` and `tests/error` pass on Windows (`file_page_size`, `file_overflow` and `file_durability` are Linux-only and report skipped there).
- [x] 5.3 Add the Windows-specific cases to `tests/fileHandle`: a second `CreateFileW(GENERIC_WRITE)` and a `MoveFileExW` replace succeed while a handle is open, `FILE_APPEND_DATA` append lands at EOF, and the mapped-write + flush sequence is readable afterwards. Verify the full suite passes on Windows.

## 6. Cross-platform behaviour

- [x] 6.1 Add the concurrent positioned-read case (two threads, different offsets, one handle, both strategies where available) and a concurrent `FILE_MODE_AUTO` case to `tests/fileHandle`; verify both platform builds pass and neither reports a validation/race error.
- [x] 6.2 Add the one-shot equivalence cases (exact read, `FILE_EOF`, buffer too small, missing file, adaptive pointer continuity, write-without-truncate, symlink follow, `fun_async_await(&r, 0)` on a failed read) to `tests/fileHandle` so the wrapper contract is exercised from the new suite as well; verify both platform builds pass.

## 7. Build scripts and documentation

- [x] 7.1 Add `arch/file/<platform>/fileHandle.c` to every Windows batch and Linux shell build script that compiles `fileRead.c`, `fileWrite.c` or `fileAppend.c` (37 scripts, including the gpt-demo `-sse`/`-avx2` variants), and add the write sources to `tests/fileAppendRing`. Leave lock-only (`tests/file_concurrent`) and notification-only (`tests/file_notification`) scripts alone; `tests/fileLock` compiles `fileRead.c`, so it is in the 37. Verify with `check-build-scripts.sh`, by building every suite and every demo on both platforms, and by running each gpt-demo variant build script.
- [x] 7.2 Correct the invalidated prose: the three `msync(MS_SYNC)` mentions in `include/fundamental/file/file.h` (enum block, inline comment, `fun_write_memory_to_file` `@param`), the deferred-request exclusivity comment in the same header, and the Constraints in `openspec/specs/file/spec.md` (updated concurrency bullet plus a new sharing bullet). Document the handle API (open policy, `got == EOF`, flush, close rules, the new TU in build lists) in `.opencode/skills/fundamental-file-io.md` and the `file` module notes in `AGENTS.md`. Verify every code block in the skill compiles against the new header.

## 8. Integration gates

- [x] 8.1 Run `run-tests-windows-amd64.bat` and `./run-tests-linux-amd64.sh` (WSL) to completion and verify `passed`/`failed=0`/`skipped` with no suite skipped for a missing source.
- [x] 8.2 Run `check-format.bat` (and the Linux formatter check), `check-build-scripts.sh`, and `openspec validate add-file-handle-api --strict`; verify all pass.
- [x] 8.3 Vendor into `../fundamental-cli`, add the new unit to both build scripts, and run the smoke tests: Windows passes 19/19 and the vendored tree contains `arch/file/*/fileHandle.c`. The Linux consumer build is broken at base (its script predates `cmd_update.c`, `src/fun/vendor.c`, the Linux signals unit and `-ffreestanding`; the only diff in that script is the new `fileHandle.c` line), so `smoke-test-linux-amd64.sh` cannot pass until that pre-existing break is repaired - recorded, not caused by this change.

## 9. Review and security follow-ups

- [x] 9.1 Derive the terminal status from the error in `file_result_error` and assert `ASYNC_COMPLETED`/`ASYNC_ERROR` on open, size, flush and close in `tests/fileHandle`.
- [x] 9.2 Carry "size known" into the ring state so a short completion on an unknown-size target completes with `got < capacity` (a pipe is read with `FILE_MODE_RING_BASED`); test with a FIFO on Linux and a named pipe on Windows.
- [x] 9.3 Tear the private Linux ring down on cancellation; test a cancelled FIFO ring read and the close that follows (Linux submits and waits inside one poll, so the released ring is the setup-stage one).
- [x] 9.4 Add the missing coverage: permission-denied open (Linux, skipped as root), a write to a non-regular target, and concurrent `FILE_MODE_AUTO` reads.
- [x] 9.5 Rework the ring routing test to use transfers of different lengths (the clamp removed its EOF request), correct the two inaccurate comments, drop the dead field and helper export, and keep suite fixtures out of the tree (temp dir, reported at start, plus ignore entry).
- [x] 9.6 Harden: `O_CLOEXEC` on Linux opens, reject ring transfers above `UINT32_MAX`, and guard the Windows mmap write with `GetFileType`.
- [x] 9.7 Hand the native to the deferred ring release when a one-shot wrapper's submit fails (so a refused close cannot leak it), and assert the process handle count returns to baseline after the drain.

- [x] 9.8 Fix the submit-failure ownership so a drained failed request is closed exactly once: capture before the drain, hand ownership only if still registered, and mark the handle (`ring_owns_native`) so a later drain plus close cannot double-close; clear the stale request tag. Give each platform run its own unpredictable fixture directory with cleanup at the end.

## 10. Freestanding filesystem size fix

- [x] 10.1 Replace the libc `stat` in `arch/filesystem/linux-amd64/file_size.c` with the raw `stat` syscall used by the directory unit, keeping the reported size and the directory refusal. Verify `demos/batch-renamer/build-linux-amd64.sh` links, the demo runs (usage output) and `tests/filesystem` passes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Commit and push the main repository, and the re-vendored `fundamental-cli` copy including its build-script edit.
- Update GitHub issue #18 with the slice 4a outcome.
