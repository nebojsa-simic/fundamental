# Tasks

## 1. Types, API declarations, and errors

- [x] 1.1 Add `StringWithLength { StringLength length; String data; }` to `include/fundamental/string/string.h`; verify a scratch TU reads a value from non-NUL-terminated bytes using `length`.
- [x] 1.2 Add `ERROR_CODE_ARCHIVE_TAR_INVALID` (310), `_PATH_UNSAFE` (311), `_WRITE_FAILED` (312) and matching `ERROR_RESULT_*` statics in `include/fundamental/error/error.h`; use braced initializers (not `fun_error_result`) and verify a scratch TU compiles.
- [x] 1.3 Add `include/fundamental/archive/archive.h` with `FunArchiveEntryType`, `FunArchiveEntry` (name/alternate_name as `StringWithLength`, type, data, size), `FunArchiveReaderVTable`, `FunArchiveReader`, `FunArchiveTarReader`, `FunArchivePathMap`, `FunArchivePathFilter`, `FunArchiveExtractOptions`, `FunArchiveStats`, and declarations for `fun_archive_tar_init`, `fun_archive_tar_next`, `fun_archive_tar_reader`, and `fun_archive_extract`; verify a scratch TU including the header compiles.

## 2. Empty-file creation

- [x] 2.1 Add `ErrorResult fun_filesystem_create_file(Path path)` in `include/fundamental/filesystem/filesystem.h` and `src/filesystem/file_create.c`; verify it converts the Path to a string and calls `fun_platform_file_create`, returning `ERROR_CODE_PERMISSION_DENIED` on failure.
- [x] 2.2 Add `arch/filesystem/windows-amd64/file_create.c` using `CreateFileW(CREATE_ALWAYS)` and closing the handle; verify a scratch test creates an empty file, truncates an existing file, and fails when the parent directory is missing.

## 3. Tar reader

- [x] 3.1 Implement header parsing in `src/archive/tar.c`: name+prefix join, octal size/mode, unsigned checksum, ustar magic, typeflag mapping, base-256 rejection; verify a synthesized single-file header yields the expected path, size, and data location.
- [x] 3.2 Enforce data bounds and padding (`offset + 512 + round_up(size, 512) <= length`), zero-block/end handling, and partial-trailing-header rejection; verify bad checksum, invalid octal, missing magic, base-256, truncated data/padding, and partial-header fixtures return `_TAR_INVALID`.
- [x] 3.3 Handle PAX: skip `g` without yielding, parse `x` records (`path=`, `size=`, later overrides earlier), expose `alternate_name` separately from `name`, apply `size=` to data/next-header offset, and reject malformed records; verify long-path, size-override, multiple-x, and malformed-x fixtures.

## 4. Generic reader

- [x] 4.1 Implement `FunArchiveReader` vtable and `fun_archive_tar_reader` adapter; verify tar entries iterate through the generic reader.
- [x] 4.2 Add a fake in-test reader (non-tar) and verify `fun_archive_extract` writes its entries, proving extraction is format-agnostic.

## 5. Extraction

- [x] 5.1 Implement `fun_archive_extract` in `src/archive/extract.c`: choose alternate/header name (alternate if present by default), copy exactly `length` bytes into a NUL-terminated buffer, invoke the mapper with both names, skip empty mapped paths, and apply the filter; verify default-name, mapper-error, empty-path, and filter-exclusion cases and skipped counts.
- [x] 5.2 For regular files and directories only, validate Windows-safe paths (leading `/` or `\`, drive letter, UNC, `..` with either separator) and abort with `_PATH_UNSAFE`; verify traversal, absolute, drive, and backslash cases, and that unsafe paths on filtered/symlink entries do not abort.
- [x] 5.3 Build full paths with `fun_string_join`, create parent directories via `fun_filesystem_create_directory`, truncate/create each file with `fun_filesystem_create_file`, and write non-zero data via `fun_write_memory_to_file` + `fun_async_await(&r, -1)`; verify nested files, directory entries, and overwrite-truncation of an existing longer file.
- [x] 5.4 Skip symlink/hardlink/unknown types and fill `FunArchiveStats` (files incl. zero-byte, explicit directories, skipped, bytes); verify zero-byte file creation and that counts/bytes match the extracted and skipped set.

## 6. Tests

- [x] 6.1 Add `tests/archive/test_archive.c` with a tar-building helper (checksum, prefix, PAX `g`/`x`, symlink, hardlink, zero file, bad checksum, invalid octal, bad magic, truncation/padding, partial header, base-256); verify every case prints `✓` and the suite exits 0.
- [x] 6.2 Add `tests/archive/build-windows-amd64.bat` with the exact source list; verify it builds and `test.exe` exits 0.
- [x] 6.3 Verify extraction into a temp directory (files, dirs, empty file, overwrite truncation, stats) and that `..`/absolute/drive/UNC paths abort; clean up the temp tree in the test.

## 7. Demo

- [x] 7.1 Add `demos/untar/demo.c` implementing `untar <input.tar> [dest-dir]` using library file I/O and the archive module (generic reader + extraction), printing stats; verify it extracts a sample tar.
- [x] 7.2 Add `demos/untar/build-windows-amd64.bat` and `README.md`; verify `validate-demo.bat` passes and the demo runs as documented.

## 8. Integration verification

- [x] 8.1 Run `tests/archive/build-windows-amd64.bat` + `test.exe` and the full `run-tests-windows-amd64.bat`; verify all pass.
- [x] 8.2 Run `clang-format` on changed files and `openspec validate add-tar-extraction`; verify clean.

## Workflow follow-up

- Archive `add-tar-extraction` after review and QA are green.
- Before any push: vendor into `../fundamental-cli` and run `smoke-test-windows-amd64.bat` per AGENTS.md.
- Linux `file_create` arch and Linux build/test are a follow-up (out of scope here).
- Make `Path`/`fun_path_to_string` drive-aware so absolute Windows targets on a non-current drive work (logged during review).
- Use long-path (`\\?\`) Windows APIs to lift the 260-char `MAX_PATH` limit (logged during review).