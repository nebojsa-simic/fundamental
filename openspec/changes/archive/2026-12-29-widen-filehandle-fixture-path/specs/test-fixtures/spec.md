# Spec Delta: test-fixtures

## ADDED Requirements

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
