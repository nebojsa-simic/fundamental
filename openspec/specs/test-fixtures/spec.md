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
