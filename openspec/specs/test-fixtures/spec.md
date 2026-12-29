# test-fixtures Specification

## Purpose

Defines how a test suite provides the files, named pipes and other fixtures its
cases need, so that a suite passes on a clean checkout and on repeated runs
instead of depending on state an earlier run left behind.

## Requirements

### Requirement: Suites create the fixtures they cannot check in

A suite that needs a file it cannot check in SHALL create that file in its own
directory before the first case that uses it, through the suite's test-only
fixture API, so the suite passes on its first run in a tree that contains no
fixture file. Immutable reference data MAY stay checked in; a scratch target that
must exist only at run time - a lock target, a FIFO, a named pipe - is created
through the seam and removed afterwards.

#### Scenario: Lock suite in a tree with no fixture files

- **WHEN** `tests/fileLock` runs in a tree that contains neither
  `test_lock.txt` nor `test_lock_exclusive.txt`
- **THEN** both files SHALL exist before the first lock attempt is made
- **AND** every lock case SHALL pass

#### Scenario: Suite needing four lock targets

- **WHEN** `tests/file_concurrent` runs in a tree that contains none of the four
  `test_concurrent_*.txt` targets it locks
- **THEN** every target SHALL exist before the case that locks it runs
- **AND** the suite SHALL pass on Linux

#### Scenario: Case rejected before the path is opened needs no fixture

- **WHEN** `tests/file_concurrent` runs its null-handle case, which
  `fun_lock_file` rejects before it touches the path
- **THEN** that case SHALL need no fixture file, and the suite SHALL NOT create
  one for it
- **AND** the case SHALL still pass, because the expected result is
  `ERROR_CODE_NULL_POINTER` and not a missing-file error

#### Scenario: Target the repository cannot store

- **WHEN** a case needs a target that cannot be committed as file content, such
  as a FIFO or a named pipe
- **THEN** the case SHALL create it at run time in that run's scratch location
- **AND** the case SHALL NOT require a committed fixture

#### Scenario: Immutable reference data stays checked in

- **WHEN** a suite needs data it never mutates, such as golden output
- **THEN** it MAY read that data from the repository instead of creating it

### Requirement: Fixture creation is idempotent

Creating a fixture SHALL succeed when the fixture already exists and SHALL
leave an existing fixture's content intact, so a suite passes on consecutive
runs and after a run that was interrupted before it finished.

#### Scenario: Second consecutive run

- **WHEN** a suite that creates its own fixtures runs twice with no cleanup
  between the runs
- **THEN** both runs SHALL pass
- **AND** the second run SHALL NOT need the first run's binaries or files to be
  deleted first

#### Scenario: Leftover file from an earlier attempt

- **WHEN** a fixture file already exists but was not created by the current run
- **THEN** the creation step SHALL treat that as success rather than failing the
  case that needs it

#### Scenario: Existing content is preserved

- **WHEN** a fixture that already exists is prepared for a case
- **THEN** its existing content SHALL NOT be truncated or replaced

### Requirement: Fixture setup is portable from shared test code

Creating and removing a fixture SHALL be reachable from shared test code through
one test-only interface. A shared test source SHALL NOT contain platform
`#ifdef`, `windows.h`, `sys/stat.h` or file-descriptor types, and the platform
implementation SHALL be a separate test-only unit that the platform build script
selects.

#### Scenario: Shared lock sources stay portable

- **WHEN** `tests/fileLock/test.c` and `tests/file_concurrent/test.c` are
  inspected
- **THEN** neither SHALL contain a platform `#ifdef`, a `windows.h` or
  `sys/stat.h` include, or a file-descriptor or pthread type

#### Scenario: Each platform build selects its own implementation

- **WHEN** a lock suite is built with its platform build script
- **THEN** the script SHALL compile the fixture unit for that platform
- **AND** the build SHALL succeed without adding library read or write code to
  the suite

#### Scenario: A suite without the unit does not link

