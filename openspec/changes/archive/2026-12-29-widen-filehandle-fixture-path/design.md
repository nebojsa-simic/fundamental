# Design: widen-filehandle-fixture-path

## Context

See `proposal.md` - Why and `specs/test-fixtures/spec.md` for the requirements.
Current state and constraints that shape the design:

- `tests/fileHandle/test.c` declares `char fixture_dir[128]` and passes it to
  `test_platform_fixture_dir(path_out, capacity)`. `platform_windows-amd64.c`
  builds the per-run directory from `GetTempPathW` / `GetTempFileNameW`
  (wide path within `MAX_PATH`), converts it to UTF-8, and rejects it when
  `fun_string_length(unique) >= capacity` (line 144). `platform_linux-amd64.c`
  hardcodes `/tmp/fundamental-filehandle.XXXXXX`, runs `mkdtemp`, and silently
  truncates the output to `capacity`.
- Inside both seams the Windows `g_fixture_dir`, `unique`, `scratch` and
  `rendered` buffers are `MAX_PATH * 3 + 1` (781) bytes, plus a cleanup `file`
  path buffer, while Linux uses `g_fixture_dir[256]` and
  `scratch[512]`/`path[512]`, so the caller's 128-byte buffer is much smaller
  than the seam's own storage.
- The seams are selected per platform by `build-windows-amd64.bat` and
  `build-linux-amd64.sh` and are reached from shared `test.c` only through
  `test_platform.h`. The test source policy applies in seams too: `getenv` is
  a banned call token in `scripts/test-stdlib-policy.txt`, so no seam may
  read `TMPDIR` via `getenv`.
- `fun_string_template` copies each `${param}` into a fixed 256-byte internal
  buffer (`src/string/stringTemplate.c`), so a parameter of 256 bytes or more
  fails with `ERROR_CODE_BUFFER_TOO_SMALL`. It MUST NOT be used to assemble
  long fixture/temp paths in probes or cleanup (QA-R1-01/QA-R1-02).
- `src/filesystem/directory.c` has internal fixed 512-byte path/temp buffers
  (`create_parent_directories` `temp[512]`, and `path_string[512]` in
  `fun_filesystem_create_directory`, `fun_filesystem_remove_directory` and
  `fun_filesystem_list_directory`), rejecting rendered fixture paths of 512+
  UTF-8 bytes with `ERROR_CODE_PATH_TOO_LONG` ("Path exceeds buffer") even
  though the widened seam capacity/worst-case bound admit them (REVIEW-R2-02).
- The Windows architecture directory primitives
  (`arch/filesystem/windows-amd64/directory.c`) reject absolute directory
  paths of `MAX_PATH - 2` (258) or more wide units for listing and
  emptiness checks, so absolute `fun_filesystem_list_directory` /
  `fun_filesystem_remove_directory` on a 258-wide-unit fixture directory
  cannot delete its files or remove it (REVIEW-R2-01/QA-R2-01).
