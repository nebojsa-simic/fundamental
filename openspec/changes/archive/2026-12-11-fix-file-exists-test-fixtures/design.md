# Design

## Context

See proposal.md — Why. The test runs with the suite directory as its working
directory and currently relies on fixture data under `test_output/` that is
ignored by git and therefore absent after a clone. It also has a Windows+Linux
`#ifdef` block already, and its Linux build script lacks the console module.

## Goals / Non-Goals

**Goals:**
- The suite passes from a clean checkout and leaves no fixture state behind.
- A real assertion failure makes the runner fail (nonzero exit code).

**Non-Goals:**
- Changing the filesystem/file APIs or adding a file-delete library function.
- Restructuring the other file_* test suites.

## Decisions

### D1: Create fixtures at startup with `fopen` and `fun_filesystem_create_directory`

The library has no portable file-delete API and no Linux
`fun_platform_file_create` implementation, so fixtures are created with C
standard `fopen(path, "wb")` and cleaned up with C standard `remove(path)`.
Directories are created with the existing, platform-independent
`fun_filesystem_create_directory` (which also creates parents). This keeps the
test self-contained without expanding the library or adding arch code.

### D2: Setup before assertions, teardown after

`setup_fixtures()` runs before the first test group and `cleanup_fixtures()`
after the last, removing the three files, the three fixture directories and
`test_output/`. Removing a directory only works when empty, so file removal is
attempted first. Setup is idempotent because create-directory treats an
existing directory as success and `fopen` truncates.

### D3: Count failures and return nonzero

`print_test_result` increments `g_failures` on a failed assertion, and `main`
returns `g_failures ? 1 : 0`, matching the repo's test convention. The Linux
runner (`set -e`) and manual runs now fail on a bad assertion instead of always
passing; the Windows runner does not inspect `errorlevel` yet, so there the exit
code is only visible to manual runs.

## Risks / Trade-offs

- **Fixture creation could fail (permissions, read-only checkout)** → Setup
  failures surface as red assertions and a nonzero exit code instead of silent
  passes, which is the desired behavior for a test suite.
- **Leftover `test_output/` from an aborted run** → Setup is idempotent; unused
  stale entries do not affect assertions, and the next successful run removes
  the known fixtures.