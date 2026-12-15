# Design

## Context

See `proposal.md` - Why for the measured failure and its cause. The facts this
design has to work with:

- `.gitignore` matches `tests/*/test_*` and re-includes only `test_*.c` and
  `test_*.h`, so `tests/fileLock/test_lock.txt`,
  `tests/fileLock/test_lock_exclusive.txt` and the four
  `tests/file_concurrent/test_concurrent_*.txt` targets cannot be committed as
  they stand, and nothing creates them.
- `arch/file/windows-amd64/fileLock.c:29-34` opens the target with
  `CreateFileW(..., OPEN_EXISTING, ...)`; the Linux lock path opens the existing
  target. A missing file is therefore an error, not something the lock creates.
- `tests/file_concurrent` is deliberately thin: its Linux build script links
  `fileLock.c`, `memory.c`, `stringOperations.c`, `async.c` and the console units,
  and no file-handle or file read/write code.
- `tests/fileLock` is not thin. Its unchanged build scripts already list
  `fileHandle.c`, `fileRead.c`, `fileReadMmap.c` and `fileReadRing.c`
  (`build-linux-amd64.sh:11-14`, `build-windows-amd64.bat:6,8`) for reasons
  unrelated to fixtures, so the coupling argument below is about
  `file_concurrent` - the suite that actually needs a creation path. `fileLock`
  adopts the same seam for one pattern in the tree, not because it lacks the
  units.
- `fun_file_open` lives in `arch/file/<platform>/fileHandle.c`, the unit that
  owns the handle lifecycle, the terminal-poll helper and the Windows ring
  registries, so creating a fixture through the library would make
  `file_concurrent` depend on the library's file-I/O machinery.
- The repository already has the pattern that avoids such coupling:
  `tests/network_peer.h` declares a test-only interface and
  `tests/test_peer_linux-amd64.c` / `tests/test_peer_windows-amd64.c` implement
  it, one unit per platform, selected by the build scripts that need it
  (`tests/http`, `tests/network`). Those units live directly under `tests/`, are
  not vendored into the library, and the shared test sources contain no platform
  guard, socket type or thread call.
- Both runners invoke a suite with the suite directory as the working directory
  (`run-tests-windows-amd64.bat` `pushd "%%d"`,
  `run-tests-linux-amd64.sh` `( cd "$test_dir" && ... )`), and the suites use
  bare relative paths today.
- `tests/fileHandle` already has a portable seam: `test_platform.h` declares
  `test_platform_unknown_size_read`, and each platform file implements it. The
  Linux FIFO writer is a thread created before the reader opens the FIFO; the
  writer is joined only after the read (`platform_linux-amd64.c:167-199`). The
  Windows case writes 4 bytes to the pipe before submitting the read
  (`platform_windows-amd64.c:176-207`).

## Goals / Non-Goals

**Goals:**

- A suite passes on its first run in a tree with no fixture files, and on every
  later run in the same tree.
- Fixture setup is portable from the shared test source: no platform `#ifdef`,
  no `windows.h`, no `sys/stat.h`, no file-descriptor type in
  `tests/fileLock/test.c` or `tests/file_concurrent/test.c`; the platform code
  lives in a test-only unit the build scripts select.
- A run-time fixture is removed once no case needs it, so a normal run leaves
  nothing behind.
- The unknown-size short-read case is deterministic by ordering its producer,
  not by relaxing the assertion.
- Every acceptance criterion in the proposal is measurable from an archive of
  `HEAD` plus both runners.

**Non-Goals:**

- Teaching `fun_lock_file` to create a missing target, or any other library or
  API change. The failure is test scaffolding, and a lock that creates files
  would change documented lock semantics.
- Committing fixture files or editing `.gitignore`; the existing ignore rule
  already covers run-time fixtures.
- Changing the runners' discovery, build or reporting behaviour. Only the
  working-directory invariant they already implement is written down in
  `test-suite-runner`.
