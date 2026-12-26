# Tasks

## 1. Error taxonomy

- [x] 1.1 Add `ERROR_CODE_MEMORY_ALLOCATION_FAILED` (260),
      `ERROR_CODE_MEMORY_OPERATION_FAILED` (261) and
      `ERROR_CODE_INVALID_ARGUMENT` (262) plus their matching
      `ERROR_RESULT_*` statics with short non-NULL messages to
      `include/fundamental/error/error.h`, in the free 260-262 block between the
      thread-pool and JSON codes.
- [x] 1.2 Extend `tests/error/test.c` to assert the three new statics' codes
      and non-NULL messages and verify `tests/error` compiles and passes on the
      current platform.

## 2. Memory mapper

- [x] 2.1 Add `arch/memory/linux-amd64/memory_error.h` with distinct
      `ARCH_MEM_ERRNO_ENOMEM`/`ARCH_MEM_ERRNO_EINVAL`/`ARCH_MEM_ERRNO_EOVERFLOW`
      constants (no macro-sharing/order dependency with `file_error.h`'s
      `ARCH_ERRNO_*`) and `memory_error_from_errno()` implementing the
      allocation, invalid argument, overflow and default rows.
- [x] 2.2 Add self-contained `arch/memory/windows-amd64/memory_error.h`
      (including `<windows.h>` before `fundamental/error/error.h`) with
      `memory_error_from_win32()` mapping `ERROR_NOT_ENOUGH_MEMORY`,
      `ERROR_OUTOFMEMORY`, `ERROR_INVALID_PARAMETER`, `ERROR_ARITHMETIC_OVERFLOW`
      and the default row.
- [x] 2.3 Extend `tests/error/test_map_linux-amd64.c` and
      `tests/error/test_map_windows-amd64.c` to include `memory_error.h` (after
      `file_error.h`) and assert every mapping row including the default row and
      message preservation (map with `"m"` and assert `.message == "m"`),
      covering `EINVAL`/`ERROR_INVALID_PARAMETER` -> `ERROR_CODE_INVALID_ARGUMENT`;
      run `tests/error` on both platforms and verify the mapping-row and message
      assertions pass.
- [x] 2.4 In `tests/error/test_map_linux-amd64.c` also assert the numeric values
      `ARCH_MEM_ERRNO_ENOMEM == 12`, `ARCH_MEM_ERRNO_EINVAL == 22` and
      `ARCH_MEM_ERRNO_EOVERFLOW == 75`; verify `tests/error` passes on Linux.

## 3. Memory implementation

- [x] 3.1 Rewire `arch/memory/linux-amd64/memory.c`: include `"memory_error.h"`
      after `fundamental/memory/memory.h`; return `ERROR_CODE_NULL_POINTER` for
      NULL arguments to fill/size/copy; return
      `ERROR_CODE_MEMORY_ALLOCATION_FAILED` for the allocation overflow precheck;
      add an equivalent `fun_memory_reallocate` precheck after the `memory ==
      NULL` early return: `newSize > (size_t)-1 - sizeof(MemoryBlockHeader) -
      PAGE_SIZE` returns NULL with `ERROR_CODE_MEMORY_ALLOCATION_FAILED` before
      computing `newTotal`/`newPages`; map `mmap`, `mremap` and `munmap` negative
      returns through `memory_error_from_errno()` preserving operation messages.
- [x] 3.2 Rewire `arch/memory/windows-amd64/memory.c`: include
      `"memory_error.h"` after `#define WIN32_LEAN_AND_MEAN`/`<windows.h>`;
      return `ERROR_CODE_NULL_POINTER` for NULL arguments to fill/size/copy;
      return `ERROR_CODE_INVALID_ARGUMENT` directly for `HeapValidate`/`HeapSize`
      invalid-block failures without reading `GetLastError()` (review-verified
      only, not public-API tested); return NULL with `ERROR_RESULT_NO_ERROR` from
      `fun_memory_reallocate(NULL, n)` before touching the heap; map every
      remaining failed heap call through `memory_error_from_win32()` with
      `GetLastError()` captured immediately and operation messages preserved.
      Windows huge allocate/reallocate failures already set `GetLastError() == 8`
      (`ERROR_NOT_ENOUGH_MEMORY`), which maps to
      `ERROR_CODE_MEMORY_ALLOCATION_FAILED`; add no extra Windows guard.
- [x] 3.3 Extend `tests/error/test.c` with public memory cases: oversized
      `fun_memory_allocate((size_t)-1)` returns NULL with
      `ERROR_CODE_MEMORY_ALLOCATION_FAILED`; `fun_memory_allocate((size_t)-1 -
      sizeof(size_t) - 4096)` (at the Linux precheck boundary, below its `>`
      comparison) returns NULL with `ERROR_CODE_MEMORY_ALLOCATION_FAILED`,
      exercising the Linux `mmap` `ENOMEM` path and Windows `HeapAlloc`
      `ERROR_NOT_ENOUGH_MEMORY` path through the mappers; reallocating an
      allocated block to `(size_t)-1` returns NULL with
      `ERROR_CODE_MEMORY_ALLOCATION_FAILED` while the original block is preserved
      and freed by the test; NULL fill/copy/size arguments return
      `ERROR_CODE_NULL_POINTER` (size value 0);
      `fun_memory_reallocate(NULL, 64)` returns NULL with
      `ERROR_CODE_NO_ERROR` and `.message == NULL`; run `tests/error` on both
      platforms and verify all cases pass.

## 4. File change notification errors

- [x] 4.1 Rewire `arch/file/linux-amd64/fileNotification.c` to include
      `"file_error.h"`; map `inotify_init` failure through
      `file_io_error_from_errno()` and `inotify_add_watch` failure through
      `file_error_from_errno()`, preserving the operation messages; compile-check
      that both branches route through the helper.
