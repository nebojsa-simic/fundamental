# Tasks

## 1. Shared Fixture Capacity and Seam Buffers

- [x] 1.1 In `tests/fileHandle/test_platform.h`, declare
  `TEST_PLATFORM_FIXTURE_PATH_CAPACITY 1024` and
  `TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY 778` with a comment stating the
  precise worst-case bound (259 Windows wide content units, at most 3 UTF-8
  bytes per unit = 777 bytes, plus NUL = 778 total), and declare
  `TestCaseOutcome test_platform_fixture_long_path_probe(char *path_out,
  size_t capacity)` with its contract comment: clears `path_out` when
  capacity > 0; returns `TEST_CASE_FAIL` when capacity < 778 before any
  environment check (so 512 or 128 fails there with no control directory
  created); preconditions are obtaining the temp root and proving a short-ASCII
  path works through the library path primitives on both platforms (Windows:
  create the unique base directory itself with `test_seam_path_from_cstr`,
  `fun_filesystem_create_directory`, `fun_path_to_string` round-trip check and
  keep it as the probe base, removing it only in final cleanup; Linux:
  `mkdtemp` base plus a short-ASCII control child created, round-tripped via
  `fun_path_to_string` and removed with `fun_filesystem_remove_directory`
  using `fun_path_from_cstr` / `fun_filesystem_create_directory`; failure ->
  cleanup and `TEST_CASE_SKIP`) plus, on Windows, whether the remaining legacy directory
  budget (`MAX_PATH - 12` = 248 wide units total, <=247 content units used)
  can, by filling remaining wide units with 3-byte UTF-8 U+3042 characters,
  make the full directory path reach >=128 UTF-8 bytes with non-ASCII (else
  cleanup and `TEST_CASE_SKIP`); after preconditions pass, any
  failure to parse/create/round-trip the long non-ASCII root or fixture,
  rendering mismatch, capacity rejection/truncation, or path <128 UTF-8 bytes
  or lacking non-ASCII returns `TEST_CASE_FAIL`; cleans up without touching
  cwd or the active fixture directory. Size `fixture_dir` in
  `tests/fileHandle/test.c`,
  the fixture/scratch/cleanup path buffers in
  `tests/fileHandle/platform_windows-amd64.c` (`g_fixture_dir`, `unique`,
  `scratch`, `rendered`, cleanup `file` and `scratch`, replacing every
  `MAX_PATH * 3 + 1`) and in `tests/fileHandle/platform_linux-amd64.c`
  (`g_fixture_dir[256]`, cleanup `scratch`/`path` 512-byte buffers) by
  `TEST_PLATFORM_FIXTURE_PATH_CAPACITY`. Make the Linux fixture seam check
  the fixed 34-byte `/tmp/fundamental-filehandle.XXXXXX` template length
  against capacity and clear `path_out` and return BEFORE `mkdtemp` (no
  directory created, no cwd change, no leak); confirm the Windows seam's
  capacity check clears `path_out` (when capacity > 0) and returns after
  `DeleteFileW` and before creating the fixture directory so no directory is
  left. Verify `tests/fileHandle` builds via `build-windows-amd64.bat` (and
  `build-linux-amd64.sh` on a Linux/WSL host if available), runs with the
  default temp root and exits 0, and on Windows exits 0 with no
  `FAIL: fixture directory unavailable` when `TMP`/`TEMP` is set to a
  >=128-byte ASCII temp root and to a >=128-UTF-8-byte non-ASCII temp root.
  The reject-when-too-small contract (spec requirement "The fileHandle seams
  reject a fixture path that does not fit") has an inspection-only acceptance
  criterion: confirm in the seam sources that the capacity check clears
  `path_out` (when capacity > 0) and precedes directory creation (`mkdtemp` on
  Linux; `CreateDirectory`/the library directory creation on Windows), leaves
  no directory behind and changes no cwd. No runtime branch is reachable at
  the fixed shared capacity (34-byte Linux template and fitting Windows fixture
  path), so no runtime case is required. The worst-case 778-byte bound is
  verified by constant arithmetic (259 units at most 777 UTF-8 bytes plus NUL)
  and the probe's runtime minimum-capacity check (task 2.3); no
  near-259-wide-unit render is required.

## 2. Long Non-ASCII Fixture-Path Probe

- [x] 2.1 Implement `test_platform_fixture_long_path_probe` in
  `tests/fileHandle/platform_windows-amd64.c`: clear `path_out` when
  capacity > 0; return `TEST_CASE_FAIL` when capacity <
  `TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY` (778) before any environment
  check; obtain the temp root from `test_seam_get_temp_path_utf8` and create
  the short-ASCII control directory, which is the unique base directory
  itself, through the library path primitives: `GetTempFileNameW`/`DeleteFileW`
  plus `test_seam_path_from_cstr`/`fun_filesystem_create_directory`/
  `fun_path_to_string` round-trip check, keeping the base in place for the long
  root and fixture child (removed only in final cleanup, not in precondition
  a); any failure cleans up and returns `TEST_CASE_SKIP`; compute the remaining
  legacy directory budget (`CreateDirectoryW` limit `MAX_PATH - 12` = 248
  wide units total, use <=247 content units conservatively) and test
  feasibility by filling all remaining wide units within 247 with U+3042
  (1 wide unit, 3 UTF-8 bytes each) plus the ASCII prefix/suffix and fixture
  child component: return `TEST_CASE_SKIP` only when even that maximum cannot
  bring the full directory path to >=128 UTF-8 bytes with non-ASCII
  characters; otherwise choose the smallest U+3042 count that reaches 128
  UTF-8 bytes while the total directory path fits <=247 wide content units,
  and create the long non-ASCII root directory and a fixture child under it
  with the same `test_seam_path_from_cstr` / `fun_filesystem_create_directory`
  / `fun_path_to_string` drive-qualified round-trip check as fixture setup, copy
  the rendered path into `path_out` when `length < capacity`, and classify
  any post-precondition failure/mismatch/truncation/short-or-non-non-ASCII
  path as `TEST_CASE_FAIL`; remove child, long root and base on every exit
  path without calling `SetCurrentDirectoryW`. Wire the probe into
  `tests/fileHandle/test.c` `main()` using a
  `probe_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY]` buffer, reporting
  `TEST_CASE_SKIP` through `skip("fixture_long_non_ascii_path", ...)` and
  otherwise `expect(outcome == TEST_CASE_PASS,
  "fixture_long_non_ascii_path")`. Verify `tests/fileHandle` builds with
  `build-windows-amd64.bat` and `test.exe` passes with the probe case reported
  as passed (not skipped/failed) under the default temp root and under a long
  non-ASCII `TMP`/`TEMP` root, with no leftover probe directories.
- [x] 2.2 Implement `test_platform_fixture_long_path_probe` in
  `tests/fileHandle/platform_linux-amd64.c`: use the fixed `/tmp` root (no
  `getenv`, no `TMPDIR` read, matching the existing seam and the test source
  policy); clear `path_out` when capacity > 0; return `TEST_CASE_FAIL` when
  capacity < 778 before any environment check; create a short-ASCII unique base
  with `mkdtemp` under `/tmp`, then create and remove a short-ASCII control
  child under it with `fun_path_from_cstr` / `fun_filesystem_create_directory`
  / `fun_path_to_string` round-trip check / `fun_filesystem_remove_directory`
  - if `mkdtemp` or the short control child
  creation/round-trip/removal fails, clean up the base and return
  `TEST_CASE_SKIP`;
  then create a long non-ASCII root directory (repeated U+3042 plus ASCII
  prefix/suffix, component within `NAME_MAX`, full UTF-8 path >=128 bytes)
  and a fixture child under it using `fun_path_from_cstr` /
  `fun_filesystem_create_directory` / `fun_path_to_string` round-trip checks,
  copy the rendered path into `path_out` when it fits, and classify any
  post-precondition failure/mismatch/truncation/short-or-non-non-ASCII path
  as `TEST_CASE_FAIL`; remove fixture, long root and base on every exit path
  without calling `chdir`. Verify `tests/fileHandle/build-linux-amd64.sh`
  builds and the resulting `test` passes with the probe case reported as
  passed (not skipped/failed), no leftover probe directories, no `getenv`/
  `TMPDIR` references added, and the active fixture directory and cwd
  unchanged (subsequent suite cases still pass against the active fixture).
- [x] 2.3 Verify the probe guards the shared capacity: run with the default
  short temp root (or any temp root short enough that `main()`'s
  `fixture_dir` fits at capacity 128, so the suite reaches the probe instead
  of exiting early at `FAIL: fixture directory unavailable`). Temporarily set
  `TEST_PLATFORM_FIXTURE_PATH_CAPACITY` to 512 (below the 778 minimum),
  rebuild `tests/fileHandle`, confirm the `fixture_long_non_ascii_path` case
  reports `TEST_CASE_FAIL` at the capacity-minimum check (before any control
  directory is created) and `test.exe` exits non-zero; then set it to 128,
  rebuild (still under the short temp root), confirm the same
  `TEST_CASE_FAIL` at the capacity-minimum check (not `TEST_CASE_SKIP`, no
  control directory created) and the suite exits non-zero; restore 1024,
  rebuild, and confirm the suite passes. Run this on Windows (required) and on
  Linux when a Linux/WSL host is available. Also confirm a normal run prints
  the active fixture path unchanged (cwd and active fixture directory
  untouched by the probe).

## 3. Integration Verification

- [x] 3.1 Run `openspec validate "widen-filehandle-fixture-path" --strict`
  and verify it exits clean with no errors or warnings.

## 4. Round-1 Review and QA Fixes

Note: tasks 4.1-4.4 supersede the probe construction/cleanup details in tasks
1.1 and 2.1-2.2 (shared fixture-child helper, direct-root Windows probe, both
root/fixture assertions, no `fun_string_template` in path assembly,
long-path-safe cleanup).

- [x] 4.1 Add an internal per-seam fixture-child helper shared by
  `test_platform_fixture_dir` and `test_platform_fixture_long_path_probe`
  (REVIEW-R1-04): Windows does `GetTempFileNameW` under the caller root wide
  path -> `DeleteFileW` -> UTF-8 convert -> capacity check before
  `CreateDirectory` -> `test_seam_path_from_cstr` /
  `fun_filesystem_create_directory` -> `fun_path_to_string` round-trip ->
  checked copy; Linux does `fun_string_join` of root/prefix + `XXXXXX` ->
  capacity check before `mkdtemp` -> checked copy. Remove
  `fun_string_template` from all probe and cleanup path assembly (use
  `fun_string_join`/direct bounded copies/Path primitives) and check every
  `fun_string_copy` result, propagating failures (REVIEW-R1-02/QA-R1-01). Verify
  `tests/fileHandle` builds via `build-windows-amd64.bat` (and
  `build-linux-amd64.sh` on a Linux/WSL host if available), runs with the
  default temp root and exits 0; inspect that no changed probe/cleanup path
  uses `fun_string_template` and no `fun_string_copy` result is ignored.
- [x] 4.2 Implement the Windows direct-root probe model and both-path
  assertions (QA-R1-01/REVIEW-R1-01): precondition (a) creates a short-ASCII
  control directory directly under the temp root
  (`GetTempFileNameW`/`DeleteFileW`/library create/round-trip) and removes it
  (no `fhlXXXX.tmp` base kept); precondition (b) builds the long non-ASCII root
  directly under the temp root as `temp_root + "\\" + repeat U+3042 +
  process-id text`, choosing the smallest repeat whose rendered root path is
  >=128 UTF-8 bytes with non-ASCII while root content is <=247 wide content
  units and the fixture child (`root + "\\" + 11-char fhdXXXX.tmp`) fits the
  `MAX_PATH` wide conversion (<=259 content + NUL), returning
  `TEST_CASE_SKIP` if no repeat fits; create the fixture child via the shared
  helper (task 4.1); assert BOTH the rendered root path and fixture child path
  are >=128 UTF-8 bytes and contain non-ASCII; post-precondition
  creation/render/helper/capacity/assertion failures return `TEST_CASE_FAIL`;
  cleanup removes fixture child, long root and any remaining control. Verify
  `tests/fileHandle` builds with `build-windows-amd64.bat` and probe reports
  `TEST_CASE_PASS` (not `TEST_CASE_SKIP`) with exit 0 and zero leftover
  directories/files under the default temp root, a 240-character ASCII
  `TMP`/`TEMP` root, and a 246-UTF-8-byte non-ASCII `TMP`/`TEMP` root, with both
  root and fixture rendered paths >=128 UTF-8 bytes and non-ASCII.
- [x] 4.3 Update the Linux probe in
  `tests/fileHandle/platform_linux-amd64.c`: keep fixed `/tmp` (no `getenv`/
  `TMPDIR`), `mkdtemp` unique base plus short control child
  create/round-trip/remove, create the long non-ASCII root under the base,
  create the fixture child via the shared helper (task 4.1), assert BOTH root
  and fixture rendered paths are >=128 UTF-8 bytes with non-ASCII, and clean up
  fixture, long root, remaining control and base without `chdir`. Verify
  `build-linux-amd64.sh` builds and `test` passes with probe
  `TEST_CASE_PASS` (not skipped/failed), zero leftover probe directories/files,
  and no `getenv`/`TMPDIR` references.
- [x] 4.4 Make cleanup long-path safe (QA-R1-02): Windows
  `test_platform_cleanup_fixtures` converts `g_fixture_dir` to wide,
  `SetCurrentDirectoryW` into the fixture directory, deletes each fixture file
  with `DeleteFileW` on the relative UTF-8-converted name, returns to the temp
  root (`GetTempPathW`) and removes the fixture directory via library/`Path`
  primitives; Linux cleanup joins `g_fixture_dir` + `/` + name with
  `fun_string_join` into a capacity-sized buffer, `unlink`s the file and
  removes the fixture directory via `fun_filesystem_remove_directory`, checking
  conversion/copy results. Verify on Windows (required) and Linux when
  available that runs with a 246-UTF-8-byte non-ASCII `TMP`/`TEMP` root (Windows)
  and a 240-character ASCII root exit 0 and leave zero leftover fixture
  directories or fixture files (including `<fixture_dir>\<name>` exceeding
  legacy `MAX_PATH` on Windows). Re-run the capacity-shrink 512/128 FAIL and
  restore-1024 PASS check from task 2.3 after the refactor.
- [x] 4.5 (Round 2, REVIEW-R2-02) Widen the internal fixed path/temp buffers
  in `src/filesystem/directory.c` from 512 to 4096:
  `create_parent_directories` `temp[512]` -> `temp[4096]`, and
  `path_string[512]` -> `path_string[4096]` in
  `fun_filesystem_create_directory`, `fun_filesystem_remove_directory` and
  `fun_filesystem_list_directory`. Make no public API/header, error-code or
  extended-length (`\\?\`) change. Verify `tests/fileHandle` builds via
  `build-windows-amd64.bat` (and `build-linux-amd64.sh` on a Linux/WSL host if
  available) and passes with the default temp root.
- [x] 4.6 (Round 2, REVIEW-R2-02) Verify the library buffer widening on the
  affected suite: on Windows set `TMP`/`TEMP` to a hostable 211-wide-unit /
  531-UTF-8-byte non-ASCII temp root and confirm `tests/fileHandle/test.exe`
  exits 0 with the fixture directory created and reported in full (no
  `FAIL: fixture directory unavailable`, no `ERROR_CODE_PATH_TOO_LONG`), the
  suite's fixture files exercised, and cleanup leaves zero leftover fixture
  directories/files; verify fixture paths at the 511/512/523 UTF-8-byte
  boundary are created and reported without `ERROR_CODE_PATH_TOO_LONG` and
  cleaned up (Windows required, Linux/WSL if available). Full platform test
  matrix is deferred to QA.
- [x] 4.7 (Round 2, REVIEW-R2-01/QA-R2-01) Update Windows
  `test_platform_cleanup_fixtures` to enumerate entries relative to cwd
  inside the fixture directory (`SetCurrentDirectoryW` into fixture dir,
  `FindFirstFileW(L"*")` / `WIN32_FIND_DATAW`), delete each fixture file by
  its relative wide name with `DeleteFileW`, restore the temp cwd
  (`GetTempPathW`), then remove the fixture directory via library removal with
  a `RemoveDirectoryW` fallback when library emptiness/removal hits the
  258-wide-unit guard; MUST NOT call absolute
  `fun_filesystem_list_directory` on long fixture directories. Verify with a
  247-character hostable ASCII `TMP`/`TEMP` root (active fixture directory
  258 wide content units): `test.exe` exits 0 and leaves zero fixture files
  or directories in the root; also re-verify 240-character ASCII and
  246-UTF-8-byte non-ASCII roots leave zero leftovers.
- [x] 4.8 (Round 2, REVIEW-R2-03) Correct the
  `test_platform_fixture_long_path_probe` contract comment in
  `tests/fileHandle/test_platform.h` to distinguish environment precondition
  failures (`TEST_CASE_SKIP`: temp root unavailable, short-ASCII control
  create/round-trip/remove failure, Windows no fitting repeat count) from
  internal path build/join/format failures (`TEST_CASE_FAIL`, even during
  precondition setup). Verify by inspection that the comment matches both
  seam implementations, design D3 and the spec scenario.

## QA gate expectations

- Run the full platform test matrix (`run-tests-windows-amd64.ps1` and
  `./run-tests-linux-amd64.sh`) on the final tree and confirm every suite
  passes with zero failures, including `tests/fileHandle` with the long-path
  probe.
- Confirm `tests/fileHandle` reports probe `TEST_CASE_PASS` (not SKIP) and
  leaves zero leftover fixture/probe directories or files with hostable
  240-character ASCII and 246-UTF-8-byte non-ASCII `TMP`/`TEMP` roots, and
  that both root and fixture rendered paths are >=128 UTF-8 bytes with
  non-ASCII characters.
- Confirm the maximum hostable 247-character ASCII `TMP`/`TEMP` root on
  Windows (fixture directory 258 wide content units) exits 0 and leaves zero
  leftover fixture directories or fixture files.
- Confirm a hostable 211-wide-unit / 531-UTF-8-byte non-ASCII `TMP`/`TEMP`
  root on Windows runs the suite to exit 0 with the fixture directory created,
  reported in full and cleaned up (0 leftovers), and that 511/512/523-byte
  fixture paths work, covering the `src/filesystem/directory.c` buffer
  widening; run the full test matrix on the final tree since the library
  directory unit changed.
- Run `./check-format.sh` / `check-format.bat`, `./check-build-scripts.sh` and
  the test-stdlib policy gate (`./check-test-stdlib.sh` /
  `check-test-stdlib.ps1`) and confirm they pass, including no banned calls
  such as `getenv` in the `tests/fileHandle` seams.
- Vendor the tree into `../fundamental-cli` and run its Windows and Linux
  smoke tests per the AGENTS.md pre-push checklist.
- Run `openspec validate "widen-filehandle-fixture-path" --strict` on the
  final tree.

## Workflow follow-up

- Archive the change with `openspec archive widen-filehandle-fixture-path`
  after review, QA and security gates are satisfied.
- Verify the archived specs and commit/push the completed change.