- `demos/meta-probe`, `fundamental-cli`, the `fileHandle` suite's other cases.

## Decisions

### D1: The suite creates its own fixtures, instead of committing them

Alternatives considered:

- **Commit the fixture files and re-include them in `.gitignore`.** Rejected:
  a named pipe cannot be committed as file content, an empty lock target is
  scratch space rather than data, and a committed file would keep the suite
  green even if the code stopped creating what it needs - which is exactly the
  state that hid this bug.
- **Have the lock implementation create a missing target.** Rejected: library
  behaviour change, out of scope, and it would silently turn a typo'd path into
  a new file.

Chosen: `tests/fileLock/test.c` and `tests/file_concurrent/test.c` create their
targets before the first case that locks one, through a test-only fixture seam
(D2-D4), and remove them after the last unlock. This keeps the clean-archive
scenario honest: the fixtures cannot exist there, so a green run proves creation
happened.

### D2: The fixture seam is test-only, not the library file API

The obvious portable creation path is `fun_file_open` with `FUN_FILE_WRITE`
(Windows `OPEN_ALWAYS`, Linux `O_CREAT` without `O_EXCL`, so both
create-if-absent). It is the wrong tool here:

- `fun_file_open` lives in `arch/file/<platform>/fileHandle.c`, the unit that
  owns the handle lifecycle, the terminal-poll helper and the Windows ring
  registries. `tests/file_concurrent` links none of that today, so the handle
  unit - and whatever it reaches - would be a new dependency bought for a
  zero-byte scratch file: the suite would link and initialise rings, registries
  and strategy fields its lock cases never touch, and every dependency that unit
  gains later would land in the suite.
- `tests/fileLock` already lists `fileHandle.c` and the read units in its
  unchanged scripts, so for it the choice is not about new link dependencies. It
  uses the same seam so both lock suites create fixtures through one pattern
  instead of two, and so neither suite depends on the library's write path for a
  file it never writes.
- Creating a zero-byte fixture is not file-I/O behaviour worth testing in either
  suite. A suite that pins library internals only to make a scratch file is
  coupled to code it never exercises, so a refactor of the file module would
  break a lock test.

Chosen instead: a two-function, test-only seam (`tests/file_fixture.h` plus one
implementation unit per platform), the same shape the repository already uses
for the loopback peer. `tests/file_concurrent` then links exactly one extra unit
and `tests/fileLock` adds one path to a link line it already has; in both suites
the new unit calls two platform primitives and nothing from the library.

Alternatives rejected: `fun_write_file_*` (writes content and links the write
units plus the mmap/ring strategies); a bare `fopen`/`touch` in the shared source
(platform-specific, and forbidden by `test-stdlib-cleanup`); committing the
fixture files (D1).

### D3: Header plus one unit per platform, following the existing precedent

- `tests/file_fixture.h` - guard, `<stdbool.h>`, and two declarations:
  `bool test_fixture_create(const char *path);` (create the file when it is
  absent, never truncate an existing one) and
  `bool test_fixture_remove(const char *path);` (best-effort delete; true when
  the path is gone, including when it was already gone). The header documents
  that the implementation is a per-platform unit selected by the test build
  scripts, that it is not part of the vendored library, and that shared test code
  calls only these two functions.
- `tests/file_fixture_windows-amd64.c` - `CreateFileA(path,
  GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
  OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL)` then `CloseHandle`; removal with
  `DeleteFileA`, true when it succeeds or the error is `ERROR_FILE_NOT_FOUND`.
- `tests/file_fixture_linux-amd64.c` - `open(path, O_RDWR | O_CREAT, 0600)` then
  `close`; removal with `unlink`, true when it succeeds or `errno` is `ENOENT`.

Rationale for the shape: it mirrors `tests/network_peer.h` +
`tests/test_peer_<platform>.c`, so a reader of the test tree meets one pattern,
not two. The units live directly under `tests/`, like the peer units, so nothing
is added to `arch/`, `src/` or `include/` and nothing reaches
`fundamental-cli`. A shared source includes the header as
`"../file_fixture.h"`, which resolves relative to the including file, so the
existing suite build scripts need no extra `-I`.