- **WHEN** a build script that compiles a suite using the fixture API omits the
  fixture unit
- **THEN** the build SHALL fail with an undefined reference
- **AND** it SHALL NOT fall back to a library implementation

### Requirement: A suite removes the fixtures it created

A suite SHALL remove a run-time fixture once no case needs it, and removal SHALL
succeed when the path is already gone, so a completed run leaves no scratch file
behind.

#### Scenario: Fixtures are gone after a completed run

- **WHEN** a lock suite finishes its last case
- **THEN** the lock targets it created SHALL no longer exist
- **AND** a following `git status` SHALL report no fixture file

#### Scenario: Removing an absent fixture counts as success

- **WHEN** the removal step runs for a fixture that does not exist, including a
  leftover already cleaned by hand
- **THEN** the step SHALL report success rather than failing the suite

#### Scenario: Skipped cleanup is harmless

- **WHEN** a run ends early, before its cleanup, leaving a fixture behind
- **THEN** the next run SHALL still pass
- **AND** it SHALL NOT require the file to be deleted first

### Requirement: A concurrent fixture producer finishes before the read

A case whose fixture has a concurrent producer SHALL submit its read only after
the producer has finished, so the completion is the fixture's buffered bytes
and not an artefact of ordering.

#### Scenario: FIFO short read on Linux

- **WHEN** the unknown-size short-read case runs against a FIFO
- **THEN** the writer SHALL have written and closed before the positioned read
  is submitted
- **AND** the completion SHALL report `ASYNC_COMPLETED` with those 4 bytes

#### Scenario: Named-pipe short read on Windows

- **WHEN** the unknown-size short-read case runs against a named pipe
- **THEN** the read SHALL be submitted only after the 4-byte write reports a
  completed write of 4 bytes
- **AND** the completion SHALL report `ASYNC_COMPLETED` with those 4 bytes

#### Scenario: Repeated runs under load

- **WHEN** the short-read case runs ten consecutive times while the machine is
  under load
- **THEN** every run SHALL pass

#### Scenario: A short completion still fails the case

- **WHEN** the read completes with fewer than the 4 fixture bytes, or with an
  error
- **THEN** the case SHALL fail
- **AND** the expected byte count SHALL NOT be relaxed to make it pass

### Requirement: Run-time fixtures stay out of version control

A fixture a suite creates at run time SHALL be matched by an ignore rule, so a
run leaves the working tree clean and no fixture has to be committed or deleted
by hand.

#### Scenario: Working tree after a run

- **WHEN** a suite runs and a run-time fixture survives, either because cleanup
  was skipped or because a case intentionally keeps it
- **THEN** `git status` SHALL report no untracked and no modified file

#### Scenario: Export contains no run-time fixture

- **WHEN** the repository is exported with `git archive HEAD`
- **THEN** the export SHALL contain no lock-target fixture file
- **AND** the suites SHALL still pass in the extracted tree

### Requirement: The suite passes on a clean checkout, twice

Every suite whose build script produces a test entry point for a platform SHALL
build and pass when the repository is exported with `git archive HEAD` into an
empty temporary directory, on two consecutive runs. A build script that
deliberately produces no entry point is outside this gate.

#### Scenario: Clean Windows export

- **WHEN** the Windows runner runs in a tree extracted from an archive of `HEAD`
- **THEN** `tests/fileLock` and `tests/fileHandle` SHALL pass
- **AND** the summary SHALL report zero failed suites

#### Scenario: Clean Linux export

- **WHEN** the Linux runner runs in a tree extracted from an archive of `HEAD`
- **THEN** `tests/fileLock`, `tests/file_concurrent` and `tests/fileHandle` SHALL
  pass
- **AND** the summary SHALL report zero failed suites

#### Scenario: Second run in the same extracted tree

- **WHEN** the same runner runs a second time in that extracted tree
- **THEN** the summary SHALL again report zero failed suites

#### Scenario: Stub build script is outside the gate