- Windows test helpers already expose `test_seam_get_temp_path_utf8`,
  `test_seam_utf8_to_wide`, `test_seam_wide_to_utf8`,
  `test_seam_path_from_cstr` and `fun_filesystem_*` / `fun_path_to_string`.
  Legacy (non-extended) Windows directory paths passed to `CreateDirectoryW`
  are limited to `MAX_PATH - 12` = 248 wide units total (`\\?\` paths are
  issue #35, a non-goal); a fixture directory plus fixture file name must fit
  the `MAX_PATH` (260 wide units including NUL) wide conversion.

## Goals / Non-Goals

**Goals:**

- One portable fixture-path capacity constant plus a documented worst-case
  minimum in `test_platform.h`, used by `test.c` and both seams so the output
  buffer is never smaller than the seam's storage and the minimum covers every
  path the Windows seam can produce.
- A portable long/non-ASCII fixture-path boundary probe behind
  `test_platform_fixture_long_path_probe(path_out, capacity)` returning
  `TestCaseOutcome`, wired into `tests/fileHandle` so shrinking the shared
  capacity below the worst-case minimum fails the suite and hostable long
  ASCII/non-ASCII `TMP`/`TEMP` roots pass instead of skipping.
- Share the fixture-child creation/capacity/round-trip/copy logic between the
  suite seam and the probe through an internal per-seam helper so the probe
  exercises the same fixture path creation helper as the suite seam.
- Probe is self-contained: temporary location, leaves cwd and active fixture
  directory untouched, cleans up on pass, fail and skip, with a precise
  FAIL-versus-SKIP rule and long-path-safe cleanup.

**Non-Goals:**

- No library public API/header changes, no error-code changes, no
  extended-length (`\\?\`) path support (issue #35) and no library
  path-handling changes beyond widening the internal fixed path/temp buffers
  in `src/filesystem/directory.c` from 512 to 4096 (D8).
- No change to the Linux temp root source: it stays the fixed `/tmp`; no
  `getenv`/`TMPDIR` lookup is added and no claim is made that 1024 covers
  arbitrary `PATH_MAX` `TMPDIR` paths.
- No changes to other suites' fixture seams, no new build-script source units
  and no change to fixture creation/cleanup semantics outside the buffer
  width, reject contract, shared helper, probe and long-path cleanup.
- No new error codes or test source policy exemptions.

## Decisions

### D1. Shared capacity constant and worst-case minimum

Add to `tests/fileHandle/test_platform.h`:

```c
#define TEST_PLATFORM_FIXTURE_PATH_CAPACITY 1024
#define TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY 778
```

Use `TEST_PLATFORM_FIXTURE_PATH_CAPACITY` for:

- `char fixture_dir[TEST_PLATFORM_FIXTURE_PATH_CAPACITY]` and the probe's
  `probe_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY]` in `test.c`;
- Windows `g_fixture_dir`, `unique`, `scratch`, `rendered` and the cleanup
  path buffers in `platform_windows-amd64.c` (replacing every
  `MAX_PATH * 3 + 1`, including cleanup `file`, `scratch` and joined relative
  fixture-file names);
- Linux `g_fixture_dir`, cleanup `scratch` and assembled `path` buffers in
  `platform_linux-amd64.c` (replacing `256`/`512` for path storage; directory
  listing/line scratch remains as needed to hold `fun_filesystem_list_directory`
  output).

Bound rationale (one precise bound used in header comment, spec and tasks):
`GetTempPathW` and `GetTempFileNameW` write into `MAX_PATH` (260) wide-unit
buffers including the NUL, so the rendered fixture path is at most 259 wide
content units. At most 3 UTF-8 bytes per UTF-16 unit (BMP characters;
surrogate pairs are 4 bytes per 2 units) gives at most 777 UTF-8 bytes, plus
the NUL terminator = **778 bytes total**. `TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY`
is that 778-byte bound; the shared capacity 1024 leaves headroom. Linux keeps
the fixed `/tmp` root, so the 778 minimum is a Windows seam bound and the
Linux paths generated by this suite are far shorter; the design makes no
`PATH_MAX`/`TMPDIR` coverage claim.

Verification of the worst-case bound: constant math (259 * 3 + 1 = 778) and
the probe's runtime minimum-capacity check (`capacity < 778` returns
`TEST_CASE_FAIL`); no near-259-wide-unit render is needed or attempted.

### D2. Shared fixture-child helper and reject contract

Both seams gain an internal per-seam helper that creates one fixture child
with the exact flow of `test_platform_fixture_dir` (REVIEW-R1-04), and both
`test_platform_fixture_dir` and the probe call it:

- **Windows helper**: wide `GetTempFileNameW` under the caller's root wide
  path -> `DeleteFileW` (remove placeholder file) -> convert to UTF-8
  (`test_seam_wide_to_utf8`) -> capacity check (`length >= capacity` -> clear
  `path_out` when capacity > 0 and return failure BEFORE creating the
  directory) -> `test_seam_path_from_cstr` / `fun_filesystem_create_directory`
  -> `fun_path_to_string` drive-qualified round-trip check -> copy result into
  the caller's buffer, checking every `fun_string_copy` result. The suite seam
  passes the temp root; the probe passes its long non-ASCII temporary root.
- **Linux helper**: build the fixture template from the caller's root/prefix
  plus `XXXXXX` with `fun_string_join` into a capacity-sized buffer -> capacity
  check (`fun_string_length(template) >= capacity` -> clear `path_out` when
  capacity > 0 and return failure BEFORE `mkdtemp`) -> `mkdtemp` -> copy the
  created path into `path_out` with `fun_string_copy`, checking its result.
  The suite seam uses its fixed `/tmp` prefix; the probe uses its long
  non-ASCII root.

`test_platform_fixture_dir` additionally changes directory into the created
fixture directory on success and records `g_fixture_dir` as before; the probe
never changes directory. On both seams rejection clears `path_out` (when
capacity > 0), leaves it empty, changes no working directory and leaves no
fixture directory behind (the Windows capacity check runs after
`DeleteFileW` and before directory creation; the Linux check runs before
`mkdtemp`).

Alternative considered: keep Linux truncation or create-then-remove on
rejection. Rejected: a truncated path silently points at another directory,
and a created-then-removed path can leak if the process exits early.

Acceptance criterion for the reject contract: code inspection that the
capacity check precedes directory creation (`mkdtemp` on Linux;
`CreateDirectory`/the library directory creation on Windows) and clears
`path_out` when capacity > 0. At the fixed shared capacity (1024) the reject
branch is unreachable at runtime (the fixed Linux template is 34 bytes and the
Windows fixture path fits), so no runtime case exercises it; the inspection
is the accepted verification, recorded in task 1.1.

### D3. Probe interface, capacity check and FAIL-versus-SKIP rule

`test_platform.h` declares:

```c
TestCaseOutcome test_platform_fixture_long_path_probe(char *path_out,
                                                      size_t capacity);