`OPEN_ALWAYS` on Windows and `O_CREAT` without `O_EXCL` on Linux give
create-if-absent and open-if-present without an existence probe and without a
race; neither truncates, so an existing fixture's content survives (D5 relies on
that). Removal returning true for an already-absent path keeps the step
idempotent, so a second run never fails on cleanup and a crashed run's leftover
is still covered.

### D4: The build scripts select the matching unit

Three scripts gain exactly one source path each, the platform's fixture unit:

- `tests/fileLock/build-windows-amd64.bat` -> `tests/file_fixture_windows-amd64.c`
- `tests/fileLock/build-linux-amd64.sh` -> `tests/file_fixture_linux-amd64.c`
- `tests/file_concurrent/build-linux-amd64.sh` -> `tests/file_fixture_linux-amd64.c`

`tests/file_concurrent` has no Windows script (its `.bat` is the stub that makes
the runner report the suite as skipped), so no Windows unit is added there and
the shared source still needs no `#ifdef`. No library source is added to any
suite: the lock builds keep the unit list they have today plus the fixture unit.

Both failure modes are loud rather than silent: a script that forgets the unit
fails to link with an undefined reference, and a script that names the other
platform's unit fails to compile on this one. No script gains an `-I` for
`tests/`, because the shared sources include the header by relative path.

### D5: Lock fixtures are prepared once, before the cases, and removed after them

`main()` creates every target the suite will lock before the first case and
removes them after the last unlock. Cases keep their current bare relative
names. Rationale: creation is not the behaviour under test, so it must not sit
inside a case where a failure would be reported as a lock failure; the "already
locked" cases need the target to exist before their first lock attempt (Windows
will not create it); and removal keeps a normal run from leaving scratch files
behind.

Both mains have a single cleanup tail after the case chain, so removal runs on
every normal exit: a successful run, a case failure that sets the exit code, and
a creation failure, where `create_lock_targets()` first removes the targets it
already made and then takes the same tail. Only a crash or a kill skips
removal; the `.gitignore` rule then keeps that leftover invisible to
`git status`, and idempotent creation means the next run passes anyway.

### D6: Linux FIFO ordering - open the reader, then join the writer, then read

Sequence in `test_platform_unknown_size_read`: create the FIFO, start the writer
thread (it blocks in `open(O_WRONLY)` until a reader exists), open the reading
handle, join the writer, then submit `fun_file_read_at`.

- Joining before opening the reader would deadlock: the writer's blocking
  `open(O_WRONLY)` cannot return without a reader.
- Joining after the read is the bug: the read may be submitted against an empty
  pipe, and the ring read then reports a completion that is not the 4 buffered
  bytes.
- After the join, the writer has written 4 bytes and closed its end. The pipe
  holds those bytes and then reports EOF, so a 16-byte positioned read on an
  unknown-size target must complete with `got == 4`: the case keeps testing what
  it was written to test, and the completion can no longer be attributed to a
  writer that has not run yet.

The open can fail, and there the order above has a branch of its own: with no
reader ever created the writer is still blocked in `open(O_WRONLY)`, so joining
it would hang the suite. The case therefore detaches the writer, unlinks the
FIFO and returns `TEST_CASE_FAIL`, so a broken open is reported as a failure
instead of as a stuck run. That is safe because the FIFO is gone and no reader
can ever appear, so the detached thread never wakes to write; if it did, it
would write into the `writer_job` of a frame that has returned, which is why that
job is static storage rather than a stack local. One static is enough because the
suite runs its cases sequentially and separate runs are separate processes.

Alternatives rejected: a condition variable or flag handshake between the
threads (more machinery than a join for the same guarantee), and writing from
the main thread (removes the concurrent-producer shape the case exists for).

### D7: Windows needs no reordering, only an explicit invariant