- **WHEN** a suite's build script for that platform deliberately leaves no test
  entry point, as `tests/file_concurrent`'s Windows script does
- **THEN** the clean-export gate SHALL NOT require that suite to run
- **AND** the runner SHALL report it as skipped, and the skip SHALL NOT count as
  a failure

### Requirement: The fileHandle fixture seam accepts long and non-ASCII fixture paths

The `tests/fileHandle` Windows fixture seam SHALL accept a `TMP`/`TEMP` temp
root whose UTF-8 path is at least 128 bytes and contains non-ASCII
characters, copying the full fixture path into the caller's buffer without
truncation or rejection. The shared fixture-path capacity used by both seams
SHALL be at least 778 bytes, the Windows seam worst-case bound: 259 Windows
wide content units at up to 3 UTF-8 bytes each (777 bytes), plus NUL. The
Linux seam uses the fixed `/tmp` fixture root.

#### Scenario: Long ASCII temp root on Windows

- **WHEN** `tests/fileHandle` runs with `TMP`/`TEMP` set to a valid ASCII temp
  root whose UTF-8 path is at least 128 bytes (for example a 240-character
  hostable root)
- **THEN** the fixture directory SHALL be created and reported in full
- **AND** the suite SHALL NOT print `FAIL: fixture directory unavailable`
- **AND** the suite SHALL exit 0

#### Scenario: Long non-ASCII temp root on Windows

- **WHEN** `tests/fileHandle` runs with `TMP`/`TEMP` set to a valid temp root
  whose UTF-8 path is at least 128 bytes and contains non-ASCII characters
  (for example a 246-UTF-8-byte hostable root)
- **THEN** the fixture directory SHALL be created and reported in full
- **AND** the suite SHALL exit 0

#### Scenario: Long non-ASCII temp root beyond the 512-byte library buffer

- **WHEN** `tests/fileHandle` runs with `TMP`/`TEMP` set to a hostable
  211-wide-unit / 531-UTF-8-byte non-ASCII temp root whose fixture path fits
  the shared capacity and Windows legacy directory budget
- **THEN** the fixture directory SHALL be created and reported in full
  without `ERROR_CODE_PATH_TOO_LONG`
- **AND** the suite SHALL exit 0 and remove the fixture directory and files

#### Scenario: Fixture paths across the 512-byte boundary are accepted

- **WHEN** the Windows seam renders fixture paths of 511, 512 or 523 UTF-8
  bytes within its capacity and legacy directory budget
- **THEN** the fixture directory SHALL be created and reported in full
- **AND** cleanup SHALL remove the fixture directory and its files with zero
  leftovers

#### Scenario: Capacity covers the Windows seam worst-case rendered path

- **WHEN** the Windows `tests/fileHandle` seam renders a fixture path of up to
  259 wide content units, at most 3 UTF-8 bytes per unit
- **THEN** the shared fixture-path capacity SHALL be at least 778 bytes
  including the NUL terminator (259 units at most 777 UTF-8 bytes plus NUL)
- **AND** the seam SHALL NOT truncate or reject that rendered path
- **AND** the bound SHALL be verified by constant arithmetic and the probe's
  minimum-capacity check, with no near-259-wide-unit render required

#### Scenario: Linux fixture path under the fixed /tmp root

- **WHEN** `tests/fileHandle` runs on Linux, which uses the fixed `/tmp`
  fixture root
- **THEN** the fixture directory path SHALL be reported without truncation
- **AND** the suite SHALL exit 0

### Requirement: The fileHandle seams reject a fixture path that does not fit

When the rendered fixture path length is at least the caller's `path_out`
capacity, both `tests/fileHandle` platform seams SHALL reject it instead of
truncating: clear `path_out` (when capacity > 0), leave the working directory
unchanged and leave no fixture directory behind. The Linux seam SHALL compare
its fixed `/tmp` template length with capacity before creating any directory.

#### Scenario: Linux rejects before creating a directory