```

Contract, in evaluation order:

1. Clear `path_out` when `capacity > 0`.
2. **Capacity bound**: if `capacity < TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY`
   (778), return `TEST_CASE_FAIL`. This runs regardless of environment so a
   shrink to e.g. 512 or 128 fails the suite at runtime at this check before
   any control directory is created.
3. **Precondition (a)**: obtain the platform temp root (Windows
   `test_seam_get_temp_path_utf8`; Linux fixed `/tmp`) and prove a short-ASCII
   path works through the library path primitives:
   - **Windows**: create a short-ASCII control directory **directly under the
     temp root** (`GetTempFileNameW` in the temp root / `DeleteFileW` /
     `test_seam_path_from_cstr` / `fun_filesystem_create_directory` /
     `fun_path_to_string` round-trip check), then remove it with
     `fun_filesystem_remove_directory`. No unique base directory is kept; the
     long non-ASCII root is created directly under the temp root in
     precondition (b).
   - **Linux**: create a unique base with `mkdtemp` under `/tmp`, then create,
     round-trip-verify and remove a short-ASCII control child under it with
     `fun_path_from_cstr` / `fun_filesystem_create_directory` /
     `fun_path_to_string` / `fun_filesystem_remove_directory`; the base stays
     for the long root and fixture child and is removed in step 7.

   If obtaining the root or creating/round-tripping/removing the short-ASCII
   control fails at any step, clean up and return `TEST_CASE_SKIP`: the
   environment cannot host the probe at all.
4. **Precondition (b), Windows only**: build the long non-ASCII temporary root
   directly under the temp root as
   `temp_root + "\\" + repeat U+3042 + process-id text` (unique), choosing the
   smallest repeat count whose rendered root path is >=128 UTF-8 bytes and
   contains non-ASCII while the root content stays <=247 wide content units
   (`CreateDirectoryW` legacy limit `MAX_PATH - 12` = 248 wide units total,
   using <=247 conservatively) and the fixture child (`root + "\\" +
   11-char fhdXXXX.tmp`) fits the `MAX_PATH` wide conversion (<=259 content
   units + NUL). If no repeat fits, clean up and return `TEST_CASE_SKIP`.
   (Linux's fixed `/tmp` root always leaves room for a `NAME_MAX`-safe long
   component.)
5. **After the preconditions pass**, ANY failure to create or render the long
   root, any failure of the shared fixture-child helper (parse, create,
   round-trip, capacity rejection/truncation, copy), or either the long
   temporary root or the fixture child rendered UTF-8 path being shorter than
   128 bytes or lacking non-ASCII bytes returns `TEST_CASE_FAIL`. Both the
   **root path and the fixture child path** are asserted to be >=128 UTF-8
   bytes and contain non-ASCII. Because the short-ASCII control has already
   proven the environment writable and the library path primitive working, a
   failure here is a regression (for example shrunk seam buffers or internal
   string-template limits) and must not be classified `SKIP`.
6. On success, copy the rendered fixture path into `path_out` (`length <
   capacity`, checking `fun_string_copy` result) and return `TEST_CASE_PASS`.
7. Every exit path (pass, fail, skip) removes its fixture child, long root,
   any remaining control directory and (Linux only) `mkdtemp` base directory
   in reverse order, tolerating already-absent paths. On Windows no base
   directory is kept and the precondition (a) control was already removed;
   cleanup covers it too for early-exit safety. The probe never changes cwd
   or `g_fixture_dir`.

`test.c` declares `char probe_path[TEST_PLATFORM_FIXTURE_PATH_CAPACITY]` and
runs the probe as one case before cleanup:

```
TestCaseOutcome outcome =
    test_platform_fixture_long_path_probe(probe_path, sizeof probe_path);
