# Tasks

## 1. Test-only fixture seam

- [x] 1.1 Add `tests/file_fixture.h`: include guard, `<stdbool.h>`, and two
  declarations - `bool test_fixture_create(const char *path);` (create the file
  when absent, never truncate an existing one) and
  `bool test_fixture_remove(const char *path);` (best-effort delete; true when
  the path is gone, including when it was already gone). The header documents
  that the implementation is a per-platform unit selected by the test build
  scripts, that it is not part of the vendored library, and that shared test code
  calls only these two functions. Verify: the header contains no platform
  include and no `"fundamental/..."` include, and `grep -nE 'windows\.h|sys/stat\.h|#ifdef' tests/file_fixture.h` prints nothing.
- [x] 1.2 Add `tests/file_fixture_windows-amd64.c`: implement
  `test_fixture_create` with
  `CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL)`
  followed by `CloseHandle`, and `test_fixture_remove` with `DeleteFileA`,
  returning true when it succeeds or the error is `ERROR_FILE_NOT_FOUND`.
  Verify: compile it standalone with
  `cd tests && gcc -std=c11 -Wall -Wextra -c file_fixture_windows-amd64.c -o nul`
  - no warnings.
- [x] 1.3 Add `tests/file_fixture_linux-amd64.c`: implement
  `test_fixture_create` with `open(path, O_RDWR | O_CREAT, 0600)` followed by
  `close`, and `test_fixture_remove` with `unlink`, returning true when it
  succeeds or `errno` is `ENOENT`. Verify:
  `cd tests && gcc -std=c17 -Wall -Wextra -c file_fixture_linux-amd64.c -o /tmp/ff.o`
  - no warnings.
- [x] 1.4 Select the unit in the three build scripts that need it:
  `tests/fileLock/build-windows-amd64.bat` and
  `tests/fileLock/build-linux-amd64.sh` get their platform's unit,
  `tests/file_concurrent/build-linux-amd64.sh` gets the Linux unit, and
  `tests/file_concurrent/build-windows-amd64.bat` stays the existing stub.
  Verify: `git diff` on the three scripts adds exactly one path each, all under
  `tests/`, and no `arch/`, `src/` or `include/` path is added or removed;
  `cd tests/fileLock && ./build-windows-amd64.bat` and `./build-linux-amd64.sh`
  link, `cd tests/file_concurrent && ./build-linux-amd64.sh` links, and
  `./check-build-scripts.sh` passes.

- [x] 1.5 Record the rule in `AGENTS.md`'s "Test Organization" section: a suite
  creates a run-time fixture it cannot check in through the test-only seam
  (`tests/file_fixture.h` plus one unit per platform selected by the build
  script), before the first case that uses it, idempotently, and removes it
  afterwards; the units live under `tests/` and are not vendored. Verify: the
  wording names the seam and matches the requirements in
  `specs/test-fixtures/spec.md`.

## 2. `tests/fileLock`

- [x] 2.1 In `tests/fileLock/test.c`, create `test_lock.txt` and
  `test_lock_exclusive.txt` with `test_fixture_create` before the first lock case
  runs (in `main`, before `test_fun_lock_file_basic`), report a failed creation
  through the existing console lines instead of locking a missing file, and
  remove both with `test_fixture_remove` after the last unlock. Verify:
  `rm -f tests/fileLock/test_lock*.txt`, then build and run the suite on Windows
  and Linux - "All file lock tests passed!" with no "Basic lock test failed", and
  both files are gone afterwards.
- [x] 2.2 Prove idempotency for this suite. Verify: run the suite twice in a row
  with no manual steps between the runs (both pass), then pre-create
  `tests/fileLock/test_lock.txt` by hand (`touch`) and run again - still
  "All file lock tests passed!".
- [x] 2.3 Prove the clean-tree case for this suite. Verify:
  `git archive HEAD | tar -x -C "$TMPDIR/fundamental-clean"`, then in that tree
  build and run `tests/fileLock` twice on Windows (`build-windows-amd64.bat` +
  `test.exe`) and twice on Linux (`build-linux-amd64.sh` + `./test`); all four
  runs pass and `git status` in the extracted tree lists no fixture file.