- **WHEN** the Linux fixture seam is called with a capacity at or below the
  length of the fixed `/tmp/fundamental-filehandle.XXXXXX` template
- **THEN** the seam SHALL clear `path_out` and return before `mkdtemp`
- **AND** no fixture directory SHALL be created or left behind
- **AND** the working directory SHALL remain unchanged

#### Scenario: Windows rejects without leaving a fixture directory

- **WHEN** the Windows fixture seam is called with a capacity at or below the
  length of the rendered fixture path
- **THEN** the seam SHALL clear `path_out` and return before creating the
  fixture directory
- **AND** the temporary placeholder file SHALL be removed and no fixture
  directory SHALL be left behind
- **AND** the working directory SHALL remain unchanged

### Requirement: The fileHandle suite probes the long non-ASCII fixture path boundary

The `tests/fileHandle` suite SHALL run a self-contained boundary probe that
clears `path_out` when capacity > 0. Using the seam's shared fixture-child
helper, it creates a long non-ASCII temporary root and fixture child, asserts
both rendered paths are >=128 UTF-8 bytes with non-ASCII, fills `path_out`,
and cleans up without touching cwd or the active fixture directory. It fails
below 778 or on rejection, truncation or mismatch, and skips only on an
environment pre-check failure.

#### Scenario: Probe passes with the shared capacity

- **WHEN** `tests/fileHandle` runs with the shared fixture-path capacity and
  the environment can host the probe path
- **THEN** the probe SHALL create a long non-ASCII root and fixture directory,
  assert both rendered paths are >=128 UTF-8 bytes with non-ASCII characters,
  verify the rendered fixture path round-trips into `path_out`, and report
  `TEST_CASE_PASS`

#### Scenario: Probe exercises the seam's fixture-child helper

- **WHEN** the boundary probe creates its fixture child under the long
  non-ASCII root
- **THEN** it SHALL use the same per-seam fixture-child creation, capacity
  check, round-trip and copy helper as `test_platform_fixture_dir`
- **AND** the probe's fixture-child path SHALL be subject to the same reject
  contract as the suite seam

#### Scenario: Hostable long TMP/TEMP roots pass the probe

- **WHEN** `tests/fileHandle` runs with a hostable 240-character ASCII or
  246-UTF-8-byte non-ASCII `TMP`/`TEMP` root whose rendered fixture path fits
  the shared capacity and Windows legacy directory budget
- **THEN** the probe SHALL report `TEST_CASE_PASS`, not `TEST_CASE_SKIP`
- **AND** both the temporary root and fixture child rendered paths SHALL be at
  least 128 UTF-8 bytes and contain non-ASCII characters
- **AND** the suite SHALL exit 0 with zero leftover probe directories or files

#### Scenario: Capacity below the worst-case minimum fails the probe, not skips

- **WHEN** the shared fixture-path capacity is reduced below 778 bytes, for
  example to 512 or to 128
- **THEN** the probe SHALL report `TEST_CASE_FAIL` at the capacity-minimum
  check before creating any control directory, not `TEST_CASE_SKIP`
- **AND** the suite SHALL exit non-zero

#### Scenario: Long non-ASCII path rejection or mismatch fails the probe

- **WHEN** capacity is at least 778 bytes and the short-ASCII control
  pre-check succeeds, but creating, parsing or round-tripping the long
  non-ASCII root or fixture directory fails, differs from its rendering, or
  either the root or fixture rendered path is shorter than 128 UTF-8 bytes or
  lacks non-ASCII bytes
- **THEN** the probe SHALL clean up and report `TEST_CASE_FAIL`
- **AND** the suite SHALL exit non-zero

#### Scenario: Environment cannot host a long non-ASCII path

