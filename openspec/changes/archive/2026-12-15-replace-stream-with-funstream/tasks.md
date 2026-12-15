# Tasks

## 1. Public surface

- [x] 1.1 Rewrite `include/fundamental/stream/stream.h`: remove `StreamMode`, `FileStream`, `DEFINE_RESULT_TYPE(FileStream)`, and all old `fun_stream_*` declarations; add `FunFileStreamState`, `FunMemoryStreamState`, `FunStreamVTable`, `FunStream`, `fun_stream_from_file`, `fun_stream_from_memory`, and `fun_stream_read` with documentation comments. Verify `gcc --std=c17 -fsyntax-only` on a stub that includes the header, declares a `FunStream`, and takes the address of every new function succeeds.

## 2. New source files

- [x] 2.1 Write `src/stream/streamFromFile.c`: implement `fun_stream_from_file` — validate parameters, zero `state->offset`, wire up the file vtable. Verify the stub from 1.1 compiles against this unit.
- [x] 2.2 Write `src/stream/streamFromMemory.c`: implement `fun_stream_from_memory` — validate parameters (null data with non-zero length is an error), zero state, wire up the memory vtable. Verify compilation.
- [x] 2.3 Write `src/stream/streamRead.c`: implement `fun_stream_read` — null/validity checks, vtable dispatch, wrap the provider's result. For the file provider, call `fun_file_read_at` then `fun_async_await` internally in the provider's `read` function; for the memory provider, `fun_memory_copy` synchronously. Both providers always return a terminal status. Verify compilation.

## 3. Delete old sources and arch directories

- [x] 3.1 Delete `src/stream/streamFile.c`, `streamFlow.c`, `streamLifecycle.c`, `streamLifecycle_linux.c`. Verify the old symbols no longer appear in a `grep -E 'fun_stream_(create_file_read|open|destroy|close|write|can_read|can_write|is_end_of_stream|current_position)'` across the `src/stream/` tree.
- [x] 3.2 Delete `arch/stream/linux-amd64/` and `arch/stream/windows-amd64/` directories and all their contents. Verify `find arch/stream -type f` returns empty.

## 4. Test suite rewrite

- [x] 4.1 Write a new `tests/stream/test.c` covering: file stream construction, read from empty file, read from small file with capacities 1, page-1, page, page+1, larger than remainder, memory stream construction and read, two concurrent streams over one handle at different offsets, zero-capacity read returns `got == 0`, repeated EOF returns `got == 0`, null stream and null dest parameters, stream from closed handle, non-owning close leaves handle usable. Follow the console/checkmark pattern (`GREEN_CHECK`). Verify `build-windows-amd64.bat && test.exe` passes all cases.
- [x] 4.2 Overwrite both build scripts: `tests/stream/build-windows-amd64.bat` and `tests/stream/build-linux-amd64.sh` list only `test.c`, the three new stream sources, and the file handle sources. Verify `build-linux-amd64.sh && ./test` passes in WSL.
- [x] 4.3 Delete the old test files (`testFileStreamRead.c`, `testFileStreamWrite.c`, `testFileStreamLifecycle.c`, `testFileStreamError.c`, `testFileStreamAdvanced.c`, `testStreamCanWrite.c`, `test.c`) and the variant build scripts (`build-windows-amd64-streamWrite.bat`, `build-windows-amd64-canWrite.bat`). Verify the test directory contains only the new `test.c` and the two build scripts plus `testData/`.

## 5. Error test migration

- [x] 5.1 Rewrite the stream error cases in `tests/error/test.c`: replace old `fun_stream_create_file_read` / `fun_stream_open` / `fun_stream_destroy` calls with `fun_file_open` + `fun_stream_from_file` + `fun_stream_read`. Keep the same error code assertions (missing file → `FILE_NOT_FOUND`, directory → `FILE_NOT_REGULAR`, permission denied → `PERMISSION_DENIED`, null-vtable stream → `FILE_NOT_OPEN`). Verify `tests/error/build-windows-amd64.bat && test.exe` passes and the stream error cases report the same codes.

## 6. Build script fan-out

- [x] 6.1 Update `tests/error/build-windows-amd64.bat` and `tests/error/build-linux-amd64.sh`: replace the six old stream/arch entries with the three new `src/stream/*.c` files. Verify both scripts compile and the tests pass.
- [x] 6.2 Update the 10 demo build scripts (`demos/log-analyzer`, `demos/gpt-demo` with SSE/AVX2 variants, `demos/gltf-parser`), each on both platforms, to replace old stream source entries with the three new files. Verify `check-build-scripts.sh` reports no issues and each demo build script compiles.

## 7. Demo call site migration

- [x] 7.1 Migrate `demos/log-analyzer/demo.c`: replace `fun_stream_create_file_read` / `fun_stream_destroy` / status-check loop with `fun_file_open` + `fun_stream_from_file` + `fun_stream_read` loop until `got == 0` + `fun_file_close`. Verify the demo builds and runs against its test log file.
- [x] 7.2 Migrate `demos/gpt-demo/main.c`: same pattern as log-analyzer. Verify the demo builds and runs (reports model weights without error).
- [x] 7.3 Migrate `demos/gltf-parser/demo.c`: same pattern as log-analyzer. Verify the demo builds and runs against a test glTF file.

## 8. Integration gates

- [x] 8.1 Run `run-tests-windows-amd64.bat` and `./run-tests-linux-amd64.sh` (WSL) to completion and verify `passed`/`failed=0` with no suite skipped for a missing source.
- [x] 8.2 Run `check-format.bat`, `check-build-scripts.sh`, and `openspec validate replace-stream-with-funstream --strict`; verify all pass.
- [x] 8.3 Vendor into `../fundamental-cli`, update both build scripts, and run the smoke tests. Windows smoke passes (19/19); the vendored tree contains the three new stream files and no arch/stream/ directory. Linux smoke is a pre-existing failure at base (build-linux-amd64.sh predates cmd_update.c, src/fun/vendor.c, the signals unit and -ffreestanding — fundamental-cli#13), recorded as a limitation not caused by this change.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Commit and push the main repository, and the re-vendored `fundamental-cli` copy including its build-script edits.
- Update GitHub issue #18 with the slice 4b outcome.