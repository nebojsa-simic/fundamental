# Proposal

## Why

A security review of the config module, run after the environment-fallback
fix, verified three memory-safety / file-access defects (all pre-existing,
none introduced by that fix):

1. **Stack buffer overflow on deep executable paths (high).**
   `fun_config_load()` passes `const char *exe_dir_comps[16]` and
   `joined_comps[20]` into `fun_path_from_cstr()` / `fun_path_join()`,
   but those write up to a hard-coded 256 components and take no capacity.
   An executable directory with 17+ components already overflows; both
   error returns are ignored. `src/tls/tls_roots.c` has the same shape
   with 64 components.
2. **Windows reparse-point guard is ineffective (medium).**
   `CreateFileA()` follows a symbolic link unless
   `FILE_FLAG_OPEN_REPARSE_POINT` is passed, so
   `fun_platform_is_reparse_point()` sees the target's attributes.
   A config file swapped for a link is therefore read and written
   through, contradicting the documented guarantee that a link is
   refused.
3. **Linux INI reads follow links and accept non-regular files (medium).**
   The read open uses `O_RDONLY` only, unlike the size and write opens
   which use `O_NOFOLLOW`. A planted symlink discloses any readable file
   through the config API, and a FIFO makes `fun_config_load()` block
   indefinitely at startup.

Two smaller verified issues are fixed too: a present-but-empty environment
variable is reported as "not found" on Windows, and the environment
fallback's read limit is duplicated at the call site (a faithful revert of
the #9 fix is invisible to the default test build).

## What Changes

- Introduce `FUN_PATH_MAX_COMPONENTS` (256) in `path.h`, use it in
  `src/filesystem/path.c`, and size every internal `Path` component array
  from it (`config.c`, `tls_roots.c`), with `_Static_assert`s so a smaller
  array cannot be reintroduced. Check `fun_path_from_cstr()` /
  `fun_path_join()` results in `fun_config_load()`.
- Windows: add `FILE_FLAG_OPEN_REPARSE_POINT` to every config `CreateFileA()`
  (read, size, write) and refuse reparse points on the read path as well.
- Linux: open INI reads with `O_NOFOLLOW | O_NONBLOCK`, and require a
  regular file via `fstat` in read, size and write helpers; `O_NONBLOCK`
  also keeps FIFOs from blocking. This also fixes the
  `fun_platform_get_file_size()` directory case from issue #12.
- Windows: treat a present-but-empty environment variable as found (`""`).
- Linux fallback: read `/proc/self/environ` through one helper that derives
  the limit from the buffer capacity, plus a static assert on the buffer
  size.
- Document that INI/env values are truncated at the documented limits, and
  that symlinked INI files are refused on both read and write.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `path-type`: adds a component-capacity guarantee for string→Path
  conversion and join.
- `config`: adds regular-file/symlink enforcement for INI access and
  empty-environment-variable semantics.

## Impact

- `include/fundamental/filesystem/path.h`, `src/filesystem/path.c`
- `src/config/config.c`, `arch/config/linux-amd64/env.c`,
  `arch/config/windows-amd64/env.c`, `include/fundamental/config/config.h`
- `src/tls/tls_roots.c` (component array sizing only)
- `tests/config/`, `tests/path_type/` (regression tests)
- Behavior change: an INI file that is a symlink is now ignored on read
  (it was already refused on write), and a non-regular INI (FIFO, device)
  is ignored instead of being read or blocking. Non-regular files with a
  size query now report `WRITE_FAILED` rather than a bogus size.
- Deferred to follow-up issues (require an API/error-channel decision, not
  a safe patch): fail-open when the 8 KiB env/CLI value pool is exhausted,
  and unifying value-truncation semantics across platforms.