- **WHEN** the temp root cannot be obtained or the short-ASCII control path
  (on Windows a control directory created directly under the temp root; on
  Linux a short control child under the `mkdtemp` base) cannot be
  created/round-tripped/removed, or on Windows no U+3042 repeat count fits the
  legacy directory budget (`MAX_PATH - 12` = 248 wide units total, root content
  at most 247 content units, fixture child within the `MAX_PATH` wide
  conversion) while bringing the rendered root path to at least 128 UTF-8
  bytes with non-ASCII characters
- **THEN** the probe SHALL clean up and report `TEST_CASE_SKIP`
- **AND** the skip SHALL NOT fail the suite

#### Scenario: Internal path build or join failure fails the probe, not skips

- **WHEN** an internal path build, join or numeric formatting step fails
  while constructing the probe's long root or fixture path (for example a
  buffer-too-small or conversion error), even during precondition setup
- **THEN** the probe SHALL clean up and report `TEST_CASE_FAIL`, not
  `TEST_CASE_SKIP`
- **AND** only environment precondition failures SHALL report
  `TEST_CASE_SKIP`

#### Scenario: Probe leaves the active fixture state untouched and cleans up

- **WHEN** the probe finishes, whether it passed, failed or skipped
- **THEN** it SHALL leave the process working directory and the active
  fixture directory unchanged
- **AND** it SHALL remove every temporary directory, control, long root and
  fixture it created, leaving no leftover directories or files

### Requirement: The fileHandle suite removes fixtures on long UTF-8 fixture paths

The `tests/fileHandle` suite SHALL remove its active fixture directory and
every fixture file it created even when `<fixture_dir>\<name>` exceeds the
Windows legacy `MAX_PATH` limit, the fixture directory is 258 wide content
units, or an internal string-template parameter limit applies. Windows cleanup
SHALL enumerate entries relative to cwd inside the fixture directory. After a
completed run the fixture directory and files SHALL be gone, with no leftover
fixture entry.

#### Scenario: Long non-ASCII temp root leaves no leftovers

- **WHEN** `tests/fileHandle` runs with a hostable 246-UTF-8-byte non-ASCII
  `TMP`/`TEMP` root (or a 240-character ASCII root, or a 211-wide-unit /
  531-UTF-8-byte non-ASCII root) and exits 0
- **THEN** the active fixture directory and every fixture file it created
  SHALL be removed
- **AND** the temp root SHALL contain zero leftover fixture directories or
  files

#### Scenario: Windows cleanup deletes files beyond legacy MAX_PATH

- **WHEN** the active Windows fixture directory path plus a fixture file name
  exceeds `MAX_PATH` wide units
- **THEN** cleanup SHALL enumerate entries relative to cwd inside the fixture
  directory, delete every fixture file by relative wide name, restore the
  temp cwd and remove the fixture directory (using a `RemoveDirectoryW`
  fallback if library removal hits a wide-length guard)
- **AND** cleanup SHALL NOT call absolute `fun_filesystem_list_directory` on
  the long fixture directory
- **AND** cleanup SHALL NOT fail or leave the fixture directory behind

#### Scenario: Maximum hostable 247-character ASCII temp root leaves no leftovers

- **WHEN** `tests/fileHandle` runs with `TMP`/`TEMP` set to a 247-character
  hostable ASCII root so the active fixture directory is 258 wide content
  units and contains fixture files, and the suite exits 0
- **THEN** cleanup SHALL delete every fixture file and remove the 258-wide-unit
  fixture directory
- **AND** the temp root SHALL contain zero leftover fixture directories or
  files

#### Scenario: Cleanup uses non-template path joins

- **WHEN** cleanup assembles fixture file paths from a long fixture
  directory
- **THEN** it SHALL use path joins or bounded copies that are not limited by
  `fun_string_template`'s 256-byte parameter buffer
- **AND** every copy result SHALL be checked rather than ignored

### Requirement: The config INI-write `plat_make_tmpdir` helper reports setup failure