`PIPE_TYPE_BYTE | PIPE_WAIT` with a 64-byte buffer means `WriteFile` returns only
after the 4 bytes are in the pipe, and the case already submits the read only
after `written == 4`, so the ordering already holds there. The change records
that dependency in the case (comment plus the existing completed-write gate) so
a later edit cannot reorder the read ahead of the write, and adds nothing
functional.

Alternatives rejected: `PeekNamedPipe` as a precondition check (on the server
handle it reports data written *by* the client, not the bytes the server wrote),
and a retry loop around a zero or short completion (that is precisely the
assertion loosening this change forbids).

### D8: Verification is measured, not inferred

- Clean-tree gate: `git archive HEAD` into an empty temp directory, then build
  and run the three suites there, twice, on Windows and on Linux.
- Full runners on the changed tree must report `failed=0`.
- The short-read case runs ten consecutive times with the machine loaded.
- `check-format` (clang-format 22.1.8) and `check-build-scripts` must stay clean;
  a grep for `#ifdef`, `windows.h`, `sys/stat.h` and pthread in the two shared
  lock sources must stay empty.
- No suite gains a library source: a diff of the three build scripts adds exactly
  one path each, and it points under `tests/`.

## Risks / Trade-offs

- **A stale fixture in a developer's worktree can still hide a creation bug** -
  the clean-archive run is the gate that cannot be fooled: those files do not
  exist in the export, so only creation can make the suite pass.
- **The seam duplicates two platform calls in test code** - accepted: six lines
  per platform, and it has no behaviour of its own to drift from, unlike a
  reimplementation of file handling. The alternative (creating the fixture
  through `fun_file_open`, which adds `fileHandle.c` and what it reaches to
  `tests/file_concurrent`) couples a thin suite to library internals it never
  exercises, which is the larger long-term cost. The coupling rationale is D2.
- **Three build scripts must each be edited to select the right unit** - a
  forgotten path fails at link with an undefined reference and a wrong-platform
  path fails to compile, so both mistakes surface on the first build rather than
  at run time; `check-build-scripts.sh` runs over the edited scripts as a second
  gate.
- **Removal runs on every normal exit** - both mains keep one cleanup tail after
  the case chain, so success, a case failure and a creation failure all reach it,
  and a creation failure first removes what it already made. Only a crash or a
  kill skips removal; the existing `.gitignore` rule keeps such a leftover
  invisible to `git status`, and idempotent creation means the next run passes
  anyway.
- **`openspec/specs/test-stdlib-cleanup/spec.md` already has a "File fixtures
  are pre-created" scenario** ("checked into the repository as a fixture rather
  than created with `fopen`/`fwrite` at test time"). That scenario is
  intentionally left unmodified, because this change is ADDED-only and rewriting
  another capability's requirement is not this change's business. The recorded
  carve-out is the closing sentence of the new test-fixtures requirement "Suites
  create the fixtures they cannot check in": immutable reference data MAY stay
  checked in, while a scratch target that must exist only at run time (lock
  target, FIFO, named pipe) is created through the seam and removed afterwards.
  That keeps the archived scenario's intent - no `fopen`/`fwrite` in tests, no
  committed scratch state - while the two sentences read together rather than in
  conflict. If the tree should instead state the carve-out inside
  `test-stdlib-cleanup` itself, that is a separate MODIFIED delta, not a silent
  rewrite here.
- **A remaining Windows short completion would mean the flake is not fixture
  ordering** - then it is a library defect and must be reported; the assertion
  stays `got == 4` and no retry may be added.
- **Running a suite directly from another directory puts its fixtures in that
  directory** - accepted, and the reason the runner's suite-directory working
  directory is specced rather than left implicit.

## Migration Plan

None: test-only, no deployed state, no data migration. Existing developer
worktrees keep their leftover fixture files, which the idempotent creation step
accepts; the first run after the change also removes them. Rollback is reverting
the commit; the library and its consumers are unaffected.