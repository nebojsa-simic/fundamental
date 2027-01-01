# Design

## Context

See `proposal.md` - Why. The filesystem create path is:

- `src/filesystem/file_create.c` renders the `Path` into a 512-byte string
  through `fun_path_render_shared` (which rejects invalid root shapes and
  other structural Path errors), applies an explicit post-render check that
  rejects an empty relative rootless Path, then calls
  `int fun_platform_file_create(const char *path)`. Any negative return is
  mapped to `ERROR_CODE_PERMISSION_DENIED` (`"Cannot create file"`).
- `arch/filesystem/windows-amd64/file_create.c` converts UTF-8 to UTF-16 and
  calls `CreateFileW` with `CREATE_ALWAYS`; it returns `0` on success and `-1`
  on conversion or open failure. It has no explicit NULL-path guard and ignores
  the `CloseHandle` return value.
- `arch/filesystem/linux-amd64/` currently has only `directory.c`,
  `file_exists.c`, `file_size.c` and `path.c`. Sibling Linux units are
  freestanding: they include only minimal headers and issue raw x86_64
  `syscall` inline assembly (`file_size.c` uses a local static inline
  `syscall2` helper with `"a"(n)` and `"D"`/`"S"` operands).
- `tests/filesystem` builds `src/filesystem/directory.c`, `file_exists.c`,
  `file_size.c`, `path.c` and `walk.c` plus the matching platform arch units
  on both platforms, but does not compile `src/filesystem/file_create.c` or
  either platform `file_create.c` unit.
- The Linux test seam links the test-only raw-syscall support unit
  `tests/test_sys_linux-amd64.c`, which supplies the closed POSIX symbol
  surface (`open`, `close`, `stat`, `chmod`, ...). It has no `umask` symbol.
- The repository already uses compile-time test seams: `FUN_INI_TEST_SEAMS`
  in config/ini units and `FUNDAMENTAL_TEST_PATH_HOOKS` with
  `arch/filesystem/windows-amd64/path_test_hooks.h` in the Windows filesystem
  path unit. Both are inert in production builds because the defining build
  scripts are test-only.
- Reference implementation for the missing unit exists in fundamental-cli
  commit `587f453` (`vendor/fundamental/arch/filesystem/linux-amd64/file_create.c`).

## Goals / Non-Goals

**Goals:**

- Provide the Linux `fun_platform_file_create` implementation so freestanding
  Linux builds that compile `src/filesystem/file_create.c` link and create or
  truncate files directly through the kernel.
- Compile `src/filesystem/file_create.c` and the platform `file_create.c` unit
  into the filesystem suite on both platforms, and cover the create, truncate,
  error, Linux mode and Linux close-failure behaviors at the public API
  boundary.
- Keep the test suite freestanding and within the test source policy, using
  seam units for inherently OS-specific probes (umask/mode, direct platform
  call, test-only close-failure hook).

**Non-Goals:**

- No Linux `tests/archive` build or fixture seam work; the archive suite stays
  as-is.
- No change to `arch/filesystem/windows-amd64/file_create.c`, the public API,
  the 512-byte path buffer, or `fun_filesystem_create_file` truncation
  semantics.
- No test seam behavior in production builds: the Linux close-failure hook is
  compiled only under `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS`, which only the
  Linux filesystem test build script defines.
- No fundamental-cli vendoring or smoke-test redesign.

## Decisions

### Linux platform unit uses raw `open`/`close` syscalls

`arch/filesystem/linux-amd64/file_create.c` includes `<stddef.h>` and defines
local constants `SYS_open 2`, `SYS_close 3`, `O_WRONLY 00000001`,
`O_CREAT 00000100`, `O_TRUNC 00001000`, and `CREATE_MODE 0644`. Two local
`static inline` helpers (`syscall1` for `close`, `syscall3` for `open`) use the
same inline-assembly style as `arch/filesystem/linux-amd64/file_size.c`:
`"syscall"` with `"=a"(ret)`, input register constraints `"a"`, `"D"`, `"S"`,
`"d"` where needed, and clobbers `"rcx"`, `"r11"`, `"memory"`.

`fun_platform_file_create(const char *path)`:

1. Returns `-1` when `path == NULL` before issuing any syscall.
2. Calls `open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644)`. A negative return
   (Linux syscalls return `-errno`) returns `-1`.
3. Calls `close(fd)`. Under `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS`, when the
   test hook has forced close failure, the close result is treated as `-1`
   after the real `close(fd)` call so the descriptor is not leaked. A negative
   close result returns `-1`; otherwise returns `0`.

`O_CREAT` applies `0644` only when creating; truncating an existing file keeps
its existing mode, and the process umask applies to the creation mode. The
unit captures no `errno` and does not inspect the returned error number because
`src/filesystem/file_create.c` maps every negative platform result to the same
`ERROR_CODE_PERMISSION_DENIED` error.

Alternatives considered: calling libc `open`/`close` breaks the repository's
`-nostdlib -ffreestanding` builds; using `fun_file_open` would pull the async
file module and its Windows/Linux ring machinery into the filesystem layer for
a synchronous create-and-close operation and would conflict with the existing
platform signature.

