# Tasks

## 1. Error taxonomy

- [x] 1.1 Add `ERROR_CODE_FILE_NOT_FOUND` (16), `ERROR_CODE_FILE_NOT_REGULAR`
      (17), `ERROR_CODE_FILE_EOF` (18), `ERROR_CODE_FILE_IO_FAILED` (19) and
      `ERROR_CODE_FILE_NOT_OPEN` (20) to
      `include/fundamental/error/error.h`, after the core 0-15 block.
- [x] 1.2 Add the matching `ERROR_RESULT_FILE_*` statics with short messages
      ("File not found", "Path is not a regular file", "Unexpected end of
      file", "File I/O failed", "File is not open").
- [x] 1.3 Change `fun_error_result()` to take `uint16_t` so codes >= 256 are no
      longer truncated.

## 2. Linux mapper and `arch/file`

- [x] 2.1 Add `arch/file/linux-amd64/file_error.h`: `ARCH_ERRNO_*` numeric
      constants, an `S_ISREG`-equivalent mask, `file_error_from_errno()` (path
      opens) and `file_io_error_from_errno()` (operations on an open
      descriptor), per design.md decision 2.
- [x] 2.2 `fileReadMmap.c`: map open failures with the path table; map `fstat`
      failure with the operation table; reject a non-regular `fstat` result
      with `FILE_NOT_REGULAR`; report `mmap` failure as `FILE_IO_FAILED`;
      report the past-EOF pre-check as `FILE_EOF`.
- [x] 2.3 `fileReadRing.c`: map `io_uring_setup`, open, `io_uring_enter` and
      negative CQE results; ring-region `mmap` failures are
      `FILE_IO_FAILED`; a zero-byte completion is `FILE_EOF`.
- [x] 2.4 `fileWriteMmap.c`: map open (path table), `fstat`/size, `ftruncate`,
      `msync`, `fsync` (operation table); `mmap` failure is `FILE_IO_FAILED`.
- [x] 2.5 `fileWriteRing.c`: map setup, ring-region `mmap`, open,
      `io_uring_enter` and negative CQE results.
- [x] 2.6 `fileAppend.c`: map the mmap and ring paths (open, `fstat`,
      `ftruncate`, `mmap`, `msync`, `fsync`, ring setup/enter/CQE).
- [x] 2.7 `fileLock.c`: map open, `flock` acquire and `flock` release
      failures; keep `EAGAIN` as the retry condition and
      `ERROR_RESULT_LOCK_TIMEOUT` on deadline expiry.

## 3. Windows mapper and `arch/file`

- [x] 3.1 Add `arch/file/windows-amd64/file_error.h` with
      `file_error_from_win32(DWORD, const char *)`,
      `file_open_error_win32(const char *utf8_path, const char *message)`
      (captures `GetLastError()` then disambiguates directories with
      `GetFileAttributesW`) and
      `file_error_from_hresult(HRESULT, const char *)`.
- [x] 3.2 `fileReadMmap.c`: map path-conversion, open (via
      `file_open_error_win32`), `GetFileSizeEx`, mapping and view failures;
      report the past-EOF pre-check as `FILE_EOF`.
- [x] 3.3 `fileReadRing.c`: map `CreateIoRing`/`BuildIoRingReadFile`/
      `SubmitIoRing` `HRESULT`s by carrying a mapped `ErrorResult` out of the
      `cleanup:` label instead of the literal `1`; set a mapped error when a
      completion reports failure (today `code == 0`).
- [x] 3.4 `fileReadStandard.h`: map path-conversion, open, seek and read
      failures (kept consistent although currently unreferenced).
- [x] 3.5 `fileWriteMmap.c`: map path conversion, open, size, extend, mapping,
      view and flush failures.
- [x] 3.6 `fileWriteRing.c`: map `HRESULT` from `CreateIoRing`,
      `BuildIoRingWriteFile` and `SubmitIoRing`; drop the literal `1` fallback;
      report `FILE_IO_FAILED` when a completed write reports an error.
- [x] 3.7 `fileAppend.c`: map the mmap path (conversion, open, size, extend,
      mapping, view, flush) and the ring path (setup, open, build, submit).
- [x] 3.8 `fileLock.c`: map conversion, open and close failures; implement
      `fun_file_lock_with_timeout` (retry on sharing/lock violation, monotonic
      deadline, `ERROR_RESULT_LOCK_TIMEOUT`) and delegate `fun_lock_file` to
      it with the 5 s default.

## 4. `arch/stream`

- [x] 4.1 Include the platform `file_error.h` from
      `arch/stream/{linux,windows}-amd64/stream.h` using
      `"../../file/<platform>/file_error.h"`.
- [x] 4.2 `arch/stream/linux-amd64/streamOpen.c`: map open and `fstat`; in read
      mode close the descriptor and return `FILE_NOT_REGULAR` when the opened
      object is not regular, leaving `file_descriptor == -1`.
- [x] 4.3 `arch/stream/linux-amd64/streamRead.c`: `FILE_NOT_OPEN` for an
      unopened stream; map `lseek` and `read` failures with the operation
      table.
- [x] 4.4 `arch/stream/linux-amd64/streamWrite.c`: `FILE_NOT_OPEN`; map
      `lseek`, `write` and short-write failures with the operation table.
- [x] 4.5 `arch/stream/windows-amd64/streamOpen.c`: map conversion, open (via
      `file_open_error_win32`) and size failures; on every failure close the
      handle and leave `file_handle == INVALID_HANDLE_VALUE`.
- [x] 4.6 `arch/stream/windows-amd64/streamRead.c`: `FILE_NOT_OPEN`; map seek
      and read failures.
- [x] 4.7 `arch/stream/windows-amd64/streamWrite.c`: `FILE_NOT_OPEN`; map
      seek, write and short-write failures (`FILE_IO_FAILED` for the short
      write: `GetLastError()` is meaningless after a successful `WriteFile`).

## 5. Tests

- [x] 5.1 Add `tests/error/test.c` (shared source, console output style,
      default strategy only): `fun_error_result` preserves 305/600 and the five
      `ERROR_RESULT_FILE_*` statics carry code and message; missing file ->
      `FILE_NOT_FOUND` for read, stream open, write into a missing directory,
      append into a missing directory and lock; directory -> `FILE_NOT_REGULAR`
      for read, stream open (read/write/append mode), write and append, plus
      the `FILE_NOT_OPEN` follow-up after a failed stream open; past-EOF ->
      `FILE_EOF`; lock contention -> `LOCK_TIMEOUT`; zeroed `FileStream` read
      and write -> `FILE_NOT_OPEN`; permission -> `PERMISSION_DENIED` for the
      file read and the stream open, passing on that code and skipping only
      when the attempt succeeds (any other code fails the test). Use `.` as the
      directory target on both platforms.
- [x] 5.2 Add `tests/error/build-linux-amd64.sh` and
      `tests/error/build-windows-amd64.bat` mirroring the file/stream source
      lists in the existing suites (no stdlib beyond the test file, no
      platform `#ifdef`).
- [x] 5.3 Tighten `tests/fileRead/test_linux.c`: past-EOF expectations become
      `ERROR_CODE_FILE_EOF`, and add a `FILE_MODE_RING_BASED` past-EOF case.
- [x] 5.4 Tighten `tests/fileRead/test.c`: the past-EOF assertion becomes
      `ERROR_CODE_FILE_EOF`, and
      `test_fun_read_file_in_memory_non_existent_file` (which asserts only
      `ASSERT_ERROR` today) gains `ERROR_CODE_FILE_NOT_FOUND`.
- [x] 5.5 Tighten `tests/file_permission/test.c`: use `.` as the directory
      target (the current `"/tmp"` does not exist on Windows), then pin
      `FILE_NOT_FOUND` for the missing read, `FILE_NOT_REGULAR` for the
      directory read and write, and `PERMISSION_DENIED` for the read-only
      write.
- [x] 5.6 Add `tests/error/test_map_linux-amd64.c` and
      `tests/error/test_map_windows-amd64.c`, each included by its own platform
      build script, that includes `file_error.h` directly and asserts the
      mapping rows no portable operation can produce (`ENOENT`, `ENOTDIR`,
      `ELOOP`, `ENAMETOOLONG`, `EOVERFLOW`, `EBADF`, `EISDIR`, `EROFS`, ring
      `EINVAL`, a real over-long path and a FIFO on Linux; `ERROR_HANDLE_EOF`,
      `ERROR_INVALID_HANDLE`, `ERROR_DIRECTORY`, `ERROR_FILENAME_EXCED_RANGE`,
      `ERROR_WRITE_PROTECT`, `FACILITY_WIN32` and foreign `HRESULT`s, and the
      Windows over-long-path `FILE_IO_FAILED` behavior). Note in the change
      notes that the Windows size-query reset in 4.5 stays review-only.

## 6. Validation and delivery

- [x] 6.1 `openspec validate file-error-taxonomy` (and `--strict`).
- [x] 6.2 Run the affected suites and the full runners on Windows
      (`run-tests-windows-amd64.bat`) and Linux
      (`wsl -d fedora ./run-tests-linux-amd64.sh` - the WSL distro available on
      this host; AGENTS.md's host is `fedor`).
- [x] 6.3 Run `code-format` on changed sources (clang-format, repo style) and
      `./check-build-scripts.sh` for the new build scripts.
- [x] 6.4 Vendor into `../fundamental-cli` (`./vendor-fundamental.sh`) and run
      its smoke tests (`smoke-test-windows-amd64.bat`,
      `./smoke-test-linux-amd64.sh`) - AGENTS.md pre-push gate.
- [x] 6.5 Add `tests/error` to the "Current test directories" list in
      `AGENTS.md`.
- [x] 6.6 File the follow-up issues recorded in the proposal: raw codes in
      `fileNotification`/`arch/memory` (#25); the Windows IoRing read completing
      without reading (#27, includes the probe result: 4-byte file, 16 bytes
      requested, `ASYNC_COMPLETED`, `code == 0`); and the Windows IoRing
      shared-ring completion routing (#26).