if (outcome == TEST_CASE_SKIP)
    skip("fixture_long_non_ascii_path", "temp root cannot host long path");
else
    expect(outcome == TEST_CASE_PASS, "fixture_long_non_ascii_path");
```

With the shared constant shrunk below 778 (for example to 512 or to 128) the
probe returns `TEST_CASE_FAIL` at step 2 immediately, before any control
directory is created, regardless of the environment. The capability-shrink
regression is therefore always reported as FAIL and never as SKIP.

FAIL-versus-SKIP boundary (REVIEW-R2-03): only **environment precondition
failures** return `TEST_CASE_SKIP` - temp root unavailable, short-ASCII
control path creation/round-trip/removal failure, or Windows precondition (b)
finding no repeat count that fits the legacy directory budget. **Internal
path build/join/format failures** (for example `fun_string_from_int`,
`probe_build_component`, `probe_join_path` failures during precondition (b)
root construction or control path joins) return `TEST_CASE_FAIL`, even when
they happen during precondition setup. The `test_platform.h` contract comment
MUST state this distinction explicitly; the seam implementations classify
accordingly.

### D4. Windows probe construction (direct root, legacy budget)

- Temp root from `test_seam_get_temp_path_utf8` (so a long `TMP`/`TEMP`) is
  exercised. Precondition (a) creates a short-ASCII control directory directly
  under the temp root (`GetTempFileNameW`/`DeleteFileW` plus
  `test_seam_path_from_cstr` / `fun_filesystem_create_directory` /
  `fun_path_to_string` round-trip) and removes it; no `fhlXXXX.tmp` unique base
  layer is kept.
- Precondition (b) builds the long non-ASCII root directly under the temp
  root as `temp_root + "\\" + repeat U+3042 + process-id text`. Repeated U+3042
  is 1 wide unit and 3 UTF-8 bytes; the process-id text keeps the name unique
  across concurrent runs. Choose the smallest repeat count for which the
  rendered **root** path reaches >=128 UTF-8 bytes and contains non-ASCII
  while the root content stays <=247 wide content units and the fixture child
  (`root + "\\" + 11-char fhdXXXX.tmp`) fits the `MAX_PATH` wide conversion
  (<=259 content units + NUL). Test feasibility by maximizing the repeat
  within that budget; if no repeat fits, clean up and return `TEST_CASE_SKIP`.
- Create the long root with `test_seam_path_from_cstr` /
  `fun_filesystem_create_directory` and verify the `fun_path_to_string`
  drive-qualified round-trip and that the rendered root path is >=128 UTF-8
  bytes with non-ASCII bytes.
- Create the fixture child under the long root through the shared
  fixture-child helper (D2): `GetTempFileNameW` under the long root wide path
  -> `DeleteFileW` -> UTF-8 convert -> capacity check before
  `CreateDirectory` -> `test_seam_path_from_cstr` /
  `fun_filesystem_create_directory` -> `fun_path_to_string` round-trip ->
  checked copy into `path_out` when `length < capacity`.
- Assert BOTH the rendered root path and the rendered fixture child path are
  >=128 UTF-8 bytes and contain non-ASCII bytes (REVIEW-R1-01). Any failure
  after preconditions (root creation/render, helper creation/render/capacity,
  either assertion) is `TEST_CASE_FAIL`.
- Path strings are assembled without `fun_string_template` (for example
  `fun_string_copy` + `fun_string_join` or direct bounded appends into
  capacity-sized buffers); every `fun_string_copy` result is checked.
- Cleanup removes fixture child (helper-owned) then long root, and the control
  directory if still present; no `SetCurrentDirectoryW` in the probe, so cwd
  and `g_fixture_dir` are unaffected.

### D5. Linux probe construction under the fixed /tmp root

- The temp root is the fixed `/tmp` directory, matching
  `test_platform_fixture_dir`; the seam MUST NOT call `getenv` or read
  `TMPDIR` (`getenv` is a banned call token in
  `scripts/test-stdlib-policy.txt`).
- Create a unique base directory with `mkdtemp` under `/tmp` (for example
  `/tmp/fundamental-filehandle-probe.XXXXXX`), then create, round-trip-verify
  and remove a short-ASCII control child under it with `fun_path_from_cstr` /
  `fun_filesystem_create_directory` / `fun_path_to_string` /
  `fun_filesystem_remove_directory` (precondition a). If `mkdtemp` or the
  short control child fails, clean up the base and return `TEST_CASE_SKIP`.
- Under that base create a long non-ASCII root directory (repeated U+3042 plus
  ASCII prefix/suffix, component size within `NAME_MAX` (255 bytes), full
  rendered root UTF-8 path >=128 bytes with non-ASCII) and verify its
  `fun_path_from_cstr` / `fun_filesystem_create_directory` /
  `fun_path_to_string` round-trip. Then create the fixture child under the
  long root through the shared fixture-child helper (D2: `fun_string_join`
  root/prefix + `XXXXXX` -> capacity check before `mkdtemp` -> checked copy).
- Assert BOTH the rendered root path and the rendered fixture child path are
  >=128 UTF-8 bytes and contain non-ASCII bytes (REVIEW-R1-01). After the
  short control child succeeds any failure, mismatch, capacity
  rejection/truncation or failed assertion is `TEST_CASE_FAIL`.
- Cleanup removes fixture child, long root, control child if still present and
  base with `fun_filesystem_remove_directory` on every exit path, without
  calling `chdir`, so cwd and `g_fixture_dir` stay unchanged.

### D6. Path assembly, policy and cleanup across long UTF-8 paths

- `fun_string_template` MUST NOT be used for path assembly in either probe or
  in cleanup (QA-R1-01/QA-R1-02): its 256-byte per-parameter buffer rejects
  valid long path components. Use `fun_string_join`, `fun_string_copy` into
  capacity-sized buffers, direct bounded copies, or `Path` primitives instead.
  Every `fun_string_copy` return value SHALL be checked and a failure
  propagated/classified, never ignored (REVIEW-R1-02).
- Probe path joins are shared within a seam without template limits and keep
  an internal join failure out of the environment-SKIP classification.
- Active fixture cleanup must handle `<fixture_dir>\<name>` exceeding legacy
  `MAX_PATH` on Windows and a 258-wide-unit fixture directory itself
  (QA-R1-02/REVIEW-R2-01/QA-R2-01):
  - **Windows** `test_platform_cleanup_fixtures`: convert `g_fixture_dir` to
    wide, `SetCurrentDirectoryW` into the fixture directory, enumerate entries
    relative to cwd with `FindFirstFileW(L"*")` / `WIN32_FIND_DATAW`, delete
    each fixture file with `DeleteFileW` on its relative wide name (relative
    names stay well below `MAX_PATH`), then `SetCurrentDirectoryW` back to the
    temp root (from `GetTempPathW`) and remove the fixture directory via the
    library removal with a `RemoveDirectoryW` fallback when library removal or
    emptiness checking hits the 258-wide-unit guard. Cleanup MUST NOT call
    absolute `fun_filesystem_list_directory` (or absolute `Path` listing) on
    the long fixture directory; check conversion/copy results.
  - **Linux** `test_platform_cleanup_fixtures`: join `g_fixture_dir` + `/` +
    entry name with `fun_string_join` into a capacity-sized buffer, `unlink`
    each file, then remove the fixture directory via
    `fun_filesystem_remove_directory`.
  - Both leave no fixture directory or fixture file behind on a completed run,
    including the maximum hostable 247-char ASCII root (fixture dir 258 wide
    content units) on Windows.
- Test-source policy: `test_platform.h` stays portable (only `stdbool.h`,
  `stddef.h`, `stdint.h` and the library header); `test.c` adds no includes
  beyond what it already has. Windows probe uses `windows.h` APIs only in
  `platform_windows-amd64.c`; Linux probe uses POSIX helpers only in
  `platform_linux-amd64.c`. No `getenv`, no `TMPDIR` read and no banned stdlib
  headers/calls are added; path rendering and directory operations use
  `fun_string_*`, `fun_path_*` and `fun_filesystem_*` (never
  `fun_string_template` for long paths). The test-stdlib policy gate is
  expected to pass clean (QA gate).
- Probe contract comment in `test_platform.h` MUST say environment
  precondition failures return `TEST_CASE_SKIP` while internal path
  build/join/format failures return `TEST_CASE_FAIL`, matching D3 and both
  seam implementations (REVIEW-R2-03).

### D7. Shared fixture-child helper

Add one internal per-seam helper (static function in each platform unit, no
new build-script source unit) that performs the fixture-child flow of D2:
create unique name under the given root wide path, delete placeholder,
convert to UTF-8, check capacity before directory creation, parse via
`Path`, create directory, round-trip via `fun_path_to_string`, and copy the
rendered path into the caller's buffer with checked copies. `test_platform_fixture_dir`
and the probe both call it, so the probe's fixture-child path is the same code
path as the suite seam (REVIEW-R1-04). The helper returns a failure code the
caller classifies (seam rejects; probe returns `TEST_CASE_FAIL` after
preconditions, never `SKIP`).

Alternative considered: keep duplicated probe path creation. Rejected: the
probe would not catch regressions in the seam's fixture-child capacity or
round-trip logic, the issue #36 path itself.

### D8. Library internal directory path buffers

Widen the internal fixed path/temp buffers in `src/filesystem/directory.c`
from 512 to 4096 (REVIEW-R2-02):

- `create_parent_directories` `temp[512]` -> `temp[4096]`;
- `fun_filesystem_create_directory`, `fun_filesystem_remove_directory` and
  `fun_filesystem_list_directory` `path_string[512]` -> `path_string[4096]`.

Rationale: rendered fixture paths up to the shared 1024-byte capacity and
worst-case 778-byte UTF-8 bound were rejected at 512+ UTF-8 bytes with
`ERROR_CODE_PATH_TOO_LONG` ("Path exceeds buffer"), so a hostable 211-wide /
531-byte UTF-8 non-ASCII temp root failed the suite and the probe failed on
roots whose seam fixture path itself fit. 4096 covers every path within the
shared capacity and matches the repository's generous path buffers. This
change is limited to these internal fixed buffers: no public API/header
change, no new error codes, no extended-length (`\\?\`) support (issue #35
remains a non-goal) and no other directory semantics change. Full test matrix
coverage is deferred to QA; tasks 4.5/4.6 verify the affected suite and the
511/512/523-byte boundary.

## Risks / Trade-offs

- [Windows probe path exceeds the legacy directory limit when `TMP`/`TEMP` is
  long] -> Build the root directly under the temp root (no nested base layer),
  derive the U+3042 repeat from the root path to reach >=128 UTF-8 bytes within
  <=247 root wide content units, require the fixture child to fit the
  `MAX_PATH` wide conversion, and return `TEST_CASE_SKIP` only in precondition
  (b) when no repeat fits.
- [Long probe paths could be misreported as SKIP through an internal string
  limit] -> No `fun_string_template` in path assembly; use
  `fun_string_join`/direct bounded copies and check every copy result. Hostable
  240-char ASCII and 246-UTF-8-byte non-ASCII `TMP`/`TEMP` roots must report
  probe PASS.
- [A long-path regression could be misreported as SKIP] -> Precondition (a)
  proves temp-root writability and the short path primitive pipeline first on
  both platforms; after that, root/fixture creation, render, capacity and
  >=128/non-ASCII assertions for both root and fixture are `TEST_CASE_FAIL`.
  Shrinking the capacity to 512 or 128 fails at step 2 and reports FAIL.
- [Active fixture cleanup leaves directories behind for long UTF-8 fixture
  paths] -> Cleanup avoids `fun_string_template`; Windows cleanup enumerates
  entries relative to cwd inside the fixture directory with
  `FindFirstFileW(L"*")` / `WIN32_FIND_DATAW`, deletes files by relative wide
  name, restores the temp cwd and removes the directory via library removal
  with a `RemoveDirectoryW` fallback (never absolute library listing on long
  fixture dirs); Linux joins with `fun_string_join` and unlinks before
  removing the directory.
- [Library directory buffers reject 512+ UTF-8 fixture paths] -> Widen
  `src/filesystem/directory.c` internal `temp`/`path_string` buffers from 512
  to 4096 (D8) and verify a 211-wide/531-byte UTF-8 non-ASCII root and the
  511/512/523-byte boundary in tasks 4.5/4.6.
- [A regression in path-building during probe preconditions could be reported
  as SKIP] -> Only environment preconditions SKIP; internal path
  build/join/format failures return FAIL, and the probe contract comment
  states the distinction explicitly (REVIEW-R2-03).
- [Probe leaves directories behind on early return] -> One cleanup path
  removes fixture child, long root, remaining control and Linux base in reverse
  order on pass, fail and skip, tolerating already-absent paths.
- [Shrinking the constant to 512 would pass a probe that only checks 128
  bytes] -> Step 2 compares `capacity` with
  `TEST_PLATFORM_FIXTURE_PATH_MIN_CAPACITY` (778), so any shrink below the
  Windows seam worst-case bound fails the suite at runtime.
- [Linux reject-on-too-small could leak a directory] -> The fixed 34-byte
  `/tmp/fundamental-filehandle.XXXXXX` template length is checked against
  capacity before `mkdtemp`; rejection creates nothing and changes no cwd.
- [Non-ASCII filesystem support] -> U+3042 in an NTFS temp directory or Linux
  `/tmp` UTF-8 filesystem is valid; only environment preconditions (root
  unavailable, control directory not creatable, Windows budget infeasible)
  cause `TEST_CASE_SKIP`.

## Migration Plan

- Single-suite plus internal-buffer change: update `test_platform.h`,
  `test.c`, both platform seams and the internal path buffers in
  `src/filesystem/directory.c` together; no data migration and no build-script
  edits.
- Rollback: revert the four test files, `src/filesystem/directory.c` and the
  spec delta; no public API or other suites are affected.
- Archive with `openspec archive widen-filehandle-fixture-path` after review,
  QA and security gates; QA owns the full platform test matrix, policy/format
  gates and vendored smoke test.
