# Proposal: widen-filehandle-fixture-path

## Why

Issue #36 (follow-up from REVIEW-R7-01): `tests/fileHandle/test.c` passes a
128-byte buffer to `test_platform_fixture_dir()`. On Windows the seam rejects
the per-run fixture directory whenever its UTF-8 path length is at least the
caller capacity, and on Linux the output is silently truncated to the caller
buffer (after `mkdtemp` has already created the directory). A valid long or
non-ASCII temp root on Windows (for example a 138-byte ASCII or
168-UTF-8-byte non-ASCII `TMP`/`TEMP`) therefore leaves `fixture_dir` empty
and the whole suite exits 1 with `FAIL: fixture directory unavailable`. The
fixture path creation and cleanup paths also hit internal 512-byte library
directory buffers and a 258-wide-unit directory listing/removal guard, so
hostable roots inside the widened bounds are still rejected or leaked.
Extended-length `\\?\` path support remains issue #35.

## What Changes

- Declare `TEST_PLATFORM_FIXTURE_PATH_CAPACITY` (1024) and the documented
  worst-case minimum `TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY` (778 = 259
  Windows wide content units at up to 3 UTF-8 bytes each, 777 bytes, plus
  NUL) in `tests/fileHandle/test_platform.h`.
- Use the shared capacity for the `fixture_dir` buffer in
  `tests/fileHandle/test.c` and for the fixture and path scratch/cleanup UTF-8
  buffers in both platform seams (`platform_windows-amd64.c` including cleanup
  path buffers, `platform_linux-amd64.c`), so the caller's buffer is never
  smaller than the seam's own storage. The Linux seam keeps the fixed `/tmp`
  fixture root; no `getenv`/`TMPDIR` lookup is added.
- Share the fixture-child creation/capacity/round-trip/copy logic between
  `test_platform_fixture_dir` and the probe through an internal per-seam
  helper (Windows `GetTempFileNameW` under root wide -> `DeleteFileW` -> UTF-8
  convert -> capacity check before `CreateDirectory` ->
  `test_seam_path_from_cstr`/`fun_filesystem_create_directory`/
  `fun_path_to_string` round-trip -> checked copy; Linux `fun_string_join`
  root/prefix + `XXXXXX` -> capacity check before `mkdtemp` -> checked copy).
  Both seams reject instead of truncating when the rendered path does not
  fit, clearing `path_out`, changing no working directory and leaving no
  directory behind.
- Widen the library's internal directory path buffers in
  `src/filesystem/directory.c` from 512 to 4096 (`create_parent_directories`
  temp buffer and the `path_string` buffers in
  `fun_filesystem_create_directory`, `fun_filesystem_remove_directory` and
  `fun_filesystem_list_directory`) so fixture paths up to the shared 1024
  capacity and worst-case 778-byte UTF-8 bound are not rejected with
  `ERROR_CODE_PATH_TOO_LONG`. No public API or header change; extended-length
  paths remain issue #35.
- Add a portable seam hook
  `test_platform_fixture_long_path_probe(path_out, capacity)` returning
  `TestCaseOutcome`: it clears `path_out` when capacity > 0 and fails when
  capacity is below 778 before any environment check. Preconditions: on
  Windows create and remove a short-ASCII control directory directly under
  the temp root, then build the long non-ASCII temporary root directly under
  the temp root as `temp_root + "\\" + repeat U+3042 + process-id text`,
  choosing the smallest repeat whose rendered root path is >=128 UTF-8 bytes
  with non-ASCII while root content is <=247 wide content units and the
  fixture child fits the `MAX_PATH` wide conversion (skip when no repeat
  fits); on Linux keep its `/tmp` `mkdtemp` base plus a short control child,
  then create the long non-ASCII root under the base and the fixture child
  via the shared helper. After preconditions, the probe asserts BOTH the
  temporary root and fixture child rendered paths are >=128 UTF-8 bytes with
  non-ASCII; any failure returns `TEST_CASE_FAIL`. The probe contract comment
  distinguishes environment precondition failures (SKIP) from internal path
  build/join failures (FAIL).
- All path assembly in probes and cleanup avoids `fun_string_template` (its
  256-byte internal parameter buffer rejects valid long path components); it
  uses `fun_string_join`/direct bounded copies/Path primitives and checks
  every `fun_string_copy` result. Windows cleanup enumerates entries relative
  to cwd inside the fixture directory with `FindFirstFileW(L"*")` /
  `WIN32_FIND_DATAW`, deletes files by relative wide name, restores the temp
  cwd and removes the fixture directory via library removal with a
  `RemoveDirectoryW` fallback (no absolute `fun_filesystem_list_directory` on
  long fixture dirs); Linux cleanup joins with `fun_string_join` and unlinks.
  Probe leaves cwd and the active fixture directory untouched and cleans up
  all its directories on every exit path.
- No library public headers, error codes or build-script source lists change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `test-fixtures`: adds `tests/fileHandle` requirements for long/non-ASCII
  fixture path acceptance with a 778-byte minimum capacity (including library
  directory buffers accepting paths past 512 UTF-8 bytes), reject-without-
  truncation or directory leak on both seams via a shared helper, a long
  non-ASCII boundary probe asserting both root and fixture paths with precise
  FAIL-versus-SKIP semantics, and long-path-safe fixture cleanup (Windows
  relative enumeration) leaving no leftovers.

## Impact

- `tests/fileHandle/test_platform.h`: shared capacity constants (1024 and 778),
  corrected probe contract comment, and long-path probe declaration.
- `tests/fileHandle/test.c`: `fixture_dir` buffer sized by the shared constant
  and the probe case wired into `main`.
- `tests/fileHandle/platform_windows-amd64.c`: fixture/scratch/cleanup buffers
  use the shared constant; shared fixture-child helper; reject contract
  verified; direct-root long non-ASCII probe within the 247-wide-unit legacy
  directory budget with both root/fixture assertions; relative-enumeration
  cleanup with `RemoveDirectoryW` fallback.
- `tests/fileHandle/platform_linux-amd64.c`: fixture/scratch buffers use the
  shared constant; pre-`mkdtemp` reject; shared fixture-child helper; probe
  under fixed `/tmp` with both root/fixture assertions and no banned calls;
  non-template cleanup joins.
- `src/filesystem/directory.c`: internal directory path/temp buffers widened
  from 512 to 4096; no public API/header changes.
- No library public headers, error codes, build scripts or other suites are
  affected; extended-length `\\?\` paths remain out of scope (issue #35).