- [x] 2.4 Confirm the shared source stayed portable. Verify:
  `grep -nE '#ifdef|windows\.h|sys/stat\.h|pthread|int fd' tests/fileLock/test.c`
  prints nothing, and the only fixture-related include is
  `#include "../file_fixture.h"`.

## 3. `tests/file_concurrent` (Linux)

- [x] 3.1 In `tests/file_concurrent/test.c`, create
  `test_concurrent_lock.txt`, `test_concurrent_timeout.txt`,
  `test_concurrent_held.txt` and `test_concurrent_relock.txt` with
  `test_fixture_create` before the first case runs, and remove them after the
  last case. The null-handle case needs no target: `fun_lock_file` rejects a
  NULL handle before it touches the path. Verify:
  `rm -f tests/file_concurrent/test_concurrent_*.txt`, then build and run - all
  seven cases pass, the suite prints "All concurrent file tests passed!", and no
  `test_concurrent_*.txt` remains.
- [x] 3.2 Prove idempotency and the clean-tree case for this suite. Verify: run
  `./test` twice in a row with no manual steps (both pass), pre-create one target
  by hand and run again (passes), then repeat in the tree extracted with
  `git archive HEAD` and confirm both runs pass with no fixture file left.
- [x] 3.3 Confirm the shared source stayed portable. Verify:
  `grep -nE '#ifdef|windows\.h|sys/stat\.h|pthread|int fd' tests/file_concurrent/test.c`
  prints nothing, and the only fixture-related include is
  `#include "../file_fixture.h"`.
- [x] 3.4 In `tests/file_concurrent/test.c`, assert the specific code for the
  null-handle case: `result.code == ERROR_CODE_NULL_POINTER` on top of
  `fun_error_is_error(result)`, so an implementation that opened the path before
  validating the handle would return `FILE_NOT_FOUND` and fail the case instead
  of passing it. Verify: a scratch copy whose expectation is changed to
  `ERROR_CODE_FILE_NOT_FOUND` reports "Lock null handle test failed" and exits 1,
  while the shipped assertion passes.

## 4. `tests/fileHandle` short-read determinism

- [x] 4.1 In `tests/fileHandle/platform_linux-amd64.c`, order the FIFO case as
  create - start writer - open reading handle - join writer - submit
  `fun_file_read_at`, and keep the expectation `ASYNC_COMPLETED` with
  `got == 4`. Verify: build and run the suite - `unknown_size_read_short_completion`
  passes and no other case changes outcome.
- [x] 4.2 Make the ten-run check from the design. Verify: on Linux run the suite
  ten consecutive times while a background CPU load is active
  (`for i in $(seq 10); do ./test || echo "run $i failed"; done` with a busy
  loop in the background) and confirm no run reports a failure.
- [x] 4.3 In `tests/fileHandle/platform_windows-amd64.c`, state the ordering
  dependency the case already relies on (the read is submitted only after
  `WriteFile` reports 4 written bytes to a `PIPE_TYPE_BYTE | PIPE_WAIT` pipe),
  without changing the assertion. Verify: `git diff` on the file shows comment
  changes only plus, if any code moves, no change to the `got == 4 &&
  memcmp(buffer, "data", 4) == 0` condition; then run the suite ten consecutive
  times under load on Windows with no failure.
- [x] 4.4 Prove the assertion was not loosened. Verify: `git diff` for
  `tests/fileHandle/` contains no retry loop, no byte-count change and no
  relaxation of `TEST_CASE_PASS`; a deliberately shortened read (temporarily
  writing fewer bytes locally, uncommitted) still fails the case.

## 5. Full-suite gates on the changed tree

- [x] 5.1 Verify `run-tests-windows-amd64.bat` from the repository root prints
  `failed=0` and "All tests completed successfully", with `tests/fileLock` and
  `tests/fileHandle` among the passed suites.