The `plat_make_tmpdir` helpers in the `tests/config` platform INI-write units
(Windows and Linux) SHALL return explicit success/failure, clear the caller's
output on failure when capacity > 0, and check every temp-root retrieval,
numeric-format, join, stale-removal and directory-creation result. On failure
they SHALL create no new directory; stale-removal failure SHALL report failure
without replacement and may leave the pre-existing directory.
`ini_write_fixture_*` helpers are out of scope.

#### Scenario: Long Windows temp root fails cleanly

- **WHEN** the config suite runs with `TEMP`/`TMP` set to a 240-character
  directory and the Windows `plat_make_tmpdir` helper renders a fixture
  directory into a 256-byte buffer
- **THEN** the helper SHALL return failure and clear the output buffer
- **AND** no new fixture directory SHALL be created for that call

#### Scenario: Oversized fixture name fails before creating a directory

- **WHEN** either platform `plat_make_tmpdir` helper is called with a fixture
  name whose rendered path exceeds the caller's buffer or an intermediate join
  buffer
- **THEN** the helper SHALL return failure and clear the output buffer
- **AND** it SHALL create no new directory

#### Scenario: Temp-root retrieval failure and invalid inputs fail cleanly

- **WHEN** either platform helper cannot retrieve the temp root, receives a
  NULL or empty temp root/name, or is called with NULL or zero-capacity output
- **THEN** it SHALL return failure
- **AND** it SHALL clear the output buffer when capacity > 0 if an output
  buffer exists
- **AND** it SHALL create no new directory

#### Scenario: Stale-removal failure reports failure without a replacement

- **WHEN** `fun_test_ini_write_remove_tree` fails on a pre-existing stale
  fixture directory for either platform `plat_make_tmpdir` helper
- **THEN** the helper SHALL return failure and clear the output buffer
- **AND** it SHALL NOT call directory creation to make a replacement
- **AND** the pre-existing stale directory may remain

#### Scenario: Successful setup reports the created directory

- **WHEN** the temp root and fixture name fit their buffers, stale removal
  succeeds and directory creation succeeds
- **THEN** the helper SHALL return success with the full directory path
- **AND** that directory SHALL exist

### Requirement: Config INI-write target builder rejects invalid dirs, leaves and targets

The `tests/config` platform INI-write target builder SHALL require a non-NULL,
non-empty leaf that starts with the platform separator and names one final
component (no `.`/`..`, no extra separators). It SHALL reject missing or
zero-capacity output, empty/root-only/unsafe directories and leaves, and joined
targets with no named parent component or no leaf. On failure it SHALL clear
output when capacity > 0 and make no filesystem access.

#### Scenario: Builder rejects missing output and invalid leaves

- **WHEN** the builder is given missing or zero-capacity output, or a leaf that
  is NULL, empty, lacks a leading separator (bare `app.ini`), is `.` or `..`,
  or contains extra separators such as `\a\b`
- **THEN** it SHALL reject the call and clear output when capacity > 0 and an
  output buffer exists
- **AND** it SHALL make no filesystem access

#### Scenario: Builder rejects empty, root-only and unsafe dirs or joined targets

- **WHEN** the builder is given dir `""`, `\`, `/`, `C:\`, `C:`, `C:temp` or
  `C:\temp\..` (Windows) or `.`, `..` or `/tmp/..` (Linux) with a valid
  platform leaf (`\app.ini` or `/app.ini`), or dir `C:\` with leaf `\app.ini`
- **THEN** it SHALL reject the call and clear output when capacity > 0
- **AND** it SHALL make no filesystem access

#### Scenario: Builder accepts valid nested and relative-directory targets

- **WHEN** the builder is given a non-empty nested directory under the temp
  root or a named relative directory with a separator (`scratch\run` on Windows,
  `scratch/run` on Linux) and a valid leaf (`\app.ini` or `/app.ini`)
- **THEN** it SHALL return success with a non-empty safe target
- **AND** it SHALL make no filesystem access

### Requirement: Config INI-write target guard rejects root-only and platform-unsafe targets

The `tests/config` platform INI-write target guard SHALL reject empty paths,
root-only parents and `.`/`..` segments, with no output buffer and no filesystem
access. On Windows it SHALL also reject bare relative names, drive-relative
paths, `\\?\`/`\\.\` prefixes and UNC share-root parents. On Linux it SHALL
also reject bare relative names and ambiguous leading `//` roots. Named nested
or relative paths with a separator and named parent component are safe.