- [x] 4.2 Rewire `arch/file/windows-amd64/fileNotification.c` to include
      `"file_error.h"`; capture `GetLastError()` immediately before cleanup in
      the `CreateEvent`, `MultiByteToWideChar`, `CreateFileW` directory-open and
      `CreateThread` failure branches and map each through
      `file_error_from_win32()`, preserving the operation messages; review-verify
      each branch routes through the helper and compile the source via
      `tests/error` (these branches are review-verified mapping sites covered by
      the file mapper rows and public directory-open case).
- [x] 4.3 Extend `tests/error/test.c` with
      `#include "fundamental/filesystem/filesystem.h"` and a
      missing-parent-directory registration case built with
      `fun_path_separator()` expecting `ASYNC_ERROR`,
      `ERROR_CODE_FILE_NOT_FOUND` and a non-NULL message; add
      `arch/file/<platform>/fileNotification.c`, `src/filesystem/path.c` and
      `arch/filesystem/<platform>/path.c` to the matching `tests/error` build
      scripts; verify `tests/error` compiles and passes on both platforms.
- [x] 4.4 Harden `arch/file/linux-amd64/fileNotification.c`: after NULL
      validation and before allocating state, copying the path or touching the
      OS, measure the path length and return `ASYNC_ERROR` with
      `ERROR_RESULT_PATH_TOO_LONG` / `ERROR_CODE_PATH_TOO_LONG` for paths of 512
      bytes or more; make `get_parent_dir()` take the destination capacity and
      return failure rather than writing past it, preserving parent extraction
      for valid paths; compile and review both changes.
- [x] 4.5 Harden `arch/file/windows-amd64/fileNotification.c`: add the same
      512-byte public path guard before allocation/copy/OS calls returning
      `ASYNC_ERROR` with `ERROR_RESULT_PATH_TOO_LONG` / `ERROR_CODE_PATH_TOO_LONG`;
      make `get_parent_dir()` take the destination capacity and return failure
      rather than writing past it, preserving parent extraction for valid paths;
      compile and review both changes.
- [x] 4.6 Extend `tests/error/test.c` with a public over-long-path case: build a
      600-byte path using `fun_path_separator()`, call
      `fun_register_file_change_notification`, and assert `ASYNC_ERROR`,
      `ERROR_CODE_PATH_TOO_LONG`, no notification state started
      (`result.state == NULL`) and no crash; verify `tests/error` passes on
      both platforms (without the guards this crashes with stack smashing on
      Linux and stack buffer overrun on Windows).

## 5. Validation and delivery

- [x] 5.1 Run `code-format` on changed C sources and `./check-build-scripts.sh`
      and verify both pass.
- [x] 5.2 Run the full `run-tests-windows-amd64.bat` and Linux runner, verifying
      all suites pass; verify `tests/file_notification` passes on Linux and is
      reported as skipped on Windows (its Windows build script is a Linux-only
      no-op). Evidence (final fixed tree): Windows `passed=49 failed=1 skipped=5`;
      the single failure is pre-existing environment in `tests/gguf` (`FAIL:
      layout` at `tests/gguf/test_gguf.c:25`) because an ignored 640-byte
      placeholder exists at `models/openai_gpt-oss-20b-MXFP4.gguf` (`models/`
      gitignored, untracked); `tests/error` and `tests/memory` pass, and
      `tests/file_notification` is skipped. Linux/WSL `passed=51 failed=1
      skipped=3`; the single failure is the known timing-sensitive `tests/crypto`
      `FAIL: test_ecdsa_p384_timing`, and an individual rerun
      `tests/crypto/./test` passed all tests; `tests/error` and `tests/memory`
      pass, and `tests/file_notification` passes 4/4. Demos: 7 passed, 0 failed,
      11 skipped on both platforms. `check-format.bat` passed (346 files) and
      `check-build-scripts.sh` passed (113 scripts audited); `openspec validate
      --strict` passed. An earlier baseline QA iteration had identical
      pre-existing notes (Windows gguf placeholder failure, Linux crypto timing
      flake).
- [x] 5.3 Vendor the library into `../fundamental-cli` and run its smoke tests
      on both platforms: `fundamental-cli/vendor-fundamental.sh` exited 0 and
      consumed the change (`vendor/fundamental/arch/memory/{linux,windows}-amd64/memory_error.h`
      present and `vendor/fundamental/include/fundamental/error/error.h` contains
      `ERROR_CODE_MEMORY_ALLOCATION_FAILED` (260) and
      `ERROR_CODE_INVALID_ARGUMENT` (262), matching the main tree); Windows
      `smoke-test-windows-amd64.bat` passed 19/19. Linux
      `smoke-test-linux-amd64.sh` fails pre-existing in `fundamental-cli`'s
      `build-linux-amd64.sh` before the project build (undefined references
      `fun_signals_install_handlers`, `cmd_update_execute`,
      `fun_vendor_fundamental`, `sysconf`, `fun_stream_from_file`,
      `fun_stream_read`); proven pre-existing at `fundamental-cli` HEAD `4de687e`
      by extracting `git -c core.autocrlf=false archive HEAD` to `/tmp` and
      reproducing the identical linker errors, tracked by `fundamental-cli`
      issue #13 ("Linux build/smoke is broken: stale source list and hosted
      page-size under -nostdlib").
- [x] 5.4 Run `openspec validate "memory-notification-error-taxonomy" --strict`
      and verify it passes.

## Workflow follow-up

- Archive the change with `openspec archive memory-notification-error-taxonomy`
  after review and implementation are complete.