- [x] 5.2 Verify `./run-tests-linux-amd64.sh` from the repository root prints
  `failed=0` and "All tests completed successfully", with `tests/fileLock`,
  `tests/file_concurrent` and `tests/fileHandle` among the passed suites.
- [x] 5.3 Verify the clean-archive gate end to end: extract
  `git archive HEAD` into an empty temporary directory and run both full runners
  there twice each; every run ends on "All tests completed successfully" with no
  failed suite.
- [x] 5.4 Verify `git status` is clean after the runs in the working tree and in
  the extracted trees (no untracked fixture file, no modified `.gitignore`).
- [x] 5.5 Verify `./check-format.sh` prints "Format check passed" with
  clang-format 22.1.8 and `./check-build-scripts.sh` passes.
- [x] 5.6 Verify `openspec validate "fix-test-fixture-hygiene" --strict` is
  green.

## Verification evidence

- Full runners on the changed tree: Windows `passed=50 failed=0 skipped=5`,
  Linux `passed=52 failed=0 skipped=3`, both ending on "All tests completed
  successfully"; `tests/fileLock`, `tests/file_concurrent` and
  `tests/fileHandle` were among the suites compiled and run.
- Clean-archive gate: `git archive HEAD` extracted into an empty directory plus
  the ten changed/new files; `tests/fileLock` (Windows and Linux),
  `tests/file_concurrent` (Linux) and `tests/fileHandle` (both) built and passed
  twice each from a state with no fixture file, with no fixture left behind; a
  hand-made `test_lock.txt` / `test_concurrent_held.txt` leftover did not break
  a rerun; both full runners completed twice in the export (`passed=50 failed=0
  skipped=5` on Windows, `passed=52 failed=0 skipped=3` on Linux) and no
  `test_lock*.txt` or `test_concurrent*.txt` remained.
- Seam behaviour: `test_fixture_create` preserved the content of an existing
  5-byte file (never truncates), `test_fixture_remove` returned true twice for
  the same path, and a leftover fixture did not fail the next run.
- Portability: the `#ifdef|windows.h|sys/stat.h|pthread|int fd` grep is empty in
  both lock suites and `../file_fixture.h` is their only fixture include;
  `tests/file_concurrent` creates the four targets its cases lock.
- Short-read determinism: `unknown_size_read_short_completion` passed ten
  consecutive Linux runs under four busy loops, nine more as three concurrent
  copies, and ten consecutive Windows runs under load; a deliberately shortened
  writer made the case fail, so `got == 4 && memcmp(buffer, "data", 4) == 0` is
  still enforced. The Linux FIFO case reports `TEST_CASE_FAIL` (not a hang) when
  the reading handle cannot open: with a simulated open failure the suite
  returned failure in under a second, while the same simulation with the
  unconditional join timed out. The writer's job is now static so a detached
  writer can never point at a returned frame; the success path is unchanged
  (`unknown_size_read_short_completion` still passes on both platforms).
- Gates: `check-format.bat` printed "Format check passed (362 files)" with
  clang-format 22.1.8 (`check-format.sh` is not runnable in this WSL - no
  clang-format binary - so every new/changed file was dry-run checked
  individually), `check-build-scripts.sh` printed "Build-script check passed
  (115 scripts audited)", and `openspec validate --strict` is green.
- `git status --short` after the runs lists only the intended edits and the three
  new test-only units: no fixture file, no build output, no `.gitignore` change.

## Workflow follow-up

- Vendor the library into `../fundamental-cli` and run its smoke test on both
  platforms before pushing, per the AGENTS.md pre-push checklist; the change
  touches no library source, so the expected result is an unchanged vendored
  tree.
- Archive the change after review with `openspec archive`, which creates
  `openspec/specs/test-fixtures/spec.md` and adds the working-directory
  requirement to `openspec/specs/test-suite-runner/spec.md`.
- If the tree should state explicitly that a suite may create fixtures which
  cannot be checked in, follow up with a separate MODIFIED delta on
  `test-stdlib-cleanup`'s "File fixtures are pre-created" scenario; this change
  is ADDED-only and leaves that scenario as it stands.