#### Scenario: Windows guard rejects unsafe forms

- **WHEN** the Windows target guard is given `""`, bare `app.ini`, `\app.ini`,
  `/app.ini`, `C:\app.ini`, `C:app.ini`, `C:temp\app.ini`,
  `C:\temp\..\app.ini`, `\\?\C:\app.ini`, `\\.\C:\app.ini` or
  `\\server\share\app.ini`
- **THEN** the guard SHALL reject the target
- **AND** it SHALL perform no filesystem access

#### Scenario: Linux guard rejects unsafe forms

- **WHEN** the Linux target guard is given `""`, bare `app.ini`, `/`,
  `/app.ini`, `/tmp/../app.ini` or `//tmp/app.ini`
- **THEN** the guard SHALL reject the target
- **AND** it SHALL perform no filesystem access

#### Scenario: Guard accepts valid nested and named-relative targets

- **WHEN** the Windows guard is given `C:\temp\funi_ini_probe\app.ini`,
  `scratch\run\app.ini` or `\\server\share\sub\app.ini`, or the Linux guard is
  given `/tmp/funi_ini_probe/app.ini` or `scratch/run/app.ini`
- **THEN** the guard SHALL accept the target

### Requirement: Config INI-write setup or target failure reports failure, never skip

When a `tests/config` platform INI-write case's temp-directory helper, target
builder or target guard fails, the case SHALL report its affected result as
failed and SHALL NOT be skipped. It SHALL NOT read, write, configure, create or
remove the target or otherwise operate on an empty or root-only path. A
capability or privilege skip (symlink, DACL, FIFO) SHALL be allowed only after
setup succeeded and SHALL NOT turn setup failure into a skip.

#### Scenario: Failed fixture setup performs no operation

- **WHEN** the temp-directory helper, target builder or target guard fails
  because of a long temp root, an oversized name or a rejected target
- **THEN** the affected case SHALL report its result as a counted failure, not
  a skip
- **AND** it SHALL make no read, write, config, create or remove call on the
  target
- **AND** the filesystem root (`/` on Linux, drive root on Windows) SHALL
  remain untouched
- **AND** a long-TEMP suite run SHALL exit non-zero

#### Scenario: Capability skip only after successful setup

- **WHEN** temp-directory and target setup succeed but a privileged or
  capability-dependent fixture (symlink, DACL or FIFO) is unavailable
- **THEN** the case MAY report a counted skip instead of a failure
- **AND** no operation SHALL be performed on an empty or unsafe target

### Requirement: Config INI-write cases check secondary path and numeric-format setup

Every `tests/config` platform INI-write case SHALL check each secondary path
or numeric-format setup result before using it, including candidate paths,
victims, stale-temp names, directory prefixes, report names and direct
`fun_string_from_int` calls. When any such setup fails, the case SHALL report
failure without operating on a path derived from the failed setup and never on
an empty or root-only path.

#### Scenario: Secondary join failure is reported safely

- **WHEN** a secondary `plat_join2`/`plat_join3`, candidate or victim path
  builder, saved-file path, directory-prefix join or report-name join fails
- **THEN** the case SHALL report failure
- **AND** it SHALL NOT read, write, configure, create or remove a path derived
  from that failed setup

#### Scenario: Direct numeric format failure is reported safely

- **WHEN** a direct `fun_string_from_int` call, such as the Windows or Linux
  stale-temp PID formatting or expected-name formula formatting, fails
- **THEN** the case SHALL report failure
- **AND** it SHALL NOT use the partial path or perform an operation on an empty
  or root-only path

