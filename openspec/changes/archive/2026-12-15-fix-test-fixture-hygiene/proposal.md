# Proposal

## Why

A clean checkout cannot pass the full suite. Exported with `git archive HEAD`
(58aee64) into an empty directory, `tests/fileLock` fails with "Basic lock test
failed" on Windows and Linux, `tests/file_concurrent` fails on Linux, and
`tests/fileHandle`'s `unknown_size_read_short_completion` fails intermittently
(under load and in suite runs; it also fails at that base commit).

The lock failures are not a lock bug. Both suites lock files by a bare relative
path (`test_lock.txt`, `test_lock_exclusive.txt`, `test_concurrent_*.txt`),
Windows opens them with `CreateFileW(..., OPEN_EXISTING, ...)`
(`arch/file/windows-amd64/fileLock.c:29-34`) and the Linux path opens the
existing target, but nothing in the repository creates those files: `.gitignore`
line 4 (`tests/*/test_*`) matches them and lines 5-6 re-include only `.c`/`.h`.
They therefore exist only in a working tree where the suite has already run, so
the suite passes on leftover state and the last green full-suite run proved
nothing. The `fileHandle` failure is a test-side race: on Linux the writer
thread is created, the FIFO is opened and the ring read is submitted before the
writer is guaranteed to have written (`tests/fileHandle/platform_linux-amd64.c:167-199`),
and the writer is joined only after the read, so the completion is not the
buffered 4 bytes.

## What Changes

- `tests/fileLock/test.c`: create `test_lock.txt` and `test_lock_exclusive.txt`
  in the suite directory before the first lock case and remove them after the
  last unlock, through a test-only fixture seam (see the next bullet).
- New test-only scaffolding, the same shape as the existing
  `tests/network_peer.h` + `tests/test_peer_<platform>.c`: `tests/file_fixture.h`
  declares `test_fixture_create` (create if absent, never truncate) and
  `test_fixture_remove` (best effort, true when the path is gone);
  `tests/file_fixture_windows-amd64.c` and
  `tests/file_fixture_linux-amd64.c` implement them with the platform's create
  and delete calls. The units live under `tests/`, are not vendored, and keep
  library read/write code out of a lock suite.
- `tests/file_concurrent/test.c`: the same for its four
  `test_concurrent_*.txt` targets;
  `tests/file_concurrent/build-linux-amd64.sh` gains
  `../../tests/file_fixture_linux-amd64.c`. The two `tests/fileLock` build
  scripts gain their platform's unit as well. No library source is added to any
  suite.
- `tests/fileHandle/platform_linux-amd64.c`: join the FIFO writer after the
  reading handle is open and before `fun_file_read_at` is submitted, so the
  4 bytes are buffered when the read is submitted.
- `tests/fileHandle/platform_windows-amd64.c`: the case already submits the read
  only after a completed 4-byte `WriteFile`; the change records that ordering as
  the case's stated precondition instead of leaving it incidental. The
  assertion (`ASYNC_COMPLETED`, `got == 4`) is not relaxed on either platform.
- Specs: a new `test-fixtures` capability owns fixture lifecycle (create what
  cannot be checked in, idempotency, portability, deterministic concurrent
  fixtures, git cleanliness, clean-checkout gate), and `test-suite-runner` gains
  the working-directory invariant those fixtures rely on.
- No library behaviour change, no API change, no `.gitignore` change: the
  fixtures stay matched by `tests/*/test_*`, so a leftover from an interrupted
  run is invisible to `git status` and the next run's idempotent creation
  accepts it.

## Capabilities

### New Capabilities

- `test-fixtures`: how a test suite provides the files and named pipes its cases
  need - created at run time through a test-only fixture seam when they cannot be
  checked in, idempotent, removed when no case needs them, portable in shared
  sources, deterministic when a producer is concurrent, ignored by git, and
  sufficient for a suite to pass on a clean export. Its behaviour is not runner
  behaviour: a suite must satisfy it when executed directly, not only through
  `run-tests-*.bat`/`.sh`, so it does not belong in `test-suite-runner`, whose
  purpose is discovery, execution, reporting and exit status.

### Modified Capabilities

- `test-suite-runner`: one requirement is added (no existing requirement
  changes) - the runner invokes a suite's build script and test entry point with
  the suite directory as the working directory. That invariant already holds in
  both runners and is exactly what cwd-relative fixture creation depends on, but
  it is currently unspecified.

## Impact

- `tests/file_fixture.h`, `tests/file_fixture_windows-amd64.c`,
  `tests/file_fixture_linux-amd64.c` (new test-only scaffolding),
  `tests/fileLock/test.c`, `tests/fileLock/build-windows-amd64.bat`,
  `tests/fileLock/build-linux-amd64.sh`, `tests/file_concurrent/test.c`,
  `tests/file_concurrent/build-linux-amd64.sh`,
  `tests/fileHandle/platform_linux-amd64.c`,
  `tests/fileHandle/platform_windows-amd64.c`.
- `tests/fileLock/test.c` and `tests/file_concurrent/test.c` stay free of
  platform `#ifdef`, `windows.h`, `sys/stat.h` and file-descriptor types: the
  seam is the only platform boundary and each build script selects one
  implementation unit under `tests/`.
- `tests/file_concurrent` keeps the small link list it has today (`fileLock.c`,
  memory, string operations, async, console): the fixture unit is the only
  addition, so the suite does not start linking the library's file-handle or
  read/write code to obtain a scratch file. `tests/fileLock` is not thin - its
  unchanged build scripts already list `fileHandle.c` and the read units
  (`build-linux-amd64.sh:11-14`, `build-windows-amd64.bat:6,8`) for reasons
  unrelated to fixtures - so it gains only the fixture unit and adopts the same
  seam so both suites follow one pattern.
- Fixtures become run-time artifacts in the suite directory, created before the
  cases that lock them, removed after, and matched by the existing `.gitignore`
  rule, so no fixture file is committed.
- Acceptance: `git archive HEAD` into an empty directory passes
  `tests/fileLock` (Windows and Linux), `tests/file_concurrent` (Linux) and
  `tests/fileHandle` on two consecutive runs; both full runners report
  `failed=0`; the short-read case passes ten consecutive runs under load; the
  format gate stays clean.
- Out of scope: `demos/meta-probe`'s crash, `fundamental-cli`'s Linux build, any
  library API or lock/read behaviour change.