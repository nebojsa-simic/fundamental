# Spec Delta: test-fixtures

## ADDED Requirements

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
