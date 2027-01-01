# Proposal: linux-file-create

## Why

On Linux, `src/filesystem/file_create.c` calls `fun_platform_file_create`, but
`arch/filesystem/linux-amd64/` has no `file_create.c` unit. Any freestanding
Linux build that calls `fun_filesystem_create_file` (archive extraction,
tooling) therefore fails to link with an undefined reference, as reproduced end
to end in fundamental-cli issue #23 OBS-01. The Windows backend exists, but the
filesystem test suite never compiles or exercises either `file_create.c` unit.

## What Changes

- Add `arch/filesystem/linux-amd64/file_create.c` implementing
  `int fun_platform_file_create(const char *path)` with raw x86_64 `open` and
  `close` syscalls (`O_WRONLY | O_CREAT | O_TRUNC`, creation mode `0644`
  subject to the process umask), returning `0` on success and `-1` on a NULL
  path, open failure, or close failure. This matches the Windows unit's `0`/`-1`
  signature and success/failure convention; unlike the Windows unit (which has
  no explicit NULL guard and ignores `CloseHandle` failure), the Linux unit
  guards NULL and reports close failure, so the library reports an error
  without rolling back the created or truncated file when the platform close
  fails. Add a compile-time test-only seam header and hook
  (`FUNDAMENTAL_TEST_FILE_CREATE_SEAMS`, absent from production builds)
  following the repository's existing test-hook pattern so the close-failure
  return path is deterministically testable.
- Extend `tests/filesystem` on both platforms to compile
  `src/filesystem/file_create.c` and the platform `file_create.c` unit, and
  cover creating a new empty file, truncating an existing non-empty file,
  missing-parent failure, the existing Path validation error scenarios, the
  Linux creation mode under umasks `000`, `022`, and `077`, a Linux direct
  platform NULL-path probe, and the Linux close-failure path through the
  compile-time test seam. Add platform seam helpers for Linux
  umask/mode inspection and the Linux platform probes, backed by a raw-syscall
  `umask` symbol in `tests/test_sys_linux-amd64.c`.
- Update the `test-stdlib-cleanup` requirement that says
  `fun_filesystem_create_file` is not required (no Linux backend; Windows
  truncates) to reflect that it is now implemented on both platforms, add a
  scenario covering file creation/truncation through that primitive, and add
  Linux creation-mode and close-failure scenarios to the `filesystem` Create
  empty file requirement.
- Update the stale test-source policy wording in `AGENTS.md` to match the new
  backend and the extended Linux raw-syscall test support unit.

No public API or `fun_filesystem_create_file` truncation semantics change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `filesystem`: adds Linux creation-mode behavior (mode `0644` subject to the
  process umask) and Linux creation-mode/close-failure scenarios (reporting
  an error without rolling back the created/truncated file on close failure)
  to the existing Create empty file requirement; all existing scenarios are
  preserved verbatim.
- `test-stdlib-cleanup`: updates the seam/shared file-operation preference
  requirement to include the now-implemented `fun_filesystem_create_file`
  primitive on Linux and Windows and adds a matching scenario for test file
  creation/truncation through the library primitive.

## Impact

- `arch/filesystem/linux-amd64/file_create.c`: new freestanding raw-syscall
  platform unit.
- `arch/filesystem/linux-amd64/file_create_test_hooks.h`: test-only hook
  declarations compiled only when `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS` is
  defined.
- `tests/filesystem/test_filesystem.c` and both platform seam units/headers:
  new create-file coverage and seam helpers.
- `tests/filesystem/build-linux-amd64.sh` and `build-windows-amd64.bat`:
  compile `src/filesystem/file_create.c` and the matching platform
  `file_create.c` unit; the Linux script additionally defines
  `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS` for the filesystem suite compile only.
- `tests/test_sys_linux-amd64.c`: adds raw-syscall `umask` support for the
  Linux seam.
- `AGENTS.md`: updates the stale `fun_filesystem_create_file` and Linux
  raw-syscall surface descriptions.
- No change to fundamental-cli, the Windows `file_create.c` unit, the archive
  suite build scripts, or the public filesystem API.