### Close-failure compile-time test seam

Testing the close-failure return path needs a deterministic failure without a
real kernel close error. The design follows the existing
`FUNDAMENTAL_TEST_PATH_HOOKS` pattern:

- New `arch/filesystem/linux-amd64/file_create_test_hooks.h` declares, only
  under `#ifdef FUNDAMENTAL_TEST_FILE_CREATE_SEAMS`,
  `void fun_test_file_create_set_close_failure(int enabled);`.
- `arch/filesystem/linux-amd64/file_create.c` implements that hook and a file-static
  `g_test_close_failure` flag only under the same macro. When the macro is
  undefined (production and all non-filesystem builds), the hook symbol,
  flag and forced-failure branch are absent from the object; the production
  close-result check (`< 0` -> `-1`) remains.
- `tests/filesystem/build-linux-amd64.sh` adds
  `-DFUNDAMENTAL_TEST_FILE_CREATE_SEAMS` to its `CFLAGS` for the whole Linux
  filesystem suite compile, so the arch unit and Linux seam both see the
  macro. The Windows build script does not define it and the Windows arch unit
  is unchanged.

The hook is enabled only inside the Linux seam test and reset to disabled after
the call; the real `close(fd)` always runs first so the test leaves no open
descriptor.

### Filesystem suite coverage and seam additions

Both `tests/filesystem/build-linux-amd64.sh` and
`tests/filesystem/build-windows-amd64.bat` add
`src/filesystem/file_create.c` and their platform's `file_create.c` unit to the
existing source list, preserving the bounded build-script grammar and existing
compile/link flags (apart from the Linux test-only define above).

Shared tests in `tests/filesystem/test_filesystem.c` use the library API only
(`fun_filesystem_create_file`, `fun_file_exists`, `fun_file_size`) and existing
fixture helpers (`test_filesystem_write_fixture`,
`test_filesystem_remove_fixture`, `test_filesystem_seam_fixture_path`,
`make_path_from_string`, `print_test_result`, `print_skip_result`):

- Create a new empty file under the existing `test_output` directory; verify
  success, existence, and size `0`.
- Truncate an existing non-empty file written through the fixture seam; verify
  success, existence, and size `0`.
- Request a file under a missing parent directory; verify an error is returned
  and no file is created.
- Path validation scenarios already in the `filesystem` spec:
  - relative rootless Path with `count == 0` and non-NULL components ->
    `ERROR_CODE_PATH_INVALID`, no file created;
  - Path with `components == NULL` (including count `0`) ->
    `ERROR_CODE_NULL_POINTER`;
  - invalid root shapes (`root` non-NULL with `is_absolute = false`, empty
    root, trailing separator) -> `ERROR_CODE_PATH_INVALID`, with an existing
    canary file left untruncated and no relative file created.
- Linux creation mode (only when the seam reports mode support, otherwise
  `print_skip_result`): a runtime probe,
  `create_file_mode_dir_supports_modes`, creates
  `test_output/create_file_mode_probe.txt` through
  `fun_filesystem_create_file` under umask `077` and checks that its mode bits
  are `0600` through the seam (restoring the previous umask and removing the
  probe file). When the probe confirms mode semantics, each case uses its named
  `test_output/create_file_mode_*.txt` path. When the probe does not confirm
  mode semantics (for example WSL `/mnt/c` drvfs reports `0777` for every
  file), the case instead creates a distinct temp-root file from
  `test_filesystem_seam_fixture_path(TEST_FS_FIXTURE_POSIX_DOUBLE_SLASH, "", ...)`
  and registers that path for defensive cleanup in `cleanup_tests()`. For each
  umask setting `022`, `000`, and `077`, the case saves the current process
  umask through the seam, sets the target umask, creates the file through
  `fun_filesystem_create_file`, verifies its mode bits through the seam
  (`0644`, `0644`, `0600` respectively, proving both the requested `0644`
  creation mode and umask application), restores the previous umask
  unconditionally through the seam, and removes the file. Only an unsupported
  platform seam (`file_mode_supported()` false, i.e. Windows) skips; if both
  `test_output` and the temp-root fallback ignore mode bits (or any mode
  assertion fails), the case reports a failed check rather than a skip.
  All three files are cleaned up on every path before `cleanup_tests()` runs.
- Linux direct platform NULL path (only when supported, else
  `print_skip_result`): assert that `fun_platform_file_create(NULL)` returns
  `-1`. Windows does not support this probe and records a skip; its unit is
  unchanged, and library-level Path validation keeps NULL out of the platform
  call.
- Linux close-failure path (only when supported, else `print_skip_result`):
  reset the hook to enabled, call `fun_filesystem_create_file` on a fresh
  `test_output` path, reset the hook to disabled unconditionally, and verify
  `ERROR_CODE_PERMISSION_DENIED` plus an existing zero-length file at the
  target path; remove the file. Windows does not support this probe and
  records a skip.