### Requirement: Config INI-write cleanup never removes paths from failed setup

Direct cleanup in `tests/config` platform INI-write cases and helpers,
including `test_seam_delete_file_utf8`/`unlink` of candidate, victim, stale,
saved and temp paths and `fun_test_ini_write_remove_tree`, SHALL run only when
the corresponding path setup succeeded and the path is non-empty and safe.
Stack path buffers SHALL be initialized or cleared so failed setup never passes
an uninitialized path to a removal call.

#### Scenario: Direct delete or unlink is gated on its path setup

- **WHEN** a candidate, victim, stale, saved or temp path join or setup fails
- **THEN** the case or helper SHALL NOT call `test_seam_delete_file_utf8` or
  `unlink` on that path
- **AND** the stack buffer SHALL be zero-initialized or cleared so no
  uninitialized path is passed

#### Scenario: Created fixture directory cleanup is gated safely

- **WHEN** a temp-directory helper fails without creating a directory, or a
  target/setup step fails after a directory was created
- **THEN** `fun_test_ini_write_remove_tree` SHALL be called only for a
  directory that was actually created and is safe
- **AND** a created directory SHALL still be removed when a later target or
  secondary setup step fails

### Requirement: Config INI-write write, read and forge helpers refuse unsafe targets

The `tests/config` platform INI-write wrappers `plat_write_text`,
`plat_read_text` and `plat_forge_config` SHALL refuse an empty, root-only or
otherwise unsafe target before opening, creating, truncating, reading or
mutating it. On refusal they SHALL return failure, `plat_forge_config` SHALL
leave the caller's `Config` zeroed, and no filesystem access SHALL occur for the
rejected target.

#### Scenario: Forge refusal executes in the probe

- **WHEN** the probe calls `plat_forge_config` with an unsafe target such as
  `\app.ini`
- **THEN** `plat_forge_config` SHALL return failure
- **AND** the caller's `Config` SHALL remain zeroed
- **AND** no filesystem call SHALL be attempted for that target

#### Scenario: Write and read wrappers guard before file access

- **WHEN** `plat_write_text` and `plat_read_text` are inspected in source
- **THEN** the unsafe-target guard SHALL precede any file open, read, write or
  truncate call
- **AND** the wrappers SHALL return failure before filesystem access for an
  unsafe target

### Requirement: The config INI-write suite probes unsafe-path failure handling

The `tests/config` INI-write platform suite SHALL run a self-contained probe
that does not mutate the environment, change the working directory or write
files. On Windows it exercises a synthetic 240-character temp root; on both
platforms it exercises overlong fixture names through the pure builder and
real helper, asserts failure with cleared output, asserts target builder/guard
reject unsafe targets, asserts `plat_forge_config` refuses an unsafe target,
and accepts a valid nested target.

#### Scenario: Probe passes without writing files or mutating the environment

- **WHEN** the config suite runs with the default temp root
- **THEN** the probe SHALL report a counted pass
- **AND** on Windows the synthetic 240-character root SHALL fail through the
  pure builder with cleared output, and on both platforms the overlong fixture
  names SHALL fail with cleared output through the pure builder and the real
  helper
- **AND** unsafe targets SHALL be rejected by the builder, guard and forge
  wrapper while a valid nested target is accepted
- **AND** the probe SHALL NOT mutate `TEMP`/`TMP`, change the working directory
  or write files; the real-helper long-name calls SHALL return before stale
  removal or directory creation (verified by helper contract and source
  inspection)

#### Scenario: Probe fails when builder, helper or guard regresses

- **WHEN** the Windows builder accepts the synthetic long root, either platform
  helper or pure builder accepts an overlong name into an insufficient buffer
  or reports success on failure, the guard or builder accepts an unsafe target,
  the forge wrapper accepts an unsafe target, or a valid target is rejected
- **THEN** the probe SHALL report a counted failure
- **AND** the suite SHALL exit non-zero
