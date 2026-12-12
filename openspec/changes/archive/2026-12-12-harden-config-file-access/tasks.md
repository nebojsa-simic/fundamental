# Tasks

## 1. Path Component Capacity

- [x] 1.1 Add `#define FUN_PATH_MAX_COMPONENTS 256` next to the `Path`
  type in `include/fundamental/filesystem/path.h`, document that callers
  passing their own component array must size it accordingly, and replace
  both literal `max_components = 256` bounds in `src/filesystem/path.c`
  with the constant; verify `tests/path_type` still builds and passes.
- [x] 1.2 In `src/config/config.c`, size `exe_dir_comps` and
  `joined_comps` from `FUN_PATH_MAX_COMPONENTS`, add
  `_Static_assert`s tying the array lengths to the constant, and check the
  returns of `fun_path_from_cstr()` / `fun_path_join()`; on failure, skip
  the INI source and leave `ini_path_valid` false.
- [x] 1.3 Size `src/tls/tls_roots.c`'s `components[]` from
  `FUN_PATH_MAX_COMPONENTS` with a `_Static_assert`, and switch
  `src/archive/extract.c`'s three `components[256]` arrays to the constant
  so the repository has one source of truth. The same change sizes
  the demo and test arrays in `demos/gzip-decompress`,
  `demos/pem-inspect`, `demos/untar`, `tests/archive` and
  `tests/filesystem`, removing the remaining 16/64-entry Path arrays.
- [x] 1.4 Add regression tests in `tests/path_type/test_path_operations.c`
  (or the closest existing file): a 300-component path returns
  `ERROR_CODE_BUFFER_TOO_SMALL`; a join whose combined count exceeds the
  capacity keeps `output->count <= FUN_PATH_MAX_COMPONENTS`; and the
  Windows build of the suite passes.

## 2. Regular-File Enforcement (Linux)

- [x] 2.1 In `arch/config/linux-amd64/env.c`, add the x86-64 `struct stat`
  layout, `SYS_fstat`, and `S_ISREG` helpers; open the read with
  `O_RDONLY | O_NOFOLLOW | O_NONBLOCK`, add `O_NONBLOCK` to the size and
  write opens, and require a regular file in all three helpers (non-regular
  → `-2`, symlink → `-1` from `open()`).
- [x] 2.2 Add a Linux-only regression unit (new file compiled only by
  `tests/config/build-linux-amd64.sh`) that creates a symlink, a directory
  and a FIFO in a temp directory and asserts `fun_platform_read_text_file()`
  and `fun_platform_get_file_size()` fail immediately for each, and that a
  regular file still reads; wire it into the config suite with its own hook.
- [x] 2.3 Verify the directory case from issue #12: a Config whose
  `ini_path` is a directory makes `fun_config_set_ini()` return
  `ERROR_CODE_CONFIG_INI_WRITE_FAILED`, not `BUFFER_TOO_SMALL`; add the
  assertion to the new Linux unit.

## 3. Reparse-Point Enforcement (Windows)

- [x] 3.1 Add `FILE_FLAG_OPEN_REPARSE_POINT` to the three config
  `CreateFileA()` calls in `arch/config/windows-amd64/env.c` and refuse a
  reparse point in `fun_platform_read_text_file()` as the size and write
  helpers already do; verify the Windows config suite still reads and
  writes its regular-file fixtures.
- [x] 3.2 Confirm the Windows suite covers the regular-file path
  (read, append, update) after the flag change; note in the change that
  link refusal is reviewed, not automated, because creating symlinks needs
  privilege.

## 4. Environment Fixes

- [x] 4.1 In `arch/config/windows-amd64/env.c`, distinguish an empty value
  from "not found" with `GetLastError() == ERROR_ENVVAR_NOT_FOUND`; add a
  Windows check to `tests/config/test_env_fallback_windows-amd64.c` that
  sets `FUN_ENV_FALLBACK_WIN_TEST_4C1` to `""`, asserts the lookup
  succeeds with an empty string, and restores the previous value.
- [x] 4.2 Add `read_environ_block()` in `arch/config/linux-amd64/env.c`,
  derive the read limit there (`capacity - 1`), call it with
  `sizeof(env_buf)`, and add a `_Static_assert` on the buffer size.
- [x] 4.3 Document in `include/fundamental/config/config.h` that INI and
  environment values are truncated at the documented buffer limits
  (Linux prefix, Windows not-found for oversized values), and that INI
  targets that are links or non-regular files are refused on read as well
  as write.

## 5. Verification

- [x] 5.1 Build and run `tests/config`, `tests/path_type`, `tests/filesystem`
  and `tests/tls` on Windows and in WSL Fedora; record pre-existing
  failures (compare with `main` if any appear). Observed: Windows config
  86/0 (five new file-access checks, empty-env check), path operations
  13/0; Linux config 92/0, path_type/filesystem/tls all pass.
- [x] 5.2 Run the ASan build of the config suite in `docker.io/library/gcc:14`
  (`CFLAGS_EXTRA=-fsanitize=address LDFLAGS_EXTRA=-fsanitize=address`,
  `ASAN_OPTIONS=detect_leaks=0`) to confirm the new path arrays and stat
  handling are clean. Observed: 92 passed, 0 failed, 0 `AddressSanitizer`
  reports; the previously failing container `test_config_set_ini_write_failure`
  now passes because a directory is rejected as non-regular.
- [ ] 5.3 Run `run-tests-windows-amd64.bat`; record the result.
- [ ] 5.4 Run `openspec validate harden-config-file-access`, archive, and
  commit + push (no approval gate).
- [x] 5.5 Close fundamental issue #12 (fixed by 2.1/2.3) and open follow-up
  issues for the two deferred findings (value-pool fail-open on exhaustion;
  cross-platform value-truncation semantics). Observed: opened #13 (pool
  fail-open) and #14 (silent truncation); #12 is closed after the push that
  contains this change.