Every file created by the new shared tests (the new empty file, truncate
fixture, named mode and probe files, registered temp-root fallback mode paths,
close-failure file, and validation canary) is removed through
`test_filesystem_remove_fixture` in the test body on success and failure paths;
`cleanup_tests()` also defensively removes those named fixture paths and any
registered temp-root mode fallback paths before its final
`remove_dir("test_output")`, so the suite leaves a clean tree and repeated runs
pass.

`tests/filesystem/test_filesystem_seam.h` gains a small platform-neutral seam
surface implemented in both existing seam units:

- `bool test_filesystem_seam_file_mode_supported(void);`
- `bool test_filesystem_seam_set_umask(unsigned int mask, unsigned int *previous);`
  (sets the process umask to `mask`; when `previous != NULL` writes the prior
  mask so the caller can restore it with another call)
- `bool test_filesystem_seam_file_mode(const char *path, unsigned int *mode);`
  (returns permission bits `0777`)
- `bool test_filesystem_seam_platform_file_create_null_supported(void);`
- `bool test_filesystem_seam_platform_file_create_null_rejected(void);`
- `bool test_filesystem_seam_platform_file_create_close_failure_supported(void);`
- `bool test_filesystem_seam_set_platform_file_create_close_failure(bool enabled);`

Linux implementations use `umask`/`stat` (mode support true, NULL probe calls
`fun_platform_file_create(NULL) == -1`, close-failure helpers include
`file_create_test_hooks.h` under `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS` and call
`fun_test_file_create_set_close_failure`). The seam declares
`extern int fun_platform_file_create(const char *path);`, which is permitted in
a seam unit and remains forbidden in shared sources. Windows implementations
return `false` for the mode, direct-platform NULL and close-failure probes, so
the shared tests skip those cases there. To supply the Linux `umask` symbol
without libc, `tests/test_sys_linux-amd64.c` adds `mode_t umask(mode_t mask)`
issuing raw x86_64 syscall `95` (sibling of its existing `chmod`/`fchmod`
wrappers). The umask is process-global, so the test always restores it within
the same test function before finishing; the suite runs single-threaded.

### Spec deltas preserve existing requirement blocks

The `test-stdlib-cleanup` delta uses `## MODIFIED Requirements` with the exact
requirement header `Seam and shared file operations prefer library primitives`
and both existing scenarios copied verbatim. Its description is reworded from
"use implemented semantically matching library primitives where they exist" to
"use matching library primitives" and lists the now-implemented
`fun_filesystem_create_file` among the primitives; it states the primitive is
cross-platform for zero-length create/truncate, while native non-truncating
create/delete and non-empty fixture seams remain seam-only (native
content-writing fixture seams stay permitted for non-empty fixture data). This
wording keeps the description at 495 characters for strict validation. A new
scenario `File creation uses library primitive` covers the newly mandated
primitive and explicitly permits native content-writing fixture seams for
non-empty fixture data without changing the copied scenarios.

The `filesystem` delta uses `## MODIFIED Requirements` with the exact
requirement header `Create empty file`, all existing scenarios copied verbatim,
description clauses added for reporting an error without rolling back the
created/truncated file on platform close failure and for the Linux `0644`
creation mode subject to the process umask, and four new Linux scenarios
appended: creation mode under umasks `022` (`0644`), `000` (`0644`) and `077`
(`0600`), and platform close failure reporting `ERROR_CODE_PERMISSION_DENIED`
with the zero-length file created at the target path.

### Documentation update

`AGENTS.md` has the same stale claim that `fun_filesystem_create_file` is not
required because it has no Linux backend, and its Linux raw-syscall support
unit description lists the supplied POSIX surface. Update both sentences to
match the new backend, the seam probes and the added `umask` symbol.

## Risks / Trade-offs

- [The Linux unit returns `-1` when `close` fails after a successful
  create/truncate, so the library reports an error even though the file
  changed] -> This matches the agreed contract and reference patch; the
  close-failure scenario explicitly records that the target exists and the
  compile-time hook verifies the error return deterministically without rollback
  or errno-specific reporting outside scope.
- [Test hook symbols could leak into production objects] -> The hook header,
  flag and function are compiled only under `FUNDAMENTAL_TEST_FILE_CREATE_SEAMS`,
  which only the Linux filesystem test build script defines; task verification
  inspects a production object with `nm` to confirm the hook symbol is absent.
- [Changing process umask in a test could leak to later tests] -> The test
  saves and restores the previous mask unconditionally for each umask case
  before finishing; no other filesystem tests depend on a modified umask.
- [Linux-only probes skip on Windows, leaving the Windows direct platform NULL
  path and close-failure path untested] -> The Windows arch unit is explicitly
  out of scope and has no NULL guard or close-failure reporting; the public API
  rejects invalid Paths before the platform call and the Windows unit is
  exercised by create/truncate tests.
- [New fixture files left under `test_output` would make `cleanup_tests()`
  fail to remove the directory] -> Each new test removes its created files, and
  `cleanup_tests()` explicitly removes the named fixture paths before removing
  `test_output`; repeated runs are verified in tasks.
- [New Linux unit is only linked into the filesystem suite in this change]
  -> The archive suite remains Windows-only by scope; Linux consumers that
  compile `src/filesystem/file_create.c` (including generated builds) now have
  the required symbol, which is the reported failure mode.
